#pragma once
#include <string.h>

#include "convert.h"

namespace convert {

constexpr uint32_t kSize = 0x7FFFFFF0, kFirstPiece = 0x7FFF0000;
constexpr uint32_t kOffset = 0x0FFFFFFF;
constexpr uint32_t kNone = 0xFFFFFFFF;
enum Kind : uint32_t { kVirtual = 5, kPhysical = 6 };
enum Channel { kPosition = 0, kWeights = 16, kJoints = 20, kChannels = 52 };

struct Lane { uint32_t offset; uint8_t size, form; };
struct Geometry {
    uint32_t index, vertex, record;
    uint32_t vertices;
    Lane lanes[kChannels];
};
struct Span { uint32_t start, size; };

template <class T> T load(const uint8_t* p) { T v; memcpy(&v, p, sizeof v); return v; }
template <class T> void store(uint8_t* p, T v) { memcpy(p, &v, sizeof v); }

struct Body {
    Bytes& data;
    uint32_t size, gfx, cut;
    Body(Bytes& d, uint32_t sysinfo, uint32_t gfxinfo) : data(d), size(sysinfo & kSize), gfx(gfxinfo & kSize), cut(gfxinfo & kFirstPiece) {}
    bool whole() const { return uint64_t{size} + gfx == data.size(); }
    bool holds(uint64_t at, uint32_t n) const { return at + n <= size; }
    template <class T> T get(uint64_t at) const { return holds(at, sizeof(T)) ? load<T>(&data[at]) : T{}; }
    uint32_t follow(uint64_t at, Kind kind = kVirtual) const;
    bool buffer(uint32_t object, Span* out) const;
    uint8_t* physical(uint32_t at) const { return &data[size + at]; }
};
bool geometries(const Body& body, std::vector<Geometry>* out);

}
