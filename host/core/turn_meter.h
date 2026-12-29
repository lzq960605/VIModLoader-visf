#pragma once
#include <stdint.h>
namespace vp {
enum TurnCost { kCostText, kCostQuery, kCostFault, kTurnCosts };
struct Cost {
    uint64_t ticks;
    uint32_t calls;
};
inline Cost g_turn_costs[kTurnCosts];
struct Timed {
    Cost& cost;
    const uint64_t from = __builtin_ia32_rdtsc();
    explicit Timed(TurnCost c) : cost(g_turn_costs[c]) {}
    ~Timed() { cost.ticks += __builtin_ia32_rdtsc() - from, cost.calls++; }
};
}
