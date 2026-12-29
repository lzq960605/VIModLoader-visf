#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
void wake_args(uint64_t id, const uint64_t* args, size_t argc);
void wake_frame();
}
