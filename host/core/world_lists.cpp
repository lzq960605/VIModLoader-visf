#include "world_lists.h"

#include <string.h>

namespace vp {
namespace {

constexpr uint32_t kSizeAt = 8, kRoomAt = 0xC, kSpotsAt = 0x20, kUsedAt = 0x28;
constexpr uint32_t kLeastSize = 0x40, kMostSize = 0x4000, kMostRoom = 65536;
constexpr uint32_t kTypeAt = 0x30;
constexpr uint8_t kTypes[kKinds] = {3, 0, 4};

constexpr uint32_t kAirRow = 24, kAirNameAt = 4, kAirRows = 4096;
struct AirRow { int32_t place; float first, second; };
struct AirChange {
    int32_t kind, count;
    const AirRow* rows;
    uint8_t none[0x38];
    uint32_t flags, more;
    int32_t priority, curve;
    float strength, last;
};
static_assert(sizeof(AirChange) == 0x60 && __builtin_offsetof(AirChange, flags) == 0x48 && __builtin_offsetof(AirChange, strength) == 0x58, "un cambio");
constexpr uint32_t kAirFlags = 4;
constexpr int32_t kAirPriority = 13100;

ListGame g_game;
struct AirSet { uint32_t name; int32_t place; float value; };
AirSet g_air[kAirMost];
int g_air_count;
AirRow g_rows[kAirMost];
AirChange g_change;

template <class T> T at(uint64_t p) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(p), sizeof v);
    return v;
}
bool pointer(uint64_t p) { return p > 0xffff && !(p >> 47); }

struct List { uint64_t first, spots; uint32_t size, room, used; };
bool list_of(Kind kind, List* out) {
    const uint64_t where = g_game.pools[static_cast<int>(kind)], it = where ? at<uint64_t>(where) : 0;
    if (!pointer(it)) return false;
    *out = {at<uint64_t>(it), at<uint64_t>(it + kSpotsAt), at<uint32_t>(it + kSizeAt), at<uint32_t>(it + kRoomAt), at<uint32_t>(it + kUsedAt)};
    return pointer(out->first) && pointer(out->spots) && out->size >= kLeastSize && out->size <= kMostSize && out->room && out->room <= kMostRoom && out->used;
}
bool taken(const List& l, uint32_t i) { return (at<uint32_t>(l.spots + i * 4ull) & l.used) == l.used; }

int air_place(uint32_t name) {
    const uint64_t rows = g_game.air_names && g_game.air ? at<uint64_t>(g_game.air_names) : 0;
    if (!pointer(rows) || !name) return -1;
    for (uint32_t i = 0; i < kAirRows && at<uint32_t>(rows + i * kAirRow) == i; i++)
        if (at<uint32_t>(rows + i * kAirRow + kAirNameAt) == name) return static_cast<int>(i);
    return -1;
}

}

void lists_install(const ListGame& game) { g_game = game, g_air_count = 0; }

bool list_size(Kind kind, int* used, int* room) {
    List l;
    if (!list_of(kind, &l)) return false;
    int n = 0;
    for (uint32_t i = 0; i < l.room; i++) n += taken(l, i);
    *used = n, *room = static_cast<int>(l.room);
    return true;
}

int list_all(Kind kind, WorldRef* out, int room) {
    List l;
    if (!g_game.name_of || !list_of(kind, &l)) return -1;
    const uint8_t type = kTypes[static_cast<int>(kind)];
    int n = 0;
    for (uint32_t i = 0; i < l.room; i++) {
        if (!taken(l, i)) continue;
        const uint64_t it = l.first + static_cast<uint64_t>(i) * l.size;
        if (type && at<uint8_t>(it + kTypeAt) != type) continue;
        alignas(16) WorldRef who = {};
        reinterpret_cast<void (*)(uint64_t, WorldRef*, uint32_t)>(g_game.name_of)(it, &who, 0);
        if (!who.a || !who.b || who.a == ~0ull || who.b == ~0ull) continue;
        if (n < room) out[n] = who;
        n++;
    }
    return n;
}

const char* game_label(uint32_t label) {
    return label && g_game.label_text ? reinterpret_cast<const char* (*)(uint32_t, uint32_t)>(g_game.label_text)(label, 0) : nullptr;
}

bool air_known(uint32_t name) { return air_place(name) >= 0; }
bool air_get(uint32_t name, float* value) {
    const int place = air_place(name);
    if (place < 0) return false;
    *value = at<float>(g_game.air + static_cast<uint32_t>(place) * 4);
    return true;
}
bool air_set(uint32_t name, float value) {
    const int place = g_game.air_push ? air_place(name) : -1;
    if (place < 0) return false;
    for (int i = 0; i < g_air_count; i++)
        if (g_air[i].name == name) return g_air[i].value = value, true;
    if (g_air_count == kAirMost) return false;
    g_air[g_air_count++] = {name, place, value};
    return true;
}
void air_clear(uint32_t name) {
    int kept = 0;
    for (int i = 0; name && i < g_air_count; i++)
        if (g_air[i].name != name) g_air[kept++] = g_air[i];
    g_air_count = kept;
}
void air_frame() {
    if (!g_air_count) return;
    for (int i = 0; i < g_air_count; i++) g_rows[i] = {g_air[i].place, g_air[i].value, g_air[i].value};
    g_change = {1, g_air_count, g_rows, {}, kAirFlags, 0, kAirPriority, -1, 1.f, 0.f};
    reinterpret_cast<void (*)(const AirChange*, float, int32_t)>(g_game.air_push)(&g_change, 1.f, -1);
}

}
