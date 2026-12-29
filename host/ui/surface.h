#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ui_natives.h"

namespace vp {
namespace ui {

constexpr int kSurfaces = 16, kSurfaceNeeded = 4, kSurfaceSmall = 7, kSurfaceTextures = 11, kSurfaceSmallSlots = kSurfaceSmall * 16;
constexpr int kSurfaceSlots = kSurfaceSmallSlots + (kSurfaceTextures - kSurfaceSmall) * 64;
constexpr int surface_side(int texture) { return texture < kSurfaceSmall ? 512 : 1024; }
constexpr int kTileSide = 128, kTileInner = kTileSide - 2;

void surface_install(const SpriteTex tex[kSurfaceTextures]);
void surface_memory(void* (*take)(size_t), void (*give)(void*));
int surface_open();
void surface_close(int id);
void surface_raise(int id);
void surface_place(int id, float x, float y, float w, float h, float opacity);
bool surface_put(int id, const uint32_t* px, int w, int h, int stride, void (*breathe)());
bool surface_pending(int id);

using SurfaceDraw = bool (*)(SpriteTex tex, float x, float y, float w, float h, UvRect uv, uint8_t alpha);
void surface_paint(SurfaceDraw draw);
void surface_let_go();

void surface_without(SpriteTex tex, bool gone);

struct SurfaceStats {
    uint64_t same;
    uint64_t blocks, uploads, flips;
    uint64_t rough, bare;
    uint64_t reloads;
    uint64_t shrunk;
    uint64_t halved;
    uint64_t no_memory;
    int slots;
};
SurfaceStats surface_stats();
void surface_reset();

}
}
