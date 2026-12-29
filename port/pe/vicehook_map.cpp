#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

constexpr uint64_t kAdd = 0x09692FFDAAB262ACull, kMove = 0x1DC2B631B0098B0Aull, kRemove = 0xB8555AB50D3C3625ull, kWhere = 0x6C660BB25792A0F9ull,
                   kLabel = 0xDDBB343E2839E45Eull, kSprite = 0xF812ADA38B08B2CDull, kColourOn = 0x40E921D099D2C9B5ull, kColourOff = 0xC2873E904FA62842ull,
                   kScale = 0x84D05DA82C78BBE9ull;
constexpr uint32_t kWaypoint = 0x85C4987B;
struct Marker { int id; WorldRef on; uint32_t colour; };
constexpr int kMost = 256;
Marker g_markers[kMost];
int g_count;

int find(int id) {
    for (int i = 0; id && tick_thread() && i < g_count; i++)
        if (g_markers[i].id == id) return i;
    return -1;
}
bool move_to(int id, const Vec3& to) {
    uint64_t cells[3] = {static_cast<uint32_t>(id), 0, 0};
    memcpy(&cells[1], &to, sizeof to);
    return native_run(kMove, cells, 3)[0] & 0xff;
}
bool place_of(const WorldRef& who, Vec3* out) {
    if (!entity_there(who)) return false;
    memcpy(out, ask(kWhere, who.a, who.b, 0), sizeof *out);
    return true;
}
int add(const Vec3& at, uint32_t style, const WorldRef& on) {
    if (g_count == kMost) return 0;
    uint64_t cells[3] = {style ? style : kWaypoint, 0, 0};
    memcpy(&cells[1], &at, sizeof at);
    const int id = static_cast<int>(native_run(kAdd, cells, 3)[0]);
    if (id) g_markers[g_count++] = {id, on, 0};
    return id;
}

int marker_add(Vec3 at, uint32_t style) { return tick_thread() ? add(at, style, {}) : 0; }
int marker_on(WorldRef who, uint32_t style) {
    Vec3 at;
    return tick_thread() && place_of(who, &at) ? add(at, style, who) : 0;
}
int marker_move(int id, Vec3 to) {
    const int i = find(id);
    if (i < 0) return 0;
    g_markers[i].on = {};
    return move_to(id, to);
}
int marker_name(int id, uint32_t label) { return label && find(id) >= 0 ? ask(kLabel, id, label), 1 : 0; }
int marker_sprite(int id, uint32_t sprite) { return sprite && find(id) >= 0 ? ask(kSprite, id, sprite, 1), 1 : 0; }
int marker_scale(int id, float scale) { return scale > 0.f && scale <= 10.f && find(id) >= 0 ? ask(kScale, id, scale), 1 : 0; }
int marker_colour(int id, uint32_t colour) {
    const int i = find(id);
    if (i < 0) return 0;
    if (g_markers[i].colour) ask(kColourOff, id, g_markers[i].colour), g_markers[i].colour = 0;
    if (!colour) return 1;
    if (!(ask(kColourOn, id, colour)[0] & 0xff)) return 0;
    g_markers[i].colour = colour;
    return 1;
}
int marker_remove(int id) {
    const int i = find(id);
    if (i < 0) return 0;
    uint64_t cell = static_cast<uint32_t>(id);
    ask(kRemove, &cell);
    if (static_cast<uint32_t>(cell)) return 0;
    g_markers[i] = g_markers[--g_count];
    return 1;
}
void follow() {
    for (int i = 0; i < g_count; i++) {
        Marker& m = g_markers[i];
        Vec3 at;
        if (!(m.on.a || m.on.b)) continue;
        if (place_of(m.on, &at)) move_to(m.id, at);
        else m.on = {};
    }
}

int marker_info(int, void*) { return 0; }
uint32_t sprite_add(const char*, const char*) { return 0; }
int sprite_swap(uint32_t, const char*, const char*) { return 0; }
void sprite_restore(uint32_t) {}
int picture_swap(uint64_t, const char*, const char*) { return 0; }
void picture_restore(uint64_t) {}
int picture_load(const char*) { return -1; }

const Row kRows[] = {
    VP_ROW_AS("mapMarkerAdd", marker_add), VP_ROW_AS("mapMarkerAddForEntity", marker_on), VP_ROW_AS("mapMarkerMove", marker_move),
    VP_ROW_AS("mapMarkerRemove", marker_remove), VP_ROW_AS("mapMarkerName", marker_name), VP_ROW_AS("mapMarkerSprite", marker_sprite),
    VP_ROW_AS("mapMarkerColour", marker_colour), VP_ROW_AS("mapMarkerScale", marker_scale), VP_ROW_AS("mapMarkerInfo", marker_info),
    VP_ROW_AS("mapSpriteAdd", sprite_add), VP_ROW_AS("mapSpriteSwap", sprite_swap), VP_ROW_AS("mapSpriteRestore", sprite_restore),
    VP_ROW_AS("uiPictureSwap", picture_swap), VP_ROW_AS("uiPictureRestore", picture_restore), VP_ROW_AS("pictureDictionaryLoad", picture_load),
};
bool can(const char* name) { return !strncmp(name, "mapMarker", 9) && strcmp(name, "mapMarkerInfo"); }
}

const Family kMapFamily = {table_of(kRows), &can, &follow};

}
}
