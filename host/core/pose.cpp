#include "pose.h"

#include <stddef.h>
#include <string.h>

#include "bone_names.h"
#include "watch.h"

namespace vp {
namespace {

PoseGame g_game;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class F> F* fn(uint64_t p) { return reinterpret_cast<F*>(p); }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

constexpr uint64_t kBody = 0x00, kPartCount = 0x14, kParts = 0x18, kBodyBones = 0x1D8, kBodySkip = 0x30, kBodyPerBone = 0x60;
constexpr uint64_t kRecords = 0x28, kBoneCount = 0x6C, kRecordSize = 0x50;
constexpr uint32_t kFloatsPerBone = 12;
struct Four { float v[4]; };
struct Record { Four turn, move, size; };

uint64_t skeleton_of(const WorldRef& ped) {
    const uint64_t object = g_game.skeleton_of ? world_object(ped, g_game.ped_class) : 0;
    const uint64_t skeleton = object ? fn<uint64_t(uint64_t)>(g_game.skeleton_of)(object) : 0;
    return pointer(skeleton) ? skeleton : 0;
}
uint32_t bone_in(uint64_t skeleton, int32_t tag) {
    if (!skeleton) return kNoBone;
    const auto find = fn<uint64_t(uint64_t, uint32_t)>(g_game.bone_of);
    uint64_t r = find(skeleton, static_cast<uint32_t>(tag));
    if (const uint32_t full = r & 1 ? 0 : bone_full(static_cast<uint32_t>(tag))) r = find(skeleton, full);
    const uint32_t bone = static_cast<uint32_t>(r >> 32);
    return (r & 1) && bone < skeleton_bones(skeleton) ? bone : kNoBone;
}

struct Entry {
    bool used, tagged;
    uint64_t owner;
    WorldRef ped;
    uint64_t skeleton;
    uint32_t bone;
    int32_t tag;
    uint32_t until;
    BoneWish wish;
};
struct Bent { uint64_t skeleton; uint32_t first, count; };
struct Change { uint32_t bone; bool only_animated; BoneWish wish; };
struct Page {
    uint32_t readers, peds;
    Bent ped[kMostBentPeds];
    Change change[kMostBent];
};
struct Desk {
    uint32_t taken;
    alignas(16) Four value[kMostInBody * 3];
    Place place[kMostInBody];
    uint64_t record[kMostInBody];
};
constexpr int kDesks = 3;
struct Sitter {
    uint64_t skeleton;
    WorldRef ped;
    uint32_t until, lock, bones, shot, served;
    uint32_t ahead;
    const void* source;
    uint32_t rich, heard;
    bool painted;
    uint32_t since;
    bool settled;
    struct Sheet* sheet;
};
struct Sheet {
    Four live[kMostInBody * 3], paint[kMostInBody * 3];
    Place place[kMostInBody];
    uint8_t touched[kMostInBody];
};
constexpr uint32_t kAheadMs = 200, kSettleMs = 450;
struct State {
    Sitter sitter[kMostSitters];
    Entry entry[kMostBent];
    Page page[2];
    Desk desk[kDesks];
    alignas(16) Four work[kMostInBody * 3];
    Four shown[kMostInBody * 3];
    Place bench[kMostInBody];
};
State* g_state;
uint32_t g_live;
uint32_t g_any;
uint32_t g_used, g_now, g_bent, g_sitters;
PoseStats g_stats;
bool g_dirty;

const Page* open_page() {
    for (;;) {
        const uint32_t i = __atomic_load_n(&g_live, __ATOMIC_SEQ_CST);
        Page* const p = &g_state->page[i];
        __atomic_add_fetch(&p->readers, 1u, __ATOMIC_SEQ_CST);
        if (__atomic_load_n(&g_live, __ATOMIC_SEQ_CST) == i) return p;
        __atomic_sub_fetch(&p->readers, 1u, __ATOMIC_SEQ_CST);
    }
}
void close_page(const Page* p) { __atomic_sub_fetch(&const_cast<Page*>(p)->readers, 1u, __ATOMIC_SEQ_CST); }
const Bent* find_bent(const Page* p, uint64_t skeleton) {
    for (uint32_t i = 0; i < p->peds; i++)
        if (p->ped[i].skeleton == skeleton) return &p->ped[i];
    return nullptr;
}

Desk* take_desk() {
    constexpr int kTries = 200000;
    for (int i = 0; i < kTries; i++) {
        Desk& d = g_state->desk[i % kDesks];
        if (!__atomic_exchange_n(&d.taken, 1u, __ATOMIC_ACQUIRE)) return &d;
        __builtin_ia32_pause();
    }
    return nullptr;
}
void leave_desk(Desk* d) { __atomic_store_n(&d->taken, 0u, __ATOMIC_RELEASE); }

bool take(uint32_t* lock) {
    constexpr int kTries = 200000;
    for (int i = 0; i < kTries; i++) {
        if (!__atomic_exchange_n(lock, 1u, __ATOMIC_ACQUIRE)) return true;
        __builtin_ia32_pause();
    }
    return false;
}
void leave(uint32_t* lock) { __atomic_store_n(lock, 0u, __ATOMIC_RELEASE); }
Sitter* sitter_of(uint64_t skeleton) {
    if (!__atomic_load_n(&g_sitters, __ATOMIC_ACQUIRE)) return nullptr;
    for (Sitter& s : g_state->sitter)
        if (__atomic_load_n(&s.skeleton, __ATOMIC_ACQUIRE) == skeleton) return &s;
    return nullptr;
}

float root(float v) {
    __asm__("sqrtss %0, %0" : "+x"(v));
    return v;
}
float positive(float v) { return v < 0 ? -v : v; }
float angle_of(float cosine) { return root(1 - cosine) * (1.5707288f + cosine * (-0.2121144f + cosine * (0.0742610f - 0.0187293f * cosine))); }
float sine(float a) {
    const float s = a * a;
    return a * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72))));
}
Four times(const Four& a, const Four& b) {
    return {{a.v[3] * b.v[0] + a.v[0] * b.v[3] + a.v[1] * b.v[2] - a.v[2] * b.v[1], a.v[3] * b.v[1] - a.v[0] * b.v[2] + a.v[1] * b.v[3] + a.v[2] * b.v[0],
             a.v[3] * b.v[2] + a.v[0] * b.v[1] - a.v[1] * b.v[0] + a.v[2] * b.v[3], a.v[3] * b.v[3] - a.v[0] * b.v[0] - a.v[1] * b.v[1] - a.v[2] * b.v[2]}};
}
float dot(const Four& a, const Four& b) { return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2] + a.v[3] * b.v[3]; }
Four mix(const Four& a, float x, const Four& b, float y) {
    Four r;
    for (int i = 0; i < 4; i++) r.v[i] = a.v[i] * x + b.v[i] * y;
    return r;
}
constexpr Four kStill = {{0, 0, 0, 1}};
Four whole(const Four& q) {
    const float n = dot(q, q);
    return n > 0 ? mix(q, (q.v[3] < 0 ? -1.f : 1.f) / root(n), q, 0) : kStill;
}
Four between(const Four& from, const Four& to, float t) {
    constexpr float kClose = 0.9995f;
    const Four a = whole(from), b0 = whole(to);
    const float d0 = dot(a, b0), d = positive(d0);
    const Four b = d0 < 0 ? mix(b0, -1, b0, 0) : b0;
    const float angle = d < kClose ? angle_of(d) : 0, s = sine(angle);
    return s > 0 ? whole(mix(a, sine((1 - t) * angle) / s, b, sine(t * angle) / s)) : whole(mix(a, 1 - t, b, t));
}
void change_turn(Four* now, const BoneWish& w) {
    Four turn;
    memcpy(turn.v, w.turn, sizeof turn.v);
    switch (w.mode) {
    case BoneMode::Over: *now = times(*now, turn); break;
    case BoneMode::Add: *now = whole(times(*now, between(kStill, turn, w.weight))); break;
    case BoneMode::Replace: *now = between(*now, turn, w.weight); break;
    }
}
void change_three(float* now, const float* by, BoneMode mode, float weight, bool size) {
    for (int i = 0; i < 3; i++) {
        if (mode == BoneMode::Replace) now[i] += (by[i] - now[i]) * weight;
        else if (mode == BoneMode::Over && size) now[i] *= by[i];
        else now[i] += by[i] * (mode == BoneMode::Add ? weight : 1.f);
    }
}

