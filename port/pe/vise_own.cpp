#include <string.h>

#include "../../host/core/pose.h"
#include "host_api.h"
#include "vise_core.h"
#include "thread.h"

namespace vp {
namespace pe {
struct Vec3 { float x, y, z, w; };
}
}

extern "C" {
int spawnVehicle(uint64_t model, vp::pe::Vec3 pos, float heading, void* out);
int spawnObject(uint64_t model, vp::pe::Vec3 pos, void* out);
int spawnPed(uint64_t model, vp::pe::Vec3 pos, float heading, void* out);
}

namespace vp {
namespace pe {
namespace {

enum class Want : uint8_t { Ped, Vehicle, Object, Give };
enum State : int32_t { kUnknown, kPending, kReady, kFailed };
struct Entity { uint64_t cells[2]; };
struct Request {
    uint32_t id;
    Want kind;
    State state;
    bool kept;
    uint64_t model;
    Vec3 at;
    float heading;
    Entity entity;
};
constexpr int kRequests = 64;
Request g_requests[kRequests];
uint32_t g_last;

MsFn<int, const Entity*, uint32_t> give_weapon() {
    static const auto fn = vicehook_fn<int, const Entity*, uint32_t>("giveWeapon");
    return fn;
}

Request* oldest() {
    Request* first = nullptr;
    for (Request& r : g_requests)
        if (r.id && r.state == kPending && (!first || r.id < first->id)) first = &r;
    return first;
}
void work() {
    for (;; thread_yield(0)) {
        while (Request* const r = oldest()) {
            const Request now = *r;
            Entity made{};
            bool ok = false;
            switch (now.kind) {
            case Want::Ped: ok = spawnPed(now.model, now.at, now.heading, &made) != 0; break;
            case Want::Vehicle: ok = spawnVehicle(now.model, now.at, now.heading, &made) != 0; break;
            case Want::Object: ok = spawnObject(now.model, now.at, &made) != 0; break;
            case Want::Give: ok = give_weapon()(&now.entity, static_cast<uint32_t>(now.model)) != 0; break;
            }
            if (r->id != now.id) continue;
            r->entity = made, r->state = ok ? kReady : kFailed;
        }
    }
}

Request* room() {
    Request* old = nullptr;
    for (Request& r : g_requests) {
        if (!r.id) return &r;
        if (!r.kept && r.state != kPending && (!old || r.id < old->id)) old = &r;
    }
    return old;
}
uint32_t ask(const Request& want) {
    static const bool works = host_start_script(&work);
    Request* const r = works ? room() : nullptr;
    if (!r) return 0;
    *r = want;
    return r->id = ++g_last, r->state = kPending, g_last;
}
Request* by_id(uint64_t id) {
    for (Request& r : g_requests)
        if (r.id && r.id == static_cast<uint32_t>(id)) return &r;
    return nullptr;
}

template <class T> T cell(const vise_native_ctx_v1* c, uint32_t i) {
    T v;
    return memcpy(&v, &c->args[i], sizeof v), v;
}
vise_status_t answer_with(vise_native_ctx_v1* c, uint64_t a) { return c->returns[0] = a, c->return_count = 1, VISE_OK; }

template <Want K, bool kTracked> vise_status_t create(vise_native_ctx_v1* c) {
    if (c->arg_count < 3 || !c->args[0]) return VISE_ERR_INVALID_ARG;
    Request r{};
    r.kind = K, r.model = c->args[0], r.kept = kTracked;
    memcpy(&r.at, &c->args[1], 2 * sizeof c->args[1]);
    r.heading = K != Want::Object && c->arg_count > 3 ? cell<float>(c, 3) : 0.f;
    if (!__builtin_isfinite(r.at.x) || !__builtin_isfinite(r.at.y) || !__builtin_isfinite(r.at.z) || !__builtin_isfinite(r.heading)) return VISE_ERR_INVALID_ARG;
    const uint32_t id = ask(r);
    if (kTracked) return answer_with(c, id);
    c->returns[1] = id, c->returns[0] = id != 0, c->return_count = 2;
    return VISE_OK;
}
vise_status_t created(vise_native_ctx_v1* c) {
    if (c->arg_count < 1) return VISE_ERR_INVALID_ARG;
    const Request* const r = by_id(c->args[0]);
    if (r && r->state == kReady) memcpy(c->returns, &r->entity, sizeof r->entity);
    return c->return_count = 2, VISE_OK;
}
vise_status_t result(vise_native_ctx_v1* c) {
    if (c->arg_count < 1) return VISE_ERR_INVALID_ARG;
    const Request* const r = by_id(c->args[0]);
    c->returns[0] = static_cast<uint64_t>(r && r->kept ? r->state : kUnknown);
    if (r && r->kept && r->state == kReady) memcpy(&c->returns[1], &r->entity, sizeof r->entity);
    return c->return_count = 3, VISE_OK;
}
vise_status_t release(vise_native_ctx_v1* c) {
    if (c->arg_count < 1) return VISE_ERR_INVALID_ARG;
    Request* const r = by_id(c->args[0]);
    if (!r || !r->kept) return answer_with(c, 0);
    if (r->state == kPending) r->kept = false;
    else *r = {};
    return answer_with(c, 1);
}
vise_status_t give(vise_native_ctx_v1* c) {
    constexpr uint64_t kMost = 65535;
    if (c->arg_count < 4 || !(c->args[0] | c->args[1]) || !static_cast<uint32_t>(c->args[2])) return VISE_ERR_INVALID_ARG;
    const uint32_t count = cell<uint32_t>(c, 3);
    if (!count || count > kMost) return VISE_ERR_INVALID_ARG;
    Request r{};
    r.kind = Want::Give, r.model = static_cast<uint32_t>(c->args[2]);
    memcpy(&r.entity, c->args, sizeof r.entity);
    return answer_with(c, ask(r) != 0);
}

uint32_t g_subtitle;
vise_status_t subtitle(vise_native_ctx_v1* c) {
    constexpr int kUsual = 5000, kMost = 30000;
    static const auto show = vicehook_fn<uint32_t, const char*, int>("hudSubtitle");
    if (c->arg_count < 1 || !c->args[0]) return VISE_ERR_INVALID_ARG;
    const int ms = c->arg_count > 1 ? cell<int32_t>(c, 1) : 0;
    g_subtitle = show(reinterpret_cast<const char*>(c->args[0]), ms <= 0 ? kUsual : ms > kMost ? kMost : ms);
    return answer_with(c, g_subtitle);
}
vise_status_t no_subtitle(vise_native_ctx_v1* c) {
    static const auto clear = vicehook_fn<int, uint32_t>("hudSubtitleClear");
    const uint32_t which = c->arg_count ? static_cast<uint32_t>(c->args[0]) : 0;
    return answer_with(c, clear(which ? which : g_subtitle) != 0);
}

constexpr uint64_t tag(const char (&s)[9]) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | static_cast<uint8_t>(s[i]);
    return v;
}
struct Own { uint64_t id; const char* name; vise_status_t (*fn)(vise_native_ctx_v1*); const char* needs; };
const Own kOwn[] = {
    {tag("VISEPED1"), "_CREATE_PED", create<Want::Ped, false>, nullptr},
    {tag("VISEPED2"), "_CREATE_PED_POLL", created, nullptr},
    {tag("VISECRV1"), "_CREATE_VEHICLE", create<Want::Vehicle, false>, nullptr},
    {tag("VISECRO1"), "_CREATE_OBJECT", create<Want::Object, false>, nullptr},
    {tag("VISECRO2"), "_CREATE_OBJECT_POLL", created, nullptr},
    {tag("VISETRP1"), "_CREATE_PED_TRACKED", create<Want::Ped, true>, nullptr},
    {tag("VISETRV1"), "_CREATE_VEHICLE_TRACKED", create<Want::Vehicle, true>, nullptr},
    {tag("VISETRO1"), "_CREATE_OBJECT_TRACKED", create<Want::Object, true>, nullptr},
    {tag("VISETRR1"), "_CREATE_RESULT", result, nullptr},
    {tag("VISETRX1"), "_CREATE_RELEASE", release, nullptr},
    {tag("VISEGIV1"), "_GIVE_ITEM_TO_PED", give, "giveWeapon"},
    {tag("VISESUB1"), "_SHOW_SUBTITLE", subtitle, "hudSubtitle"},
    {tag("VISESUB0"), "_CLEAR_SUBTITLE", no_subtitle, "hudSubtitleClear"},
};
bool offered(const Own& o) { return !o.needs || vicehook_row(o.needs); }

}

uint64_t vise_own_id(vise_str_view_t name) {
    constexpr char kSpace[] = "VISE::";
    constexpr size_t kLead = sizeof kSpace - 1;
    if (name.len <= kLead || memcmp(name.data, kSpace, kLead)) return 0;
    const auto is = [&](const char* own) { return strlen(own) == name.len - kLead && !memcmp(own, name.data + kLead, name.len - kLead); };
    for (const Own& o : kOwn)
        if (is(o.name)) return offered(o) ? o.id : 0;
    for (int i = 0; i < kPoseOwnCount; i++)
        if (is(kPoseOwn[i].name)) return pose_possible() ? kPoseOwn[i].id : 0;
    return 0;
}
bool vise_own_call(uint64_t id, vise_native_ctx_v1* c, vise_status_t* out) {
    for (const Own& o : kOwn)
        if (o.id == id && offered(o)) return *out = o.fn(c), true;
    for (int i = 0; i < kPoseOwnCount; i++)
        if (kPoseOwn[i].id == id) return *out = kPoseOwn[i].fn(c), true;
    return false;
}

}
}
