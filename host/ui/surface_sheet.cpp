#include "surface_sheet.h"

#include <string.h>

#include "texobj.h"
#include "ui.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kBlock = 16;
constexpr uint64_t kRestDraws = 4;
constexpr uint64_t kSpareDraws = 60;

constexpr uint32_t side_of(int t) { return static_cast<uint32_t>(surface_side(t)); }
constexpr uint32_t bytes_of(int t) { return side_of(t) * side_of(t); }
constexpr int slots_of(int t) { return surface_side(t) / kTileSide * (surface_side(t) / kTileSide); }
constexpr int first_of(int t) { return t <= kSurfaceSmall ? t * 16 : kSurfaceSmallSlots + (t - kSurfaceSmall) * 64; }
static_assert(first_of(kSurfaceTextures) == kSurfaceSlots, "una baldosa por sitio");

struct Slot { bool used; uint64_t left; };
SpriteTex g_tex[kSurfaceTextures];
uint8_t* g_pixels[kSurfaceTextures];
uint8_t* g_kept[kSurfaceTextures];
uint8_t g_probe[kSurfaceTextures][kBlock];
bool g_taken, g_large, g_no_large;
Slot g_slots[kSurfaceSlots];
uint64_t g_draw, g_large_used;
void* (*g_take)(size_t);
void (*g_give)(void*);

bool g_without[kSurfaceTextures];
bool same(SpriteTex a, SpriteTex b) { return a.dict == b.dict && a.tex == b.tex; }

uint8_t* find_pixels(int t) {
    if (g_without[t]) return nullptr;
    const TexLookup lookup = ui_texture_lookup();
    const uint64_t obj = lookup && sprite_tex_set(g_tex[t]) ? lookup(g_tex[t].dict, g_tex[t].tex) : 0;
    return obj ? reinterpret_cast<uint8_t*>(bc7_pixels(obj, side_of(t))) : nullptr;
}
void keep(int t) {
    memcpy(g_kept[t], g_pixels[t], bytes_of(t));
    memcpy(g_probe[t], g_pixels[t], kBlock);
}
bool take(int t) {
    uint8_t* const found = find_pixels(t);
    if (!found) return false;
    if (!g_kept[t] && !(g_take && (g_kept[t] = static_cast<uint8_t*>(g_take(bytes_of(t)))))) return false;
    g_pixels[t] = found;
    keep(t);
    return true;
}
void put_back(int t) {
    if (g_pixels[t] && find_pixels(t) == g_pixels[t] && !memcmp(g_pixels[t], g_probe[t], kBlock)) memcpy(g_pixels[t], g_kept[t], bytes_of(t)), tex_publish(g_pixels[t], bytes_of(t));
    g_pixels[t] = nullptr;
}
bool take_all() {
    for (int t = 0; t < kSurfaceNeeded; t++)
        if (!find_pixels(t)) return false;
    for (int t = 0; t < kSurfaceSmall; t++)
        if (!take(t) && t < kSurfaceNeeded) {
            while (t--) put_back(t);
            return false;
        }
    return g_taken = true;
}
void free_kept(int t) {
    if (g_kept[t] && g_give) g_give(g_kept[t]);
    g_kept[t] = nullptr;
}
void large_ones() {
    if (!g_large) return;
    bool have = false, used = sheet_used() > kSurfaceSmallSlots / 2;
    for (int t = kSurfaceSmall; t < kSurfaceTextures; t++) have = have || g_pixels[t];
    for (int i = kSurfaceSmallSlots; i < kSurfaceSlots; i++) used = used || g_slots[i].used;
    if (!have && !g_no_large) {
        for (int t = kSurfaceSmall; t < kSurfaceTextures; t++) have = take(t) || have;
        g_no_large = !have;
        used = true;
    }
    if (used) g_large_used = g_draw;
    if (g_draw - g_large_used < kSpareDraws) return;
    for (int t = kSurfaceSmall; t < kSurfaceTextures; t++) put_back(t), free_kept(t);
    g_large = g_no_large = false;
}
int texture_of(int slot) { return slot < kSurfaceSmallSlots ? slot / 16 : kSurfaceSmall + (slot - kSurfaceSmallSlots) / 64; }

}

