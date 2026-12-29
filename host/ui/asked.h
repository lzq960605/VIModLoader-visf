#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace ui {

enum class Ask : uint8_t { Rect = 'R', Text = 'T', Image = 'I', Add = 'A', Poly = 'P', Line = 'L', MaskOn = 'M', MaskOff = 'E', Name = 'N' };

constexpr int kAskedWindows = 16;
struct AskedWindow { uint64_t px; int32_t w, h, room; float x, y, wide, high, opacity; };

inline void asked(Ask, int, int, uint32_t, float, float, float, float, const void* = nullptr, uint32_t = 0) {}
inline void asked_font(int) {}
inline void asked_frame() {}
inline void asked_window(int, const uint32_t*, int, int, int, void* (*)(size_t)) {}
inline void asked_place(int, float, float, float, float, float) {}

}
}
