#include "savehold.h"

#include "native_bridge.h"
#include "tick.h"
#include "watch.h"

namespace vp {
namespace {

constexpr uint64_t kSave[2] = {2718388657578113385ull, 14220392437171746660ull};
constexpr uint32_t kGiveUpMs = 10000;
constexpr int kAutosave = 2, kKinds = 3;

uint32_t g_from, g_ms;
uint32_t g_waiting;
uint32_t g_trying[kKinds];

bool holding() {
    const uint32_t ms = __atomic_load_n(&g_ms, __ATOMIC_ACQUIRE);
    return ms && tick_ms() - g_from < ms;
}

template <int Which>
void on_save(NativeCtx* ctx) {
    const int kind = Which ? kAutosave : static_cast<int>(static_cast<uint32_t>(ctx->args[0]));
    if (kind >= 0 && kind < kKinds && (Which || kind < kAutosave) && !is_own_ctx(ctx) && holding()) {
        __atomic_fetch_or(&g_waiting, 1u << kind, __ATOMIC_ACQ_REL);
        ctx->ret[0] = 1;
        return;
    }
    if (const uint64_t original = watch_original(watch_address_of(kSave[Which]))) reinterpret_cast<void (*)(NativeCtx*)>(original)(ctx);
}

bool make(int kind) {
    vp_impl_nativeInit(kSave[kind == kAutosave]);
    if (kind != kAutosave) vp_impl_nativePush64(static_cast<uint64_t>(kind));
    const uint64_t* const r = vp_impl_nativeCall();
    return r && static_cast<uint32_t>(r[0]);
}

}

uint32_t saves_hold(uint32_t ms) {
    if (ms) {
        const WatchState queue = watch_native(kSave[0], reinterpret_cast<uint64_t>(&on_save<0>));
        const WatchState automatic = watch_native(kSave[1], reinterpret_cast<uint64_t>(&on_save<1>));
        const auto lost = [](WatchState s) { return s == kWatchFree || s == kWatchFailed; };
        if (lost(queue) && lost(automatic)) return kSavesUnheld;
    }
    g_from = tick_ms();
    __atomic_store_n(&g_ms, ms, __ATOMIC_RELEASE);
    return __atomic_load_n(&g_waiting, __ATOMIC_ACQUIRE);
}

void saves_drop(uint32_t bits) { __atomic_fetch_and(&g_waiting, ~bits, __ATOMIC_ACQ_REL); }

void saves_frame() {
    const uint32_t waiting = __atomic_load_n(&g_waiting, __ATOMIC_ACQUIRE);
    const bool held = holding();
    for (int kind = 0; kind < kKinds; kind++) {
        if (held || !(waiting >> kind & 1)) { g_trying[kind] = 0; continue; }
        if (!g_trying[kind]) g_trying[kind] = tick_ms() ? tick_ms() : 1;
        if (make(kind) || tick_ms() - g_trying[kind] > kGiveUpMs) saves_drop(1u << kind), g_trying[kind] = 0;
    }
}

void saves_reset() {
    g_from = g_ms = g_waiting = 0;
    for (uint32_t& t : g_trying) t = 0;
}

}
