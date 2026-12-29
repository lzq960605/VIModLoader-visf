#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

constexpr uint32_t kPcStoryFlag = 0x98F84A8;
constexpr uint32_t kPcConditions = 0x9DF7A28;
constexpr uint32_t kPcAtmosphere = 0x856E340;
constexpr uint32_t kPcTimedStay = 0x3E950FF, kPcTimedCall = 0x3E95141;

void pc_weather_install(uint64_t image);
void pc_weather_frame();
bool pc_weather_opens(uint64_t at, uint64_t size);

}
}
