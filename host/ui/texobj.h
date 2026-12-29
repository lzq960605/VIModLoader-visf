#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace vp {
namespace ui {

constexpr size_t kTexPixels = 0x18;
constexpr size_t kTexWidth = 0x38;
constexpr size_t kTexHeight = 0x3a;
constexpr size_t kTexMips = 0x3e;
constexpr size_t kTexFormat = 0x3f;
constexpr size_t kTexBytes = 0x54;
constexpr uint8_t kFormatBc7 = 98;

template <typename T>
T tex_field(uint64_t obj, size_t off) {
    T v;
    memcpy(&v, reinterpret_cast<const uint8_t*>(obj) + off, sizeof v);
    return v;
}

inline uint32_t block16_offset(uint32_t bx, uint32_t by, uint32_t side) {
    constexpr uint32_t kTileBlocks = 16, kTileBytes = 4096;
    const auto bit = [](uint32_t v, int n) { return (v >> n) & 1u; };
    const uint32_t in_tile = bit(by, 0) << 4 | bit(by, 1) << 5 | bit(bx, 0) << 6 | bit(bx, 1) << 7 |
                             bit(by, 2) << 8 | bit(bx, 2) << 9 | bit(by, 3) << 10 | bit(bx, 3) << 11;
    return (by / kTileBlocks * (side / 4 / kTileBlocks) + bx / kTileBlocks) * kTileBytes + in_tile;
}

constexpr size_t kTexLine = 64;
inline void (*g_tex_watch)(const void* line) = nullptr;
inline void tex_line(const void* at) {
    __builtin_ia32_clflush(at);
    if (g_tex_watch) g_tex_watch(at);
}
inline void tex_fence() { __builtin_ia32_mfence(); }
inline void tex_publish(const void* from, size_t bytes) {
    const uint64_t begin = reinterpret_cast<uint64_t>(from) & ~static_cast<uint64_t>(kTexLine - 1), end = reinterpret_cast<uint64_t>(from) + bytes;
    for (uint64_t at = begin; at < end; at += kTexLine) tex_line(reinterpret_cast<const void*>(at));
    tex_fence();
}

inline uint64_t bc7_pixels(uint64_t obj, uint32_t side) {
    constexpr uint32_t kTail = 4096, kSmallest = 64;
    if (tex_field<uint16_t>(obj, kTexWidth) != side || tex_field<uint16_t>(obj, kTexHeight) != side || tex_field<uint8_t>(obj, kTexMips) != 1 ||
        tex_field<uint8_t>(obj, kTexFormat) != kFormatBc7)
        return 0;
    const uint32_t bytes = tex_field<uint32_t>(obj, kTexBytes), whole = side * side;
    uint32_t copies = kTail;
    for (uint32_t s = side / 2; s >= kSmallest; s /= 2) copies += s * s;
    return bytes == whole ? tex_field<uint64_t>(obj, kTexPixels) : bytes == whole + copies ? tex_field<uint64_t>(obj, kTexPixels) + copies : 0;
}

constexpr size_t kTexCard = 0x78, kCardWords = 8;
constexpr uint32_t kCardBc1 = 169, kCardBc7 = 181, kCardOrder = 5, kCardFlat = 9, kCardColours = 7 << 9 | 6 << 6 | 5 << 3 | 4;
constexpr uint32_t kHighMask = 0xff, kFormatAt = 20, kWidthLowAt = 30, kWidthHighMask = 0xfff, kHeightAt = 14, kHeightMask = 0x3fff, kOrderAt = 20, kKindAt = 28;

inline uint64_t card_pixels(const uint32_t* c) { return (static_cast<uint64_t>(c[1] & kHighMask) << 32 | c[0]) << 8; }
inline uint32_t card_width(const uint32_t* c) { return ((c[2] & kWidthHighMask) << 2 | c[1] >> kWidthLowAt) + 1; }
inline uint32_t card_height(const uint32_t* c) { return (c[2] >> kHeightAt & kHeightMask) + 1; }
inline void card_blocks(uint32_t* c, uint64_t pixels, uint32_t side, uint32_t format) {
    const uint32_t wide = side - 1;
    const uint32_t mine[kCardWords] = {static_cast<uint32_t>(pixels >> 8), static_cast<uint32_t>(pixels >> 40) | format << kFormatAt | (wide & 3) << kWidthLowAt,
                                       (c[2] & ~(kWidthHighMask | kHeightMask << kHeightAt)) | wide >> 2 | wide << kHeightAt,
                                       kCardFlat << kKindAt | kCardOrder << kOrderAt | kCardColours};
    memcpy(c, mine, sizeof mine);
}

}
}
