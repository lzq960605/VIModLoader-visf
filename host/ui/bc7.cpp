#include "bc7.h"

#include <string.h>

namespace vp {
namespace ui {
namespace {

constexpr int kWeight[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

struct Bits {
    uint64_t v[2];
    int at;
    uint32_t get(int n) {
        uint32_t x = 0;
        for (int i = 0; i < n; i++, at++) x |= static_cast<uint32_t>(v[at >> 6] >> (at & 63) & 1) << i;
        return x;
    }
};

struct End { int c[4], low; };
int value(const End& e, int c) { return e.c[c] * 2 + e.low; }

using Row = float __attribute__((ext_vector_type(16)));
using Ints = int __attribute__((ext_vector_type(16)));
using Pixels = uint32_t __attribute__((ext_vector_type(16)));
using Color = float __attribute__((ext_vector_type(4)));
using Levels = int __attribute__((ext_vector_type(4)));

float total(Color v) { return v.x + v.y + v.z + v.w; }
Color quarter(Row v) {
    const auto half = v.lo + v.hi;
    return half.lo + half.hi;
}
Color totals(Row r, Row g, Row b, Row a) {
    const Color p = quarter(r), q = quarter(g), s = quarter(b), t = quarter(a);
    const Color low = __builtin_shufflevector(p, q, 0, 4, 1, 5) + __builtin_shufflevector(p, q, 2, 6, 3, 7);
    const Color high = __builtin_shufflevector(s, t, 0, 4, 1, 5) + __builtin_shufflevector(s, t, 2, 6, 3, 7);
    return __builtin_shufflevector(low, high, 0, 1, 4, 5) + __builtin_shufflevector(low, high, 2, 3, 6, 7);
}
float total(Row v) { return total(quarter(v)); }
float least_of(Row v) {
    const auto half = __builtin_elementwise_min(v.lo, v.hi);
    const auto part = __builtin_elementwise_min(half.lo, half.hi);
    const auto pair = __builtin_elementwise_min(part.lo, part.hi);
    return pair.x < pair.y ? pair.x : pair.y;
}
float most_of(Row v) { return -least_of(-v); }

using Pair = float __attribute__((ext_vector_type(8)));
using PairInts = int __attribute__((ext_vector_type(8)));
void nearest(Color va, Color vb, End out[2]) {
    Pair v;
    v.lo = va, v.hi = vb;
    const Pair most = 127, none = 0;
    const Pair even = __builtin_elementwise_max(__builtin_elementwise_min(v * 0.5f + 0.5f, most), none), odd = __builtin_elementwise_max(__builtin_elementwise_min(v * 0.5f, most), none);
    const PairInts c0 = __builtin_convertvector(even, PairInts), c1 = __builtin_convertvector(odd, PairInts);
    const Pair d0 = v - __builtin_convertvector(c0 * 2, Pair), d1 = v - __builtin_convertvector(c1 * 2 + 1, Pair);
    const Pair off0 = d0 * d0, off1 = d1 * d1;
    const float even_off[2] = {total(off0.lo), total(off0.hi)}, odd_off[2] = {total(off1.lo), total(off1.hi)}, alpha[2] = {va.w, vb.w};
    for (int i = 0; i < 2; i++) {
        const int low = alpha[i] >= 254.5f ? 1 : alpha[i] <= 0.5f ? 0 : odd_off[i] < even_off[i];
        const PairInts& c = low ? c1 : c0;
        const Levels l = i ? c.hi : c.lo;
        out[i] = End{{l.x, l.y, l.z, l.w}, low};
    }
}

void write(End a, End b, uint64_t tones, uint8_t out[16]) {
    if (tones & 8) {
        const End t = a;
        a = b, b = t, tones = ~tones;
    }
    uint64_t v[2] = {1u << 6, static_cast<uint64_t>(b.low) | (tones & 7) << 1 | (tones & ~15ull)};
    for (int c = 0; c < 4; c++) v[0] |= static_cast<uint64_t>(a.c[c] | b.c[c] << 7) << (7 + 14 * c);
    v[0] |= static_cast<uint64_t>(a.low) << 63;
    memcpy(out, v, 16);
}

void straight(Pixels px, Row v[4]) {
    v[3] = __builtin_convertvector(px >> 24, Row);
    for (int c = 0; c < 3; c++) v[c] = __builtin_convertvector(px >> static_cast<uint32_t>(16 - 8 * c) & 255u, Row);
    const float clearest = least_of(v[3]);
    if (clearest >= 255.f) return;
    const Row one = 1, most = 255, k = 255.f / __builtin_elementwise_max(v[3], one);
    for (int c = 0; c < 3; c++) v[c] = __builtin_elementwise_min(v[c] * k, most);
    const float weight = total(v[3]);
    if (clearest > 0 || weight <= 0) return;
    const Ints unseen = v[3] == 0.f;
    for (int c = 0; c < 3; c++) {
        const Row mean = total(v[c] * v[3]) / weight;
        v[c] = unseen ? mean : v[c];
    }
}

template <int kChannels> bool main_axis(const Row v[4], Color* out) {
    float wide = 0;
    int most = 0;
    for (int c = 0; c < kChannels; c++) {
        const float w = most_of(v[c]) - least_of(v[c]);
        if (w > wide) wide = w, most = c;
    }
    if (wide < 1.f) return false;
    const Row none = 0;
    Row along = v[most];
    for (int turn = 0;; turn++) {
        const Color next = totals(along * v[0], along * v[1], along * v[2], kChannels == 4 ? along * v[3] : none);
        const float size = total(__builtin_elementwise_abs(next));
        if (size < 1e-6f) return false;
        *out = next / size;
        if (turn == 1) return true;
        along = v[0] * out->x + v[1] * out->y + v[2] * out->z;
        if (kChannels == 4) along += v[3] * out->w;
    }
}

uint64_t pack(Ints tone) {
    using Bytes = uint8_t __attribute__((ext_vector_type(16)));
    const Bytes b = __builtin_convertvector(tone, Bytes);
    uint64_t v[2];
    memcpy(v, &b, sizeof v);
    constexpr uint64_t kBytes = ~0ull / 257, kShorts = ~0ull / 65537;
    for (uint64_t& x : v) x = (x | x >> 4) & kBytes, x = (x | x >> 8) & kShorts, x = static_cast<uint32_t>(x | x >> 16);
    return v[0] | v[1] << 32;
}

void flat(Color v, uint8_t out[16]) {
    End e[2];
    nearest(v, v, e);
    write(e[0], e[0], 0, out);
}

template <int kChannels> void shaded(Row v[4], uint8_t out[16]) {
    const Color middle = totals(v[0], v[1], v[2], v[3]) / 16;
    v[0] -= middle.x, v[1] -= middle.y, v[2] -= middle.z;
    if (kChannels == 4) v[3] -= middle.w;
    Color way;
    if (!main_axis<kChannels>(v, &way)) return flat(middle, out);
    const Color none = 0, full = 255;
    Row along = v[0] * way.x + v[1] * way.y + v[2] * way.z;
    if (kChannels == 4) along += v[3] * way.w;
    const float size = 1 / total(way * way);
    End e[2];
    nearest(__builtin_elementwise_max(__builtin_elementwise_min(middle + least_of(along) * size * way, full), none),
            __builtin_elementwise_max(__builtin_elementwise_min(middle + most_of(along) * size * way, full), none), e);
    const Levels la = {e[0].c[0], e[0].c[1], e[0].c[2], e[0].c[3]}, lb = {e[1].c[0], e[1].c[1], e[1].c[2], e[1].c[3]};
    const Color start = __builtin_convertvector(la * 2 + e[0].low, Color), step = __builtin_convertvector(lb * 2 + e[1].low, Color) - start;
    const float span = total(step * step);
    uint64_t tones = 0;
    if (span > 0) {
        const Color by = step * (64 / span), gap = (middle - start) * by;
        Row t = v[0] * by.x + v[1] * by.y + v[2] * by.z + (total(gap) + 0.5f);
        if (kChannels == 4) t += v[3] * by.w;
        const Row last = 64, first = 0;
        const Ints w = __builtin_convertvector(__builtin_elementwise_max(__builtin_elementwise_min(t, last), first), Ints);
        tones = pack((w * 15 + 26) >> 6);
    }
    write(e[0], e[1], tones, out);
}

}

void bc7_encode(const uint32_t px[16], uint8_t out[16]) {
    Pixels p;
    memcpy(&p, px, sizeof p);
    uint32_t differ = 0, solid = px[0];
    for (int i = 1; i < 16; i++) differ |= px[i] ^ px[0], solid &= px[i];
    const bool opaque = solid >> 24 == 255;
    Row v[4];
    if (opaque) {
        for (int c = 0; c < 3; c++) v[c] = __builtin_convertvector(p >> static_cast<uint32_t>(16 - 8 * c) & 255u, Row);
        v[3] = 255;
    } else {
        straight(p, v);
    }
    if (!differ) return flat(Color{v[0].s0, v[1].s0, v[2].s0, v[3].s0}, out);
    return opaque ? shaded<3>(v, out) : shaded<4>(v, out);
}

void bc7_decode(const uint8_t in[16], uint32_t px[16]) {
    Bits r{};
    memcpy(r.v, in, 16);
    r.at = 7;
    End e[2];
    for (int c = 0; c < 4; c++) e[0].c[c] = static_cast<int>(r.get(7)), e[1].c[c] = static_cast<int>(r.get(7));
    e[0].low = static_cast<int>(r.get(1)), e[1].low = static_cast<int>(r.get(1));
    for (int i = 0; i < 16; i++) {
        const int w = kWeight[r.get(i ? 4 : 3)];
        uint32_t p = 0;
        for (int c = 0; c < 4; c++) {
            const uint32_t v = static_cast<uint32_t>((value(e[0], c) * (64 - w) + value(e[1], c) * w + 32) >> 6);
            p |= v << (c == 3 ? 24 : 16 - 8 * c);
        }
        px[i] = p;
    }
}

}
}
