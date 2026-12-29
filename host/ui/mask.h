#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace ui {

struct Box { float x0, y0, x1, y1; };
constexpr int kMaskBoxes = 48;

void mask_begin(const uint8_t* alpha, int w, int h);
void mask_end();
void clip_begin(float x, float y, float w, float h);
void clip_end();
uint8_t mask_moved(uint8_t mask, float dx, float dy);
void mask_frame();
uint8_t mask_now();
int mask_cut(uint8_t mask, const Box& item, Box out[kMaskBoxes]);
void mask_reset();

}
}
