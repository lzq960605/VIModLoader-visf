#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr int32_t kElectFrames = 60;
constexpr int32_t kLostFrames = 90;
constexpr size_t kSeenCap = 32;

struct ClockNatives {
    uint64_t frame_count;
    uint64_t system_time;
    uint64_t this_thread;
    uint64_t thread_active;
    uint64_t runner_table;
};
struct ClockStats { uint32_t turns, missed, stood; };

bool clock_install(const ClockNatives& n);

uint32_t clock_ms();
bool clock_gate();
bool clock_new_frame();
int32_t clock_thread();
bool clock_stands_in();
void clock_turn_over();
ClockStats clock_stats();

void clock_reset();

}
