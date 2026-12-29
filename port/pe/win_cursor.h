#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

enum CursorShape { kArrow, kIBeam, kHand, kSizeNWSE, kSizeNESW, kSizeWE, kSizeNS, kSizeAll, kCursorShapes };
constexpr int kDesignArrow = 1, kDesignThick = 2, kDesignRing = 3, kDesignStripes = 4;
constexpr int kPointerDesign = kDesignStripes;
constexpr int kCursorSide = 48;

struct CursorImage { int w, h; float hot_x, hot_y; const uint32_t* px; };
CursorImage cursor_image(int shape, int design);
int cursor_shape_of(uint64_t id);

}
}
