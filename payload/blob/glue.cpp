#include <stdint.h>

#include "tick.h"

namespace {
int g_last_page = 0;
}

extern "C" {

void vp_impl_scriptRegister(uint64_t, void* main) { vp::script_start((vp::ScriptMain)main); }
void vp_impl_scriptUnregister(uint64_t) {}
void vp_impl_scriptWait(uint64_t ms) { vp::vpWait((uint32_t)ms); }

}
