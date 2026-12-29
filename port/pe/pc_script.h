#pragma once
#include <stdint.h>

#include "pc_money.h"

namespace vp {
namespace pe {

constexpr int kTlsGame = 16;
constexpr uint32_t kPcNothing = 0x4380, kPcScriptProgram = 0x4400, kPcScriptTable = 0x4500, kPcScriptMethods = 8;

void* pc_script_install(uint64_t image);
uint64_t pc_script_call(PcCall which);
void pc_script_frame();

struct PcScriptStats { uint32_t held, done, refused; };
PcScriptStats pc_script_stats();

}
}
