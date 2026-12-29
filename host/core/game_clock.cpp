#include "game_clock.h"

#include <string.h>

#include "native_call.h"
#include "spawn.h"
#include "tick.h"

namespace vp {
namespace {

constexpr int32_t kNone = -1;
constexpr size_t kRetCells = 4;

struct Seen {
    int32_t id;
    int32_t frames;
    int32_t last;
    int32_t behind;
};

constexpr int64_t kTlsRunner = -0x180;
constexpr uint64_t kRunnerProgram = 0x08, kRunnerFromProgram = 0x18;
constexpr int32_t kTrusted = 8;

ClockNatives g_natives{};
ClockStats g_stats{};
uint64_t g_chosen_program;
uint64_t g_lent;
uint64_t g_was_program, g_was_from[2];
bool g_refused;
int32_t g_last_frame = kNone;
int32_t g_last_paint = kNone;
int32_t g_elect_start = kNone;
int32_t g_chosen = kNone;
int32_t g_chosen_seen = 0;
Seen g_seen[kSeenCap];
size_t g_seen_count = 0;

int32_t call_int(uint64_t handler_va, uint32_t argc = 0, uint64_t arg = 0) {
    uint64_t args[2] = {arg, 0};
    uint64_t ret[kRetCells] = {};
    NativeCtx ctx{};
    ctx.args = args;
    ctx.ret = ret;
    ctx.argc = argc;
    ctx.slot = kCtxSlot;
    vp_invoke_aligned(handler_va, &ctx);
    return static_cast<int32_t>(ret[0]);
}

void note_seen(int32_t thread, int32_t frame) {
    for (size_t i = 0; i < g_seen_count; i++) {
        if (g_seen[i].id != thread) continue;
        if (g_seen[i].last != frame) g_seen[i].frames++;
        g_seen[i].last = frame;
        return;
    }
    if (g_seen_count < kSeenCap) g_seen[g_seen_count++] = Seen{thread, 1, frame, 0};
}

int32_t busiest() {
    const Seen* best = &g_seen[0];
    for (size_t i = 1; i < g_seen_count; i++) {
        const Seen& s = g_seen[i];
        if (s.frames > best->frames || (s.frames == best->frames && s.id < best->id)) best = &s;
    }
    return best->id;
}

bool elected(int32_t frame, int32_t thread) {
    if (g_chosen != kNone) {
        if (thread == g_chosen) {
            g_chosen_seen = frame;
            return true;
        }
        if (frame - g_chosen_seen < kLostFrames) return false;
        g_chosen = kNone;
        g_elect_start = kNone;
    }
    if (g_elect_start == kNone) {
        g_elect_start = frame;
        g_seen_count = 0;
    }
    note_seen(thread, frame);
    if (frame - g_elect_start < kElectFrames) return false;
    g_chosen = busiest();
    g_chosen_seen = frame;
    return g_chosen == thread;
}

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class T> void put(uint64_t p, T v) { memcpy(reinterpret_cast<void*>(p), &v, sizeof v); }

uint64_t runner_now() {
    const uint64_t runner = at<uint64_t>(thread_base() + static_cast<uint64_t>(kTlsRunner));
    return runner && at<uint64_t>(runner) == g_natives.runner_table ? runner : 0;
}
void give_back() {
    if (!g_lent) return;
    put(g_lent + kRunnerProgram, g_was_program), put(g_lent + kRunnerFromProgram, g_was_from[0]), put(g_lent + kRunnerFromProgram + 8, g_was_from[1]);
    g_lent = 0;
}
bool lend() {
    const uint64_t runner = g_refused || !g_chosen_program ? 0 : runner_now();
    if (!runner || !(call_int(g_natives.thread_active, 2, static_cast<uint32_t>(g_chosen)) & 0xFF)) return false;
    g_was_program = at<uint64_t>(runner + kRunnerProgram), g_was_from[0] = at<uint64_t>(runner + kRunnerFromProgram), g_was_from[1] = at<uint64_t>(runner + kRunnerFromProgram + 8);
    put(runner + kRunnerProgram, g_chosen_program);
    g_lent = runner;
    if (call_int(g_natives.this_thread) == g_chosen) return true;
    give_back();
    g_refused = true;
    return false;
}
bool order(int32_t frame, int32_t thread) {
    if (!g_natives.thread_active || !g_natives.runner_table || g_chosen == kNone) return false;
    if (thread == g_chosen) {
        for (size_t i = 0; i < g_seen_count && g_chosen_seen != frame; i++)
            if (g_seen[i].last == frame) g_seen[i].behind = 0;
        return false;
    }
    Seen* s = nullptr;
    for (size_t i = 0; i < g_seen_count; i++)
        if (g_seen[i].id == thread) s = &g_seen[i];
    if (!s && g_seen_count < kSeenCap) *(s = &g_seen[g_seen_count++]) = Seen{thread, 0, kNone, 0};
    if (!s || s->last == frame) return false;
    s->last = frame;
    if (g_chosen_seen == frame) return s->behind++, false;
    return s->behind >= kTrusted;
}
void count(int32_t frame, bool stood) {
    if (g_last_frame != kNone && frame - g_last_frame > 1 && frame - g_last_frame < kLostFrames) g_stats.missed += static_cast<uint32_t>(frame - g_last_frame - 1);
    g_stats.turns++, g_stats.stood += stood;
    g_last_frame = frame;
}

}

bool clock_install(const ClockNatives& n) {
    if (n.frame_count == 0 || n.system_time == 0 || n.this_thread == 0) return false;
    clock_reset();
    g_natives = n;
    tick_set_clock(&clock_ms);
    tick_set_gate(&clock_gate, &clock_turn_over);
    return true;
}

uint32_t clock_ms() { return static_cast<uint32_t>(call_int(g_natives.system_time)); }

bool clock_gate() {
    const int32_t frame = call_int(g_natives.frame_count);
    if (frame == g_last_frame && !g_natives.thread_active) return false;
    const int32_t thread = call_int(g_natives.this_thread);
    if (thread <= 0) return false;
    const bool may = order(frame, thread);
    if (elected(frame, thread)) {
        if (frame == g_last_frame) return false;
        const uint64_t runner = g_natives.runner_table ? runner_now() : 0;
        g_chosen_program = runner ? at<uint64_t>(runner + kRunnerProgram) : 0;
        return count(frame, false), true;
    }
    if (!may || frame == g_last_frame || !lend()) return false;
    return count(frame, true), true;
}
bool clock_stands_in() { return g_lent != 0; }
void clock_turn_over() { give_back(); }
ClockStats clock_stats() { return g_stats; }

bool clock_new_frame() {
    const int32_t frame = call_int(g_natives.frame_count);
    if (frame == g_last_paint) return false;
    g_last_paint = frame;
    return true;
}

int32_t clock_thread() { return g_chosen; }

void clock_reset() {
    g_natives = ClockNatives{};
    g_stats = ClockStats{};
    g_chosen_program = g_lent = 0;
    g_refused = false;
    g_last_frame = kNone;
    g_last_paint = kNone;
    g_elect_start = kNone;
    g_chosen = kNone;
    g_chosen_seen = 0;
    g_seen_count = 0;
}

}
