#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr uint32_t kPcPlayerNative = 0x4504480;
constexpr uint32_t kPcPlayerCall = 0x45044A7;
constexpr uint32_t kPcPlayerInner = 0x5172940;

void pc_player_install(uint64_t image);
uint64_t pc_player_call(PcCall which);
bool pc_player_changed();
bool pc_player_opens(uint64_t at, uint64_t n);
void pc_player_turn();

}
}
