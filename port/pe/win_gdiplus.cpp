#include <math.h>
#include <smmintrin.h>
#include <stdio.h>

#include "../web/picture.h"
#include "gdip.h"
#include "host_api.h"
#include "win.h"

namespace vp {
namespace pe {
namespace gdip {

bool readable(const void* p) { return host_readable(reinterpret_cast<uint64_t>(p), sizeof(uint32_t)); }

namespace {
uint32_t times(uint32_t p, uint32_t k) {
    constexpr uint32_t kPair = 0xff00ff, kHalf = 0x800080;
    uint32_t a = (p & kPair) * k + kHalf, b = (p >> 8 & kPair) * k + kHalf;
    a = (a + (a >> 8 & kPair)) >> 8 & kPair, b = (b + (b >> 8 & kPair)) & ~kPair;
    return a | b;
}
uint32_t over(uint32_t below, uint32_t p) { return p + times(below, 255 - (p >> 24)); }
constexpr int kRowsBetween = 8;

void over_eight(uint32_t* row, uint32_t p) {
    const __m128i color = _mm_set1_epi32(static_cast<int>(p)), k = _mm_set1_epi16(static_cast<int16_t>(255 - (p >> 24))), half = _mm_set1_epi16(128), none = _mm_setzero_si128();
    const auto part = [&](__m128i v) {
        v = _mm_add_epi16(_mm_mullo_epi16(v, k), half);
        return _mm_srli_epi16(_mm_add_epi16(v, _mm_srli_epi16(v, 8)), 8);
    };
    for (int i = 0; i < 8; i += 4) {
        __m128i* const at = reinterpret_cast<__m128i*>(row + i);
        const __m128i below = _mm_loadu_si128(at);
        _mm_storeu_si128(at, _mm_add_epi32(color, _mm_packus_epi16(part(_mm_unpacklo_epi8(below, none)), part(_mm_unpackhi_epi8(below, none)))));
    }
}
void pour(uint32_t* row, int n, const uint8_t* cover, const uint8_t* clip, uint32_t color) {
    constexpr uint64_t kFull = ~0ull;
    for (int x = 0; x < n;) {
        uint64_t some = 0, most = kFull;
        const bool eight = x + 8 <= n;
        if (eight) memcpy(&some, cover + x, 8);
        if (eight && clip) memcpy(&most, clip + x, 8);
        if (eight && (!some || !most)) { x += 8; continue; }
        if (some == kFull && most == kFull) {
            if (color >> 24 == 255) for (int i = 0; i < 8; i++) row[x + i] = color;
            else over_eight(row + x, color);
            x += 8;
            continue;
        }
        for (const int end = eight ? x + 8 : n; x < end; x++) {
            const uint32_t k = clip ? (cover[x] * clip[x] + 127u) / 255 : cover[x];
            if (!k) continue;
            const uint32_t p = k == 255 ? color : times(color, k);
            row[x] = p >> 24 == 255 ? p : over(row[x], p);
        }
    }
}
}

uint32_t multiplied(uint32_t argb) { return (times(argb, argb >> 24) & 0xffffff) | (argb & 0xff000000); }

void paint(const Graphics& g, const web::Mask& m, int at_x, int at_y, const Ink& ink, bool rest, int x0, int x1) {
    const int left = m.x + at_x, top = m.y + at_y;
    int a = left > x0 ? left : x0, b = left + m.w < x1 ? left + m.w : x1, c = top > 0 ? top : 0, d = top + m.h < g.to.h ? top + m.h : g.to.h;
    a = a > 0 ? a : 0, b = b < g.to.w ? b : g.to.w;
    if (g.clipped) {
        a = a > g.clip.x ? a : g.clip.x, b = b < g.clip.x + g.clip.w ? b : g.clip.x + g.clip.w;
        c = c > g.clip.y ? c : g.clip.y, d = d < g.clip.y + g.clip.h ? d : g.clip.y + g.clip.h;
    }
    for (int y = c; y < d && a < b; y++) {
        if (rest && (y & (kRowsBetween - 1)) == 0) thread_breathe();
        const uint8_t* const cover = &m.cover[static_cast<size_t>(y - top) * static_cast<size_t>(m.w)];
        const uint8_t* const clip = g.clipped ? &g.clip.cover[static_cast<size_t>(y - g.clip.y) * static_cast<size_t>(g.clip.w)] : nullptr;
        uint32_t* const row = g.to.px + static_cast<int64_t>(y) * g.to.stride;
        constexpr int kAtOnce = 256;
        uint32_t colors[kAtOnce];
        for (int from = a, to; ink.line && from < b; from = to) {
            to = from + kAtOnce < b ? from + kAtOnce : b;
            int first = from, last = to;
            while (first < last && !(cover[first - left] && (!clip || clip[first - g.clip.x]))) first++;
            while (last > first && !(cover[last - 1 - left] && (!clip || clip[last - 1 - g.clip.x]))) last--;
            if (first < last) ink.line(ink.user, first, y, last - first, colors);
            for (int x = first; x < last; x++) {
                const uint32_t k = clip ? (cover[x - left] * clip[x - g.clip.x] + 127u) / 255 : cover[x - left], p = k == 255 ? colors[x - first] : times(colors[x - first], k);
                row[x] = p >> 24 == 255 ? p : over(row[x], p);
            }
        }
        if (!ink.line && !ink.at) pour(row + a, b - a, cover + (a - left), clip ? clip + (a - g.clip.x) : nullptr, ink.solid);
        for (int x = a; !ink.line && ink.at && x < b; x++) {
            uint32_t k = cover[x - left];
            if (clip) k = (k * clip[x - g.clip.x] + 127) / 255;
            if (!k) continue;
            const uint32_t color = ink.at(ink.user, x, y), p = k == 255 ? color : times(color, k);
            row[x] = p >> 24 == 255 ? p : over(row[x], p);
        }
    }
}
void fill(const Graphics& g, const web::Path& p, const Ink& ink, bool odd) {
    web::Mask m;
    if (p.pts.empty()) return;
    web::fill(p, 0, 0, g.to.w, g.to.h, &m, odd);
    if (m.w) paint(g, m, 0, 0, ink, true);
}

namespace {

struct Shape : Thing { web::Path path; bool odd = true; };
struct Pen : Thing { uint32_t color; float width; };
struct Image : Thing {
    Bits bits{};
    bool own = false, straight = false;
    std::string file;
    ~Image() { if (own) free(bits.px); }
};
struct Attributes : Thing {};

web::Path placed(const web::Path& p, const web::Matrix& m) {
    web::Path out = p;
    for (web::Pt& q : out.pts) q = m.at(q.x, q.y);
    return out;
}

int GdiplusStartup(uint64_t* token, const void*, void*) { return token ? (*token = 1, kOk) : kBadParameter; }
void GdiplusShutdown(uint64_t) {}

int GdipCreatePath(int mode, void** out) {
    Shape* const s = new Shape;
    s->odd = mode == 0;
    return give(s, Is::Path, out);
}
int GdipDeletePath(void* p) { return drop<Shape>(p, Is::Path); }
bool open_figure(const web::Path& p) { return !p.pts.empty() && (p.ends.empty() || p.ends.back() != p.pts.size()); }
void go(web::Path* p, web::Pt to) { open_figure(*p) ? p->line(to) : p->move(to); }
int GdipAddPathArc(void* h, float x, float y, float w, float height, float from, float sweep) {
    Shape* const s = as<Shape>(h, Is::Path);
    if (!s) return kBadParameter;
    constexpr float kRadian = 3.14159265f / 180;
    const float rx = w / 2, ry = height / 2, turn = sweep > 360 ? 360 : sweep < -360 ? -360 : sweep;
    int n = static_cast<int>(sqrtf(fabsf(rx) + fabsf(ry)) * fabsf(turn) / 45) + 2;
    n = n > 96 ? 96 : n;
    for (int i = 0; i <= n; i++) {
        const float a = (from + turn * static_cast<float>(i) / static_cast<float>(n)) * kRadian;
        go(&s->path, {x + rx + rx * cosf(a), y + ry + ry * sinf(a)});
    }
    return kOk;
}
int GdipAddPathBezier(void* h, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4) {
    Shape* const s = as<Shape>(h, Is::Path);
    if (!s) return kBadParameter;
    go(&s->path, {x1, y1}), s->path.cubic({x2, y2}, {x3, y3}, {x4, y4});
    return kOk;
}
int GdipAddPathLine(void* h, float x1, float y1, float x2, float y2) {
    Shape* const s = as<Shape>(h, Is::Path);
    if (!s) return kBadParameter;
    go(&s->path, {x1, y1}), s->path.line({x2, y2});
    return kOk;
}
int GdipClosePathFigure(void* h) {
    Shape* const s = as<Shape>(h, Is::Path);
    return s ? s->path.close(), kOk : kBadParameter;
}

int GdipCreateSolidFill(uint32_t color, void** out) {
    Brush* const b = new Brush;
    b->color = color;
    return give(b, Is::Brush, out);
}
int GdipDeleteBrush(void* p) { return drop<Brush>(p, Is::Brush); }
int GdipCreatePen1(uint32_t color, float width, int, void** out) {
    Pen* const p = new Pen;
    p->color = color, p->width = width;
    return give(p, Is::Pen, out);
}
int GdipDeletePen(void* p) { return drop<Pen>(p, Is::Pen); }

int GdipGetImageGraphicsContext(void* image, void** out) {
    Image* const i = as<Image>(image, Is::Image);
    if (!i || !i->bits.px) return kBadParameter;
    Graphics* const g = new Graphics;
    g->to = i->bits;
    return give(g, Is::Graphics, out);
}
int GdipCreateFromHDC(void* dc, void** out) {
    Bits b;
    if (!dc_bits(dc, &b)) return kBadParameter;
    Graphics* const g = new Graphics;
    g->to = b;
    return give(g, Is::Graphics, out);
}
int GdipDeleteGraphics(void* p) { return drop<Graphics>(p, Is::Graphics); }
int GdipSetPixelOffsetMode(void* h, int mode) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    if (!g) return kBadParameter;
    g->shift = mode == 2 || mode == 4 ? 0.f : 0.5f;
    return kOk;
}
int quality(void* h, int) { return as<Graphics>(h, Is::Graphics) ? kOk : kBadParameter; }
int GdipFlush(void*, int) { return kOk; }

int GdipResetWorldTransform(void* h) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    return g ? g->world = {}, kOk : kBadParameter;
}
int transform(void* h, const web::Matrix& m, int after) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    if (!g) return kBadParameter;
    g->world = after ? m.then(g->world) : g->world.then(m);
    return kOk;
}
int GdipTranslateWorldTransform(void* h, float x, float y, int after) { return transform(h, {1, 0, 0, 1, x, y}, after); }
int GdipScaleWorldTransform(void* h, float x, float y, int after) { return transform(h, {x, 0, 0, y, 0, 0}, after); }
int GdipRotateWorldTransform(void* h, float degrees, int after) {
    const float a = degrees * 3.14159265f / 180, k = cosf(a), s = sinf(a);
    return transform(h, {k, s, -s, k, 0, 0}, after);
}

int GdipResetClip(void* h) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    return g ? g->clipped = false, g->clip = {}, kOk : kBadParameter;
}
int GdipSetClipPath(void* h, void* path, int mode) {
    enum { kReplace = 0, kIntersect = 1 };
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    const Shape* const s = as<Shape>(path, Is::Path);
    if (!g || !s) return kBadParameter;
    if (mode != kReplace && mode != kIntersect) {
        static bool told;
        if (!told) told = true, logf("[pe] GDI+: recorte combinado de otra forma (%d): se trata como interseccion", mode);
    }
    web::Mask m;
    if (!s->path.pts.empty()) web::fill(placed(s->path, g->device()), 0, 0, g->to.w, g->to.h, &m, s->odd);
    if (g->clipped && mode != kReplace)
        for (int y = 0; y < m.h; y++)
            for (int x = 0; x < m.w; x++) {
                const int u = m.x + x - g->clip.x, v = m.y + y - g->clip.y;
                const bool in = u >= 0 && v >= 0 && u < g->clip.w && v < g->clip.h;
                uint8_t& c = m.cover[static_cast<size_t>(y) * static_cast<size_t>(m.w) + static_cast<size_t>(x)];
                c = in ? static_cast<uint8_t>((c * g->clip.cover[static_cast<size_t>(v) * static_cast<size_t>(g->clip.w) + static_cast<size_t>(u)] + 127) / 255) : 0;
            }
    g->clipped = true, g->clip = static_cast<web::Mask&&>(m);
    return kOk;
}

