#include "probe.h"

#include "../head.h"
#include "all_natives.h"
#include "spawn.h"
#include "spawnbench.h"
#include "tick.h"

extern "C" {
extern __attribute__((visibility("hidden"))) VpHead g_head;
void vp_impl_nativeInit(uint64_t id);
void vp_impl_nativePush64(uint64_t v);
uint64_t* vp_impl_nativeCall(void);
}

namespace vp {
namespace {

VpProbe g_probe;

void call(const uint64_t* first) {
    vp_impl_nativeInit(g_probe.native);
    if (first) vp_impl_nativePush64(first[0]), vp_impl_nativePush64(first[1]);
    for (uint32_t i = 0; i < g_probe.argc; i++) vp_impl_nativePush64(g_probe.args[i]);
    const uint64_t* const r = vp_impl_nativeCall();
    g_probe.ret[0] = r ? r[0] : 0;
    g_probe.ret[1] = r ? r[1] : 0;
    g_probe.calls++;
}

bool bench() {
    uint64_t models[VP_PROBE_THINGS];
    int n = 0;
    for (uint64_t i = 0; i < g_probe.made && i < VP_PROBE_THINGS && n < static_cast<int>(g_probe.args[0]); i++) {
        const VpProbeThing& t = g_probe.things[(g_probe.made - 1 - i) % VP_PROBE_THINGS];
        if (t.kind == VP_THING_PED) models[n++] = t.model;
    }
    return spawnbench_start(models, n);
}

void attend() {
    const uint32_t asked = __atomic_load_n(&g_probe.asked, __ATOMIC_ACQUIRE);
    if (asked == g_probe.done) return;
    g_probe.calls = 0;
    if (g_probe.native == kSpawnBench) g_probe.calls = g_probe.args[0] <= VP_PROBE_THINGS && bench();
    else if (g_probe.argc <= VP_PROBE_ARGS && any_native_va(g_probe.native)) {
        const uint64_t n = g_probe.made < VP_PROBE_THINGS ? g_probe.made : VP_PROBE_THINGS;
        if (g_probe.each == VP_THING_NONE) call(nullptr);
        else
            for (uint64_t i = 0; i < n; i++) {
                const VpProbeThing& t = g_probe.things[i];
                if (t.kind == g_probe.each && (!g_probe.model || t.model == g_probe.model)) call(t.ref);
            }
    }
    __atomic_store_n(&g_probe.done, asked, __ATOMIC_RELEASE);
}

void each_tick(void*) {
    attend();
    queue_push(each_tick, nullptr);
}

}

void probe_start() {
    g_head.probe = reinterpret_cast<uint64_t>(&g_probe);
    queue_push(each_tick, nullptr);
}

void probe_made(uint32_t kind, uint64_t model, const EntityRef& e) {
    g_probe.things[g_probe.made % VP_PROBE_THINGS] = {model, {e.a, e.b}, kind};
    g_probe.made++;
}

}
