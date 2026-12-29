#pragma once
#include <stdint.h>

namespace vp {
struct EntityRef;
void probe_start();
void probe_made(uint32_t kind, uint64_t model, const EntityRef& e);
}
