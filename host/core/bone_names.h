#pragma once

#include <stdint.h>

namespace vp {

constexpr uint32_t bone_long(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) h += static_cast<uint8_t>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t bone_short(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) {
        h = (h << 4) + static_cast<uint8_t>(*s >= 'a' && *s <= 'z' ? *s - 32 : *s);
        h = (h ^ (h >> 28 << 4)) << 4 >> 4;
    }
    return h % 0xFE8F + 0x170;
}

struct BoneNumbers { uint32_t brief, full; };
constexpr BoneNumbers bone_numbers(const char* name) { return {bone_short(name), bone_long(name)}; }
#define VP_SIDES(rest) bone_numbers("SKEL_L_" rest), bone_numbers("SKEL_R_" rest)
#define VP_FINGER(n) VP_SIDES("FINGER" n "0"), VP_SIDES("FINGER" n "1"), VP_SIDES("FINGER" n "2")
constexpr BoneNumbers kBoneNumbers[] = {
    bone_numbers("SKEL_ROOT"), bone_numbers("SKEL_PELVIS"), bone_numbers("SKEL_SPINE_ROOT"), bone_numbers("SKEL_SPINE0"), bone_numbers("SKEL_SPINE1"),
    bone_numbers("SKEL_SPINE2"), bone_numbers("SKEL_SPINE3"), bone_numbers("SKEL_SPINE4"), bone_numbers("SKEL_SPINE5"), bone_numbers("SKEL_SPINE6"),
    bone_numbers("SKEL_NECK_1"), bone_numbers("SKEL_NECK_2"), bone_numbers("SKEL_HEAD"), VP_SIDES("CLAVICLE"), VP_SIDES("UPPERARM"), VP_SIDES("FOREARM"),
    VP_SIDES("HAND"), VP_SIDES("THIGH"), VP_SIDES("CALF"), VP_SIDES("FOOT"), VP_SIDES("TOE0"), VP_FINGER("0"), VP_FINGER("1"), VP_FINGER("2"),
    VP_FINGER("3"), VP_FINGER("4"), bone_numbers("PH_L_HAND"), bone_numbers("PH_R_HAND"), bone_numbers("PH_L_FOOT"), bone_numbers("PH_R_FOOT"),
    bone_numbers("IK_L_HAND"), bone_numbers("IK_R_HAND"), bone_numbers("IK_L_FOOT"), bone_numbers("IK_R_FOOT"), bone_numbers("IK_HEAD"),
    bone_numbers("IK_ROOT"), bone_numbers("MH_L_ELBOW"), bone_numbers("MH_R_ELBOW"), bone_numbers("MH_L_KNEE"), bone_numbers("MH_R_KNEE"),
    bone_numbers("RB_L_ARMROLL"), bone_numbers("RB_R_ARMROLL"), bone_numbers("RB_L_FOREARMROLL"), bone_numbers("RB_R_FOREARMROLL"),
    bone_numbers("RB_L_THIGHROLL"), bone_numbers("RB_R_THIGHROLL"), bone_numbers("RB_NECK_1"), bone_numbers("FACIAL_FACIALROOT"),
};
#undef VP_FINGER
#undef VP_SIDES
static_assert(bone_short("SKEL_HEAD") == 0x5226 && bone_short("SKEL_R_FOREARM") == 0xD3AB && bone_short("SKEL_PELVIS") == 0xDB88, "los del manual de ViceHook");

constexpr uint32_t bone_full(uint32_t brief) {
    for (const BoneNumbers& b : kBoneNumbers)
        if (b.brief == brief) return b.full;
    return 0;
}

}
