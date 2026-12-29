// Based on VISE (MIT). See THIRD-PARTY.md.
#include <math.h>
#include <string.h>

#include "../../host/core/pose.h"
#include "vicehook.h"
#include "vise_core.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kFlags = VISE_ANIM_POSE_WRITE_ROTATION | VISE_ANIM_POSE_WRITE_TRANSLATION | VISE_ANIM_POSE_WRITE_SCALE | VISE_ANIM_POSE_ADDITIVE;
constexpr uint32_t kFirstSize = offsetof(vise_anim_pose_override_v1, scale_x), kMostRows = 4096;
constexpr int64_t kMostMs = 86400000ll * 365;
constexpr uint64_t kOwn = 0x564953454F574E31ull;

struct PoseTable {
    vise_anim_pose_api_v1 base;
    VISE_CALL vise_status_t (*set)(void*, uint64_t, uint64_t, uint64_t, const vise_anim_pose_override_v1*);
    VISE_CALL vise_status_t (*clear)(void*, uint64_t, uint64_t);
    VISE_CALL vise_status_t (*clear_bone)(void*, uint64_t, uint64_t, uint32_t);
    VISE_CALL vise_status_t (*bones)(void*, uint64_t, uint64_t, uint32_t*);
    VISE_CALL vise_status_t (*bone_by_name)(void*, uint64_t, uint64_t, uint32_t, uint32_t*);
    VISE_CALL vise_status_t (*set_many)(void*, uint64_t, uint64_t, uint64_t, const vise_anim_pose_override_v1*, uint32_t);
};

bool good(const vise_anim_pose_override_v1& o) {
    const bool size = o.flags & VISE_ANIM_POSE_WRITE_SCALE;
    if (o.flags & ~kFlags || !(o.flags & kFlags & ~VISE_ANIM_POSE_ADDITIVE) || o.size < (size ? sizeof o : kFirstSize)) return false;
    if (!(o.weight >= 0.f && o.weight <= 1.f) || o.ttl_ms < 0 || o.ttl_ms > kMostMs) return false;
    if (o.flags & VISE_ANIM_POSE_WRITE_ROTATION && !(number(o.rot_x) && number(o.rot_y) && number(o.rot_z) && number(o.rot_w))) return false;
    if (o.flags & VISE_ANIM_POSE_WRITE_TRANSLATION && !(number(o.pos_x) && number(o.pos_y) && number(o.pos_z))) return false;
    return !size || (number(o.scale_x) && number(o.scale_y) && number(o.scale_z));
}
BoneWish wish_of(const vise_anim_pose_override_v1& o) {
    BoneWish w{0, o.flags & VISE_ANIM_POSE_ADDITIVE ? BoneMode::Add : BoneMode::Replace, o.weight, {0, 0, 0, 1}, {}, {1, 1, 1}};
    if (o.flags & VISE_ANIM_POSE_WRITE_ROTATION) w.parts |= kBoneTurn, w.turn[0] = o.rot_x, w.turn[1] = o.rot_y, w.turn[2] = o.rot_z, w.turn[3] = o.rot_w;
    if (o.flags & VISE_ANIM_POSE_WRITE_TRANSLATION) w.parts |= kBoneMove, w.move[0] = o.pos_x, w.move[1] = o.pos_y, w.move[2] = o.pos_z;
    if (o.flags & VISE_ANIM_POSE_WRITE_SCALE) w.parts |= kBoneSize, w.size[0] = o.scale_x, w.size[1] = o.scale_y, w.size[2] = o.scale_z;
    return w;
}
vise_status_t status_of(PoseResult r) {
    switch (r) {
    case PoseResult::Ok: return VISE_OK;
    case PoseResult::Nobody: case PoseResult::NoBone: return VISE_ERR_NOT_FOUND;
    case PoseResult::Full: return VISE_ERR_INVALID_ARG;
    case PoseResult::Off: break;
    }
    return VISE_ERR_UNAVAILABLE;
}
bool same_way(const vise_anim_pose_override_v1& a, const vise_anim_pose_override_v1& b) {
    return a.weight == b.weight && a.ttl_ms == b.ttl_ms && !((a.flags ^ b.flags) & VISE_ANIM_POSE_ADDITIVE);
}

