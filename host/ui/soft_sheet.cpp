#include "soft_sheet.h"

#include <string.h>

#include "font.h"
#include "outside.h"
#include "surface.h"
#include "texobj.h"
#include "ui.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kSide = 512, kBytes = kSide * kSide, kOwnSide = 1024;
constexpr uint8_t kMark[16] = {'v', 'p', 's', 'o', 'f', 't'};
struct Kept { uint8_t was[kBytes]; };
Outside<Kept> g_kept;
SpriteTex g_tex;
uint8_t* g_pixels;
uint32_t g_side = kSide;

uint8_t* find(uint32_t* side) {
    const TexLookup lookup = ui_texture_lookup();
    const uint64_t obj = lookup && sprite_tex_set(g_tex) ? lookup(g_tex.dict, g_tex.tex) : 0;
    *side = obj && tex_field<uint16_t>(obj, kTexWidth) == kOwnSide ? kOwnSide : kSide;
    return obj ? reinterpret_cast<uint8_t*>(bc7_pixels(obj, *side)) : nullptr;
}
uint8_t* mark(uint8_t* pixels) { return pixels + block16_offset(g_side / 4 - 1, g_side / 4 - 1, g_side); }

}

void soft_sheet_install(SpriteTex tex) { g_tex = tex; }
SpriteTex soft_sheet_texture() { return g_tex; }
uint32_t soft_sheet_side() { return g_side; }

uint8_t* soft_sheet_take(bool* lost) {
    *lost = false;
    uint32_t side = kSide;
    uint8_t* now = find(&side);
    if (now && now == g_pixels && side == g_side && !memcmp(mark(now), kMark, sizeof kMark)) return now;
    *lost = g_pixels != nullptr;
    g_pixels = nullptr;
    if (!now) return nullptr;
    g_side = side;
    if (side == kSide) surface_without(g_tex, true), memcpy(g_kept->was, now, kBytes);
    memcpy(mark(now), kMark, sizeof kMark);
    tex_publish(mark(now), sizeof kMark);
    return g_pixels = now;
}

void soft_sheet_let_go() {
    uint32_t side = kSide;
    if (g_pixels && g_side == kSide && find(&side) == g_pixels && side == kSide && !memcmp(mark(g_pixels), kMark, sizeof kMark)) memcpy(g_pixels, g_kept->was, kBytes), tex_publish(g_pixels, kBytes);
    g_pixels = nullptr;
    surface_without(g_tex, false);
}

void soft_sheet_reset() { g_pixels = nullptr, g_tex = {0, 0}, g_side = kSide; }

}
}
