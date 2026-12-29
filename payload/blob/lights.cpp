#include "lights.h"

#include <string.h>

#include "tick.h"

extern "C" {
void vp_impl_nativeInit(uint64_t id);
void vp_impl_nativePush64(uint64_t v);
uint64_t* vp_impl_nativeCall(void);
}

extern "C" {
float vp_light_per_point = 15.f;
float vp_light_range = 14.f;
}

namespace vp {
namespace {

constexpr uint64_t kSetIntensity = 0x53A80D1BF83F0785, kSetColour = 0x9DD690B6913D5986, kDrawLight = 0xF206D80B2D261FB3;
constexpr uint64_t kExists = 0xD1F0E9882BD42914, kCoords = 0x6C660BB25792A0F9, kModel = 0x6DEF2C9A2589560C;
constexpr uint64_t kDimensions = 0x2FAB58182347222A;

constexpr int kMax = 32;
constexpr uint32_t kCheckMs = 1000;
constexpr uint8_t kWarm[3] = {255, 214, 170};

struct Lamp {
    uint64_t ref[2];
    float intensity;
    uint8_t rgb[3];
    bool placed;
    float at[3];
    uint32_t checked_ms;
};

Lamp g_lamps[kMax];
int g_count;
bool g_own_call;

uint64_t cell(float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    return bits;
}
float as_float(uint64_t c) {
    float f;
    memcpy(&f, &c, sizeof f);
    return f;
}

uint64_t* call(uint64_t id, const uint64_t* cells, int n) {
    vp_impl_nativeInit(id);
    for (int i = 0; i < n; i++) vp_impl_nativePush64(cells[i]);
    g_own_call = true;
    uint64_t* const r = vp_impl_nativeCall();
    g_own_call = false;
    return r;
}

Lamp* find(const uint64_t* ref) {
    for (int i = 0; i < g_count; i++)
        if (g_lamps[i].ref[0] == ref[0] && g_lamps[i].ref[1] == ref[1]) return &g_lamps[i];
    return nullptr;
}

Lamp* find_or_add(const uint64_t* ref) {
    if (Lamp* const l = find(ref)) return l;
    if (g_count == kMax) return nullptr;
    Lamp& l = g_lamps[g_count++];
    l = Lamp{{ref[0], ref[1]}, 0.f, {kWarm[0], kWarm[1], kWarm[2]}, false, {0.f, 0.f, 0.f}, 0};
    return &l;
}

float bulb_height(const Lamp& l) {
    const uint64_t* const model = call(kModel, l.ref, 2);
    alignas(16) float low[4] = {}, high[4] = {};
    const uint64_t cells[3] = {model ? model[0] : 0, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)};
    call(kDimensions, cells, 3);
    return high[2] >= -low[2] ? high[2] : low[2];
}

bool refresh(Lamp& l, uint32_t now) {
    if (l.placed && now - l.checked_ms < kCheckMs) return true;
    const uint64_t* r = call(kExists, l.ref, 2);
    if (!r || (r[0] & 0xff) == 0) return false;
    const uint64_t cells[3] = {l.ref[0], l.ref[1], 0};
    r = call(kCoords, cells, 3);
    if (!r) return false;
    float at[3];
    memcpy(at, r, sizeof at);
    if (!l.placed || memcmp(at, l.at, sizeof(float) * 2) != 0) at[2] += bulb_height(l);
    else at[2] = l.at[2];
    memcpy(l.at, at, sizeof l.at);
    l.placed = true;
    l.checked_ms = now;
    return true;
}

void draw(const Lamp& l) {
    if (l.intensity <= 0.f) return;
    uint64_t cells[7] = {0, 0, l.rgb[0], l.rgb[1], l.rgb[2], cell(vp_light_range), cell(l.intensity * vp_light_per_point)};
    memcpy(cells, l.at, sizeof l.at);
    call(kDrawLight, cells, 7);
}

}

void lights_args(uint64_t id, uint64_t* args, size_t argc) {
    if (g_own_call) return;
    if (id == kSetIntensity && argc >= 3) {
        Lamp* const l = find_or_add(args);
        if (!l) return;
        l->intensity = as_float(args[2]);
        args[2] = cell(0.f);
    } else if (id == kSetColour && argc >= 5) {
        if (Lamp* const l = find_or_add(args))
            for (int i = 0; i < 3; i++) l->rgb[i] = static_cast<uint8_t>(args[2 + i]);
    }
}

void lights_frame() {
    if (g_count == 0) return;
    const uint32_t now = tick_ms();
    for (int i = 0; i < g_count;) {
        if (refresh(g_lamps[i], now)) draw(g_lamps[i++]);
        else g_lamps[i] = g_lamps[--g_count];
    }
}

}
