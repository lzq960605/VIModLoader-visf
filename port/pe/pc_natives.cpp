#include "pc_natives.h"

#include <stddef.h>
#include <string.h>

#include "abi.h"
#include "host_pc_natives.h"
#include "pc_text.h"

extern "C" {
void nativeInit(uint64_t id);
}

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

static_assert(offsetof(PcNativeContext, argc) == 0x10 && offsetof(PcNativeContext, room) == 0x14, "contexto de PC");
constexpr uint32_t kMostArgs = 16, kMostResults = 16, kResults = 2;
PcNativeStats g_stats;

void run(const PcNativeContext* c, uint64_t id) {
    if (!c || !c->ret || (c->argc && !c->args)) return;
    if (c->argc > kMostArgs) {
        if (g_stats.refused++ == 0) logf("[pe] un native con %u argumentos: no caben", c->argc);
        return;
    }
    g_stats.calls++;
    nativeInit(id);
    for (uint32_t i = 0; i < c->argc; i++) text_push(c->args[i]);
    const uint64_t* const r = text_call();
    const uint32_t room = c->room ? c->room : kResults;
    if (r) memcpy(c->ret, r, (room < kMostResults ? room : kMostResults) * sizeof *r);
}

}

bool pc_native_at(uint32_t rva, uint64_t* id) {
    int lo = 0, hi = vp_pc_native_count;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (vp_pc_native_rva[mid] < rva) lo = mid + 1;
        else hi = mid;
    }
    if (lo == vp_pc_native_count || vp_pc_native_rva[lo] != rva) return false;
    *id = vp_pc_native_id[lo];
    return true;
}
uint64_t pc_native_gate() { return reinterpret_cast<uint64_t>(&Ms<&run>::call); }
PcNativeStats pc_native_stats() { return g_stats; }

}
}
