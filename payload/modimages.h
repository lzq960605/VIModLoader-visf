#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wsign-compare"
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_ASSERT(x) ((void)0)
#define STBI_MAX_DIMENSIONS 4096
#include "../ref/stb/stb_image.h"
#pragma clang diagnostic pop

enum { IMG_CELL_W = 160, IMG_CELL_H = 92, IMG_UNIT = 32, IMG_CUTOUT_SIDE = 256, IMG_STRIP_SIDE = 480, IMG_LETTER_SIDE = 64, IMG_LETTERS_MIN = 60, IMG_LETTER_WIDTHS = 5 };
enum { IMG_SEEN = 4, IMG_SHOWN = 32, IMG_SOLID = 240, IMG_KIND_OPAQUE = 1, IMG_KIND_SOFT = 3, IMG_HEAD = 16 };

struct ModImage { uint16_t w, h; uint32_t kind, size; uint8_t* body; };

static uint64_t img_path_hash(const char* path) {
    uint64_t h = 14695981039346656037ull;
    char last = '/';
    for (; *path; path++) {
        char c = *path == '\\' ? '/' : *path;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if (c == '/' && last == '/') continue;
        h = (h ^ (uint8_t)c) * 1099511628211ull;
        last = c;
    }
    return h;
}

static float img_lanczos(float x) {
    if (x == 0.f) return 1.f;
    if (x <= -3.f || x >= 3.f) return 0.f;
    const float p = 3.14159265f * x;
    return 3.f * sinf(p) * sinf(p / 3.f) / (p * p);
}
static int img_squeeze(const float* from, int in, int in_step, int in_next, float* to, int out, int out_step, int out_next, int lines) {
    const float scale = (float)in / (float)out, wide = scale > 1.f ? scale : 1.f, reach = 3.f * wide;
    float* const w = malloc(sizeof(float) * ((size_t)(2 * reach) + 3));
    if (!w) return -1;
    for (int o = 0; o < out; o++) {
        const float mid = ((float)o + 0.5f) * scale;
        int a = (int)(mid - reach + 0.5f), b = (int)(mid + reach + 0.5f);
        a = a < 0 ? 0 : a, b = b > in ? in : b;
        float total = 0.f;
        for (int i = a; i < b; i++) total += w[i - a] = img_lanczos(((float)i + 0.5f - mid) / wide);
        for (int l = 0; l < lines; l++) {
            float sum[4] = {0};
            for (int i = a; i < b; i++)
                for (int c = 0; c < 4; c++) sum[c] += w[i - a] * from[4 * ((size_t)l * in_next + (size_t)i * in_step) + c];
            for (int c = 0; c < 4; c++) to[4 * ((size_t)l * out_next + (size_t)o * out_step) + c] = sum[c] / total;
        }
    }
    free(w);
    return 0;
}
static float* img_resize(const uint8_t* px, int iw, int ih, int w, int h) {
    float* const in = malloc(sizeof(float) * 4 * (size_t)iw * ih);
    float* const half = malloc(sizeof(float) * 4 * (size_t)w * ih);
    float* const out = malloc(sizeof(float) * 4 * (size_t)w * h);
    int ok = in && half && out;
    for (size_t i = 0; ok && i < (size_t)iw * ih; i++) {
        const float a = px[4 * i + 3] / 255.f;
        for (int c = 0; c < 3; c++) in[4 * i + c] = px[4 * i + c] * a;
        in[4 * i + 3] = a;
    }
    ok = ok && !img_squeeze(in, iw, 1, iw, half, w, 1, w, ih) && !img_squeeze(half, ih, w, 1, out, h, w, 1, w);
    for (size_t i = 0; ok && i < (size_t)w * h; i++) {
        float* const p = out + 4 * i;
        const float a = p[3] < 0.f ? 0.f : p[3] > 1.f ? 1.f : p[3];
        for (int c = 0; c < 3; c++) {
            const float v = a > 0.f ? p[c] / a : 0.f;
            p[c] = v < 0.f ? 0.f : v > 255.f ? 255.f : v;
        }
        p[3] = a * 255.f;
    }
    free(in), free(half);
    if (!ok) free(out);
    return ok ? out : 0;
}

