#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ui_natives.h"

namespace vp {
namespace ui {

constexpr int kStripMax = 60;

void strips_sync();

struct Strip {
    float width;
    float pad;
    float edge;
    UvRect uv;
};
bool strip_take(const char** s, Strip* out);
int strips_needed(const char* s);

UvRect ramp_uv(float from, float to, bool vertical);

struct StripStats { uint64_t made, full; };
StripStats strip_stats();
void strips_reset();

}
}
