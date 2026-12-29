#pragma once
#include "pc_request.h"

namespace vp {
namespace pe {
VpPcRequest* pc_request();
bool pc_code_install();
enum class PcHook : uint8_t { Ok, Unknown, Different, Taken };
PcHook pc_hook(uint64_t rva, uint64_t detour, uint64_t* original, const uint8_t* expected, uint32_t n);
bool pc_unhook(uint64_t rva);
bool pc_hooked(uint64_t rva);
}
}