static uint32_t img_565(const float* c) {
    static const float kTop[3] = {31.f, 63.f, 31.f};
    uint32_t q[3];
    for (int i = 0; i < 3; i++) q[i] = (uint32_t)((c[i] < 0.f ? 0.f : c[i] > 255.f ? 255.f : c[i]) * kTop[i] / 255.f + 0.5f);
    return q[0] << 11 | q[1] << 5 | q[2];
}
static void img_from565(uint32_t v, float* c) {
    c[0] = (float)(v >> 11 & 31) * 255.f / 31.f, c[1] = (float)(v >> 5 & 63) * 255.f / 63.f, c[2] = (float)(v & 31) * 255.f / 31.f;
}
static void img_block(const float px[16][3], const uint8_t seen[16], uint8_t out[8]) {
    float mean[3] = {0}, cov[3][3] = {{0}}, axis[3] = {1.f, 1.f, 1.f}, lo = 0.f, hi = 0.f;
    int n = 0;
    for (int i = 0; i < 16; i++)
        if (seen[i]) { n++; for (int c = 0; c < 3; c++) mean[c] += px[i][c]; }
    for (int c = 0; c < 3; c++) mean[c] /= (float)(n ? n : 1);
    for (int i = 0; i < 16; i++)
        for (int a = 0; seen[i] && a < 3; a++)
            for (int b = 0; b < 3; b++) cov[a][b] += (px[i][a] - mean[a]) * (px[i][b] - mean[b]);
    for (int turn = 0; turn < 8; turn++) {
        float next[3], size = 0.f;
        for (int a = 0; a < 3; a++) next[a] = cov[a][0] * axis[0] + cov[a][1] * axis[1] + cov[a][2] * axis[2] + 1e-9f, size += next[a] * next[a];
        size = sqrtf(size);
        for (int a = 0; a < 3; a++) axis[a] = size > 0.f ? next[a] / size : 0.577f;
    }
    for (int i = 0; i < 16; i++) {
        float t = 0.f;
        for (int c = 0; seen[i] && c < 3; c++) t += (px[i][c] - mean[c]) * axis[c];
        lo = t < lo ? t : lo, hi = t > hi ? t : hi;
    }
    float top[3], low[3], pal[4][3];
    for (int c = 0; c < 3; c++) top[c] = mean[c] + hi * axis[c], low[c] = mean[c] + lo * axis[c];
    const uint32_t x = img_565(top), y = img_565(low), big = x > y ? x : y, small = x > y ? y : x;
    const int holes = n < 16;
    const uint32_t c0 = holes ? small : big, c1 = holes ? big : small;
    img_from565(c0, pal[0]), img_from565(c1, pal[1]);
    for (int c = 0; c < 3; c++) {
        pal[2][c] = holes ? (pal[0][c] + pal[1][c]) / 2.f : (2.f * pal[0][c] + pal[1][c]) / 3.f;
        pal[3][c] = (pal[0][c] + 2.f * pal[1][c]) / 3.f;
    }
    uint32_t bits = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t best = 0;
        float least = 1e30f;
        for (uint32_t k = 0; seen[i] && c0 != c1 && k < (holes ? 3u : 4u); k++) {
            float d = 0.f;
            for (int c = 0; c < 3; c++) d += (px[i][c] - pal[k][c]) * (px[i][c] - pal[k][c]);
            if (d < least) least = d, best = k;
        }
        bits |= (seen[i] ? best : 3u) << (2 * i);
    }
    const uint32_t colours = c0 | c1 << 16;
    memcpy(out, &colours, 4), memcpy(out + 4, &bits, 4);
}
static void img_blocks(const float* px, int stride, int x, int y, int w, int h, int bw, int bh, float least, int edge, uint8_t* out) {
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++, out += 8) {
            float block[16][3] = {{0}};
            uint8_t seen[16] = {0};
            for (int i = 0; i < 16; i++) {
                int px_x = bx * 4 + i % 4, px_y = by * 4 + i / 4;
                if (edge) px_x = px_x < w ? px_x : w - 1, px_y = px_y < h ? px_y : h - 1;
                if (px_x >= w || px_y >= h) continue;
                const float* const p = px + 4 * ((size_t)(y + px_y) * stride + x + px_x);
                memcpy(block[i], p, sizeof block[i]);
                seen[i] = edge || p[3] >= least;
            }
            img_block(block, seen, out);
        }
}