constexpr uint32_t kUnset = ~0u;
bool unset(const Four& f) {
    uint32_t bits[4];
    memcpy(bits, f.v, sizeof bits);
    return (bits[0] & bits[1] & bits[2] & bits[3]) == kUnset;
}
Four settled(const Four& f, const Four& rest) {
    Four r;
    for (int i = 0; i < 4; i++) {
        uint32_t bits;
        memcpy(&bits, &f.v[i], sizeof bits);
        r.v[i] = bits == kUnset ? rest.v[i] : f.v[i];
    }
    return r;
}
uint64_t posed_at(uint64_t skeleton) {
    return at<uint64_t>(skeleton + kBody) + at<uint32_t>(skeleton + kBodyBones) * kBodyPerBone + kBodySkip;
}
bool copy_body(Desk* d, uint64_t skeleton, const float* values, const Place* places, uint32_t* bones) {
    const uint32_t n = skeleton_bones(skeleton);
    if (!n || n > kMostInBody) return false;
    const uint64_t skip = posed_at(skeleton);
    uint32_t k = 0;
    for (uint32_t i = 0; i < at<uint32_t>(skeleton + kPartCount); i++) {
        const uint64_t part = at<uint64_t>(skeleton + kParts + i * 8), records = at<uint64_t>(part + kRecords);
        for (uint32_t b = 0; b < at<uint16_t>(part + kBoneCount); b++, k++) {
            const uint16_t first = static_cast<uint16_t>(k * kFloatsPerBone);
            const Place& from = places[k];
            const bool there = at<int16_t>(skip + k * 2) != -1;
            d->record[k] = there ? records + b * kRecordSize : 0;
            d->place[k] = {first, static_cast<uint16_t>(first + 4), static_cast<uint16_t>(first + 8), {0, 0}};
            if (!there) continue;
            memcpy(d->place[k].link, from.link, sizeof from.link);
            memcpy(&d->value[k * 3], values + (from.move & kPlaceWhere), sizeof(Four));
            memcpy(&d->value[k * 3 + 1], values + (from.turn & kPlaceWhere), sizeof(Four));
            memcpy(&d->value[k * 3 + 2], values + (from.size & kPlaceWhere), sizeof(Four));
        }
    }
    *bones = n;
    return true;
}
static_assert(kMostInBody * kFloatsPerBone <= kPlaceWhere, "cabe en el sitio de un valor");
void change_body(Desk* d, uint32_t bones, const Place* places, const Change* c, uint32_t count) {
    for (; count; count--, c++) {
        if (c->bone >= bones || !d->record[c->bone]) continue;
        const Place& from = places[c->bone];
        const Record rest = at<Record>(d->record[c->bone]);
        const auto change = [&](uint8_t part, int which, uint16_t place, const Four& still) -> Four* {
            Four& v = d->value[c->bone * 3 + which];
            if (!(c->wish.parts & part) || (c->only_animated && ((place & kPlaceShared) || unset(v)))) return nullptr;
            v = settled(v, still);
            return &v;
        };
        if (Four* const v = change(kBoneTurn, 1, from.turn, rest.turn)) change_turn(v, c->wish);
        if (Four* const v = change(kBoneMove, 0, from.move, rest.move)) change_three(v->v, c->wish.move, c->wish.mode, c->wish.weight, false);
        if (Four* const v = change(kBoneSize, 2, from.size, rest.size)) change_three(v->v, c->wish.size, c->wish.mode, c->wish.weight, true);
    }
}
void sit(Sitter* s, Desk* d, uint64_t skeleton, const Place* places, uint32_t bones) {
    if (!take(&s->lock)) return;
    if (s->skeleton == skeleton) {
        const uint32_t ahead = __atomic_load_n(&s->ahead, __ATOMIC_ACQUIRE);
        const bool again = ahead && g_now - ahead < kAheadMs && s->bones == bones;
        Sheet& sheet = *s->sheet;
        if (!again) memcpy(static_cast<void*>(sheet.live), d->value, bones * 3 * sizeof(Four));
        for (uint32_t k = 0; !again && k < bones; k++) {
            const auto mark = [&](uint16_t mine, uint16_t was) { return static_cast<uint16_t>(mine | (d->record[k] ? was & kPlaceShared : kPlaceShared)); };
            const Place& p = d->place[k];
            sheet.place[k] = {mark(p.move, places[k].move), mark(p.turn, places[k].turn), mark(p.size, places[k].size), {0, 0}};
        }
        s->painted = s->painted && s->bones == bones;
        for (uint32_t k = 0; s->painted && k < bones; k++)
            for (int w = 0; w < 3; w++)
                if (sheet.touched[k] >> w & 1) d->value[k * 3 + static_cast<uint32_t>(w)] = sheet.paint[k * 3 + static_cast<uint32_t>(w)];
        s->bones = bones;
        if (!again) s->shot++;
        __atomic_add_fetch(&g_stats.shot, 1u, __ATOMIC_RELAXED);
        if (s->painted) __atomic_add_fetch(&g_stats.painted, 1u, __ATOMIC_RELAXED);
    }
    leave(&s->lock);
}
void sit_in_tree(Sitter* s, uint64_t skeleton, float* values, const Place* places, uint32_t bones) {
    if (bones > kMostInBody || !take(&s->lock)) return;
    if (s->skeleton == skeleton) {
        const uint32_t now = g_now ? g_now : 1;
        uint32_t rich = 0;
        for (uint32_t k = 0; s->source != places && k < bones; k++) rich += !(places[k].move & kPlaceShared) + !(places[k].turn & kPlaceShared) + !(places[k].size & kPlaceShared);
        if (s->source != places && (!s->source || rich > s->rich || now - s->heard > kAheadMs)) s->source = places, s->rich = rich;
        Sheet& sheet = *s->sheet;
        if (s->source == places) {
            s->heard = now;
            if (s->served == s->shot || s->bones != bones) {
                const uint64_t skip = posed_at(skeleton);
                for (uint32_t k = 0; k < bones; k++) {
                    const uint16_t where[3] = {places[k].move, places[k].turn, places[k].size}, first = static_cast<uint16_t>(k * kFloatsPerBone);
                    const uint16_t none = at<int16_t>(skip + k * 2) == -1 ? kPlaceShared : 0;
                    for (uint32_t w = 0; w < 3; w++) memcpy(&sheet.live[k * 3 + w], values + (where[w] & kPlaceWhere), sizeof(Four));
                    const auto mark = [&](uint32_t w) { return static_cast<uint16_t>((first + w * 4) | none | (where[w] & kPlaceShared)); };
                    sheet.place[k] = {mark(0), mark(1), mark(2), {0, 0}};
                }
                s->painted = s->painted && s->bones == bones;
                s->bones = bones, s->shot++;
                __atomic_add_fetch(&g_stats.shot, 1u, __ATOMIC_RELAXED);
            }
        }
        const bool paint = s->painted && s->bones == bones;
        for (uint32_t k = 0; paint && k < bones; k++) {
            if (!sheet.touched[k]) continue;
            const uint16_t where[3] = {places[k].move, places[k].turn, places[k].size};
            for (uint32_t w = 0; w < 3; w++)
                if ((sheet.touched[k] >> w & 1) && !(where[w] & kPlaceShared)) memcpy(values + where[w], &sheet.paint[k * 3 + w], sizeof(Four));
        }
        if (paint) __atomic_add_fetch(&g_stats.painted, 1u, __ATOMIC_RELAXED), __atomic_add_fetch(&g_bent, 1u, __ATOMIC_RELAXED);
        __atomic_store_n(&s->ahead, now, __ATOMIC_RELEASE);
    }
    leave(&s->lock);
}
bool anyone() { return __atomic_load_n(&g_any, __ATOMIC_ACQUIRE) || __atomic_load_n(&g_sitters, __ATOMIC_ACQUIRE); }
Desk* bend(uint64_t skeleton, const float* values, const Place* places, bool in_tree = false) {
    if (!skeleton || !values || !places) return nullptr;
    const Page* const page = open_page();
    const Bent* const who = in_tree && !g_game.by_data ? nullptr : find_bent(page, skeleton);
    Sitter* const s = in_tree ? nullptr : sitter_of(skeleton);
    Desk* d = who || s ? take_desk() : nullptr;
    uint32_t bones = 0;
    if (d && copy_body(d, skeleton, values, places, &bones)) {
        if (s) sit(s, d, skeleton, places, bones);
        if (who) change_body(d, bones, places, page->change + who->first, who->count);
        __atomic_add_fetch(&g_bent, 1u, __ATOMIC_RELAXED);
    } else if (d) {
        leave_desk(d), d = nullptr;
    }
    close_page(page);
    return d;
}
bool is_bent(uint64_t skeleton) {
    const Page* const page = open_page();
    const bool yes = find_bent(page, skeleton) || sitter_of(skeleton);
    return close_page(page), yes;
}
void shape(uint64_t skeleton, float* values, const Place* places, uint32_t bones) {
    if (!anyone()) return;
    if (Sitter* const s = sitter_of(skeleton)) sit_in_tree(s, skeleton, values, places, bones);
    Desk* const d = bend(skeleton, values, places, true);
    for (uint32_t k = 0; d && k < bones; k++) {
        if (!d->record[k]) continue;
        const uint16_t where[3] = {places[k].move, places[k].turn, places[k].size};
        for (uint32_t w = 0; w < 3; w++) {
            float* const to = values + (where[w] & kPlaceWhere);
            if (!(where[w] & kPlaceShared) && memcmp(to, &d->value[k * 3 + w], sizeof(Four))) memcpy(to, &d->value[k * 3 + w], sizeof(Four));
        }
    }
    if (d) leave_desk(d);
}

