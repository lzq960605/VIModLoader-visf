#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcLayout = 0x9DF920, kPcEvent = 0x1B96760, kPcButtons = 0x22BEE30;
constexpr uint32_t kPcMenuEntry = 32;

void pc_menu_install(uint64_t image);
uint64_t pc_menu_call(PcCall which);
bool pc_menu_opens(uint64_t at, uint64_t size);
void pc_menu_frame();

}
}
