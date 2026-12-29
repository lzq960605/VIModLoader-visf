#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

constexpr uint32_t kPcRelationship = 0xA94B7A8;
constexpr uint32_t kPcWeaponOf = 0x81790;

void pc_tuning_install(uint64_t image);
void pc_tuning_frame();
uint64_t pc_tuning_call();

}
}
