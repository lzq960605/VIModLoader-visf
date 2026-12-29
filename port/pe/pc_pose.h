#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcBoneIndex = 0x4BEA240, kPcEvalPose = 0x4DA5740, kPcParentOf = 0x4DA5A50, kPcSkeletonOf = 0x4E258A0, kPcHandleOf = 0x1FBBAC0;
constexpr uint32_t kPcEvalEntry = 24;

void pc_pose_install(uint64_t image);
uint64_t pc_pose_call(PcCall which);
bool pc_pose_opens(uint64_t at, uint64_t size);
void pc_pose_frame();

}
}
