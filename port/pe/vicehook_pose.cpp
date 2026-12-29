#include <math.h>

#include "../../host/core/pose.h"
#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

constexpr uint8_t kPlace = kBoneMove | kBoneSize;
constexpr float kMostMove = 1.f, kLeastSize = 0.1f, kMostSize = 4.f;
constexpr int kMostAtOnce = 1024;
enum { kRotation = 1, kTransform = 2, kClear = 4 };
struct BonePose { int32_t tag, flags; float rot[3], pos[3], scale[3]; int32_t result; };

bool good_turn(const float d[3]) { return number(d[0]) && number(d[1]) && number(d[2]); }
bool good_place(const float move[3], const float size[3]) {
    for (int i = 0; i < 3; i++)
        if (!(fabsf(move[i]) <= kMostMove) || !(size[i] >= kLeastSize && size[i] <= kMostSize)) return false;
    return true;
}
void turn_of(const float degrees[3], float q[4]) {
    constexpr float kHalf = 3.14159265f / 360.f;
    const float cx = cosf(degrees[0] * kHalf), sx = sinf(degrees[0] * kHalf), cy = cosf(degrees[1] * kHalf), sy = sinf(degrees[1] * kHalf),
                cz = cosf(degrees[2] * kHalf), sz = sinf(degrees[2] * kHalf);
    q[0] = sx * cy * cz + cx * sy * sz, q[1] = cx * sy * cz - sx * cy * sz, q[2] = cx * cy * sz + sx * sy * cz, q[3] = cx * cy * cz - sx * sy * sz;
}
PoseResult put(const WorldRef& ped, int32_t tag, uint8_t parts, const float* turn, const float* move, const float* size) {
    BoneWish w{parts, BoneMode::Over, 1.f, {0, 0, 0, 1}, {}, {1, 1, 1}};
    if (parts & kBoneTurn) turn_of(turn, w.turn);
    if (parts & kPlace) memcpy(w.move, move, sizeof w.move), memcpy(w.size, size, sizeof w.size);
    const uint32_t bone = pose_bone_of(ped, tag);
    return bone == kNoBone ? PoseResult::NoBone : pose_set(kPoseViceHook, ped, bone, &tag, w, 0);
}
void drop(const WorldRef& ped, int32_t tag, uint8_t parts) { pose_clear(kPoseViceHook, &ped, nullptr, tag ? &tag : nullptr, parts); }

int turn_set(WorldRef ped, int tag, float x, float y, float z) {
    const float d[3] = {x, y, z};
    return tick_thread() && good_turn(d) && put(ped, tag, kBoneTurn, d, nullptr, nullptr) == PoseResult::Ok;
}
void turn_clear(WorldRef ped, int tag) { if (tick_thread()) drop(ped, tag, kBoneTurn); }
int place_set(WorldRef ped, int tag, float x, float y, float z, float sx, float sy, float sz) {
    const float move[3] = {x, y, z}, size[3] = {sx, sy, sz};
    return tick_thread() && good_place(move, size) && put(ped, tag, kPlace, nullptr, move, size) == PoseResult::Ok;
}
void place_clear(WorldRef ped, int tag) { if (tick_thread()) drop(ped, tag, kPlace); }

uint8_t parts_of(int32_t flags) { return static_cast<uint8_t>((flags & kRotation ? kBoneTurn : 0) | (flags & kTransform ? kPlace : 0)); }
int many_set(WorldRef ped, uint8_t* list, int n, int stride) {
    if (!list || n <= 0 || n > kMostAtOnce || stride < static_cast<int>(sizeof(BonePose))) return 0;
    if (!tick_thread() || !pose_possible()) return -1;
    int done = 0;
    for (int i = 0; i < n; i++) {
        uint8_t* const at = list + static_cast<size_t>(i) * static_cast<size_t>(stride);
        BonePose b;
        memcpy(&b, at, sizeof b);
        const uint8_t parts = parts_of(b.flags);
        b.result = 0;
        if (b.flags & kClear) {
            pose_clear(kPoseViceHook, &ped, nullptr, &b.tag, parts ? parts : static_cast<uint8_t>(kBoneAll));
            b.result = 1;
        } else if (parts && (!(parts & kBoneTurn) || good_turn(b.rot)) && (!(parts & kPlace) || good_place(b.pos, b.scale))) {
            const PoseResult r = put(ped, b.tag, parts, b.rot, b.pos, b.scale);
            if (r == PoseResult::Off) return -1;
            b.result = r == PoseResult::Ok;
        }
        done += b.result;
        memcpy(at + offsetof(BonePose, result), &b.result, sizeof b.result);
    }
    return done;
}

const Row kRows[] = {
    VP_ROW_AS("pedBoneRotationSet", turn_set), VP_ROW_AS("pedBoneRotationClear", turn_clear), VP_ROW_AS("pedBoneTransformSet", place_set),
    VP_ROW_AS("pedBoneTransformClear", place_clear), VP_ROW_AS("pedBonesSet", many_set),
};
bool can(const char*) { return pose_possible(); }

}

const Family kPoseFamily = {table_of(kRows), &can, nullptr};

}
}
