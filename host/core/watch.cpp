#include "watch.h"

namespace vp {
namespace {

struct Watched {
    uint64_t id;
    InnerWatcher inner[kInnersPerNative];
    Watcher outer[kWatchersPerNative];
};

WatchSlot g_slots[kWatchSlots];
Watched g_watched[kWatchSlots];
const uint64_t* g_stubs;
WatchAddress g_address;

int slot_for(uint64_t id) {
    int empty = -1;
    for (int i = kWatchSlots - 1; i >= 0; i--) {
        if (g_watched[i].id == id) return i;
        if (g_watched[i].id == 0) empty = i;
    }
    const uint64_t fn = g_address && id ? g_address(id) : 0;
    if (empty < 0 || fn == 0 || !g_stubs) return -1;
    g_watched[empty].id = id;
    g_slots[empty].fn = fn;
    g_slots[empty].native = 1;
    g_slots[empty].stub = g_stubs[empty];
    return empty;
}

bool ask(int slot) {
    uint32_t fresh = kWatchFree;
    __atomic_compare_exchange_n(&g_slots[slot].state, &fresh, static_cast<uint32_t>(kWatchWanted), false, __ATOMIC_ACQ_REL,
                                __ATOMIC_ACQUIRE);
    return fresh != kWatchFailed;
}

}

void watch_install(const uint64_t stubs[kWatchSlots], WatchAddress address) {
    g_stubs = stubs;
    g_address = address;
}

WatchSlot* watch_table() { return g_slots; }

bool watch_add(uint64_t id, Watcher w) {
    const int slot = w ? slot_for(id) : -1;
    if (slot < 0) return false;
    for (Watcher& have : g_watched[slot].outer) {
        if (have && have != w) continue;
        __atomic_store_n(&have, w, __ATOMIC_RELEASE);
        return ask(slot);
    }
    return false;
}

bool watch_add_inner(uint64_t id, InnerWatcher w) {
    const int slot = w ? slot_for(id) : -1;
    if (slot < 0) return false;
    for (InnerWatcher& have : g_watched[slot].inner) {
        if (have && have != w) continue;
        __atomic_store_n(&have, w, __ATOMIC_RELEASE);
        return ask(slot);
    }
    return false;
}

static WatchState replace(uint64_t fn, uint64_t replacement, uint32_t native) {
    int slot = -1;
    for (int i = kWatchSlots - 1; fn && i >= 0; i--) {
        if (g_slots[i].fn == fn) return static_cast<WatchState>(__atomic_load_n(&g_slots[i].state, __ATOMIC_ACQUIRE));
        if (g_watched[i].id == 0) slot = i;
    }
    if (slot < 0 || !fn || !replacement) return kWatchFree;
    g_watched[slot].id = fn;
    g_slots[slot].fn = fn;
    g_slots[slot].stub = replacement;
    g_slots[slot].native = native;
    ask(slot);
    return kWatchWanted;
}
WatchState watch_function(uint64_t fn, uint64_t replacement) { return replace(fn, replacement, 0); }
WatchState watch_native(uint64_t id, uint64_t replacement) { return replace(watch_address_of(id), replacement, 1); }

uint64_t watch_address_of(uint64_t id) { return g_address && id ? g_address(id) : 0; }

uint64_t watch_original(uint64_t fn) {
    for (const WatchSlot& s : g_slots)
        if (s.fn == fn) return s.original;
    return 0;
}

void watch_dispatch(uint32_t slot, NativeCtx* ctx) {
    if (slot >= kWatchSlots || !ctx || is_own_ctx(ctx)) return;
    const Watched& w = g_watched[slot];
    for (const InnerWatcher& at : w.inner)
        if (const InnerWatcher inner = __atomic_load_n(&at, __ATOMIC_ACQUIRE)) inner(ctx, g_slots[slot].original);
    for (const Watcher& at : w.outer)
        if (const Watcher outer = __atomic_load_n(&at, __ATOMIC_ACQUIRE))
            outer(w.id, ctx->args, static_cast<int>(ctx->argc), ctx->ret);
}

void watch_reset() {
    for (int i = 0; i < kWatchSlots; i++) g_slots[i] = WatchSlot{}, g_watched[i] = Watched{};
    g_stubs = nullptr;
    g_address = nullptr;
}

}
