#pragma once
#include <stdint.h>

#include "native_call.h"

namespace vp {

constexpr int kWatchSlots = 16;
constexpr int kWatchersPerNative = 4, kInnersPerNative = 2;

enum WatchState : uint32_t { kWatchFree = 0, kWatchWanted = 1, kWatchOn = 2, kWatchFailed = 3 };

struct WatchSlot {
    uint32_t state;
    uint32_t native;
    uint64_t fn;
    uint64_t stub;
    uint64_t original;
};
static_assert(sizeof(WatchSlot) == 32, "contrato con el cargador");

using Watcher = void (*)(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret);
using InnerWatcher = void (*)(NativeCtx* ctx, uint64_t original);
using WatchAddress = uint64_t (*)(uint64_t id);

void watch_install(const uint64_t stubs[kWatchSlots], WatchAddress address);
WatchSlot* watch_table();
bool watch_add(uint64_t id, Watcher w);
bool watch_add_inner(uint64_t id, InnerWatcher w);
WatchState watch_function(uint64_t fn, uint64_t replacement);
WatchState watch_native(uint64_t id, uint64_t replacement);
uint64_t watch_original(uint64_t fn);
uint64_t watch_address_of(uint64_t id);
void watch_dispatch(uint32_t slot, NativeCtx* ctx);
void watch_reset();

}