void sheet_install(const SpriteTex tex[kSurfaceTextures]) { memcpy(g_tex, tex, sizeof g_tex); }
void sheet_memory(void* (*take)(size_t), void (*give)(void*)) { g_take = take, g_give = give; }

bool sheet_ready(uint32_t* lost) {
    *lost = 0;
    g_draw++;
    if (!g_taken && !take_all()) return false;
    large_ones();
    for (int t = 0; t < kSurfaceTextures; t++) {
        if (!g_pixels[t]) continue;
        uint8_t* const now = find_pixels(t);
        if (!now) return false;
        if (now == g_pixels[t] && !memcmp(now, g_probe[t], kBlock)) continue;
        g_pixels[t] = now;
        keep(t);
        *lost |= 1u << t;
    }
    return true;
}

static bool usable(const Slot& s, bool rested) {
    return !s.used && g_pixels[texture_of(static_cast<int>(&s - g_slots))] && (!rested || !s.left || g_draw - s.left >= kRestDraws);
}
int sheet_slots() {
    int n = 0;
    for (int t = 0; t < (g_large && !g_no_large ? kSurfaceTextures : kSurfaceSmall); t++) n += find_pixels(t) ? slots_of(t) : 0;
    return n;
}
void sheet_large() {
    if (!g_large) g_large = true, g_large_used = g_draw;
}
int sheet_free(bool rested) {
    int n = 0;
    for (const Slot& s : g_slots) n += usable(s, rested);
    return n;
}
int sheet_take(bool rested) {
    for (int i = 0; i < kSurfaceSlots; i++)
        if (usable(g_slots[i], rested)) return g_slots[i].used = true, i;
    return -1;
}
void sheet_give(int slot) {
    if (slot >= 0) g_slots[slot] = {false, g_draw};
}
int sheet_used() {
    int n = 0;
    for (const Slot& s : g_slots) n += s.used;
    return n;
}

void sheet_corner(int slot, int* x, int* y) {
    const int t = texture_of(slot), in = slot - first_of(t), across = surface_side(t) / kTileSide;
    *x = in % across * kTileSide, *y = in / across * kTileSide;
}
int sheet_side(int slot) { return surface_side(texture_of(slot)); }
int sheet_number(int slot) { return texture_of(slot); }
SpriteTex sheet_texture(int slot) { return g_tex[texture_of(slot)]; }

void sheet_write(int slot, const uint8_t bits[kTileBytes]) {
    int x, y;
    sheet_corner(slot, &x, &y);
    const int t = texture_of(slot);
    for (int by = 0; by < kTileBlocks; by++)
        for (int bx = 0; bx < kTileBlocks; bx++)
            memcpy(g_pixels[t] + block16_offset(static_cast<uint32_t>(x / 4 + bx), static_cast<uint32_t>(y / 4 + by), side_of(t)),
                   bits + static_cast<uint32_t>(by * kTileBlocks + bx) * kBlock, kBlock);
    for (int by = 0; by < kTileBlocks; by += 4)
        for (int bx = 0; bx < kTileBlocks; bx++) tex_line(g_pixels[t] + block16_offset(static_cast<uint32_t>(x / 4 + bx), static_cast<uint32_t>(y / 4 + by), side_of(t)));
    tex_fence();
    if (slot == first_of(t)) memcpy(g_probe[t], g_pixels[t], kBlock);
}

void sheet_let_go() {
    for (int t = 0; t < kSurfaceTextures; t++) put_back(t);
    for (int t = kSurfaceSmall; t < kSurfaceTextures; t++) free_kept(t);
    g_taken = g_no_large = false;
    memset(g_slots, 0, sizeof g_slots);
}

void sheet_without(SpriteTex tex, bool gone) {
    for (int t = 0; t < kSurfaceTextures; t++) if (same(g_tex[t], tex)) g_without[t] = gone;
}
bool sheet_is_without(SpriteTex tex) {
    for (int t = 0; t < kSurfaceTextures; t++) if (same(g_tex[t], tex)) return g_without[t];
    return false;
}

void sheet_reset() {
    memset(g_without, 0, sizeof g_without);
    for (int t = 0; t < kSurfaceTextures; t++) free_kept(t), g_pixels[t] = nullptr;
    g_taken = g_large = g_no_large = false, g_draw = g_large_used = 0;
    memset(g_slots, 0, sizeof g_slots);
}

}
}
