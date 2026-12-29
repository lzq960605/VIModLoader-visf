#include "pc_tuning.h"

#include <string.h>

#include "../../host/core/tuning.h"
#include "../win32/pcimage.h"
#include "abi.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kAbout = 0x28, kSheet = 0x68;
constexpr uint32_t kSpread = 0x24, kBloom = 0x50, kRecovery = 0x58, kShot = 0x5C;
constexpr int kWeapons = 64;
struct Weapon {
    uint32_t name;
    alignas(16) uint8_t it[0x80], about[0x80];
};
Weapon g_weapons[kWeapons];
int g_next;
uint64_t g_image;

int shift() {
    const TuningGame& g = tuning_game();
    const int by = static_cast<int>(kSpread) - g.spread;
    return by >= 0 && kBloom - g.bloom == static_cast<uint32_t>(by) && kRecovery - g.recovery == static_cast<uint32_t>(by) &&
                   kShot - g.shot == static_cast<uint32_t>(by) ? by : -1;
}

uint64_t weapon_of(uint32_t name) {
    const uint64_t sheet = shift() < 0 ? 0 : tuning_weapon(name);
    if (!sheet) return 0;
    Weapon* w = nullptr;
    for (Weapon& have : g_weapons)
        if (have.name == name) w = &have;
    if (!w) w = &g_weapons[g_next++ % kWeapons];
    w->name = name;
    const uint64_t about = reinterpret_cast<uint64_t>(w->about), shown = sheet - static_cast<uint64_t>(shift());
    memcpy(w->it + kAbout, &about, sizeof about);
    memcpy(w->about + kSheet, &shown, sizeof shown);
    return reinterpret_cast<uint64_t>(w->it);
}

}

void pc_tuning_install(uint64_t image) {
    g_image = image;
    pc_known(kPcRelationship, 8);
    pc_tuning_frame();
}
void pc_tuning_frame() {
    if (!g_image) return;
    const uint64_t now = tuning_relationship();
    memcpy(reinterpret_cast<void*>(g_image + kPcRelationship), &now, sizeof now);
}
uint64_t pc_tuning_call() { return reinterpret_cast<uint64_t>(&Ms<&weapon_of>::call); }

}
}
