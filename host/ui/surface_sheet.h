#pragma once
#include <stddef.h>
#include <stdint.h>

#include "surface.h"

namespace vp {
namespace ui {

constexpr int kTileBlocks = kTileSide / 4;
constexpr uint32_t kTileBytes = kTileBlocks * kTileBlocks * 16;

void sheet_install(const SpriteTex tex[kSurfaceTextures]);
void sheet_memory(void* (*take)(size_t), void (*give)(void*));
bool sheet_ready(uint32_t* lost);
int sheet_take(bool rested);
void sheet_give(int slot);
int sheet_free(bool rested);
int sheet_slots();
void sheet_large();
void sheet_write(int slot, const uint8_t bits[kTileBytes]);
void sheet_let_go();
void sheet_without(SpriteTex tex, bool gone);
bool sheet_is_without(SpriteTex tex);
SpriteTex sheet_texture(int slot);
int sheet_side(int slot);
int sheet_number(int slot);
void sheet_corner(int slot, int* x, int* y);
int sheet_used();
void sheet_reset();

}
}
