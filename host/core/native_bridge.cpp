#include "native_bridge.h"

#include "natives_gen.h"
#include "tick.h"

namespace vp {

namespace {

Resolver g_resolver = nullptr;
LockOf g_lock_of = nullptr;
ArgFilter g_arg_filter = nullptr;
ResultFilter g_result_filter = nullptr;
bool (*g_before)() = nullptr;
void (*g_after)() = nullptr;
uint64_t g_pending_id = 0;

bool g_pending_valid = false;
NativeTarget g_pending{0, 0, nullptr};
uint64_t g_stack[kArgStackCells];
size_t g_top = 0;
bool g_overflow = false;
uint64_t g_ret[kRetBufferCells];
BridgeStats g_stats{0, 0, BridgeError::None, Status::Ok, 0};

struct Spent { uint64_t id, ticks; uint32_t calls; };
constexpr size_t kSpents = 64;
Spent g_spent[kSpents];
BridgeTurn g_turn;
uint64_t g_turn_from, g_last_end, g_last_id;

void gap_until(uint64_t at, uint64_t id) {
    if (at - g_last_end > g_turn.gap_ticks) g_turn.gap_ticks = at - g_last_end, g_turn.gap_from = g_last_id, g_turn.gap_to = id;
}

void spend(uint64_t id, uint64_t ticks) {
    g_turn.ticks += ticks, g_turn.calls++;
    Spent& s = g_spent[(id ^ id >> 32) % kSpents];
    if (s.id != id) s = {id, 0, 0};
    s.ticks += ticks, s.calls++;
    if (s.ticks >= g_turn.slow_ticks) g_turn.slow_id = id, g_turn.slow_ticks = s.ticks, g_turn.slow_calls = s.calls;
}

void clear_ret() {
    for (auto& c : g_ret) c = 0;
}

void clear_pending() {
    g_pending_valid = false;
    g_pending = NativeTarget{0, 0, nullptr};
    g_top = 0;
    g_overflow = false;
}

uint64_t* fail(BridgeError e, Status st = Status::Ok) {
    g_stats.calls_failed++;
    g_stats.last_error = e;
    g_stats.last_status = st;
    clear_pending();
    clear_ret();
    return g_ret;
}

BridgeError precheck() {
    if (!g_pending_valid) return BridgeError::NoPending;
    if (g_overflow) return BridgeError::StackOverflow;
    if (!in_tick()) return BridgeError::NotInTick;
    return BridgeError::None;
}

}

BridgeTurn bridge_turn() {
    const uint64_t now = __builtin_ia32_rdtsc();
    gap_until(now, 0);
    BridgeTurn t = g_turn;
    t.since = now - g_turn_from;
    for (int i = 0; i < kTurnCosts; i++) t.cost[i] = g_turn_costs[i], g_turn_costs[i] = {};
    g_turn_from = g_last_end = now, g_last_id = 0, g_turn = {};
    if (t.calls) for (Spent& s : g_spent) s = {};
    return t;
}

const char* bridge_error_name(BridgeError e) {
    switch (e) {
    case BridgeError::None: return "none";
    case BridgeError::UnknownId: return "unknown-id";
    case BridgeError::NoPending: return "no-pending";
    case BridgeError::StackOverflow: return "stack-overflow";
    case BridgeError::NotInTick: return "not-in-tick";
    case BridgeError::CallFailed: return "call-failed";
    }
    return "?";
}

void bridge_set_resolver(Resolver r) { g_resolver = r; }
void bridge_set_lock_of(LockOf f) { g_lock_of = f; }
void bridge_set_arg_filter(ArgFilter f) { g_arg_filter = f; }
void bridge_set_result_filter(ResultFilter f) { g_result_filter = f; }
void bridge_set_around(bool (*before)(), void (*after)()) { g_before = before, g_after = after; }
LockOf bridge_lock_of() { return g_lock_of; }

bool bridge_resolve_default(uint64_t id, NativeTarget* out) {
    for (int i = 0; i < vp_native_count; i++) {
        if (vp_natives[i].id != id) continue;
        out->handler_va = vp_natives[i].va;
        out->lock_va = g_lock_of ? g_lock_of(vp_natives[i].va) : 0;
        out->name = vp_natives[i].name;
        return true;
    }
    return false;
}

BridgeStats bridge_stats() { return g_stats; }

void bridge_reset() {
    g_resolver = nullptr;
    g_lock_of = nullptr;
    g_arg_filter = nullptr;
    g_result_filter = nullptr;
    clear_pending();
    clear_ret();
    g_stats = BridgeStats{0, 0, BridgeError::None, Status::Ok, 0};
}

}

extern "C" {

void vp_impl_nativeInit(uint64_t id) {
    using namespace vp;
    clear_pending();
    NativeTarget t{0, 0, nullptr};
    const bool ok = g_resolver ? g_resolver(id, &t) : bridge_resolve_default(id, &t);
    if (!ok) {
        g_stats.last_error = BridgeError::UnknownId;
        return;
    }
    g_pending = t;
    g_pending_id = id;
    g_pending_valid = true;
}

void vp_impl_nativePush64(uint64_t cell) {
    using namespace vp;
    if (g_top >= kArgStackCells) {
        g_overflow = true;
        return;
    }
    g_stack[g_top++] = cell;
}

uint64_t* vp_impl_nativeCall() {
    using namespace vp;
    const BridgeError pre = precheck();
    if (pre != BridgeError::None) return fail(pre);

    uint64_t args[kArgStackCells];
    const size_t argc = g_top;
    for (size_t i = 0; i < argc; i++) args[i] = g_stack[i];

    if (g_arg_filter) g_arg_filter(g_pending_id, args, argc);
    const NativeTarget t = g_pending;
    const uint64_t id = g_pending_id;
    clear_pending();
    clear_ret();
    const uint64_t from = __builtin_ia32_rdtsc();
    gap_until(from, id);
    const bool around = g_before && g_before();
    const CallResult r = call(t.handler_va, t.lock_va, args, argc, g_ret);
    if (around) g_after();
    g_last_end = __builtin_ia32_rdtsc(), g_last_id = id;
    spend(id, g_last_end - from);
    if (r.status != Status::Ok) return fail(BridgeError::CallFailed, r.status);
    if (g_result_filter) g_result_filter(id, args, argc, g_ret);

    g_stats.calls_ok++;
    g_stats.last_id = id;
    g_stats.last_error = BridgeError::None;
    g_stats.last_status = Status::Ok;
    return g_ret;
}

}
