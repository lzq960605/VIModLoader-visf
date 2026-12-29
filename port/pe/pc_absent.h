#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

using MapFn = void* (*)(void* at, uint64_t size, int protection, int flags, int file, int64_t offset);
constexpr int kMostAbsent = 64;

void pc_absent_install(MapFn map);
bool pc_absent_read(uint64_t address);

}
}
