#include <stdint.h>
#include <stdio.h>

#include "../../host/core/heaps.h"
#include "host_api.h"
#include "host_slots.h"

extern "C" {
void* game_malloc(size_t);
void game_free(void*);
}

namespace {
constexpr int kMostNotes = 24;

void tell_rooms(const char* why, size_t n) {
    static int told;
    if (__atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) >= kMostNotes) return;
    char line[200];
    int at = snprintf(line, sizeof line, "[memoria] %s %zu KB. Libre en los montones del juego (y lo minimo), en MB:", why, n >> 10);
    for (int i = 0; i < vp::kHeaps; i++) {
        vp::HeapRoom r;
        if (!vp::heap_room(i, &r)) at += snprintf(line + at, sizeof line - static_cast<size_t>(at), " -");
        else at += snprintf(line + at, sizeof line - static_cast<size_t>(at), " %u (%u) de %u", static_cast<unsigned>(r.free >> 20), static_cast<unsigned>(r.least >> 20), static_cast<unsigned>(r.size >> 20));
    }
    vp::host_log(line);
}

bool ready() {
    static bool set;
    if (!set) {
        const uint64_t at[vp::kHeaps] = {VP_HEAP_0, VP_HEAP_1, VP_HEAP_2};
        vp::heaps_use(at);
        set = true;
    }
    vp::HeapRoom r;
    return vp::heap_room(0, &r);
}
}

extern "C" __attribute__((visibility("hidden"))) void* malloc(size_t n) {
    if (n < vp::kBigBlock || !ready()) return game_malloc(n);
    static uint32_t big;
    const uint32_t turn = __atomic_fetch_add(&big, 1, __ATOMIC_RELAXED);
    if (!(turn & (turn - 1))) tell_rooms("piden", n);
    void* const p = vp::heap_take(n);
    if (!p) tell_rooms("no caben", n);
    return p;
}
extern "C" __attribute__((visibility("hidden"))) void free(void* p) {
    if (p && !vp::heap_give(p)) game_free(p);
}
