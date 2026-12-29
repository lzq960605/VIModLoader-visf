#include "bc1.h"

#include <string.h>

namespace vp {
namespace ui {
namespace {

int pack565(const int c[3]) { return (c[0] * 31 + 127) / 255 << 11 | (c[1] * 63 + 127) / 255 << 5 | (c[2] * 31 + 127) / 255; }
void unpack565(int v, int c[3]) { c[0] = (v >> 11) * 255 / 31, c[1] = (v >> 5 & 63) * 255 / 63, c[2] = (v & 31) * 255 / 31; }

}

void bc1_encode(const uint32_t px[16], uint32_t seen, uint8_t out[8]) {
    const int least_seen = static_cast<int>(seen);
    struct { int c[3], a; } p[16];
    for (int i = 0; i < 16; i++) p[i] = {{static_cast<int>(px[i] >> 16 & 255), static_cast<int>(px[i] >> 8 & 255), static_cast<int>(px[i] & 255)}, static_cast<int>(px[i] >> 24)};
    int far = -1, a = 0, b = 0;
    bool holes = false;
    for (int i = 0; i < 16; i++) {
        holes = holes || p[i].a < least_seen;
        for (int j = i; j < 16 && p[i].a >= least_seen; j++) {
            if (p[j].a < least_seen) continue;
            int d = 0;
            for (int c = 0; c < 3; c++) d += (p[i].c[c] - p[j].c[c]) * (p[i].c[c] - p[j].c[c]);
            if (d > far) far = d, a = i, b = j;
        }
    }
    int c0 = pack565(p[a].c), c1 = pack565(p[b].c);
    if ((c0 < c1) != holes) { const int t = c0; c0 = c1, c1 = t; }
    const bool four = c0 > c1;
    int tone[4][3];
    unpack565(c0, tone[0]), unpack565(c1, tone[1]);
    for (int c = 0; c < 3; c++) {
        tone[2][c] = four ? (2 * tone[0][c] + tone[1][c]) / 3 : (tone[0][c] + tone[1][c]) / 2;
        tone[3][c] = (tone[0][c] + 2 * tone[1][c]) / 3;
    }
    uint32_t bits = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t best = 3;
        int off = 1 << 30;
        for (uint32_t k = 0; k < (four ? 4u : 3u) && p[i].a >= least_seen; k++) {
            int d = 0;
            for (int c = 0; c < 3; c++) d += (p[i].c[c] - tone[k][c]) * (p[i].c[c] - tone[k][c]);
            if (d < off) off = d, best = k;
        }
        bits |= best << (2 * i);
    }
    const uint16_t ends[2] = {static_cast<uint16_t>(c0), static_cast<uint16_t>(c1)};
    memcpy(out, ends, 4), memcpy(out + 4, &bits, 4);
}

void bc1_decode(const uint8_t in[8], uint32_t px[16]) {
    uint16_t ends[2];
    uint32_t bits, tones[4] = {};
    memcpy(ends, in, 4), memcpy(&bits, in + 4, 4);
    int a[3], b[3];
    unpack565(ends[0], a), unpack565(ends[1], b);
    const bool four = ends[0] > ends[1];
    const auto tone = [&](int of_a, int of_b) {
        uint32_t v = 255;
        for (int c = 0; c < 3; c++) v = v << 8 | static_cast<uint32_t>((a[c] * of_a + b[c] * of_b) / (of_a + of_b));
        return v;
    };
    tones[0] = tone(1, 0), tones[1] = tone(0, 1), tones[2] = four ? tone(2, 1) : tone(1, 1), tones[3] = four ? tone(1, 2) : 0;
    for (int i = 0; i < 16; i++) px[i] = tones[bits >> (2 * i) & 3];
}

}
}