static const int kImgWeight[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
struct ImgEnd { int c[4], low; };
static float img_level(float v) { return v < 0.f ? 0.f : v > 255.f ? 255.f : v; }
static struct ImgEnd img_end(const float v[4]) {
    struct ImgEnd best = {{0}, 0};
    float least = 1e30f;
    for (int low = 0; low < 2; low++) {
        struct ImgEnd e = {{0}, low};
        float off = 0.f;
        if ((v[3] >= 254.5f && !low) || (v[3] <= 0.5f && low)) continue;
        for (int c = 0; c < 4; c++) {
            const float q = (v[c] - (float)low) / 2.f + 0.5f;
            e.c[c] = q < 0.f ? 0 : q > 127.f ? 127 : (int)q;
            off += ((float)(e.c[c] * 2 + low) - v[c]) * ((float)(e.c[c] * 2 + low) - v[c]);
        }
        if (off < least) least = off, best = e;
    }
    return best;
}
static float img_fit(const float px[16][4], const struct ImgEnd* a, const struct ImgEnd* b, uint8_t index[16]) {
    float tone[16][4], total = 0.f;
    for (int k = 0; k < 16; k++)
        for (int c = 0; c < 4; c++) tone[k][c] = (float)(((a->c[c] * 2 + a->low) * (64 - kImgWeight[k]) + (b->c[c] * 2 + b->low) * kImgWeight[k] + 32) >> 6);
    for (int i = 0; i < 16; i++) {
        float least = 1e30f;
        for (int k = 0; k < 16; k++) {
            float d = 0.f;
            for (int c = 0; c < 4; c++) d += (px[i][c] - tone[k][c]) * (px[i][c] - tone[k][c]);
            if (d < least) least = d, index[i] = (uint8_t)k;
        }
        total += least;
    }
    return total;
}
static void img_soft_block(float px[16][4], uint8_t out[16]) {
    float mean[4] = {0}, seen[3] = {0}, weight = 0.f, cov[4][4] = {{0}}, axis[4] = {1.f, 1.f, 1.f, 1.f}, lo = 0.f, hi = 0.f;
    for (int i = 0; i < 16; i++) {
        for (int c = 0; c < 3; c++) seen[c] += px[i][c] * px[i][3];
        weight += px[i][3];
    }
    for (int i = 0; i < 16; i++)
        for (int c = 0; px[i][3] <= 0.5f && c < 3; c++) px[i][c] = weight > 0.f ? seen[c] / weight : 0.f;
    for (int i = 0; i < 16; i++) for (int c = 0; c < 4; c++) mean[c] += px[i][c] / 16.f;
    for (int i = 0; i < 16; i++)
        for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) cov[a][b] += (px[i][a] - mean[a]) * (px[i][b] - mean[b]);
    for (int c = 1, most = 0; c < 4; c++)
        if (cov[c][c] > cov[most][most]) { most = c; for (int k = 0; k < 4; k++) axis[k] = cov[c][k]; }
    for (int turn = 0; turn < 8; turn++) {
        float next[4], size = 0.f;
        for (int a = 0; a < 4; a++) {
            next[a] = 1e-9f;
            for (int b = 0; b < 4; b++) next[a] += cov[a][b] * axis[b];
            size += next[a] * next[a];
        }
        size = sqrtf(size);
        for (int a = 0; a < 4; a++) axis[a] = size > 0.f ? next[a] / size : 0.5f;
    }
    for (int i = 0; i < 16; i++) {
        float t = 0.f;
        for (int c = 0; c < 4; c++) t += (px[i][c] - mean[c]) * axis[c];
        lo = t < lo ? t : lo, hi = t > hi ? t : hi;
    }
    float ends[2][4], least = 1e30f;
    for (int c = 0; c < 4; c++) ends[0][c] = img_level(mean[c] + lo * axis[c]), ends[1][c] = img_level(mean[c] + hi * axis[c]);
    struct ImgEnd a = {{0}, 0}, b = {{0}, 0};
    uint8_t index[16] = {0};
    for (int turn = 0; turn < 3; turn++) {
        const struct ImgEnd e0 = img_end(ends[0]), e1 = img_end(ends[1]);
        uint8_t now[16];
        const float off = img_fit(px, &e0, &e1, now);
        if (off < least) least = off, a = e0, b = e1, memcpy(index, now, 16);
        float aa = 0.f, ab = 0.f, bb = 0.f, pa[4] = {0}, pb[4] = {0};
        for (int i = 0; i < 16; i++) {
            const float u = (float)kImgWeight[now[i]] / 64.f;
            aa += (1.f - u) * (1.f - u), ab += u * (1.f - u), bb += u * u;
            for (int c = 0; c < 4; c++) pa[c] += (1.f - u) * px[i][c], pb[c] += u * px[i][c];
        }
        const float det = aa * bb - ab * ab;
        if (det < 1e-4f) break;
        for (int c = 0; c < 4; c++) ends[0][c] = img_level((bb * pa[c] - ab * pb[c]) / det), ends[1][c] = img_level((aa * pb[c] - ab * pa[c]) / det);
    }
    if (index[0] > 7) {
        const struct ImgEnd t = a;
        a = b, b = t;
        for (int i = 0; i < 16; i++) index[i] = (uint8_t)(15 - index[i]);
    }
    uint64_t v[2] = {1u << 6 | (uint64_t)a.low << 63, (uint64_t)b.low | (uint64_t)index[0] << 1};
    for (int c = 0; c < 4; c++) v[0] |= (uint64_t)(a.c[c] | b.c[c] << 7) << (7 + 14 * c);
    for (int i = 1; i < 16; i++) v[1] |= (uint64_t)index[i] << (4 * i);
    memcpy(out, v, 16);
}
static void img_soft_blocks(const float* px, int stride, int x, int y, int w, int h, int bw, int bh, uint8_t* out) {
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++, out += 16) {
            float block[16][4] = {{0}};
            for (int i = 0; i < 16; i++) {
                const int px_x = bx * 4 + i % 4, px_y = by * 4 + i / 4;
                if (px_x < w && px_y < h) memcpy(block[i], px + 4 * ((size_t)(y + px_y) * stride + x + px_x), sizeof block[i]);
            }
            img_soft_block(block, out);
        }
}