void remember(Graphics* g, const web::Path& p, uint32_t color) {
    if (p.pts.empty()) return;
    Patch a{p.pts[0].x, p.pts[0].y, p.pts[0].x, p.pts[0].y, color};
    for (const web::Pt& q : p.pts) a.x0 = fminf(a.x0, q.x), a.y0 = fminf(a.y0, q.y), a.x1 = fmaxf(a.x1, q.x), a.y1 = fmaxf(a.y1, q.y);
    g->last = a;
}
int GdipFillPath(void* h, void* brush, void* path) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    const Brush* const b = as<Brush>(brush, Is::Brush);
    const Shape* const s = as<Shape>(path, Is::Path);
    if (!g || !b || !s) return kBadParameter;
    const web::Path there = placed(s->path, g->device());
    remember(g, there, b->color);
    fill(*g, there, {multiplied(b->color), nullptr, nullptr}, s->odd);
    return kOk;
}
int GdipFillRectangle(void* h, void* brush, float x, float y, float w, float height) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    const Brush* const b = as<Brush>(brush, Is::Brush);
    if (!g || !b) return kBadParameter;
    const web::Pt corners[4] = {{x, y}, {x + w, y}, {x + w, y + height}, {x, y + height}};
    web::Path p;
    p.piece(corners, 4);
    const web::Path there = placed(p, g->device());
    remember(g, there, b->color);
    fill(*g, there, {multiplied(b->color), nullptr, nullptr}, false);
    return kOk;
}
int GdipGraphicsClear(void* h, uint32_t color) {
    const Graphics* const g = as<Graphics>(h, Is::Graphics);
    if (!g) return kBadParameter;
    for (int y = 0; y < g->to.h; y++)
        for (int x = 0; x < g->to.w; x++) g->to.px[static_cast<int64_t>(y) * g->to.stride + x] = multiplied(color);
    return kOk;
}
float half_width(const Pen& p, const web::Matrix& m) {
    const float w = p.width * m.size() / 2;
    return w > 0.5f ? w : 0.5f;
}
int GdipDrawPath(void* h, void* pen, void* path) {
    const Graphics* const g = as<Graphics>(h, Is::Graphics);
    const Pen* const p = as<Pen>(pen, Is::Pen);
    const Shape* const s = as<Shape>(path, Is::Path);
    if (!g || !p || !s) return kBadParameter;
    const web::Matrix m = g->device();
    const float r = half_width(*p, m);
    web::Path line;
    web::stroke(placed(s->path, m), r, r, &line);
    fill(*g, line, {multiplied(p->color), nullptr, nullptr}, false);
    return kOk;
}
int GdipDrawLine(void* h, void* pen, float x1, float y1, float x2, float y2) {
    const Graphics* const g = as<Graphics>(h, Is::Graphics);
    const Pen* const p = as<Pen>(pen, Is::Pen);
    if (!g || !p) return kBadParameter;
    const web::Matrix m = g->device();
    const web::Pt a = m.at(x1, y1), b = m.at(x2, y2);
    const float dx = b.x - a.x, dy = b.y - a.y, n = sqrtf(dx * dx + dy * dy);
    if (n < 1e-4f) return kOk;
    const float r = half_width(*p, m) / n, nx = -dy * r, ny = dx * r;
    const web::Pt q[4] = {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
    web::Path line;
    line.piece(q, 4);
    fill(*g, line, {multiplied(p->color), nullptr, nullptr}, false);
    return kOk;
}

constexpr int kPremultiplied = 0xe200b, kStraight = 0x26200a, kNoAlpha = 0x22009;
int GdipCreateBitmapFromScan0(int w, int h, int stride, int format, uint8_t* pixels, void** out) {
    if (w <= 0 || h <= 0 || (format != kPremultiplied && format != kStraight && format != kNoAlpha) || (pixels && (stride < w * 4 || stride % 4))) {
        logf("[pe] GDI+: mapa de bits de %dx%d, formato %x, sin sitio aqui", w, h, format);
        return kBadParameter;
    }
    Image* const i = new Image;
    i->own = !pixels, i->straight = format == kStraight;
    i->bits = {pixels ? reinterpret_cast<uint32_t*>(pixels) : static_cast<uint32_t*>(calloc(static_cast<size_t>(w) * static_cast<size_t>(h), 4)), w, h, pixels ? stride / 4 : w};
    if (!i->bits.px) return delete i, kNoMemory;
    return give(i, Is::Image, out);
}
int GdipLoadImageFromFile(const wchar_t* name, void** out) {
    char path[kPathMax];
    if (!name || !local_path(name, path, sizeof path)) return kNoFile;
    FILE* const f = fopen(path, "rb");
    if (!f) return kNoFile;
    Image* const i = new Image;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size > 0) i->file.resize(static_cast<size_t>(size));
    const bool whole = size > 0 && fread(&i->file[0], 1, i->file.size(), f) == i->file.size();
    fclose(f);
    if (!whole || !web::picture_size(i->file, &i->bits.w, &i->bits.h)) {
        logf("[pe] GDI+: no se entiende la imagen %s", path);
        return delete i, kNoMemory;
    }
    return give(i, Is::Image, out);
}
int GdipSaveImageToFile(void*, const wchar_t*, const void*, const void*) { return kNotImplemented; }
int GdipDisposeImage(void* p) { return drop<Image>(p, Is::Image); }
int GdipGetImageWidth(void* p, uint32_t* out) { const Image* const i = as<Image>(p, Is::Image); return i && out ? *out = static_cast<uint32_t>(i->bits.w), kOk : kBadParameter; }
int GdipGetImageHeight(void* p, uint32_t* out) { const Image* const i = as<Image>(p, Is::Image); return i && out ? *out = static_cast<uint32_t>(i->bits.h), kOk : kBadParameter; }
bool unpacked(Image* i) {
    if (i->bits.px) return true;
    if (i->file.empty()) return false;
    std::string file;
    file.swap(i->file);
    int w = 0, h = 0;
    uint32_t* const px = web::picture_decode(file, &w, &h, &thread_breathe);
    if (!px) return logf("[pe] GDI+: imagen estropeada o sin memoria (%dx%d)", i->bits.w, i->bits.h), false;
    for (int y = 0; y < h; y++) {
        if ((y & (kRowsBetween - 1)) == 0) thread_breathe();
        for (uint32_t *p = px + static_cast<int64_t>(y) * w, *end = p + w; p < end; p++)
            *p = multiplied((*p & 0xff00ff00) | (*p & 0xff) << 16 | (*p >> 16 & 0xff));
    }
    i->bits = {px, w, h, w}, i->own = true;
    return true;
}