uint64_t g_real_component, g_real_parts, g_real_job;
uint64_t real(uint64_t* kept, uint64_t of) {
    uint64_t v = __atomic_load_n(kept, __ATOMIC_RELAXED);
    if (!v) v = watch_original(of), __atomic_store_n(kept, v, __ATOMIC_RELAXED);
    return v;
}
using Pass = void(uint64_t skeleton, const void* values, const void* places);

struct Output { const float* values; uint64_t about, maker; };
struct Places { uint64_t key, slot; uint8_t more[0x10]; };
constexpr uint64_t kPlacesAt = 0x20, kUsers = 8;
static_assert(sizeof(Places) == kPlacesAt, "los sitios van detras");
bool component_bent(const Output* out, uint64_t skeleton) {
    uint64_t kept = 0;
    fn<void(uint64_t, uint64_t*, uint64_t, uint64_t)>(g_game.places_of)(out->maker, &kept, out->about, skeleton);
    if (!kept) return false;
    Desk* const d = bend(skeleton, out->values, reinterpret_cast<const Place*>(kept + kPlacesAt));
    if (d) fn<Pass>(g_game.pass)(skeleton, d->value, d->place), leave_desk(d);
    __atomic_sub_fetch(reinterpret_cast<uint16_t*>(at<uint64_t>(kept + offsetof(Places, slot)) + kUsers), uint16_t{1}, __ATOMIC_SEQ_CST);
    return d != nullptr;
}
void on_component(const Output* out, uint64_t skeleton, uint64_t blend, uint64_t more) {
    if (anyone() && !blend && out->maker && is_bent(skeleton) && component_bent(out, skeleton)) return;
    fn<void(const Output*, uint64_t, uint64_t, uint64_t)>(real(&g_real_component, g_game.component))(out, skeleton, blend, more);
}
void on_parts(uint64_t list, const void* values, const uint8_t* mark) {
    constexpr uint64_t kCount = 0x0C, kFirst = 0x10, kMethod = 0x18;
    if (!anyone()) return fn<void(uint64_t, const void*, const uint8_t*)>(real(&g_real_parts, g_game.parts))(list, values, mark);
    const int32_t n = at<int32_t>(list + kCount);
    for (int32_t i = 0; i < n; i++) {
        const uint64_t piece = at<uint64_t>(list + kFirst + static_cast<uint64_t>(i) * 8);
        fn<void(uint64_t, const void*, uint64_t, const uint8_t*)>(at<uint64_t>(at<uint64_t>(piece) + kMethod))(piece, values, 0, mark);
    }
}
struct Job { uint8_t b[0x28]; const void* values; uint64_t skeleton; const void* places; uint64_t timer; };
bool on_job(const Job* job) {
    const auto original = fn<bool(const Job*)>(real(&g_real_job, g_game.job));
    Desk* const d = anyone() ? bend(job->skeleton, static_cast<const float*>(job->values), static_cast<const Place*>(job->places)) : nullptr;
    if (!d) return original(job);
    Job mine = *job;
    mine.values = d->value, mine.places = d->place;
    const bool r = original(&mine);
    return leave_desk(d), r;
}
bool known() {
    if (g_game.by_data) return g_game.skeleton_of && g_game.bone_of && posetree_known();
    return g_game.skeleton_of && g_game.bone_of && g_game.pass && g_game.places_of && g_game.component && g_game.parts && g_game.job;
}
bool ask() {
    if (g_game.by_data) return true;
    const WatchState all[] = {watch_function(g_game.component, reinterpret_cast<uint64_t>(&on_component)),
                              watch_function(g_game.parts, reinterpret_cast<uint64_t>(&on_parts)), watch_function(g_game.job, reinterpret_cast<uint64_t>(&on_job))};
    for (const WatchState s : all)
        if (s == kWatchFree || s == kWatchFailed) return false;
    return true;
}
bool g_failed;
bool ready() {
    if (!known() || g_failed) return false;
    if (!g_state && (g_state = static_cast<State*>(g_game.memory(sizeof(State))))) memset(static_cast<void*>(g_state), 0, sizeof(State));
    if (g_state && !ask()) g_failed = true;
    return g_state && !g_failed;
}

