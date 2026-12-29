#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace ui {

constexpr int kShapePoints = 64;
constexpr int kShapeStrips = 24;

void shape_poly(const float* xy, int n, uint32_t rgba);
void shape_line(float x1, float y1, float x2, float y2, float width, uint32_t rgba);

}
}
