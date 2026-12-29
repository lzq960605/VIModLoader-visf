#pragma once
#include <stdint.h>

namespace vp {

struct TuningGame {
    uint64_t relationship;
    uint64_t weapon_of;
    uint8_t sheet, spread, bloom, recovery, shot;
    uint64_t story_flag;
};
void tuning_install(const TuningGame& game);

uint64_t tuning_relationship();
uint64_t tuning_weapon(uint32_t weapon);
uint8_t tuning_story();
const TuningGame& tuning_game();

}
