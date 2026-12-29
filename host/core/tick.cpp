#include "tick.h"

#include "native_call.h"

namespace vp {

namespace {

struct Work {
    WorkFn fn;
    void* user;
    uint64_t stamp;
};

struct Queue {
    Work items[kQueueCap];
    size_t head;
    size_t count;
};

enum class ScriptState { None, Ready, Running, Done };

constexpr int kSavedRegs = 6;

Queue g_queue{};
TickStats g_stats{};
uint64_t g_frame = 0;
bool g_in_tick = false;
ClockFn g_clock = nullptr;
GateFn g_gate = nullptr;
void (*g_over)() = nullptr;
PaintFn g_paint = nullptr;
PaintFn g_after = nullptr;
GateFn g_paint_due = nullptr;
uint32_t g_idle_frames = 0;
bool g_after_stall = false;
bool (*g_each_paused)() = nullptr;
uint32_t g_paused_at = 0;
uint32_t g_paused_ran = 0;
bool g_in_pause = false;
void* g_ctx = nullptr;

struct Script {
    ScriptMain main;
    ScriptState state;
    bool waiting;
    bool in_host;
    bool again;
    bool paused;
    uint32_t wake_ms;
    void* sp;
    unsigned char* stack;
};
Script g_scripts[kMaxScripts];
Script* g_running = nullptr;
void* g_tick_sp = nullptr;
#ifdef VP_STACKS_OUTSIDE
constexpr size_t kOwnStack = 16;
#else
constexpr size_t kOwnStack = kScriptStackSize;
#endif
alignas(16) unsigned char g_own_stack[kOwnStack];
StackSource g_stack_source = nullptr;

uint32_t now_ms() {
    return g_clock ? g_clock() : static_cast<uint32_t>(g_frame * 1000u / kFallbackHz);
}

bool still_waiting(const Script& s) { return s.waiting && static_cast<int32_t>(now_ms() - s.wake_ms) < 0; }

bool alive(const Script& s) { return s.state == ScriptState::Ready || s.state == ScriptState::Running; }

void drain_queue() {
    while (g_queue.count > 0) {
        const Work w = g_queue.items[g_queue.head];
        if (w.stamp >= g_frame) break;
        g_queue.head = (g_queue.head + 1) % kQueueCap;
        g_queue.count--;
        g_stats.work_run++;
        w.fn(w.user);
    }
}

[[noreturn]] void script_entry() {
    g_running->main();
    g_running->state = ScriptState::Done;
    vp_fiber_switch(&g_running->sp, g_tick_sp);
    __builtin_trap();
}

void* prepare_script_stack(unsigned char* stack, size_t size) {
    auto top = reinterpret_cast<uintptr_t>(stack + size);
    top &= ~static_cast<uintptr_t>(15);
    auto* sp = reinterpret_cast<uint64_t*>(top);
    *--sp = 0;
    *--sp = reinterpret_cast<uint64_t>(&script_entry);
    for (int i = 0; i < kSavedRegs; i++) *--sp = 0;
    return sp;
}

void resume_script(Script& s) {
    if (!alive(s)) return;
    if (still_waiting(s)) {
        g_stats.wait_frames++;
        return;
    }
    s.waiting = s.again = false;
    s.state = ScriptState::Running;
    g_running = &s;
    vp_fiber_switch(&g_tick_sp, s.sp);
    g_running = nullptr;
}

void run_tick(void* ctx) {
    g_ctx = ctx;
    g_after_stall = __atomic_exchange_n(&g_idle_frames, 0u, __ATOMIC_RELAXED) > kStallFrames;
    g_frame++;
    g_stats.frames++;
    drain_queue();
    for (Script& s : g_scripts) resume_script(s);
    for (int round = 0; round < kRounds; round++)
        for (Script& s : g_scripts)
            if (s.again) resume_script(s);
    if (g_after) g_after();
}

void run_paused(void* ctx) {
    g_ctx = ctx;
    g_in_pause = true;
    g_after_stall = false;
    if (!g_each_paused()) {
        g_in_pause = false;
        return;
    }
    __atomic_store_n(&g_paused_ran, __atomic_load_n(&g_idle_frames, __ATOMIC_RELAXED), __ATOMIC_RELAXED);
    for (Script& s : g_scripts)
        if (s.paused) resume_script(s);
    for (int round = 0; round < kRounds; round++)
        for (Script& s : g_scripts)
            if (s.paused && s.again) resume_script(s);
    if (g_after) g_after();
    g_in_pause = false;
}
bool pause_due() {
    const uint32_t idle = __atomic_load_n(&g_idle_frames, __ATOMIC_RELAXED);
    if (!g_each_paused || idle <= kStallFrames || idle == g_paused_at) return false;
    __atomic_store_n(&g_paused_at, idle, __ATOMIC_RELAXED);
    return true;
}

}

bool queue_push(WorkFn fn, void* user) {
    if (fn == nullptr || g_queue.count >= kQueueCap) {
        g_stats.queue_drops++;
        return false;
    }
    const size_t tail = (g_queue.head + g_queue.count) % kQueueCap;
    g_queue.items[tail] = Work{fn, user, g_frame};
    g_queue.count++;
    return true;
}

size_t queue_size() { return g_queue.count; }

void tick_enter(void* ctx) {
    if (__atomic_exchange_n(&g_in_tick, true, __ATOMIC_ACQUIRE)) {
        __atomic_fetch_add(&g_stats.reentries, 1, __ATOMIC_RELAXED);
        return;
    }
    if (!g_gate || g_gate()) {
        run_tick(ctx);
        if (g_over) g_over();
    } else if (pause_due()) run_paused(ctx);
    else g_stats.gated++;
    if (g_paint && g_paint_due()) g_paint();
    tick_leave();
}

bool tick_paint_now(PaintFn paint) {
    if (__atomic_exchange_n(&g_in_tick, true, __ATOMIC_ACQUIRE)) return false;
    paint();
    tick_leave();
    return true;
}

bool tick_stalled_frame() {
    return __atomic_add_fetch(&g_idle_frames, 1u, __ATOMIC_RELAXED) > kStallFrames;
}

void tick_allow_pause(bool (*each)()) { g_each_paused = each; }
void script_runs_paused() {
    if (g_running) g_running->paused = true;
}
bool tick_in_pause() { return g_in_pause; }
bool tick_paused_lately() {
    const uint32_t idle = __atomic_load_n(&g_idle_frames, __ATOMIC_RELAXED), at = __atomic_load_n(&g_paused_ran, __ATOMIC_RELAXED);
    return g_each_paused && at > kStallFrames && idle >= at && idle - at <= kStallFrames;
}
bool tick_borrow(uint32_t (*real_ms)(), uint32_t ms, WorkFn work, void* user) {
    const uint32_t from = real_ms();
    while (__atomic_exchange_n(&g_in_tick, true, __ATOMIC_ACQUIRE)) {
        if (real_ms() - from >= ms) return false;
        __builtin_ia32_pause();
    }
    work(user);
    tick_leave();
    return true;
}

bool tick_after_stall() { return g_after_stall; }

void tick_leave() {
    if (!in_tick()) return;
    g_ctx = nullptr;
    __atomic_store_n(&g_in_tick, false, __ATOMIC_RELEASE);
}

uint64_t tick_hook(void* ctx, uint64_t body_va) {
    tick_enter(ctx);
    return vp_invoke_aligned(body_va, ctx);
}

void tick_set_clock(ClockFn f) { g_clock = f; }
void tick_set_gate(GateFn f, void (*over)()) { g_gate = f, g_over = f ? over : nullptr; }
void tick_set_paint(PaintFn paint, GateFn due) {
    g_paint = due ? paint : nullptr;
    g_paint_due = due;
}

void tick_set_after(PaintFn f) { g_after = f; }

bool in_tick() { return __atomic_load_n(&g_in_tick, __ATOMIC_ACQUIRE); }
void* tick_ctx() { return g_ctx; }
uint32_t tick_ms() { return now_ms(); }
uint64_t frame() { return g_frame; }
TickStats tick_stats() { return g_stats; }

void tick_set_stack_source(StackSource s) { g_stack_source = s; }

bool script_start(ScriptMain main, bool runs_paused) {
    if (main == nullptr) return false;
    for (int i = 0; i < kMaxScripts; i++) {
        Script& s = g_scripts[i];
        if (alive(s)) continue;
        if (g_stack_source && !s.stack) s.stack = static_cast<unsigned char*>(g_stack_source(kScriptStackBig));
        unsigned char* stack = g_stack_source ? s.stack : i == 0 && kOwnStack == kScriptStackSize ? g_own_stack : nullptr;
        if (!stack) return false;
        void* sp = prepare_script_stack(stack, g_stack_source ? kScriptStackBig : kScriptStackSize);
        s = Script{main, ScriptState::Ready, false, false, false, runs_paused, 0, sp, s.stack};
        return true;
    }
    return false;
}

bool script_alive() {
    for (const Script& s : g_scripts)
        if (alive(s)) return true;
    return false;
}

bool in_script() { return g_running != nullptr; }

bool vpWait(uint32_t ms) {
    if (!g_running || in_call()) return false;
    g_running->wake_ms = now_ms() + ms;
    g_running->waiting = true;
    vp_fiber_switch(&g_running->sp, g_tick_sp);
    return true;
}

bool vpWaitTurn() {
    if (!g_running || in_call()) return false;
    g_running->again = true;
    return vpWait(0);
}

bool vpHostWait() {
    if (!g_running) return false;
    Script& s = *g_running;
    s.in_host = true;
    const bool waited = vpWait(0);
    s.in_host = false;
    return waited;
}

int script_slot() { return g_running ? static_cast<int>(g_running - g_scripts) : -1; }
bool script_in_host(int slot) { return slot >= 0 && slot < kMaxScripts && alive(g_scripts[slot]) && g_scripts[slot].in_host; }

void tick_reset() {
    g_queue = Queue{};
    g_stats = TickStats{};
    g_frame = 0;
    g_in_tick = false;
    g_clock = nullptr;
    g_gate = nullptr;
    g_over = nullptr;
    g_paint = nullptr;
    g_after = nullptr;
    g_paint_due = nullptr;
    g_idle_frames = 0;
    g_after_stall = g_in_pause = false;
    g_each_paused = nullptr;
    g_paused_at = g_paused_ran = 0;
    g_ctx = nullptr;
    for (Script& s : g_scripts) s = Script{};
    g_stack_source = nullptr;
    g_running = nullptr;
    g_tick_sp = nullptr;
}

}
