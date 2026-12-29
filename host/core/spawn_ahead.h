#pragma once
#include <stdint.h>

#include "spawn.h"

namespace vp {

bool ahead_ped(uint64_t model, const float pos[3], float heading, EntityRef* out);

void ahead_tick();

struct AheadStats {
    uint32_t given;
    uint32_t spare;
    uint32_t deleted;
};
AheadStats ahead_stats();

struct PedMaker {
    bool (*spawn)(uint64_t model, const float pos[3], float heading, EntityRef* out);
    bool (*begin)(uint64_t model, const float pos[3], float heading, ScriptHold* job);
    SpawnState (*poll)(ScriptHold* job, EntityRef* out);
    bool (*wait)();
    uint32_t (*slots_free)();
};
void ahead_reset(const PedMaker* maker);

}