int GdipCreateImageAttributes(void** out) { return give(new Attributes, Is::Attributes, out); }
int GdipDisposeImageAttributes(void* p) { return drop<Attributes>(p, Is::Attributes); }
int GdipSetImageAttributesWrapMode(void* p, int, uint32_t, int) { return as<Attributes>(p, Is::Attributes) ? kOk : kBadParameter; }

struct Sample {
    Bits from;
    web::Matrix back;
    float x0, y0, x1, y1;
    int steps;
    bool straight;
    uint32_t pixel(int x, int y) const {
        const uint32_t p = from.px[static_cast<int64_t>(y) * from.stride + x];
        return straight ? multiplied(p) : p;
    }
    static int inside(float v, float a, float b) { return static_cast<int>(v < a ? a : v > b - 1 ? b - 1 : v); }
    uint32_t mean(int x, int y) const {
        uint32_t sum[4] = {};
        for (int v = 0; v < steps; v++)
            for (int u = 0; u < steps; u++) {
                const float n = static_cast<float>(steps);
                const web::Pt q = back.at(static_cast<float>(x) + (static_cast<float>(u) + 0.5f) / n, static_cast<float>(y) + (static_cast<float>(v) + 0.5f) / n);
                const uint32_t p = pixel(inside(q.x, x0, x1), inside(q.y, y0, y1));
                for (int c = 0; c < 4; c++) sum[c] += p >> (8 * c) & 255;
            }
        const uint32_t n = static_cast<uint32_t>(steps * steps);
        uint32_t out = 0;
        for (int c = 0; c < 4; c++) out |= (sum[c] + n / 2) / n << (8 * c);
        return out;
    }
    uint32_t between(int x, int y) const {
        const web::Pt q = back.at(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
        const float u = q.x - 0.5f, v = q.y - 0.5f, fu = floorf(u), fv = floorf(v);
        const int a = inside(fu, x0, x1), b = inside(fu + 1, x0, x1), c = inside(fv, y0, y1), d = inside(fv + 1, y0, y1);
        const uint32_t kx = static_cast<uint32_t>((u - fu) * 255 + 0.5f), ky = static_cast<uint32_t>((v - fv) * 255 + 0.5f);
        const uint32_t top = times(pixel(a, c), 255 - kx) + times(pixel(b, c), kx), low = times(pixel(a, d), 255 - kx) + times(pixel(b, d), kx);
        return times(top, 255 - ky) + times(low, ky);
    }
    std::vector<int> cols;
    std::vector<uint16_t> weights;
    int first = 0;
    void prepare(int from, int to) {
        first = from;
        for (int x = from; x < to; x++) {
            for (int u = 0; steps > 1 && u < steps; u++)
                cols.push_back(inside(back.a * (static_cast<float>(x) + (static_cast<float>(u) + 0.5f) / static_cast<float>(steps)) + back.e, x0, x1));
            if (steps > 1) continue;
            const float u = back.a * (static_cast<float>(x) + 0.5f) + back.e - 0.5f, fu = floorf(u);
            cols.push_back(inside(fu, x0, x1)), cols.push_back(inside(fu + 1, x0, x1));
            weights.push_back(static_cast<uint16_t>((u - fu) * 256 + 0.5f));
        }
    }
    const uint32_t* row(float y) const { return from.px + static_cast<int64_t>(inside(y, y0, y1)) * from.stride; }
    static __m128i load(uint32_t p) { return _mm_cvtepu8_epi16(_mm_cvtsi32_si128(static_cast<int>(p))); }
    static __m128i two(uint32_t p, uint32_t q) { return _mm_cvtepu8_epi16(_mm_set_epi32(0, 0, static_cast<int>(q), static_cast<int>(p))); }
    static __m128i mix(__m128i a, __m128i b, __m128i k) {
        const __m128i v = _mm_add_epi16(_mm_slli_epi16(a, 8), _mm_mullo_epi16(_mm_sub_epi16(b, a), k));
        return _mm_srli_epi16(_mm_add_epi16(v, _mm_set1_epi16(128)), 8);
    }
    void means(int x, int y, int n, uint32_t* out) const {
        const uint32_t* rows[8];
        for (int v = 0; v < steps; v++) rows[v] = row(back.d * (static_cast<float>(y) + (static_cast<float>(v) + 0.5f) / static_cast<float>(steps)) + back.f);
        const int all = steps * steps;
        const __m128i half = _mm_set1_epi16(static_cast<short>(all / 2)), one_of = _mm_set1_epi16(static_cast<short>((65536 + all - 1) / all));
        const int* c = &cols[static_cast<size_t>(x - first) * static_cast<size_t>(steps)];
        for (int i = 0; i < n; i++, c += steps) {
            __m128i sum = half;
            for (int v = 0; v < steps; v++)
                for (int u = 0; u < steps; u++) sum = _mm_add_epi16(sum, load(rows[v][c[u]]));
            const __m128i mean = _mm_mulhi_epu16(sum, one_of);
            out[i] = static_cast<uint32_t>(_mm_cvtsi128_si32(_mm_packus_epi16(mean, mean)));
        }
    }
    void neighbours(int x, int y, int n, uint32_t* out) const {
        const float v = back.d * (static_cast<float>(y) + 0.5f) + back.f - 0.5f, fv = floorf(v);
        const uint32_t *const top = row(fv), *const low = row(fv + 1);
        const __m128i down = _mm_set1_epi16(static_cast<short>((v - fv) * 256 + 0.5f));
        const size_t at = static_cast<size_t>(x - first);
        const int* c = &cols[at * 2];
        const uint16_t* k = &weights[at];
        for (int i = 0; i < n; i += 2, c += 4, k += 2) {
            const int* const d = i + 1 < n ? c + 2 : c;
            const uint16_t second = i + 1 < n ? k[1] : k[0];
            const __m128i across = _mm_unpacklo_epi64(_mm_set1_epi16(static_cast<short>(k[0])), _mm_set1_epi16(static_cast<short>(second)));
            const __m128i a = mix(two(top[c[0]], top[d[0]]), two(top[c[1]], top[d[1]]), across), b = mix(two(low[c[0]], low[d[0]]), two(low[c[1]], low[d[1]]), across);
            const __m128i p = _mm_packus_epi16(mix(a, b, down), _mm_setzero_si128());
            if (i + 1 < n) _mm_storel_epi64(reinterpret_cast<__m128i*>(out + i), p);
            else out[i] = static_cast<uint32_t>(_mm_cvtsi128_si32(p));
        }
    }
    static void line(const void* user, int x, int y, int n, uint32_t* out) {
        const Sample& s = *static_cast<const Sample*>(user);
        s.steps > 1 ? s.means(x, y, n, out) : s.neighbours(x, y, n, out);
    }
    static uint32_t at(const void* user, int x, int y) {
        const Sample& s = *static_cast<const Sample*>(user);
        return s.steps > 1 ? s.mean(x, y) : s.between(x, y);
    }
};
int GdipDrawImageRectRect(void* h, void* image, float x, float y, float w, float height, float sx, float sy, float sw, float sh, int, void*, void*, void*) {
    constexpr int kMostSteps = 8;
    const Graphics* const g = as<Graphics>(h, Is::Graphics);
    Image* const i = as<Image>(image, Is::Image);
    if (!g || !i) return kBadParameter;
    if (w == 0 || height == 0 || sw <= 0 || sh <= 0) return kOk;
    if (!unpacked(i)) return kNoMemory;
    const web::Matrix m = g->device().then({w / sw, 0, 0, height / sh, x - sx * w / sw, y - sy * height / sh});
    const float det = m.a * m.d - m.b * m.c;
    if (fabsf(det) < 1e-9f) return kOk;
    Sample s{i->bits, {m.d / det, -m.b / det, -m.c / det, m.a / det, (m.c * m.f - m.d * m.e) / det, (m.b * m.e - m.a * m.f) / det}, sx, sy, sx + sw, sy + sh, 1, i->straight, {}, {}};
    s.x0 = s.x0 > 0 ? floorf(s.x0) : 0, s.y0 = s.y0 > 0 ? floorf(s.y0) : 0;
    s.x1 = s.x1 < static_cast<float>(i->bits.w) ? ceilf(s.x1) : static_cast<float>(i->bits.w), s.y1 = s.y1 < static_cast<float>(i->bits.h) ? ceilf(s.y1) : static_cast<float>(i->bits.h);
    if (s.x1 <= s.x0 || s.y1 <= s.y0) return kOk;
    const float shrink = 1 / sqrtf(fabsf(det));
    s.steps = shrink <= 1.05f ? 1 : shrink >= kMostSteps ? kMostSteps : static_cast<int>(ceilf(shrink));
    const web::Pt corners[4] = {m.at(sx, sy), m.at(sx + sw, sy), m.at(sx + sw, sy + sh), m.at(sx, sy + sh)};
    web::Path area;
    area.piece(corners, 4);
    const bool quick = m.b == 0 && m.c == 0 && !i->straight;
    if (quick) {
        web::Rect r;
        area.bounds(&r);
        const float last = static_cast<float>(g->to.w), from = r.x < 0 ? 0 : r.x > last ? last : r.x, to = r.right() < 0 ? 0 : r.right() > last ? last : r.right();
        s.prepare(static_cast<int>(floorf(from)), static_cast<int>(ceilf(to)) + 1);
    }
    fill(*g, area, {0, &Sample::at, &s, quick ? &Sample::line : nullptr}, false);
    return kOk;
}
int GdipDrawImageRect(void* h, void* image, float x, float y, float w, float height) {
    const Image* const i = as<Image>(image, Is::Image);
    return i ? GdipDrawImageRectRect(h, image, x, y, w, height, 0, 0, static_cast<float>(i->bits.w), static_cast<float>(i->bits.h), 2, nullptr, nullptr, nullptr) : kBadParameter;
}

const Row kRows[] = {
    VP_ROW(GdiplusStartup), VP_ROW(GdiplusShutdown), VP_ROW(GdipCreatePath), VP_ROW(GdipDeletePath), VP_ROW(GdipAddPathArc), VP_ROW(GdipAddPathBezier),
    VP_ROW(GdipAddPathLine), VP_ROW(GdipClosePathFigure), VP_ROW(GdipCreateSolidFill), VP_ROW(GdipDeleteBrush), VP_ROW(GdipCreatePen1), VP_ROW(GdipDeletePen),
    VP_ROW(GdipGetImageGraphicsContext), VP_ROW(GdipCreateFromHDC), VP_ROW(GdipDeleteGraphics), VP_ROW(GdipSetPixelOffsetMode), VP_ROW(GdipFlush),
    VP_ROW_AS("GdipSetSmoothingMode", quality), VP_ROW_AS("GdipSetInterpolationMode", quality), VP_ROW_AS("GdipSetTextRenderingHint", quality),
    VP_ROW_AS("GdipSetCompositingQuality", quality), VP_ROW(GdipResetWorldTransform), VP_ROW(GdipTranslateWorldTransform), VP_ROW(GdipScaleWorldTransform),
    VP_ROW(GdipRotateWorldTransform), VP_ROW(GdipResetClip), VP_ROW(GdipSetClipPath), VP_ROW(GdipFillPath), VP_ROW(GdipFillRectangle), VP_ROW(GdipGraphicsClear),
    VP_ROW(GdipDrawPath), VP_ROW(GdipDrawLine), VP_ROW(GdipCreateBitmapFromScan0), VP_ROW(GdipLoadImageFromFile), VP_ROW(GdipDisposeImage), VP_ROW(GdipSaveImageToFile),
    VP_ROW(GdipGetImageWidth), VP_ROW(GdipGetImageHeight), VP_ROW(GdipCreateImageAttributes), VP_ROW(GdipDisposeImageAttributes),
    VP_ROW(GdipSetImageAttributesWrapMode), VP_ROW(GdipDrawImageRect), VP_ROW(GdipDrawImageRectRect),
};
const Table kTable = table_of(kRows);

}
}

const Table* gdiplus_table() { return &gdip::kTable; }

}
}
