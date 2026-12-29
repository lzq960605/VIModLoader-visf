#pragma once
#include <stddef.h>

namespace convert {
bool inflate(const void* from, size_t n, void* to, size_t size);
bool inflate_raw(const void* from, size_t n, void* to, size_t size);
}