VISE_CALL vise_status_t set_many(void* ctx, uint64_t lo, uint64_t hi, uint64_t owner, const vise_anim_pose_override_v1* rows, uint32_t n) {
    if (!ctx || !owner || owner == kPoseAnyPlugin || !(lo | hi) || !rows || !n || n > kMostRows) return VISE_ERR_INVALID_ARG;
    for (uint32_t i = 0; i < n; i++)
        if (!good(rows[i]) || !same_way(rows[0], rows[i])) return VISE_ERR_INVALID_ARG;
    if (!tick_thread() || !pose_possible()) return VISE_ERR_UNAVAILABLE;
    const WorldRef ped{lo, hi};
    const uint32_t bones = pose_bones(ped);
    for (uint32_t i = 0; i < n; i++)
        if (rows[i].bone >= bones) return VISE_ERR_NOT_FOUND;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t ms = rows[i].ttl_ms > 0x7FFFFFFF ? 0u : static_cast<uint32_t>(rows[i].ttl_ms);
        if (const vise_status_t s = status_of(pose_set(owner, ped, rows[i].bone, nullptr, wish_of(rows[i]), ms)); s != VISE_OK) return s;
    }
    return VISE_OK;
}
VISE_CALL vise_status_t set_one(void* ctx, uint64_t lo, uint64_t hi, uint64_t owner, const vise_anim_pose_override_v1* o) { return set_many(ctx, lo, hi, owner, o, 1); }
VISE_CALL vise_status_t set_plain(void* ctx, uint64_t ped, uint64_t owner, const vise_anim_pose_override_v1* o) { return set_many(ctx, ped, 0, owner, o, 1); }
VISE_CALL vise_status_t clear_ped(void* ctx, uint64_t lo, uint64_t hi) {
    if (!ctx || !(lo | hi)) return VISE_ERR_INVALID_ARG;
    const WorldRef ped{lo, hi};
    return pose_clear(kPoseAnyPlugin, &ped, nullptr, nullptr, kBoneAll), VISE_OK;
}
VISE_CALL vise_status_t clear_plain(void* ctx, uint64_t ped) { return clear_ped(ctx, ped, 0); }
VISE_CALL vise_status_t clear_owner(void* ctx, uint64_t owner) {
    if (!ctx || !owner || owner == kPoseAnyPlugin) return VISE_ERR_INVALID_ARG;
    return pose_clear(owner, nullptr, nullptr, nullptr, kBoneAll), VISE_OK;
}
VISE_CALL vise_status_t clear_bone(void* ctx, uint64_t lo, uint64_t hi, uint32_t bone) {
    if (!ctx || !(lo | hi)) return VISE_ERR_INVALID_ARG;
    const WorldRef ped{lo, hi};
    const uint32_t bones = tick_thread() ? pose_bones(ped) : 0;
    if (bones && bone >= bones) return VISE_ERR_NOT_FOUND;
    return pose_clear(kPoseAnyPlugin, &ped, &bone, nullptr, kBoneAll), VISE_OK;
}
VISE_CALL vise_status_t bones_of(void* ctx, uint64_t lo, uint64_t hi, uint32_t* out) {
    if (!ctx || !out || !(lo | hi)) return VISE_ERR_INVALID_ARG;
    const uint32_t n = tick_thread() ? pose_bones({lo, hi}) : 0;
    return n ? (*out = n, VISE_OK) : VISE_ERR_NOT_FOUND;
}
VISE_CALL vise_status_t by_name(void* ctx, uint64_t lo, uint64_t hi, uint32_t, uint32_t* out) { return ctx && out && (lo | hi) ? VISE_ERR_NOT_FOUND : VISE_ERR_INVALID_ARG; }
VISE_CALL int32_t is_active(void* ctx) { return ctx && pose_possible(); }

const PoseTable* table() {
    static PoseTable t;
    if (!t.base.size) t = {{sizeof t, 0, &t, set_plain, clear_plain, clear_owner, is_active}, set_one, clear_ped, clear_bone, bones_of, by_name, set_many};
    return &t;
}

