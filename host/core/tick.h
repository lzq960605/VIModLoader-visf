#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr size_t kQueueCap = 64;
constexpr uint32_t kFallbackHz = 60;
constexpr size_t kScriptStackSize = 256 * 1024;
constexpr size_t kScriptStackBig = 512 * 1024;
constexpr int kMaxScripts = 32;
constexpr uint32_t kStallFrames = 5;

using WorkFn = void (*)(void* user);
using ScriptMain = void (*)();
using ClockFn = uint32_t (*)();
using GateFn = bool (*)();
using PaintFn = void (*)();

struct TickStats {
    uint64_t frames;
    uint64_t work_run;
    uint64_t wait_frames;
    uint64_t reentries;
    uint64_t queue_drops;
    uint64_t gated;
};

bool queue_push(WorkFn fn, void* user);
size_t queue_size();

void tick_set_clock(ClockFn f);
void tick_set_gate(GateFn f, void (*over)() = nullptr);
void tick_set_paint(PaintFn paint, GateFn due);
void tick_set_after(PaintFn f);
bool tick_paint_now(PaintFn paint);
bool tick_stalled_frame();
bool tick_after_stall();

void tick_enter(void* ctx);
void tick_leave();
uint64_t tick_hook(void* ctx, uint64_t body_va);

bool in_tick();
void* tick_ctx();
uint32_t tick_ms();
uint64_t frame();
TickStats tick_stats();

using StackSource = void* (*)(size_t size);
void tick_set_stack_source(StackSource s);

bool script_start(ScriptMain main, bool runs_paused = false);
void tick_allow_pause(bool (*each)());
void script_runs_paused();
bool tick_in_pause();
bool tick_paused_lately();
bool tick_borrow(uint32_t (*real_ms)(), uint32_t ms, WorkFn work, void* user);

bool script_alive();
bool in_script();

bool vpWait(uint32_t ms);
constexpr int kRounds = 2;
bool vpWaitTurn();
bool vpHostWait();
int script_slot();
bool script_in_host(int slot);

void tick_reset();

}

extern "C" {
void vp_fiber_switch(void** save_sp, void* new_sp);
}
