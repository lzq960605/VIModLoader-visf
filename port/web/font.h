#pragma once
#include "raster.h"
#include "style.h"

namespace web {

bool font_add(int weight, const uint8_t* ttf, Cut cut = Cut::Plain);
float char_width(uint32_t c, const Style& s);
float text_width(const std::string& s, const Style& st);
constexpr float kFontUp = 2210.f / 2048, kFontDown = 514.f / 2048;
struct Rise { float up, down; };
Rise font_rise(Cut cut);
float line_height(const Style& s);
inline float half(float v) { return __builtin_floorf(v * 2 + 0.5f) / 2; }
inline float font_up(const Style& s) { return half(s.font * kFontUp); }
inline float font_down(const Style& s) { return half(s.font * kFontDown); }
inline float line_up(const Style& s) { return font_up(s) + __builtin_floorf(line_height(s) - font_up(s) - font_down(s)) / 2; }

const Mask* glyph(uint32_t c, const Style& s, float sx, float sy, float x);
void glyph_path(uint32_t c, const Style& s, const Matrix& m, Path* out);
void fonts_trim();

}