struct Kept { WorldRef ped; uint32_t bone; bool used; BoneWish wish; };
constexpr int kMostKept = 128;
Kept g_kept[kMostKept];
void forget(const WorldRef& ped, const uint32_t* bone) {
    for (Kept& k : g_kept)
        if (k.used && same_entity(k.ped, ped) && (!bone || k.bone == *bone)) k.used = false;
}
Kept* kept(const WorldRef& ped, uint32_t bone) {
    Kept* empty = nullptr;
    for (Kept& k : g_kept) {
        if (k.used && k.bone == bone && same_entity(k.ped, ped)) return &k;
        if (!k.used && !empty) empty = &k;
    }
    if (empty) *empty = {ped, bone, false, {0, BoneMode::Replace, 1.f, {0, 0, 0, 1}, {}, {1, 1, 1}}};
    return empty;
}
void turn_of(const float d[3], float q[4]) {
    constexpr float kHalf = 3.14159265f / 360.f;
    const float cx = cosf(d[0] * kHalf), sx = sinf(d[0] * kHalf), cy = cosf(d[1] * kHalf), sy = sinf(d[1] * kHalf), cz = cosf(d[2] * kHalf), sz = sinf(d[2] * kHalf);
    q[0] = sx * cy * cz - cx * sy * sz, q[1] = cx * sy * cz + sx * cy * sz, q[2] = cx * cy * sz - sx * sy * cz, q[3] = cx * cy * cz + sx * sy * sz;
}
template <class T> T cell_as(const vise_native_ctx_v1* c, uint32_t i) { T v; return memcpy(&v, &c->args[i], sizeof v), v; }
vise_status_t answer(vise_native_ctx_v1* c, int64_t v) { return c->returns[0] = static_cast<uint64_t>(v), c->return_count = 1, VISE_OK; }
bool person(const vise_native_ctx_v1* c, uint32_t cells, WorldRef* out) {
    if (c->arg_count < cells || !(c->args[0] | c->args[1])) return false;
    return *out = {c->args[0], c->args[1]}, true;
}
template <uint8_t kPart> vise_status_t set_part(vise_native_ctx_v1* c) {
    WorldRef ped;
    if (!person(c, 7, &ped) || !pose_possible()) return answer(c, 0);
    const int32_t bone = cell_as<int32_t>(c, 2);
    const float v[3] = {cell_as<float>(c, 3), cell_as<float>(c, 4), cell_as<float>(c, 5)}, weight = cell_as<float>(c, 6);
    if (bone < 0 || !number(v[0]) || !number(v[1]) || !number(v[2]) || !(weight >= 0.f && weight <= 1.f)) return answer(c, 0);
    if (!pose_count(kPoseAnyPlugin, ped)) forget(ped, nullptr);
    Kept* const k = kept(ped, static_cast<uint32_t>(bone));
    if (!k) return answer(c, 0);
    BoneWish w = k->wish;
    w.parts |= kPart, w.weight = weight;
    if (kPart == kBoneTurn) turn_of(v, w.turn);
    else memcpy(kPart == kBoneMove ? w.move : w.size, v, sizeof v);
    if (pose_set(kOwn, ped, static_cast<uint32_t>(bone), nullptr, w, 0) != PoseResult::Ok) return answer(c, 0);
    k->wish = w, k->used = true;
    return answer(c, 1);
}
vise_status_t clear_part(vise_native_ctx_v1* c) {
    WorldRef ped;
    if (!person(c, 3, &ped) || cell_as<int32_t>(c, 2) < 0) return answer(c, 0);
    const uint32_t bone = cell_as<uint32_t>(c, 2);
    if (clear_bone(c, ped.a, ped.b, bone) != VISE_OK) return answer(c, 0);
    return forget(ped, &bone), answer(c, 1);
}
vise_status_t clear_all(vise_native_ctx_v1* c) {
    WorldRef ped;
    if (!person(c, 2, &ped)) return answer(c, 0);
    return clear_ped(c, ped.a, ped.b), forget(ped, nullptr), answer(c, 1);
}
vise_status_t count_changed(vise_native_ctx_v1* c) {
    WorldRef ped;
    if (!person(c, 2, &ped)) return answer(c, 0xFFFFFFFFll);
    const int n = pose_count(kPoseAnyPlugin, ped);
    return answer(c, n || pose_bones(ped) ? n : 0xFFFFFFFFll);
}
vise_status_t count_all(vise_native_ctx_v1* c) {
    WorldRef ped;
    const uint32_t n = person(c, 2, &ped) ? pose_bones(ped) : 0;
    return answer(c, n ? n : 0xFFFFFFFFll);
}

}

const vise_anim_pose_api_v1* vise_pose_table() { return &table()->base; }

const ViseOwn kPoseOwn[] = {
    {0x5649534550425352ull, "_PED_BONE_SET_ROTATION", set_part<kBoneTurn>}, {0x564953455042534Full, "_PED_BONE_SET_OFFSET", set_part<kBoneMove>},
    {0x5649534550425353ull, "_PED_BONE_SET_SCALE", set_part<kBoneSize>},     {0x564953455042434Cull, "_PED_BONE_CLEAR", clear_part},
    {0x5649534550424341ull, "_PED_BONE_CLEAR_ALL", clear_all},               {0x5649534550424F43ull, "_PED_BONE_OVERRIDE_COUNT", count_changed},
    {0x5649534550424354ull, "_PED_BONE_COUNT", count_all},
};
const int kPoseOwnCount = sizeof kPoseOwn / sizeof *kPoseOwn;

}
}
