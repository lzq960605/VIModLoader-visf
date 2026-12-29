#include "heaps.h"

#include <string.h>

namespace vp {
namespace {

constexpr uint64_t kReach = 512ull << 20;
constexpr uint64_t kLeast = 16ull << 20, kMost = 8ull << 30;
constexpr size_t kAlign = 32;
constexpr int kAllocate = 0, kFree = 2;

struct Heap {
    const uint64_t* table;
    uint8_t unknown[0x18];
    uint64_t begin;
    uint8_t lists[0x1208];
    uint64_t size, used, free, least;
};
static_assert(offsetof(Heap, begin) == 0x20 && offsetof(Heap, size) == 0x1230 && offsetof(Heap, least) == 0x1248, "monton");

const Heap* g_heaps[kHeaps];

bool near(uint64_t a, uint64_t b) { return a - b + kReach < 2 * kReach; }

const Heap* known(int which) {
    const Heap* const h = g_heaps[which];
    if (!h) return nullptr;
    const uint64_t at = reinterpret_cast<uint64_t>(h), table = reinterpret_cast<uint64_t>(h->table);
    if (!table || table & 7 || !near(table, at) || !h->begin) return nullptr;
    if (h->size < kLeast || h->size > kMost || h->free > h->size || h->used > h->size) return nullptr;
    return near(h->table[kAllocate], at) && near(h->table[kFree], at) ? h : nullptr;
}

uint64_t to_spare(int which, const Heap* h) {
    const uint64_t spare = which ? kHeapSpare : 0;
    return h->free > spare ? h->free - spare : 0;
}

}

void heaps_use(const uint64_t (&at)[kHeaps]) {
    for (int i = 0; i < kHeaps; i++) g_heaps[i] = reinterpret_cast<const Heap*>(at[i]);
}

bool heap_room(int which, HeapRoom* out) {
    const Heap* const h = known(which);
    if (h) *out = {h->size, h->free, h->least};
    return h != nullptr;
}

void* heap_take(size_t n) {
    bool tried[kHeaps] = {};
    for (int turn = 0; turn < kHeaps; turn++) {
        int best = -1;
        uint64_t most = 0;
        for (int i = 0; i < kHeaps; i++) {
            const Heap* const h = tried[i] ? nullptr : known(i);
            const uint64_t room = h ? to_spare(i, h) : 0;
            if (room >= n && room > most) best = i, most = room;
        }
        if (best < 0) return nullptr;
        tried[best] = true;
        const Heap* const h = g_heaps[best];
        if (void* const p = reinterpret_cast<void* (*)(const Heap*, size_t, size_t)>(h->table[kAllocate])(h, n, kAlign)) return p;
    }
    return nullptr;
}

bool heap_give(void* p) {
    const uint64_t at = reinterpret_cast<uint64_t>(p);
    for (int i = 1; i < kHeaps; i++) {
        const Heap* const h = known(i);
        if (!h || at < h->begin || at - h->begin >= h->size) continue;
        reinterpret_cast<void (*)(const Heap*, void*)>(h->table[kFree])(h, p);
        return true;
    }
    return false;
}

}
