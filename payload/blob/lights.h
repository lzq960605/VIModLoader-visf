#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
void lights_args(uint64_t id, uint64_t* args, size_t argc);
void lights_frame();
}
