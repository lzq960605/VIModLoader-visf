#pragma once
#include <stdint.h>

#include "font.h"
#include "ui_natives.h"

namespace vp {
namespace ui {

constexpr int kPageW = 512, kPageH = 1024;
constexpr int kPageBlocksW = kPageW / 4, kPageBlocksH = kPageH / 4;
constexpr uint32_t kPageBlock = 16;
constexpr uint32_t kPageBytes = kPageBlocksW * kPageBlocksH * kPageBlock;
constexpr int kPageTextures = 4;

void page_sheet_install(const SpriteTex tex[kPageTextures]);
bool page_sheet_show(const uint8_t* blocks, uint8_t* kept);
void page_sheet_hide();
bool page_sheet_shown();
void page_sheet_changed(int bx, int by, int bw, int bh);
bool page_sheet_idle();

bool page_sheet_sync();
SpriteTex page_sheet_half(int half);

struct PageStats {
    uint64_t flips;
    uint64_t blocks;
    uint64_t reloads;
};
PageStats page_sheet_stats();
void page_sheet_reset();

}
}
