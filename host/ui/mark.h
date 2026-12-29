#pragma once
#include <emmintrin.h>
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace ui {

constexpr float kMarkWide = 1040, kMarkHigh = 1024;

struct MarkGame {
    uint64_t lookup, make, add;
    uint64_t count, buckets, entries, stride, pool;
    uint64_t dict;
    uint32_t name;
    void* (*take)(size_t);
    bool (*writable)(uint64_t at, uint64_t size);
    void (*say)(const char*);
    uint64_t measure, measured_from;
};
void mark_install(const MarkGame& game);
uint64_t mark_lookup(uint64_t owner, uint32_t flags, uint64_t dict, uint32_t name, __m128d tint);
uint64_t mark_add(uint64_t menu, uint64_t* image, float* size);
uint64_t mark_measure(uint64_t to, uint64_t image, float* size, uint64_t from);

}
}
