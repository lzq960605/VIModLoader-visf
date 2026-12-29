#pragma once
#include <stdint.h>

namespace vp {
constexpr uint64_t kSpawnBench = 1;
bool spawnbench_start(const uint64_t* models, int count);
}
