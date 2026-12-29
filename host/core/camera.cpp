#include "camera.h"

#include <string.h>

namespace vp {
namespace {

CameraGame g_game;

constexpr uint32_t kGroup = 0x110, kPlaces = 16, kCells = 0x10, kCell = 0x10, kPointer = 8;
constexpr uint8_t kFree = 0x80;
constexpr uint32_t kMostGroups = 1u << 16, kMostSteps = 64;
constexpr uint32_t kBefore = 0x9C;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47) && p % 8 == 0; }

}

void camera_install(const CameraGame& game) { g_game = game; }
bool camera_known() { return g_game.components && g_game.functions && g_game.active && g_game.active < kCameraSize; }

uint64_t camera_component(bool (*readable)(uint64_t, uint64_t)) {
    if (!camera_known() || !readable(g_game.components, 2 * sizeof(uint64_t))) return 0;
    const uint32_t groups = at<uint32_t>(g_game.components);
    const uint64_t table = at<uint64_t>(g_game.components + 8);
    if (!groups || groups & (groups - 1) || groups > kMostGroups || !pointer(table)) return 0;
    const uint8_t mark = g_game.key & 0x7f;
    for (uint32_t step = 0; step < groups && step < kMostSteps; step++) {
        const uint64_t group = table + uint64_t{((g_game.key >> 7) + step) & (groups - 1)} * kGroup;
        if (!readable(group, kGroup)) return 0;
        bool last = false;
        for (uint32_t i = 0; i < kPlaces; i++) {
            const uint8_t now = at<uint8_t>(group + i);
            last |= now == kFree;
            const uint64_t cell = group + kCells + i * kCell;
            if (now != mark || at<uint32_t>(cell) != g_game.key) continue;
            const uint64_t found = at<uint64_t>(cell + kPointer);
            return pointer(found) && readable(found, kCameraSize) && at<uint64_t>(found) == g_game.functions ? found : 0;
        }
        if (last) return 0;
    }
    return 0;
}

bool camera_ask(uint64_t component, uint32_t field, int32_t was, int32_t view) {
    if (field != kCameraOnce && field != kCameraRequest) return false;
    if (view != kViewNone && view != kViewThird && view != kViewFirst) return false;
    if (!__atomic_compare_exchange_n(reinterpret_cast<int32_t*>(component + field), &was, view, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return false;
    const auto active = [&](uint8_t on) { __atomic_store_n(reinterpret_cast<uint8_t*>(component + g_game.active), on, __ATOMIC_SEQ_CST); };
    if (field == kCameraRequest && view == kViewNone) {
        int32_t first = kViewFirst;
        __atomic_compare_exchange_n(reinterpret_cast<int32_t*>(component + kBefore), &first, kViewThird, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        active(0);
    }
    if (field == kCameraOnce && view != kViewNone) active(1);
    return true;
}

}
