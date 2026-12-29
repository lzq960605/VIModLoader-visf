#include "places.h"

#include <string.h>

namespace vp {
namespace {

PlacesGame g_game;

constexpr uint32_t kStatesAt = 0x20, kMaskAt = 0x28, kSizeAt = 8, kCapacityAt = 0xC;
constexpr uint32_t kMostRows = 4096, kMostItem = 0x10000;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

}

void places_install(const PlacesGame& game) { g_game = game; }

bool places_mission(uint8_t* out) {
    if (!g_game.mission_flag) return false;
    *out = at<uint8_t>(g_game.mission_flag);
    return true;
}

bool places_properties(PlaceRows* out) {
    if (!g_game.properties) return false;
    const PlaceRows now = {at<uint64_t>(g_game.properties), at<uint16_t>(g_game.properties + 8), at<uint16_t>(g_game.properties + 10)};
    if (!pointer(now.rows) || now.count > now.room || now.room > kMostRows) return false;
    *out = now;
    return true;
}

bool places_interiors(PlacePool* out) {
    const uint64_t pool = g_game.interiors ? at<uint64_t>(g_game.interiors) : 0;
    if (!pointer(pool)) return false;
    const PlacePool now = {at<uint64_t>(pool), at<uint32_t>(pool + kSizeAt), at<uint32_t>(pool + kCapacityAt), at<uint64_t>(pool + kStatesAt), at<uint32_t>(pool + kMaskAt)};
    if (!pointer(now.items) || !pointer(now.states) || !now.size || now.size > kMostItem) return false;
    *out = now;
    return true;
}

const uint32_t* places_actions(uint32_t* count) {
    *count = g_game.actions ? g_game.action_count : 0;
    return *count ? reinterpret_cast<const uint32_t*>(g_game.actions) : nullptr;
}

}
