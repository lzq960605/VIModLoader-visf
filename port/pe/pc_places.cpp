#include "pc_places.h"

#include <string.h>

#include "../../host/core/places.h"
#include "../win32/pcimage.h"

extern "C" {
void nativeInit(uint64_t id);
void nativePush64(uint64_t v);
uint64_t* nativeCall();
}

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint64_t kSetFlag = 0x37A6A63FE57FA549ull;
struct PoolPc { uint64_t items; uint32_t size, capacity; uint64_t other[3], states; uint32_t mask, tail; };
constexpr uint32_t kPoolAt = kPcInteriors + 0x10;
static_assert(kPcInteriorsSize == 0x10 + sizeof(PoolPc), "cabecera del almacen");

uint64_t g_image;
uint8_t g_flag;

template <class T> void put(uint32_t rva, const T& v) { memcpy(reinterpret_cast<void*>(g_image + rva), &v, sizeof v); }
uint8_t shown_flag() { return *reinterpret_cast<const volatile uint8_t*>(g_image + kPcMissionFlag); }

void sync_flag() {
    uint8_t now;
    if (!places_mission(&now)) return;
    const uint8_t wanted = shown_flag();
    if (wanted != g_flag) {
        nativeInit(kSetFlag);
        nativePush64(wanted != 0);
        nativeCall();
        places_mission(&now);
    }
    put(kPcMissionFlag, now);
    g_flag = now;
}

void show_properties() {
    PlaceRows now = {};
    places_properties(&now);
    put(kPcProperties, now.rows), put(kPcProperties + 8, now.count), put(kPcProperties + 10, now.room);
}

void show_interiors() {
    PlacePool now;
    const bool there = places_interiors(&now);
    if (there) put(kPoolAt, PoolPc{now.items, now.size, now.capacity, {}, now.states, now.mask, 0});
    put(kPcInteriors, there ? g_image + kPoolAt : uint64_t{0});
}

void show_actions() {
    uint32_t count;
    const uint32_t* const list = places_actions(&count);
    if (!list || count * sizeof *list != kPcActionsSize) return logf("[pe] sin la lista de acciones del mando");
    memcpy(reinterpret_cast<void*>(g_image + kPcActions), list, kPcActionsSize);
    pc_known(kPcActions, kPcActionsSize);
}

}

void pc_places_install(uint64_t image) {
    g_image = image;
    g_flag = 0;
    places_mission(&g_flag);
    put(kPcMissionFlag, g_flag);
    show_actions();
    pc_places_frame();
    pc_known(kPcMissionFlag, 1), pc_known(kPcProperties, 12), pc_known(kPcInteriors, kPcInteriorsSize);
}
void pc_places_frame() {
    if (g_image) sync_flag(), show_properties(), show_interiors();
}

}
}
