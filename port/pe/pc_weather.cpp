#include "pc_weather.h"

#include <string.h>

#include "../../host/core/tuning.h"
#include "../../host/core/watch.h"
#include "../../host/core/world.h"
#include "../win32/pcimage.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint64_t kSetWeather = 141481469685575909ull;
constexpr uint32_t kChanging = 0x70, kStays = 0x85;
constexpr uint8_t kFixed[3] = {0x41, 0x88, 0xD8};
constexpr uint32_t kUnreadable = 3;
uint64_t g_image;
bool g_on, g_told;

template <class T> void put(uint32_t rva, T v) { memcpy(reinterpret_cast<void*>(g_image + rva), &v, sizeof v); }

void on_set_weather(NativeCtx* ctx, uint64_t) {
    uint8_t* const now = world_weather();
    if (!g_on || !now || ctx->argc < 5 || static_cast<uint32_t>(ctx->args[2])) return;
    int32_t changing;
    memcpy(&changing, now + kChanging, sizeof changing);
    if (static_cast<uint32_t>(ctx->args[3]) && static_cast<uint32_t>(ctx->args[4]) && changing != -1) now[kStays] = 0;
}

}

void pc_weather_install(uint64_t image) {
    g_image = image, g_on = g_told = false;
    put(kPcConditions, kUnreadable), put(kPcConditions + 8, uint64_t{0});
    put(kPcAtmosphere, uint64_t{0});
    pc_known(kPcStoryFlag, 1), pc_known(kPcConditions, 16), pc_known(kPcAtmosphere, 8);
    pc_weather_frame();
}
bool pc_weather_opens(uint64_t at, uint64_t size) { return g_image && at == g_image + kPcTimedCall && size == sizeof kFixed; }
void pc_weather_frame() {
    if (!g_image) return;
    put(kPcStoryFlag, tuning_story());
    g_on = !memcmp(reinterpret_cast<const void*>(g_image + kPcTimedCall), kFixed, sizeof kFixed);
    if (!g_on || g_told) return;
    g_told = true;
    if (!watch_add_inner(kSetWeather, &on_set_weather)) logf("[pe] el tiempo que ponen los guiones no se puede vigilar: se seguira quedando fijo");
}

}
}