static int img_round(float v) { return (int)(v + 0.5f); }
static int img_least(int a, int b) { return a < b ? a : b; }
static int img_most(int a, int b) { return a > b ? a : b; }

static int img_opacity(const float* px, int stride, int x, int y, int w, int h) {
    int count[256] = {0}, shown = 0, solid = 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            const int a = (int)px[4 * ((size_t)(y + j) * stride + x + i) + 3];
            if (a >= IMG_SHOWN) count[a]++, shown++, solid += a >= IMG_SOLID;
        }
    if (!shown || solid * 10 >= shown) return 255;
    int a = 0;
    for (int before = 0; a < 255 && (before += count[a]) * 2 <= shown;) a++;
    return a;
}

static float img_snug(int w, int h) {
    const int across = (w + IMG_UNIT - 1) / IMG_UNIT, down = (h + IMG_UNIT - 1) / IMG_UNIT;
    int least = across * down;
    float best = 1.f;
    for (int a = across - 1; a <= across; a++)
        for (int d = down - 1; d <= down; d++) {
            const float kw = (float)(a * IMG_UNIT - 2) / (float)w, kh = (float)(d * IMG_UNIT - 2) / (float)h;
            const float both = kw < kh ? kw : kh, k = both < 1.f ? both : 1.f;
            if (!a || !d || k < 0.78f || a * d > least || (a * d == least && (least == across * down || k <= best))) continue;
            least = a * d, best = k;
        }
    return best;
}

