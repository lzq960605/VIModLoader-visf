#pragma once
#include <stddef.h>
#include <stdint.h>

#include "abi.h"

namespace vp {
namespace pe {

struct alignas(16) Xmm { uint64_t low, high; };
struct alignas(16) Context {
    uint64_t home[6];
    uint32_t flags, mxcsr;
    uint16_t segments[6];
    uint32_t eflags;
    uint64_t debug[6];
    uint64_t reg[16];
    uint64_t rip;
    uint8_t fx_head[160];
    Xmm xmm[16];
    uint8_t rest[1232 - 0x2a0];
};
static_assert(offsetof(Context, reg) == 0x78 && offsetof(Context, rip) == 0xf8, "CONTEXT");
static_assert(offsetof(Context, xmm) == 0x1a0 && sizeof(Context) == 1232, "CONTEXT");
enum Reg { kRax, kRcx, kRdx, kRbx, kRsp, kRbp, kRsi, kRdi, kR8, kR9, kR10 };

struct FaultRegs {
    uint64_t reg[16], rip;
    Xmm xmm[16];
};
constexpr uint32_t kAccessViolation = 0xc0000005u, kIllegal = 0xc000001du, kDivideByZero = 0xc0000094u, kBreakpoint = 0x80000003u;

bool fault_handle(uint32_t code, uint64_t address, bool writing, FaultRegs* r);

}
}
