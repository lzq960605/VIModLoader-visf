#include "app_icons.h"

#include <stdio.h>
#include <string.h>
#include <xmmintrin.h>

#include "surface.h"
#include "texobj.h"
#include "ui.h"
#include "ui_pictures.h"
#include "watch.h"

#ifndef VP_APP_ICONS
#define VP_APP_ICONS 0
#endif
uint32_t vp_app_icons = VP_APP_ICONS;

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kSheetSide = 512, kSheetBytes = kSheetSide * kSheetSide, kBlock = 16, kIconBlocks = kAppIconSide / 4;
constexpr uint64_t kNameTag = 0x7670'6963'6f6e'0000ull;
constexpr int kNotes = 64;
static_assert(kAppIconMost == kIconCells && kAppIconSide == kIconSide && kAppIconMost <= kPictures, "una casilla por icono");

using StoreFn = uint64_t (*)(uint64_t ctx, uint64_t name, uint64_t provider, uint32_t option, __m128 size, __m128 crop);
using TxdFn = uint64_t (*)(uint64_t ctx, uint64_t dict, uint32_t texture, uint64_t provider, uint32_t option, __m128 size, __m128 crop);

struct Note { uint64_t name, result; uint32_t option; float size[2], crop[4]; uint32_t done; };
PictureGame g_game;
SpriteTex g_tex;
void (*g_log)(const char*);
void* (*g_take)(size_t);
void (*g_give)(void*);
uint8_t *g_sheet, *g_kept, *g_pixels;
int g_count;
bool g_changed, g_shown;
bool g_usable;
uint32_t g_frame;
Note g_notes[kNotes];
uint32_t g_noted, g_told;
AppIconStats g_stats;

bool ours(uint64_t name) { return name - kNameTag < static_cast<uint64_t>(kAppIconMost); }

void note(uint64_t name, uint64_t result, uint32_t option, __m128 size, __m128 crop) {
    const uint32_t have = __atomic_load_n(&g_noted, __ATOMIC_ACQUIRE);
    for (uint32_t i = 0; i < have && i < kNotes; i++)
        if (__atomic_load_n(&g_notes[i].name, __ATOMIC_RELAXED) == name) return;
    const uint32_t at = have < kNotes ? __atomic_fetch_add(&g_noted, 1, __ATOMIC_ACQ_REL) : kNotes;
    if (at >= kNotes) return;
    Note& n = g_notes[at];
    float s[4];
    _mm_storeu_ps(s, size), _mm_storeu_ps(n.crop, crop);
    n.size[0] = s[0], n.size[1] = s[1], n.option = option, n.result = result;
    __atomic_store_n(&n.name, name, __ATOMIC_RELAXED);
    __atomic_store_n(&n.done, 1u, __ATOMIC_RELEASE);
}

uint64_t on_store(uint64_t ctx, uint64_t name, uint64_t provider, uint32_t option, __m128 size, __m128 crop) {
    const StoreFn original = reinterpret_cast<StoreFn>(watch_original(g_game.store));
    if (!ours(name)) {
        const uint64_t image = original(ctx, name, provider, option, size, crop);
        note(name, image, option, size, crop);
        return image;
    }
    __atomic_fetch_add(&g_stats.asked, 1, __ATOMIC_RELAXED);
    uint64_t image = 0;
    Picture p;
    if (__atomic_load_n(&vp_app_icons, __ATOMIC_ACQUIRE) == 1 && __atomic_load_n(&g_usable, __ATOMIC_ACQUIRE) && picture_find(name, &p)) {
        const __m128 part = _mm_setr_ps(p.crop.x, p.crop.y, p.crop.w, p.crop.h);
        image = reinterpret_cast<TxdFn>(g_game.txd)(ctx, p.tex.dict, p.tex.tex, provider, option, size, part);
    }
    __atomic_fetch_add(image ? &g_stats.given : &g_stats.grey, 1, __ATOMIC_RELAXED);
    if (!image) image = original(ctx, kGreyIcon, provider, option, size, crop);
    note(name, image, option, size, crop);
    return image;
}

