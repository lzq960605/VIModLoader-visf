#pragma once
#include "native_bridge.h"

namespace vp {
int any_native_count();
int any_native_row(uint64_t id);
uint64_t any_native_va(uint64_t id);
bool resolve_any_native(uint64_t id, NativeTarget* out);
}
