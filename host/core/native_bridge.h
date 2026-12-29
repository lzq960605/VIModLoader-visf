#pragma once
#include "turn_meter.h"
#include <stddef.h>
#include <stdint.h>

#include "native_call.h"

namespace vp {

constexpr size_t kArgStackCells = 16;
constexpr size_t kRetBufferCells = 16;

struct NativeTarget {
    uint64_t handler_va;
    uint64_t lock_va;
    const char* name;
};

using Resolver = bool (*)(uint64_t id, NativeTarget* out);
using LockOf = uint64_t (*)(uint64_t handler_va);

enum class BridgeError : int {
    None = 0,
    UnknownId,
    NoPending,
    StackOverflow,
    NotInTick,
    CallFailed,
};

struct BridgeStats {
    uint64_t calls_ok;
    uint64_t calls_failed;
    BridgeError last_error;
    Status last_status;
    uint64_t last_id;
};

struct BridgeTurn {
    uint64_t ticks, since;
    uint32_t calls, slow_calls;
    uint64_t slow_id, slow_ticks;
    uint64_t gap_ticks, gap_from, gap_to;
    Cost cost[kTurnCosts];
};
BridgeTurn bridge_turn();

const char* bridge_error_name(BridgeError e);

void bridge_set_resolver(Resolver r);
void bridge_set_lock_of(LockOf f);
using ArgFilter = void (*)(uint64_t id, uint64_t* args, size_t argc);
void bridge_set_arg_filter(ArgFilter f);
using ResultFilter = void (*)(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret);
void bridge_set_result_filter(ResultFilter f);
void bridge_set_around(bool (*before)(), void (*after)());
LockOf bridge_lock_of();
bool bridge_resolve_default(uint64_t id, NativeTarget* out);
BridgeStats bridge_stats();
void bridge_reset();

}

extern "C" {
void vp_impl_nativeInit(uint64_t id);
void vp_impl_nativePush64(uint64_t cell);
uint64_t* vp_impl_nativeCall();
}
