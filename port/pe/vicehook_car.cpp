// Based on ViceHook (MIT). See THIRD-PARTY.md.
#include <math.h>

#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

struct PaintColour { uint32_t part, rgb; };
#include "../../ref/vicehook/src/paintcolours.inc"
struct Shelf { const PaintColour* parts; int count; };
template <int N> constexpr Shelf shelf(const PaintColour (&p)[N]) { return {p, N}; }
constexpr Shelf kShelves[] = {shelf(kPaint1), shelf(kPaint2), shelf(kPaint3), shelf(kPaint4), shelf(kPaint5)};
constexpr int kSlots = 5;

struct Lab { float l, a, b; };
float straight(uint32_t level) {
    const float c = static_cast<float>(level) / 255.f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}
float curve(float t) { return t > 0.008856f ? powf(t, 1.f / 3.f) : 7.787f * t + 16.f / 116.f; }
Lab lab_of(uint32_t rgb) {
    const float r = straight(rgb >> 16 & 255), g = straight(rgb >> 8 & 255), b = straight(rgb & 255);
    const float x = curve((0.4124564f * r + 0.3575761f * g + 0.1804375f * b) / 0.95047f), y = curve(0.2126729f * r + 0.7151522f * g + 0.0721750f * b);
    const float z = curve((0.0193339f * r + 0.1191920f * g + 0.9503041f * b) / 1.08883f);
    return {116.f * y - 16.f, 500.f * (x - y), 200.f * (y - z)};
}
int nearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance) {
    if (slot < 1 || slot > kSlots) return 0;
    const Lab want = lab_of(rgb);
    const PaintColour* best = nullptr;
    float least = 0.f;
    for (int i = 0; i < kShelves[slot - 1].count; i++) {
        const PaintColour& p = kShelves[slot - 1].parts[i];
        const Lab has = lab_of(p.rgb);
        const float l = has.l - want.l, a = has.a - want.a, b = has.b - want.b, d = l * l + a * a + b * b;
        if (!best || d < least) best = &p, least = d;
    }
    if (part) *part = best->part;
    if (colour) *colour = best->rgb;
    if (distance) *distance = sqrtf(least);
    return 1;
}
int paint_car(WorldRef car, int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance) {
    uint32_t found;
    if (!nearest(slot, rgb, &found, colour, distance)) return 0;
    if (part) *part = found;
    return tick_thread() && world_vehicle_add(world_vehicle(car), found);
}

int siren_traffic(WorldRef car, int on) {
    constexpr uint64_t kActAsSiren = 0x313396396BBC68B5ull;
    if (!tick_thread() || world_vehicle(car) == kNobody) return 0;
    ask(kActAsSiren, car.a, car.b, on ? 1 : 0);
    return 1;
}

int part_value(uint32_t, uint32_t, float*) { return 0; }
int pedal(WorldRef, int, float, int) { return 0; }
int wheels(WorldRef, const void* out, int cap) { return cap < 0 || (cap && !out) || !tick_thread() ? -1 : 0; }
int plate_get(WorldRef, char* out, int cap) { return give_text("", out, cap), 0; }
int plate_set(WorldRef, const char*) { return 0; }
int handling_get(WorldRef, uint32_t, float*) { return 0; }
int handling_set(WorldRef, uint32_t, float) { return 0; }
void handling_reset(WorldRef) {}

const Row kRows[] = {
    VP_ROW_AS("paintNearest", nearest), VP_ROW_AS("vehiclePaintNearest", paint_car), VP_ROW_AS("vehicleSirenTraffic", siren_traffic),
    VP_ROW_AS("vehiclePartValue", part_value), VP_ROW_AS("vehiclePedal", pedal), VP_ROW_AS("vehicleWheels", wheels), VP_ROW_AS("vehiclePlateGet", plate_get),
    VP_ROW_AS("vehiclePlateSet", plate_set), VP_ROW_AS("vehicleHandlingGet", handling_get), VP_ROW_AS("vehicleHandlingSet", handling_set),
    VP_ROW_AS("vehicleHandlingReset", handling_reset),
};
bool can(const char* name) { return !strcmp(name, "paintNearest") || !strcmp(name, "vehiclePaintNearest") || !strcmp(name, "vehicleSirenTraffic"); }
}

const Family kCarFamily = {table_of(kRows), &can, nullptr};

}
}
