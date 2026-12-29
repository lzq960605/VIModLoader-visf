#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace ui {

constexpr float kLinePerScale = 0.085f;

using TexLookup = uint64_t (*)(uint64_t dict, uint32_t tex);

bool font_sync(TexLookup lookup, uint64_t dict, uint32_t tex);
bool font_ready();
uint8_t* font_pixels();
uint8_t font_alpha(int glyph, int x, int y);
int font_glyph_at(float u, float v);

struct Glyph {
    float x, w;
    float y, h;
    float u0, v0, u1, v1;
};

int font_next(const char** s);
float font_place(int glyph, float scale, float aspect, Glyph* out);
float font_width(const char* s, float scale, float aspect);
float font_px(float scale, float aspect);
float font_scale_of(float size);
float font_rise(float scale);

struct FontStats {
    uint64_t uploads;
    uint64_t missing;
    uint64_t rejected;
};
FontStats font_stats();
void font_reset();

}
}