bool same(const WorldRef& a, const WorldRef& b) { return a.a == b.a && a.b == b.b; }
bool owned(const Entry& e, uint64_t owner) { return owner == kPoseAnyPlugin ? e.owner != kPoseViceHook : e.owner == owner; }
Entry* entry_for(uint64_t owner, const WorldRef& ped, uint32_t bone) {
    Entry* empty = nullptr;
    for (Entry& e : g_state->entry) {
        if (e.used && e.owner == owner && e.bone == bone && same(e.ped, ped)) return &e;
        if (!e.used && !empty) empty = &e;
    }
    return empty;
}
uint32_t until(uint32_t ms) { return ms ? (g_now + ms ? g_now + ms : 1) : 0; }
void merge(BoneWish* into, const BoneWish& more) {
    if (more.parts & kBoneTurn) memcpy(into->turn, more.turn, sizeof into->turn);
    if (more.parts & kBoneMove) memcpy(into->move, more.move, sizeof into->move);
    if (more.parts & kBoneSize) memcpy(into->size, more.size, sizeof into->size);
    into->parts |= more.parts;
}
void drop(Entry* e) { *e = {}, g_used--, g_dirty = true; }

void follow() {
    for (Entry& e : g_state->entry) {
        if (!e.used) continue;
        uint64_t now = 0;
        const Entry* before = g_state->entry;
        while (before != &e && !(before->used && same(before->ped, e.ped))) before++;
        now = before == &e ? skeleton_of(e.ped) : before->skeleton;
        if (now == e.skeleton) continue;
        g_dirty = true, e.skeleton = now;
        if (now && e.tagged) e.bone = bone_in(now, e.tag);
    }
}
bool publish() {
    const uint32_t next = 1 - __atomic_load_n(&g_live, __ATOMIC_RELAXED);
    Page& p = g_state->page[next];
    if (__atomic_load_n(&p.readers, __ATOMIC_SEQ_CST)) return false;
    p.peds = 0;
    uint32_t n = 0;
    for (const Entry& first : g_state->entry) {
        if (!first.used || !first.skeleton || find_bent(&p, first.skeleton) || p.peds == kMostBentPeds) continue;
        Bent& who = p.ped[p.peds];
        who = {first.skeleton, n, 0};
        for (int vicehook = 0; vicehook < 2; vicehook++)
            for (const Entry& e : g_state->entry)
                if (e.used && e.skeleton == first.skeleton && (e.owner == kPoseViceHook) == (vicehook != 0)) p.change[n++] = {e.bone, !vicehook, e.wish};
        who.count = n - who.first, p.peds++;
    }
    __atomic_store_n(&g_live, next, __ATOMIC_SEQ_CST);
    __atomic_store_n(&g_any, p.peds, __ATOMIC_RELEASE);
    return true;
}
void follow_sitters() {
    uint32_t n = 0;
    for (Sitter& s : g_state->sitter) {
        if (!s.until) continue;
        const uint64_t now = static_cast<int32_t>(g_now - s.until) < 0 ? skeleton_of(s.ped) : 0;
        if (now != s.skeleton && take(&s.lock)) {
            s.bones = s.shot = s.served = s.ahead = s.since = 0, s.painted = s.settled = false;
            __atomic_store_n(&s.skeleton, now, __ATOMIC_RELEASE);
            leave(&s.lock);
        }
        if (static_cast<int32_t>(g_now - s.until) >= 0) s.until = 0;
        n += s.skeleton != 0;
    }
    g_stats.sat = n;
    __atomic_store_n(&g_sitters, n, __ATOMIC_RELEASE);
}
bool g_trees;
void follow_trees() {
    if (!posetree_known() || (!g_game.by_data && !g_sitters && !g_trees)) return;
    posetree_begin();
    const Page& p = g_state->page[g_live];
    g_trees = false;
    const auto follow_one = [](const WorldRef& ped, uint64_t skeleton, bool settle) {
        const uint64_t object = world_object(ped, g_game.ped_class);
        if (object) g_trees = true;
        return object && posetree_follow(object, skeleton, settle) == TreeFollow::Settled;
    };
    for (Sitter& s : g_state->sitter)
        if (s.skeleton) s.settled |= follow_one(s.ped, s.skeleton, !s.settled && s.since && g_now - s.since >= kSettleMs);
    for (uint32_t i = 0; g_game.by_data && i < p.peds; i++) {
        if (sitter_of(p.ped[i].skeleton)) continue;
        for (const Entry& e : g_state->entry)
            if (e.used && e.skeleton == p.ped[i].skeleton) { follow_one(e.ped, e.skeleton, false); break; }
    }
    posetree_end();
}

}

