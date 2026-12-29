#pragma once
#include <stdint.h>

namespace vp {

struct PlacesGame {
    uint64_t mission_flag;
    uint64_t properties;
    uint64_t interiors;
    uint64_t actions;
    uint32_t action_count;
};
void places_install(const PlacesGame& game);

bool places_mission(uint8_t* out);

struct PlaceRows { uint64_t rows; uint16_t count, room; };
constexpr uint32_t kPropertyRow = 0x40;
bool places_properties(PlaceRows* out);

struct PlacePool { uint64_t items; uint32_t size, capacity; uint64_t states; uint32_t mask; };
bool places_interiors(PlacePool* out);

const uint32_t* places_actions(uint32_t* count);

}
