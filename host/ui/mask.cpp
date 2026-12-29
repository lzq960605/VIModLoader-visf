#include "mask.h"

#include <string.h>

#include "outside.h"

namespace vp {
namespace ui {
namespace {

constexpr int kMasks = 128, kDeep = 32, kRuns = 6, kMostSide = 512;
constexpr float kSame = 0.0002f;
struct Mask {
    uint64_t key;
    uint32_t used;
    int count;
    bool moves;
    Box box[kMaskBoxes];
};
struct Masks { Mask at[kMasks]; };
Outside<Masks> g_masks;
uint8_t g_open[kDeep];
bool g_clips[kDeep];
int g_deep;
uint32_t g_clock;

float least(float a, float b) { return a < b ? a : b; }
float most(float a, float b) { return a > b ? a : b; }
bool near(float a, float b) { return a - b < kSame && b - a < kSame; }

uint64_t key_of(const uint8_t* p, size_t n, uint64_t key) {
    for (; n >= 8; p += 8, n -= 8) {
        uint64_t v;
        memcpy(&v, p, 8);
        key = (key ^ v) * 1099511628211ull, key ^= key >> 29;
    }
    for (; n; n--) key = (key ^ *p++) * 1099511628211ull;
    return key;
}
bool put(Box* out, int* count, const Box& b) {
    if (b.x1 - b.x0 <= 0.f || b.y1 - b.y0 <= 0.f) return true;
    for (int i = *count; i-- > 0;)
        if (near(out[i].x0, b.x0) && near(out[i].x1, b.x1) && near(out[i].y1, b.y0)) return out[i].y1 = b.y1, true;
    if (*count >= kMaskBoxes) return false;
    out[(*count)++] = b;
    return true;
}

struct Run { float from, to; };
struct Row { float seen; int count; Run run[kRuns]; };
Row row_of(const uint8_t* a, int w) {
    Row r{};
    int top = 0;
    for (int x = 0; x < w; x++) top = a[x] > top ? a[x] : top;
    if (top < 16) return r;
    r.seen = static_cast<float>(top) / 255.f;
    for (int x = 0; x < w && r.count < kRuns;) {
        if (!a[x]) { x++; continue; }
        const int first = x;
        while (x < w && a[x]) x++;
        int full = first, last = x - 1;
        while (full < x && a[full] * 100 < top * 98) full++;
        while (last >= full && a[last] * 100 < top * 98) last--;
        if (full > last) continue;
        float before = 0.f, after = 0.f;
        for (int i = first; i < full; i++) before += static_cast<float>(a[i]) / static_cast<float>(top);
        for (int i = last + 1; i < x; i++) after += static_cast<float>(a[i]) / static_cast<float>(top);
        r.run[r.count++] = {static_cast<float>(full) - before, static_cast<float>(last + 1) + after};
    }
    return r;
}
bool alike(const Row& a, const Row& b, float slack) {
    if (a.count != b.count) return false;
    for (int i = 0; i < a.count; i++) {
        const float l = a.run[i].from - b.run[i].from, r = a.run[i].to - b.run[i].to;
        if (l > slack || -l > slack || r > slack || -r > slack) return false;
    }
    return true;
}
bool boxes_of(const uint8_t* alpha, int w, int h, float slack, Mask* m) {
    m->count = 0;
    Row held{};
    float top = 0.f, seen_before = 0.f;
    const auto close = [&](float bottom) {
        for (int i = 0; i < held.count; i++)
            if (!put(m->box, &m->count, {held.run[i].from / static_cast<float>(w), top / static_cast<float>(h), held.run[i].to / static_cast<float>(w), bottom / static_cast<float>(h)})) return false;
        return true;
    };
    for (int y = 0; y <= h; y++) {
        const Row row = y < h ? row_of(alpha + static_cast<size_t>(y) * static_cast<size_t>(w), w) : Row{};
        const float at = static_cast<float>(y);
        if (!alike(row, held, slack)) {
            if (!close(at)) return false;
            held = row, top = at + (row.seen > seen_before ? 1.f - row.seen : 0.f);
        } else if (held.count && row.seen < 0.98f && seen_before >= 0.98f) {
            if (!close(at + row.seen)) return false;
            held = Row{};
        }
        seen_before = row.seen;
    }
    return true;
}

uint8_t slot_of(uint64_t key, bool* fresh) {
    int oldest = 1;
    for (int i = 1; i < kMasks; i++) {
        Mask& m = g_masks->at[i];
        if (m.key == key) return m.used = ++g_clock, *fresh = false, static_cast<uint8_t>(i);
        if (m.used < g_masks->at[oldest].used) oldest = i;
    }
    g_masks->at[oldest].key = key, g_masks->at[oldest].used = ++g_clock;
    return *fresh = true, static_cast<uint8_t>(oldest);
}

int cut(const Mask& m, const Box& b, Box* out) {
    int n = 0;
    for (int i = 0; i < m.count; i++)
        put(out, &n, {most(b.x0, m.box[i].x0), most(b.y0, m.box[i].y0), least(b.x1, m.box[i].x1), least(b.y1, m.box[i].y1)});
    return n;
}

uint8_t crossed(uint8_t outer, uint8_t inner) {
    const Mask both = g_masks->at[inner];
    bool fresh;
    const uint8_t mine = slot_of((both.key ^ (g_masks->at[outer].key << 7)) & ~1ull, &fresh);
    Mask& c = g_masks->at[mine];
    if (!fresh) return mine;
    c.count = 0, c.moves = both.moves && g_masks->at[outer].moves;
    for (int i = 0; i < both.count; i++) {
        Box part[kMaskBoxes];
        const int n = cut(g_masks->at[outer], both.box[i], part);
        for (int k = 0; k < n; k++) put(c.box, &c.count, part[k]);
    }
    return mine;
}
void open(uint8_t mask, bool clip) { g_open[g_deep] = mask, g_clips[g_deep] = clip, g_deep++; }

}

void mask_begin(const uint8_t* alpha, int w, int h) {
    const uint8_t outer = mask_now();
    if (g_deep >= kDeep) return void(g_deep++);
    uint8_t mine = outer;
    if (alpha && w > 0 && h > 0 && w <= kMostSide && h <= kMostSide) {
        bool fresh;
        const uint64_t key = key_of(alpha, static_cast<size_t>(w) * static_cast<size_t>(h), 14695981039346656037ull + static_cast<uint64_t>(w) * 1024 + static_cast<uint64_t>(h)) | 1;
        mine = slot_of(key, &fresh);
        Mask& m = g_masks->at[mine];
        for (float slack = 0.12f; fresh && !boxes_of(alpha, w, h, slack, &m); slack *= 2.f) {}
        if (fresh) m.moves = false;
        if (outer) mine = crossed(outer, mine);
    }
    open(mine, false);
}
void mask_end() { if (g_deep > kDeep || (g_deep && !g_clips[g_deep - 1])) g_deep--; }
void clip_begin(float x, float y, float w, float h) {
    const uint8_t outer = mask_now();
    if (g_deep >= kDeep) return void(g_deep++);
    const float side[4] = {x, y, w > 0.f ? w : 0.f, h > 0.f ? h : 0.f};
    for (const float v : side)
        if (!(v > -1e6f && v < 1e6f)) return open(outer, true);
    bool fresh;
    uint8_t mine = slot_of(key_of(reinterpret_cast<const uint8_t*>(side), sizeof side, 1469598103ull) | 1, &fresh);
    Mask& m = g_masks->at[mine];
    if (fresh) m.count = 0, m.moves = true, put(m.box, &m.count, {x, y, x + side[2], y + side[3]});
    if (outer) mine = crossed(outer, mine);
    open(mine, true);
}
void clip_end() {
    int at = g_deep;
    if (at > kDeep) return void(g_deep--);
    while (at > 0 && !g_clips[at - 1]) at--;
    if (at > 0) g_deep = at - 1;
}
uint8_t mask_moved(uint8_t mask, float dx, float dy) {
    if (!mask || mask >= kMasks || !g_masks->at[mask].moves || (dx == 0.f && dy == 0.f)) return mask;
    const Mask from = g_masks->at[mask];
    const float by[2] = {dx, dy};
    bool fresh;
    const uint8_t mine = slot_of(key_of(reinterpret_cast<const uint8_t*>(by), sizeof by, from.key), &fresh);
    Mask& m = g_masks->at[mine];
    if (!fresh) return mine;
    m.count = from.count, m.moves = true;
    for (int i = 0; i < from.count; i++) m.box[i] = {from.box[i].x0 + dx, from.box[i].y0 + dy, from.box[i].x1 + dx, from.box[i].y1 + dy};
    return mine;
}
void mask_frame() { g_deep = 0; }
uint8_t mask_now() { return g_deep ? g_open[(g_deep < kDeep ? g_deep : kDeep) - 1] : 0; }

int mask_cut(uint8_t mask, const Box& item, Box out[kMaskBoxes]) {
    if (!mask || mask >= kMasks) return out[0] = item, 1;
    g_masks->at[mask].used = ++g_clock;
    return cut(g_masks->at[mask], item, out);
}

void mask_reset() {
    memset(static_cast<void*>(&*g_masks), 0, sizeof *g_masks);
    g_deep = 0, g_clock = 0;
}

}
}
