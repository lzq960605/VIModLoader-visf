#include "spawn_ahead.h"

#include <string.h>

#include "native_bridge.h"
#include "script_types.h"
#include "tick.h"

namespace vp {
namespace {

constexpr int kSpares = 12;
constexpr int kBurst = 6;
constexpr uint64_t kGapFrames = 45;
constexpr int kMaxWait = 300;
constexpr int kPerCall = 4;
constexpr uint32_t kKeepFree = 16;
constexpr float kUnder = 30.f;
constexpr float kMostLift = 3.f;

enum class Step { Empty, Making, Ready };
struct Spare {
    Step step;
    uint64_t model;
    ScriptHold job;
    EntityRef made;
};

const PedMaker kGame = {&spawn_ped, &spawn_ped_begin, &spawn_poll, &vpHostWait, &spawn_slots_free};
PedMaker g_make = kGame;
Spare g_spares[kSpares];
uint64_t g_recent[kSpares];
uint64_t g_last;
int g_run, g_next_recent;
float g_lift;
bool g_know_lift;
AheadStats g_stats;

uint64_t cell(float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    return bits;
}

template <class... T> const uint64_t* on(uint64_t native, const EntityRef& e, T... cells) {
    vp_impl_nativeInit(native);
    vp_impl_nativePush64(e.a), vp_impl_nativePush64(e.b);
    (vp_impl_nativePush64(static_cast<uint64_t>(cells)), ...);
    return vp_impl_nativeCall();
}

bool exists(const EntityRef& e) {
    const uint64_t* const r = on(kEntityExists, e);
    return r && static_cast<uint32_t>(r[0]) != 0;
}

Spare* find(uint64_t model) {
    for (Spare& s : g_spares)
        if (s.model == model && (s.step == Step::Making || s.step == Step::Ready)) return &s;
    return nullptr;
}

void remember(uint64_t model) {
    for (uint64_t m : g_recent)
        if (m == model) return;
    g_recent[g_next_recent++ % kSpares] = model;
}
void forget(uint64_t model) {
    for (uint64_t& m : g_recent)
        if (m == model) m = 0;
}

void refill(const float pos[3]) {
    if (g_run < kBurst || !g_know_lift) return;
    const float below[3] = {pos[0], pos[1], pos[2] - kUnder};
    int asked = 0;
    for (uint64_t m : g_recent) {
        if (m == 0 || find(m)) continue;
        if (asked++ == kPerCall || g_make.slots_free() <= kKeepFree) return;
        for (Spare& s : g_spares) {
            if (s.step != Step::Empty) continue;
            s = Spare{Step::Making, m, {}, {}};
            if (!g_make.begin(m, below, 0.f, &s.job)) s = Spare{}, forget(m);
            break;
        }
    }
}

void look(Spare* s) {
    if (s->step != Step::Making) return;
    const SpawnState now = g_make.poll(&s->job, &s->made);
    if (now == SpawnState::Busy) return;
    if (now == SpawnState::Failed) {
        forget(s->model);
        *s = Spare{};
        return;
    }
    s->step = Step::Ready;
    on(kFreezeEntity, s->made, 1);
}

void remove(EntityRef* e) {
    on(kMissionEntity, *e, 1, 1);
    vp_impl_nativeInit(kDeleteEntity);
    vp_impl_nativePush64(reinterpret_cast<uint64_t>(e));
    vp_impl_nativeCall();
    g_stats.deleted++;
}

void learn_lift(const EntityRef& e, float asked) {
    const uint64_t* const r = on(kGetEntityCoords, e, 1);
    if (!r) return;
    float at[3];
    memcpy(at, r, sizeof at);
    const float lift = at[2] - asked;
    if (lift > -kMostLift && lift < kMostLift) g_lift = lift, g_know_lift = true;
}

void hand_over(const EntityRef& e, const float pos[3], float heading) {
    uint64_t at[2] = {0, 0};
    const float to[3] = {pos[0], pos[1], pos[2] + g_lift};
    memcpy(at, to, sizeof to);
    on(kPlaceEntity, e, at[0], at[1], 0, 0, 0, cell(0.f));
    on(kSetEntityHeading, e, cell(heading));
    on(kFreezeEntity, e, 0);
    on(kSetEntityVisible, e, 1);
}

bool take(uint64_t model, EntityRef* out) {
    Spare* const s = find(model);
    if (!s) return false;
    for (int i = 0; i < kMaxWait && s->step == Step::Making && s->model == model; i++) {
        look(s);
        if (s->step == Step::Making && !g_make.wait()) return false;
    }
    if (s->step != Step::Ready || s->model != model) return false;
    *out = s->made;
    *s = Spare{};
    return exists(*out);
}

}

bool ahead_ped(uint64_t model, const float pos[3], float heading, EntityRef* out) {
    g_run = frame() - g_last <= kGapFrames ? g_run + 1 : 1;
    g_last = frame();
    remember(model);
    EntityRef e{};
    bool ok = take(model, &e);
    if (ok) {
        hand_over(e, pos, heading);
        g_stats.given++;
        refill(pos);
        g_make.wait();
    } else {
        refill(pos);
        ok = g_make.spawn(model, pos, heading, &e);
        if (ok) learn_lift(e, pos[2]);
        else forget(model);
    }
    g_last = frame();
    *out = e;
    return ok;
}

void ahead_tick() {
    const bool over = frame() - g_last > kGapFrames;
    uint32_t left = 0;
    for (Spare& s : g_spares) {
        look(&s);
        if (over && s.step == Step::Ready) {
            if (exists(s.made)) remove(&s.made);
            s = Spare{};
        }
        left += s.step != Step::Empty;
    }
    g_stats.spare = left;
    if (!over) return;
    memset(g_recent, 0, sizeof g_recent);
    g_run = 0;
}

AheadStats ahead_stats() { return g_stats; }

void ahead_reset(const PedMaker* maker) {
    g_make = maker ? *maker : kGame;
    for (Spare& s : g_spares) s = Spare{};
    memset(g_recent, 0, sizeof g_recent);
    g_last = 0;
    g_run = g_next_recent = 0;
    g_know_lift = false;
    g_stats = AheadStats{};
}

}
