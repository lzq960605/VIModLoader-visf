#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

void decor_gradient(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float radius, float line);

enum { kFitLine, kFitWrap, kFitShrink };
struct TextStyle {
    uint32_t size;
    int font;
    float text_size;
    uint32_t rgba, bottom;
    float outline;
    uint32_t outline_rgba;
    float shadow_x, shadow_y, shadow_blur;
    uint32_t shadow_rgba;
    float tracking;
    int no_kerning, align, fit;
    float line_spacing;
};
static_assert(sizeof(TextStyle) == 64, "VhTextStyle");
constexpr int kTextStyles = 256;
int text_style(const void* style);
void text_styled(const char* s, float x, float y, float w, float h, int style);
void text_drawn(const char* s, float x, float y, float w, float h, const TextStyle& style);
void decor_reset();

}
}
