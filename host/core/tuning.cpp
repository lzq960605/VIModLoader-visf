#include "tuning.h"

#include <string.h>

namespace vp {
namespace {

constexpr uint32_t kHigh = 0x188, kLow = 0x18C, kBlocked = 0x191;
constexpr uint32_t kAbout = 0x28;
constexpr int32_t kMostPoints = 100;
constexpr float kMost = 10000.f;
TuningGame g_game;

template <class T> T at(uint64_t p) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(p), sizeof v);
    return v;
}
bool pointer(uint64_t p) { return p > 0xffff && !(p & 7); }

}

void tuning_install(const TuningGame& game) { g_game = game; }
const TuningGame& tuning_game() { return g_game; }
uint8_t tuning_story() { return g_game.story_flag && at<uint8_t>(g_game.story_flag); }

uint64_t tuning_relationship() {
    const uint64_t it = g_game.relationship ? at<uint64_t>(g_game.relationship) : 0;
    if (!pointer(it)) return 0;
    const int32_t high = at<int32_t>(it + kHigh), low = at<int32_t>(it + kLow);
    return low >= 0 && low <= high && high <= kMostPoints && at<uint8_t>(it + kBlocked) <= 1 ? it : 0;
}

uint64_t tuning_weapon(uint32_t weapon) {
    if (!g_game.weapon_of || !weapon) return 0;
    const uint64_t it = reinterpret_cast<uint64_t (*)(uint32_t)>(g_game.weapon_of)(weapon);
    const uint64_t about = pointer(it) ? at<uint64_t>(it + kAbout) : 0;
    const uint64_t sheet = pointer(about) ? at<uint64_t>(about + g_game.sheet) : 0;
    if (!pointer(sheet)) return 0;
    const uint8_t fields[] = {g_game.spread, g_game.bloom, g_game.recovery, g_game.shot};
    for (const uint8_t f : fields) {
        const float v = at<float>(sheet + f);
        if (!(v >= 0.f && v <= kMost)) return 0;
    }
    return sheet;
}

}
