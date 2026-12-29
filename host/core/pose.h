#pragma once
#include <stddef.h>
#include <stdint.h>

#include "posetree.h"
#include "world.h"

namespace vp {

struct PoseGame {
    uint64_t skeleton_of, bone_of, pass, places_of, component, parts, job;
    uint32_t ped_class;
    void* (*memory)(size_t);
    TreeGame tree;
    bool by_data;
};

constexpr uint32_t kNoBone = ~0u;
constexpr uint32_t kMostBent = 640;
constexpr uint32_t kMostBentPeds = 64;
constexpr uint32_t kMostInBody = kMostPlaces;
constexpr uint64_t kPoseViceHook = 0;
constexpr uint64_t kPoseAnyPlugin = ~0ull;

enum BoneParts : uint8_t { kBoneTurn = 1, kBoneMove = 2, kBoneSize = 4, kBoneAll = 7 };
enum class BoneMode : uint8_t {
    Over,
    Add,
    Replace,
};
struct BoneWish {
    uint8_t parts;
    BoneMode mode;
    float weight;
    float turn[4], move[3], size[3];
};
enum class PoseResult { Ok, Nobody, NoBone, Full, Off };

void pose_install(const PoseGame& game);
bool pose_possible();
uint32_t pose_bones(const WorldRef& ped);
uint32_t pose_bone_of(const WorldRef& ped, int32_t tag);
PoseResult pose_set(uint64_t owner, const WorldRef& ped, uint32_t bone, const int32_t* tag, const BoneWish& wish, uint32_t ms);
int pose_clear(uint64_t owner, const WorldRef* ped, const uint32_t* bone, const int32_t* tag, uint8_t parts);
int pose_count(uint64_t owner, const WorldRef& ped);
void pose_frame(uint32_t now_ms);
uint32_t pose_bent();

constexpr int kMostSitters = 64;
struct PoseSheet {
    uint64_t skeleton;
    uint32_t bones;
    float* values;
    const Place* places;
};
bool pose_sit(const WorldRef& ped, uint32_t ms);
uint64_t pose_skeleton(const WorldRef& ped);
int pose_retouch(bool (*brush)(const PoseSheet& sheet));
struct PoseStats { uint32_t sat, shot, painted; };
PoseStats pose_stats();
struct PoseKept { uint32_t given, kept, trees; TreeView tree[6]; };
PoseKept pose_kept();
void pose_reset();

}