void tell() {
    const uint32_t have = __atomic_load_n(&g_noted, __ATOMIC_ACQUIRE);
    for (; g_log && g_told < have && g_told < kNotes && __atomic_load_n(&g_notes[g_told].done, __ATOMIC_ACQUIRE); g_told++) {
        const Note& n = g_notes[g_told];
        char line[200];
        snprintf(line, sizeof line, "iconos: pide %u:%u%s, opcion %u, tamano %dx%d, recorte %d,%d %dx%d%s", static_cast<uint32_t>(n.name >> 32),
                 static_cast<uint32_t>(n.name), ours(n.name) ? " (nuestro)" : n.name == kGreyIcon ? " (el gris)" : "", n.option, static_cast<int>(n.size[0]),
                 static_cast<int>(n.size[1]), static_cast<int>(n.crop[0]), static_cast<int>(n.crop[1]), static_cast<int>(n.crop[2]),
                 static_cast<int>(n.crop[3]), n.result ? "" : ": sin imagen");
        g_log(line);
    }
}

uint8_t* find_pixels() {
    const TexLookup lookup = ui_texture_lookup();
    const uint64_t obj = lookup && sprite_tex_set(g_tex) ? lookup(g_tex.dict, g_tex.tex) : 0;
    return obj ? reinterpret_cast<uint8_t*>(bc7_pixels(obj, kSheetSide)) : nullptr;
}

void give_back() {
    if (g_pixels && find_pixels() == g_pixels && !memcmp(g_pixels, g_sheet, kBlock)) memcpy(g_pixels, g_kept, kSheetBytes), tex_publish(g_pixels, kSheetBytes);
    g_pixels = nullptr;
    g_shown = false;
    surface_without(g_tex, false);
}

void write() {
    if (!g_usable) return g_shown ? give_back() : void();
    surface_without(g_tex, true);
    uint8_t* const now = find_pixels();
    const bool kept = now == g_pixels && !memcmp(now, g_sheet, kBlock);
    if (kept && !g_changed) return;
    if (!kept) memcpy(g_kept, now, kSheetBytes);
    memcpy(now, g_sheet, kSheetBytes);
    tex_publish(now, kSheetBytes);
    g_pixels = now;
    g_changed = false;
    g_shown = true;
    g_stats.writes++;
}

}

void app_icons_install(const PictureGame& game, SpriteTex sheet, void (*log)(const char*)) { g_game = game, g_tex = sheet, g_log = log; }
void app_icons_memory(void* (*take)(size_t), void (*give)(void*)) { g_take = take, g_give = give; }

uint64_t app_icon_add(const uint8_t blocks[kAppIconBytes]) {
    if (!g_game.store || !g_game.txd || !g_take || g_count == kAppIconMost) return 0;
    if (!g_sheet) {
        uint8_t* const both = static_cast<uint8_t*>(g_take(2 * kSheetBytes));
        if (!both) return 0;
        memset(both, 0, kSheetBytes);
        g_kept = both + kSheetBytes;
        __atomic_store_n(&g_sheet, both, __ATOMIC_RELEASE);
    }
    const PictureCrop at = picture_cell(g_count);
    for (uint32_t y = 0; y < kIconBlocks; y++)
        for (uint32_t x = 0; x < kIconBlocks; x++)
            memcpy(g_sheet + block16_offset(at.x / 4u + x, at.y / 4u + y, kSheetSide), blocks + (y * kIconBlocks + x) * kBlock, kBlock);
    const uint64_t name = kNameTag + static_cast<uint64_t>(g_count);
    if (!picture_set(name, {g_tex, at})) return 0;
    g_count++;
    __atomic_store_n(&g_changed, true, __ATOMIC_RELEASE);
    return name;
}

bool app_icons_any() { return g_count != 0; }
bool app_icons_ready() { return g_count && watch_function(g_game.store, reinterpret_cast<uint64_t>(&on_store)) == kWatchOn; }

void app_icons_frame(bool phone_out) {
    if (!g_count) return;
    tell();
    constexpr uint32_t kLook = 32;
    if (phone_out || g_frame++ % kLook == 0) __atomic_store_n(&g_usable, find_pixels() != nullptr, __ATOMIC_RELEASE);
    if (phone_out && vp_app_icons == 1) write();
    else if (g_shown) give_back();
}

AppIconStats app_icons_stats() { return g_stats; }

void app_icons_reset() {
    if (g_sheet && g_give) g_give(g_sheet);
    g_sheet = g_kept = g_pixels = nullptr;
    g_game = PictureGame{};
    g_count = 0;
    g_changed = g_shown = g_usable = false;
    g_frame = 0;
    memset(g_notes, 0, sizeof g_notes);
    g_noted = g_told = 0;
    g_stats = AppIconStats{};
    vp_app_icons = 0;
    pictures_clear();
}

}
}