void pose_install(const PoseGame& game) { g_game = game, posetree_install(game.tree, &shape); }
bool pose_possible() { return known() && !g_failed; }
uint32_t pose_bones(const WorldRef& ped) {
    const uint64_t s = skeleton_of(ped);
    return s ? skeleton_bones(s) : 0;
}
uint32_t pose_bone_of(const WorldRef& ped, int32_t tag) { return known() ? bone_in(skeleton_of(ped), tag) : kNoBone; }

PoseResult pose_set(uint64_t owner, const WorldRef& ped, uint32_t bone, const int32_t* tag, const BoneWish& wish, uint32_t ms) {
    if (!known()) return PoseResult::Off;
    const uint64_t skeleton = skeleton_of(ped);
    if (!skeleton) return PoseResult::Nobody;
    if (bone >= skeleton_bones(skeleton)) return PoseResult::NoBone;
    if (!ready()) return PoseResult::Off;
    Entry* const e = entry_for(owner, ped, bone);
    if (!e) return PoseResult::Full;
    if (!e->used) *e = {true, tag != nullptr, owner, ped, skeleton, bone, tag ? *tag : 0, 0, {}}, g_used++;
    if (owner == kPoseViceHook) {
        e->wish.mode = wish.mode, e->wish.weight = wish.weight;
        merge(&e->wish, wish);
    } else {
        e->wish = wish;
        for (Entry& other : g_state->entry)
            if (other.used && other.owner == owner && same(other.ped, ped)) other.wish.mode = wish.mode, other.wish.weight = wish.weight, other.until = until(ms);
    }
    e->skeleton = skeleton, g_dirty = true;
    return PoseResult::Ok;
}
int pose_clear(uint64_t owner, const WorldRef* ped, const uint32_t* bone, const int32_t* tag, uint8_t parts) {
    int n = 0;
    if (!g_used) return 0;
    for (Entry& e : g_state->entry) {
        if (!e.used || !owned(e, owner) || (ped && !same(e.ped, *ped)) || (bone && e.bone != *bone) || (tag && !(e.tagged && e.tag == *tag)) || !(e.wish.parts & parts)) continue;
        n++, g_dirty = true;
        e.wish.parts &= static_cast<uint8_t>(~parts);
        if (!e.wish.parts) drop(&e);
    }
    return n;
}
int pose_count(uint64_t owner, const WorldRef& ped) {
    if (!g_used) return 0;
    int n = 0;
    for (const Entry& e : g_state->entry) {
        if (!e.used || !owned(e, owner) || !same(e.ped, ped)) continue;
        const Entry* before = g_state->entry;
        while (before != &e && !(before->used && owned(*before, owner) && same(before->ped, ped) && before->bone == e.bone)) before++;
        n += before == &e;
    }
    return n;
}
void pose_frame(uint32_t now_ms) {
    g_now = now_ms;
    if (!g_used && !g_dirty && !g_sitters && !g_trees) return;
    follow_sitters();
    for (Entry& e : g_state->entry)
        if (e.used && e.until && static_cast<int32_t>(now_ms - e.until) >= 0) drop(&e);
    if (g_used) follow();
    if (g_dirty) g_dirty = !publish();
    follow_trees();
}
uint64_t pose_skeleton(const WorldRef& ped) { return skeleton_of(ped); }
bool pose_sit(const WorldRef& ped, uint32_t ms) {
    const uint64_t skeleton = skeleton_of(ped);
    if (!skeleton || !ready()) return false;
    Sitter* empty = nullptr;
    for (Sitter& s : g_state->sitter) {
        if (s.until && same(s.ped, ped)) return s.until = until(ms), true;
        if (!s.until && !empty) empty = &s;
    }
    if (!empty || (!empty->sheet && !(empty->sheet = static_cast<Sheet*>(g_game.memory(sizeof(Sheet))))) || !take(&empty->lock)) return false;
    empty->ped = ped, empty->until = until(ms), empty->bones = empty->shot = empty->served = empty->ahead = empty->rich = empty->heard = 0, empty->painted = false, empty->source = nullptr, empty->since = 0, empty->settled = false;
    __atomic_store_n(&empty->skeleton, skeleton, __ATOMIC_RELEASE);
    leave(&empty->lock);
    return __atomic_add_fetch(&g_sitters, 1u, __ATOMIC_ACQ_REL), true;
}
constexpr uint32_t kPaintedMs = 1000;
int pose_retouch(bool (*brush)(const PoseSheet& sheet)) {
    int n = 0;
    bool more = true;
    Four *const shown = g_state ? g_state->shown : nullptr, *const work = g_state ? g_state->work : nullptr;
    Place* const place = g_state ? g_state->bench : nullptr;
    static int next = 1;
    const int from = next;
    for (int k = 0; g_sitters && k < kMostSitters && more; k++) {
        const int i = k ? 1 + (from - 1 + k - 1) % (kMostSitters - 1) : 0;
        Sitter& s = g_state->sitter[i];
        if (!s.skeleton || s.shot == s.served || !take(&s.lock)) continue;
        const uint32_t bones = s.bones;
        const uint64_t skeleton = s.skeleton;
        s.served = s.shot;
        if (i) next = 1 + i % (kMostSitters - 1);
        Sheet& sheet = *s.sheet;
        memcpy(static_cast<void*>(shown), sheet.live, bones * 3 * sizeof(Four));
        memcpy(static_cast<void*>(work), shown, bones * 3 * sizeof(Four));
        memcpy(static_cast<void*>(place), sheet.place, bones * sizeof(Place));
        leave(&s.lock);
        more = brush({skeleton, bones, work[0].v, place});
        if (!take(&s.lock)) continue;
        if (s.skeleton == skeleton && s.bones == bones) {
            s.painted = false, n++;
            for (uint32_t k = 0; k < bones; k++) {
                const uint16_t where[3] = {place[k].move, place[k].turn, place[k].size};
                sheet.touched[k] = 0;
                for (uint32_t w = 0; w < 3; w++) {
                    if ((where[w] & kPlaceShared) || !memcmp(&work[k * 3 + w], &shown[k * 3 + w], sizeof(Four))) continue;
                    sheet.paint[k * 3 + w] = work[k * 3 + w], sheet.touched[k] |= static_cast<uint8_t>(1u << w), s.painted = true;
                }
            }
        }
        if (!s.painted) s.since = 0, s.settled = false;
        else if (!s.since) s.since = g_now ? g_now : 1;
        if (s.painted && s.until && s.until - g_now < kPaintedMs) s.until = until(kPaintedMs);
        leave(&s.lock);
    }
    return n;
}
PoseStats pose_stats() { return g_stats; }
PoseKept pose_kept() {
    PoseKept r = {};
    if (!g_sitters) return r;
    Sitter& s = g_state->sitter[0];
    if (!s.skeleton || !take(&s.lock)) return r;
    constexpr uint64_t kPosed = 0x30;
    constexpr float kNear = 0.9998f;
    r.trees = posetree_views(s.skeleton, r.tree, sizeof r.tree / sizeof *r.tree);
    const uint64_t body = at<uint64_t>(s.skeleton + kBody), where = posed_at(s.skeleton);
    for (uint32_t k = 0; s.painted && k < s.bones; k++) {
        const int16_t n = s.sheet->touched[k] & 2 ? at<int16_t>(where + k * 2) : int16_t{-1};
        if (n < 0) continue;
        r.given++, r.kept += positive(dot(whole(at<Four>(body + static_cast<uint64_t>(n) * kPosed)), whole(s.sheet->paint[k * 3 + 1]))) > kNear;
    }
    leave(&s.lock);
    return r;
}
uint32_t pose_bent() { return __atomic_load_n(&g_bent, __ATOMIC_RELAXED); }
void pose_reset() {
    if (g_state) memset(static_cast<void*>(g_state), 0, sizeof(State));
    g_game = {};
    g_live = g_any = g_used = g_now = g_bent = g_sitters = 0, g_dirty = g_failed = g_trees = false, g_stats = {};
    posetree_install({}, nullptr);
    g_real_component = g_real_parts = g_real_job = 0;
}

}
