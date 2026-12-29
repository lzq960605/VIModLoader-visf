#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
uint32_t controls_button(uint32_t control);
void controls_set_window(bool (*in_front)());
void controls_frame(uint32_t held);
void controls_result(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret);
}
