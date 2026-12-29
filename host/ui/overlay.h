#pragma once
#include <stddef.h>
#include <stdint.h>

#include "overlay_hold.h"
#include "screen.h"

namespace vp {
namespace ui {

constexpr int kLayerMax = 32;
constexpr size_t kLayerItems = 384;

void overlay_rect(float x, float y, float w, float h, uint32_t rgba, float turn = 0.f);
bool overlay_turns();
void overlay_text(const char* s, float x, float y, float size, uint32_t rgba, int align);
void overlay_image(int id, float x, float y, float w, float h, float opacity);
void overlay_image_tint(int id, float x, float y, float w, float h, uint32_t rgba);
void overlay_image_part(int id, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float opacity);
void overlay_image_add(int id, float x, float y, float w, float h, uint32_t tint);
float overlay_text_width(const char* s, float size);
void overlay_frame();
void overlay_reset();

int layer_begin(int layer);
void layer_end();
void layer_draw(int layer, float dx, float dy);
void layer_free(int layer);
bool layer_exists(int layer);
void layer_each(int layer, float aspect, void (*emit)(const Elem& e, void* user), void* user);

}
}
