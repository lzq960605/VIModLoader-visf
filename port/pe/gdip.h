#pragma once
#include <string>

#include "../web/raster.h"
#include "win_gdi.h"

namespace vp {
namespace pe {
namespace gdip {

enum Status : int { kOk = 0, kError = 1, kBadParameter = 2, kNoMemory = 3, kNotImplemented = 6, kNoFile = 10, kNoFamily = 14 };
enum class Is : uint32_t { Graphics = 0x5647'5001, Image, Path, Pen, Brush, Font, Family, Format, Attributes };

struct Thing { Is is; };
struct Brush : Thing { uint32_t color; };
struct Patch { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; uint32_t color = 0; };
struct Graphics : Thing {
    Bits to;
    web::Matrix world;
    float shift = 0.5f;
    bool clipped = false;
    web::Mask clip;
    Patch last;
    web::Matrix device() const { return web::Matrix{1, 0, 0, 1, shift, shift}.then(world); }
};
bool readable(const void* p);
template <class T> T* as(void* p, Is is) {
    T* const t = static_cast<T*>(p);
    return t && readable(p) && t->is == is ? t : nullptr;
}
template <class T> int give(T* t, Is is, void** out) {
    if (!t) return kNoMemory;
    if (!out) return delete t, kBadParameter;
    return t->is = is, *out = t, kOk;
}
template <class T> int drop(void* p, Is is) {
    T* const t = as<T>(p, is);
    if (!t) return kBadParameter;
    t->is = Is{};
    return delete t, kOk;
}

struct Ink {
    uint32_t solid;
    uint32_t (*at)(const void* user, int x, int y);
    const void* user;
    void (*line)(const void* user, int x, int y, int n, uint32_t* out) = nullptr;
};
uint32_t multiplied(uint32_t argb);
void paint(const Graphics& g, const web::Mask& cover, int at_x, int at_y, const Ink& ink, bool rest, int x0 = 0, int x1 = 1 << 20);
void fill(const Graphics& g, const web::Path& device_path, const Ink& ink, bool odd);

}
}
}
