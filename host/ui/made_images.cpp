#include "made_images.h"

#include <string.h>

#include "bc7.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kBlock = 16, kUnit = 32;
constexpr size_t kBody = sizeof(CutoutHead) + kMadeHigh / 4 * (kMadeHigh / 4) * kBlock;

struct Image { Made copy[2]; uint8_t* memory; size_t room; uint32_t version; };
Image g_images[kMadeMost];
int g_count;
void* (*g_take)(size_t);

uint32_t average(const uint32_t* px, int w, int h, int rw, int rh, int x, int y) {
    const int x0 = static_cast<int>(int64_t{x} * w / rw), y0 = static_cast<int>(int64_t{y} * h / rh);
    int x1 = static_cast<int>((int64_t{x} + 1) * w / rw), y1 = static_cast<int>((int64_t{y} + 1) * h / rh);
    x1 = x1 > x0 ? x1 : x0 + 1, y1 = y1 > y0 ? y1 : y0 + 1;
    if (x1 - x0 == 1 && y1 - y0 == 1) return px[int64_t{y0} * w + x0];
    uint64_t sum[4] = {};
    for (int v = y0; v < y1; v++)
        for (int u = x0; u < x1; u++)
            for (int c = 0; c < 4; c++) sum[c] += px[int64_t{v} * w + u] >> (8 * c) & 255;
    const uint64_t n = static_cast<uint64_t>(x1 - x0) * static_cast<uint64_t>(y1 - y0);
    uint32_t p = 0;
    for (int c = 0; c < 4; c++) p |= static_cast<uint32_t>((sum[c] + n / 2) / n) << (8 * c);
    return p;
}

struct Size { int w, h; };
Size kept_size(int w, int h) {
    int64_t rw = w, rh = h;
    if (rw > kMadeWide) rh = rh * kMadeWide / rw, rw = kMadeWide;
    if (rh > kMadeHigh) rw = rw * kMadeHigh / rh, rh = kMadeHigh;
    return {rw ? static_cast<int>(rw) : 1, rh ? static_cast<int>(rh) : 1};
}
size_t body_size(Size s) { return sizeof(CutoutHead) + static_cast<size_t>((s.w + 3) / 4) * static_cast<size_t>((s.h + 3) / 4) * kBlock; }

void encode(const uint32_t* px, int w, int h, Size kept, Made* m, uint8_t* body) {
    const int rw = kept.w, rh = kept.h;
    const uint32_t bw = static_cast<uint32_t>(rw + 3) / 4, bh = static_cast<uint32_t>(rh + 3) / 4;
    const CutoutHead head = {0, 0, static_cast<uint16_t>(rw), static_cast<uint16_t>(rh), 255, {255}};
    memcpy(body, &head, sizeof head);
    for (uint32_t by = 0; by < bh; by++)
        for (uint32_t bx = 0; bx < bw; bx++) {
            uint32_t p[16];
            for (uint32_t i = 0; i < 16; i++) {
                const int x = static_cast<int>(bx * 4 + i % 4), y = static_cast<int>(by * 4 + i / 4);
                p[i] = average(px, w, h, rw, rh, x < rw ? x : rw - 1, y < rh ? y : rh - 1);
            }
            bc7_encode(p, body + sizeof head + (by * bw + bx) * kBlock);
        }
    const uint32_t uw = (static_cast<uint32_t>(rw) + kUnit - 1) / kUnit, uh = (static_cast<uint32_t>(rh) + kUnit - 1) / kUnit;
    m->entry = {0, 0, static_cast<uint32_t>(sizeof head + bw * bh * kBlock), static_cast<uint16_t>(rw), static_cast<uint16_t>(rh), kAssetSoft | uw << 16 | uh << 24};
    m->w = static_cast<uint16_t>(w), m->h = static_cast<uint16_t>(h);
    m->body = body;
}

}

void made_memory(void* (*take)(size_t)) { g_take = take; }

int made_put(int id, const uint32_t* px, int w, int h) {
    const int at = id < 0 ? g_count : id - kMadeFirst;
    if (!px || w < 1 || h < 1 || w > kMadeLargest || h > kMadeLargest || at < 0 || at >= kMadeMost || at > g_count || (id >= 0 && at == g_count)) return -1;
    Image& m = g_images[at];
    const Size kept = kept_size(w, h);
    const size_t need = body_size(kept), room = need > kBody ? need : kBody;
    if (room > m.room) {
        uint8_t* const memory = g_take ? static_cast<uint8_t*>(g_take(2 * room)) : nullptr;
        if (!memory) return -1;
        m.memory = memory, m.room = room;
    }
    const uint32_t next = m.version + 1;
    Made& to = m.copy[next % 2];
    encode(px, w, h, kept, &to, m.memory + next % 2 * m.room);
    to.version = next;
    __atomic_store_n(&m.version, next, __ATOMIC_RELEASE);
    if (at == g_count) __atomic_store_n(&g_count, at + 1, __ATOMIC_RELEASE);
    return kMadeFirst + at;
}

bool made_find(int id, Made* out) {
    const int at = id - kMadeFirst;
    if (at < 0 || at >= __atomic_load_n(&g_count, __ATOMIC_ACQUIRE)) return false;
    *out = g_images[at].copy[__atomic_load_n(&g_images[at].version, __ATOMIC_ACQUIRE) % 2];
    return true;
}

void made_reset() {
    memset(static_cast<void*>(g_images), 0, sizeof g_images);
    g_count = 0;
}

}
}
