#pragma once
#include <stddef.h>

#include "screen.h"

namespace vp {
namespace ui {

struct Gradient {
    float x, y, w, h;
    Rgba from, to;
    bool vertical;
};

size_t gradient_at(const Elem* const* e, size_t n, ScreenSize size, Gradient* out);

constexpr int kGradientLayers = 4;
struct GradientLayer {
    float x, y, w, h;
    Rgba colour;
    float from, to;
};
int gradient_layers(const Gradient& g, GradientLayer out[kGradientLayers]);

}
}
