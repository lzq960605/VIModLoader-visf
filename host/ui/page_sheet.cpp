#include "page_sheet.h"

#include <string.h>

#include "surface.h"
#include "texobj.h"
#include "ui.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kSide = 512;
constexpr uint32_t kSheetBytes = kSide * kSide;
constexpr int kSheetBlocks = kSide / 4;
constexpr uint8_t kFormatBc7 = 98;
constexpr uint64_t kRestDraws = 2;
constexpr int kWords = kPageBlocksW / 64;

struct Pair {
    uint64_t dirty[kPageBlocksH][kWords];
    uint64_t left;
    uint8_t probe[2][kPageBlock];
    bool written;
};

SpriteTex g_tex[kPageTextures];
uint8_t* g_pixels[kPageTextures];
const uint8_t* g_blocks;
uint8_t* g_kept;
Pair g_pair[2];
int g_front;
bool g_pending;
uint64_t g_draw;
PageStats g_stats;

uint8_t* find_pixels(SpriteTex t) {
    const TexLookup lookup = ui_texture_lookup();
    const uint64_t obj = lookup && sprite_tex_set(t) ? lookup(t.dict, t.tex) : 0;
    if (obj == 0 || tex_field<uint16_t>(obj, kTexWidth) != kSide || tex_field<uint16_t>(obj, kTexHeight) != kSide ||
        tex_field<uint8_t>(obj, kTexMips) != 1 || tex_field<uint8_t>(obj, kTexFormat) != kFormatBc7)
        return nullptr;
    return reinterpret_cast<uint8_t*>(tex_field<uint64_t>(obj, kTexPixels));
}

void mark(Pair* p, int bx, int by, int bw, int bh) {
    for (int y = by; y < by + bh; y++)
        for (int x = bx; x < bx + bw; x++) p->dirty[y][x / 64] |= 1ull << (x % 64);
}

void keep(int texture) { memcpy(g_kept + static_cast<uint32_t>(texture) * kSheetBytes, g_pixels[texture], kSheetBytes); }

bool still_ours(int pair) {
    const Pair& p = g_pair[pair];
    return memcmp(g_pixels[pair * 2], p.probe[0], kPageBlock) == 0 && memcmp(g_pixels[pair * 2 + 1], p.probe[1], kPageBlock) == 0;
}

bool locate() {
    for (int i = 0; i < kPageTextures; i++) {
        uint8_t* const now = find_pixels(g_tex[i]);
        if (!now) return false;
        const bool lost = now != g_pixels[i] || (g_pair[i / 2].written && !still_ours(i / 2));
        if (!lost) continue;
        g_stats.reloads++;
        const int pair = i / 2;
        g_pixels[pair * 2] = find_pixels(g_tex[pair * 2]), g_pixels[pair * 2 + 1] = find_pixels(g_tex[pair * 2 + 1]);
        if (!g_pixels[pair * 2] || !g_pixels[pair * 2 + 1]) return false;
        keep(pair * 2), keep(pair * 2 + 1);
        g_pair[pair].written = false;
        mark(&g_pair[pair], 0, 0, kPageBlocksW, kPageBlocksH);
        if (g_front == pair) g_front = -1;
        g_pending = true;
    }
    return true;
}

void copy_new(int pair) {
    Pair& p = g_pair[pair];
    for (int y = 0; y < kPageBlocksH; y++) {
        uint8_t* const to = g_pixels[pair * 2 + y / kSheetBlocks];
        const uint32_t by = static_cast<uint32_t>(y % kSheetBlocks);
        for (int w = 0; w < kWords; w++)
            for (uint64_t left = p.dirty[y][w]; left; left &= left - 1) {
                const uint32_t bx = static_cast<uint32_t>(w * 64 + __builtin_ctzll(left));
                memcpy(to + block16_offset(bx, by, kSide), g_blocks + (static_cast<uint32_t>(y) * kPageBlocksW + bx) * kPageBlock, kPageBlock);
                g_stats.blocks++;
            }
    }
    static_assert(kPageBlocksH % 4 == 0 && kSheetBlocks % 4 == 0, "cuatro filas por linea");
    for (int y = 0; y < kPageBlocksH; y += 4)
        for (int w = 0; w < kWords; w++)
            for (uint64_t left = p.dirty[y][w] | p.dirty[y + 1][w] | p.dirty[y + 2][w] | p.dirty[y + 3][w]; left; left &= left - 1)
                tex_line(g_pixels[pair * 2 + y / kSheetBlocks] + block16_offset(static_cast<uint32_t>(w * 64 + __builtin_ctzll(left)), static_cast<uint32_t>(y % kSheetBlocks), kSide));
    tex_fence();
    memset(p.dirty, 0, sizeof p.dirty);
    memcpy(p.probe[0], g_pixels[pair * 2], kPageBlock), memcpy(p.probe[1], g_pixels[pair * 2 + 1], kPageBlock);
    p.written = true;
}

}

