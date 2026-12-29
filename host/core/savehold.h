#pragma once
#include <stdint.h>

namespace vp {

constexpr uint32_t kSavesUnheld = ~0u;

uint32_t saves_hold(uint32_t ms);
void saves_drop(uint32_t bits);
void saves_frame();
void saves_reset();

}