static int img_cutout(const uint8_t* px, int iw, int ih, int side, struct ModImage* out) {
    int x0 = iw, y0 = ih, x1 = 0, y1 = 0;
    for (int y = 0; y < ih; y++)
        for (int x = 0; x < iw; x++)
            if (px[4 * ((size_t)y * iw + x) + 3] >= IMG_SEEN) x0 = img_least(x0, x), y0 = img_least(y0, y), x1 = img_most(x1, x + 1), y1 = img_most(y1, y + 1);
    if (x1 <= x0) return -1;
    const int far = img_most(x1 - x0, y1 - y0), thin = img_least(x1 - x0, y1 - y0);
    if (side == IMG_CUTOUT_SIDE && (float)thin * img_least(far, IMG_STRIP_SIDE) <= (float)(IMG_UNIT - 2) * (float)far) side = IMG_STRIP_SIDE;
    const float wanted = (float)side / (float)far, fits = wanted < 1.f ? wanted : 1.f;
    const float k = fits * img_snug((int)ceilf((float)(x1 - x0) * fits), (int)ceilf((float)(y1 - y0) * fits));
    const int fw = img_most(1, img_round((float)iw * k)), fh = img_most(1, img_round((float)ih * k));
    const int x = (int)((float)x0 * k), y = (int)((float)y0 * k);
    const int w = img_least(img_least(x + side, fw), img_round((float)x1 * k) + 1) - x, h = img_least(img_least(y + side, fh), img_round((float)y1 * k) + 1) - y;
    float* const full = w > 0 && h > 0 ? img_resize(px, iw, ih, fw, fh) : 0;
    if (!full) return -1;
    const int bw = (w + 3) / 4, bh = (h + 3) / 4, opacity = img_opacity(full, fw, x, y, w, h);
    const uint32_t units_w = (uint32_t)(w + IMG_UNIT - 1) / IMG_UNIT, units_h = (uint32_t)(h + IMG_UNIT - 1) / IMG_UNIT;
    *out = (struct ModImage){(uint16_t)fw, (uint16_t)fh, IMG_KIND_SOFT | units_w << 16 | units_h << 24, IMG_HEAD + (uint32_t)(bw * bh) * 16, 0};
    out->body = calloc(1, out->size);
    if (out->body) {
        const uint16_t place[4] = {(uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h};
        memcpy(out->body, place, sizeof place);
        out->body[8] = 255, out->body[9] = (uint8_t)opacity;
        img_soft_blocks(full, fw, x, y, w, h, bw, bh, out->body + IMG_HEAD);
    }
    free(full);
    return out->body ? 0 : -1;
}

static int img_opaque(const uint8_t* px, int iw, int ih, struct ModImage* out) {
    const float kw = (float)IMG_CELL_W / (float)iw, kh = (float)IMG_CELL_H / (float)ih;
    float k = kw < kh ? kw : kh;
    k = k < 1.f ? k : 1.f;
    const int w = img_most(1, img_round((float)iw * k)), h = img_most(1, img_round((float)ih * k));
    float* const full = img_resize(px, iw, ih, w, h);
    if (!full) return -1;
    *out = (struct ModImage){(uint16_t)w, (uint16_t)h, IMG_KIND_OPAQUE, IMG_CELL_W / 4 * (IMG_CELL_H / 4) * 8, 0};
    out->body = malloc(out->size);
    if (out->body) img_blocks(full, w, 0, 0, w, h, IMG_CELL_W / 4, IMG_CELL_H / 4, 0.f, 1, out->body);
    free(full);
    return out->body ? 0 : -1;
}

static int img_encode(const uint8_t* file, size_t len, int side, struct ModImage* out) {
    int w = 0, h = 0, n = 0, clear = 0;
    uint8_t* const px = len <= INT32_MAX ? stbi_load_from_memory(file, (int)len, &w, &h, &n, 4) : 0;
    if (!px) return -1;
    for (size_t i = 0; !clear && i < (size_t)w * h; i++) clear = px[4 * i + 3] < IMG_SOLID;
    const int st = clear ? img_cutout(px, w, h, side, out) : img_opaque(px, w, h, out);
    stbi_image_free(px);
    return st;
}