void page_sheet_install(const SpriteTex tex[kPageTextures]) { memcpy(g_tex, tex, sizeof g_tex); }

bool page_sheet_show(const uint8_t* blocks, uint8_t* kept) {
    page_sheet_hide();
    surface_let_go();
    uint8_t* found[kPageTextures];
    for (int i = 0; i < kPageTextures; i++)
        if (!(found[i] = find_pixels(g_tex[i]))) return false;
    memcpy(g_pixels, found, sizeof g_pixels);
    g_blocks = blocks, g_kept = kept;
    for (int i = 0; i < kPageTextures; i++) keep(i);
    memset(g_pair, 0, sizeof g_pair);
    for (Pair& p : g_pair) mark(&p, 0, 0, kPageBlocksW, kPageBlocksH);
    g_front = -1, g_pending = false;
    return true;
}

void page_sheet_hide() {
    if (!g_blocks) return;
    for (int i = 0; i < kPageTextures; i++)
        if (g_pair[i / 2].written && find_pixels(g_tex[i]) == g_pixels[i] && still_ours(i / 2) )
            memcpy(g_pixels[i] + kPageBlock, g_kept + static_cast<uint32_t>(i) * kSheetBytes + kPageBlock, kSheetBytes - kPageBlock);
    for (int i = 0; i < kPageTextures; i++)
        if (g_pair[i / 2].written && find_pixels(g_tex[i]) == g_pixels[i]) memcpy(g_pixels[i], g_kept + static_cast<uint32_t>(i) * kSheetBytes, kPageBlock), tex_publish(g_pixels[i], kSheetBytes);
    g_blocks = nullptr, g_kept = nullptr;
    g_front = -1, g_pending = false;
}

bool page_sheet_shown() { return g_blocks != nullptr; }

void page_sheet_changed(int bx, int by, int bw, int bh) {
    if (bx < 0) bw += bx, bx = 0;
    if (by < 0) bh += by, by = 0;
    if (bx + bw > kPageBlocksW) bw = kPageBlocksW - bx;
    if (by + bh > kPageBlocksH) bh = kPageBlocksH - by;
    if (!g_blocks || bw <= 0 || bh <= 0) return;
    for (Pair& p : g_pair) mark(&p, bx, by, bw, bh);
    g_pending = true;
}

bool page_sheet_idle() { return !g_pending; }

bool page_sheet_sync() {
    g_draw++;
    if (!g_blocks || !locate()) return false;
    const int back = g_front == 0 ? 1 : 0;
    if (g_pending && (g_front < 0 || g_draw - g_pair[back].left >= kRestDraws)) {
        copy_new(back);
        if (g_front >= 0) g_pair[g_front].left = g_draw;
        g_front = back;
        g_pending = false;
        g_stats.flips++;
    }
    return g_front >= 0;
}

SpriteTex page_sheet_half(int half) { return g_tex[(g_front > 0 ? 2 : 0) + half]; }

PageStats page_sheet_stats() { return g_stats; }

void page_sheet_reset() {
    memset(g_pixels, 0, sizeof g_pixels);
    memset(g_pair, 0, sizeof g_pair);
    g_blocks = nullptr, g_kept = nullptr;
    g_front = -1, g_pending = false, g_draw = 0;
    g_stats = PageStats{};
}

}
}
