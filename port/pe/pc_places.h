#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

constexpr uint32_t kPcMissionFlag = 0x9E40E38;
constexpr uint32_t kPcSetMission = 0x3E95DE0;
constexpr uint32_t kPcProperties = 0x7BD5A40;
constexpr uint32_t kPcActions = 0x6191240, kPcActionsSize = 0xD68;
constexpr uint32_t kPcInteriors = 0x3E93F00, kPcInteriorsSize = 0x48;

void pc_places_install(uint64_t image);
void pc_places_frame();

}
}
