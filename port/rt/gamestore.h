#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

using StoreRead = int64_t (*)(int file, uint64_t at, void* out, size_t n);

uint64_t gamestore_open(int file, uint64_t size, StoreRead read);
int64_t gamestore_read(int file, uint64_t at, void* out, size_t n);
bool gamestore_has(int file);
void gamestore_reset();

}
