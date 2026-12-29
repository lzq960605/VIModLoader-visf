#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "host_api.h"
#include "vise_core.h"
#include "win.h"

namespace vp {
namespace pe {
namespace {

struct Rgbaf { float r, g, b, a; };
struct Area { float x0, y0, x1, y1; };
constexpr float kDefaultPx = 16;
constexpr float kEm = 2048.f / 2724.f;
constexpr int kClips = 16, kFonts = 32, kPushed = 16, kCanvases = 32;
constexpr uint32_t kCanvasMost = 4096;

float g_w = 1920, g_h = 1080;
Area g_clip[kClips];
int g_clips;
float g_fonts[kFonts];
int g_font_count;
uint32_t g_pushed[kPushed];
int g_pushed_count;
struct Canvas { uint32_t w, h; int image; bool used, filled; };
Canvas g_canvases[kCanvases];

template <class... F> bool finite(F... v) { return (isfinite(v) && ...); }
uint32_t channel(float v) { return static_cast<uint32_t>((v < 0 ? 0 : v > 1 ? 1 : v) * 255.f + 0.5f); }
uint32_t packed(const Rgbaf& c) { return channel(c.r) << 24 | channel(c.g) << 16 | channel(c.b) << 8 | channel(c.a); }
Rgbaf mix(const Rgbaf& a, const Rgbaf& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

Area crossed(const Area& a, const Area& b) { return {fmaxf(a.x0, b.x0), fmaxf(a.y0, b.y0), fminf(a.x1, b.x1), fminf(a.y1, b.y1)}; }
Area clip_now() { return g_clips ? g_clip[(g_clips < kClips ? g_clips : kClips) - 1] : Area{0, 0, g_w, g_h}; }
bool empty(const Area& a) { return !(a.x1 > a.x0 && a.y1 > a.y0); }

void box(const Area& a, uint32_t rgba) {
    static const auto draw = vicehook_fn<void, float, float, float, float, uint32_t>("drawRect");
    const Area seen = crossed(a, clip_now());
    if (!empty(seen)) draw(seen.x0 / g_w, seen.y0 / g_h, (seen.x1 - seen.x0) / g_w, (seen.y1 - seen.y0) / g_h, rgba);
}
void round_box(const Area& a, float rounding, uint32_t rgba) {
    constexpr int kSteps = 4;
    constexpr float kLeast = 2;
    const float r = fminf(rounding, fminf(a.x1 - a.x0, a.y1 - a.y0) / 2);
    if (!(r >= kLeast)) return box(a, rgba);
    const int steps = r < 2 * kSteps ? static_cast<int>(r / 2) : kSteps;
    const float high = r / static_cast<float>(steps);
    for (int i = 0; i < steps; i++) {
        const float at = static_cast<float>(i) * high, up = r - at - high / 2;
        const float in = r - sqrtf(r * r - up * up);
        box({a.x0 + in, a.y0 + at, a.x1 - in, a.y0 + at + high}, rgba);
        box({a.x0 + in, a.y1 - at - high, a.x1 - in, a.y1 - at}, rgba);
    }
    box({a.x0, a.y0 + r, a.x1, a.y1 - r}, rgba);
}

bool mask_on(const Area& c) {
    constexpr int kWide = 256, kHigh = 144;
    static uint8_t grid[kWide * kHigh];
    static const auto begin = vicehook_fn<void, const uint8_t*, int, int>("beginMask");
    if (!begin) return false;
    float across[kWide];
    const auto seen = [](float from, float to, int cell) {
        const float v = fminf(to, static_cast<float>(cell + 1)) - fmaxf(from, static_cast<float>(cell));
        return v < 0 ? 0.f : v;
    };
    for (int x = 0; x < kWide; x++) across[x] = seen(c.x0 / g_w * kWide, c.x1 / g_w * kWide, x);
    for (int y = 0; y < kHigh; y++) {
        const float down = seen(c.y0 / g_h * kHigh, c.y1 / g_h * kHigh, y);
        for (int x = 0; x < kWide; x++) grid[y * kWide + x] = static_cast<uint8_t>(across[x] * down * 255.f + 0.5f);
    }
    begin(grid, kWide, kHigh);
    return true;
}
template <class F> void clipped(const Area& a, F draw) {
    static const auto end = vicehook_fn<void>("endMask");
    const Area clip = clip_now(), seen = crossed(a, clip);
    if (empty(seen)) return;
    const bool whole = a.x0 >= clip.x0 && a.y0 >= clip.y0 && a.x1 <= clip.x1 && a.y1 <= clip.y1;
    const bool masked = !whole && g_clips && mask_on(clip);
    draw();
    if (masked) end();
}

constexpr size_t kLineMost = 512;
template <class F> int each_line(const char* s, size_t n, F line) {
    int count = 0;
    char text[kLineMost];
    for (size_t at = 0; at <= n;) {
        const void* const nl = at < n ? memchr(s + at, '\n', n - at) : nullptr;
        const size_t end = nl ? static_cast<size_t>(static_cast<const char*>(nl) - s) : n;
        size_t size = end - at < sizeof text ? end - at : sizeof text - 1;
        while (size && size < end - at && (static_cast<uint8_t>(s[at + size]) & 0xc0) == 0x80) size--;
        memcpy(text, s + at, size);
        text[size] = '\0';
        line(text, count++);
        at = end + 1;
    }
    return count;
}
float width_of(const char* text, float px) {
    static const auto width = vicehook_fn<float, const char*, float>("getTextWidth");
    return width(text, px * kEm / g_h) * g_w;
}
void measure(const char* s, size_t n, float px, float* w, float* h) {
    float most = 0;
    int lines = 0;
    if (s && n && finite(px) && px > 0) lines = each_line(s, n, [&](const char* text, int) { most = fmaxf(most, width_of(text, px)); });
    if (w) *w = most;
    if (h) *h = static_cast<float>(lines) * px;
    if (h && !lines) *h = 0;
}
void write(float x, float y, const char* s, size_t n, float px, const Rgbaf& c, int align) {
    static const auto draw = vicehook_fn<void, const char*, float, float, float, uint32_t, int>("drawText");
    if (!s || !n || !finite(x, y, px, c.r, c.g, c.b, c.a) || !(px > 0)) return;
    each_line(s, n, [&](const char* text, int i) {
        if (!*text) return;
        const float w = width_of(text, px), top = y + static_cast<float>(i) * px;
        const float left = align == VISE_TEXT_ALIGN_CENTER ? x - w / 2 : align == VISE_TEXT_ALIGN_RIGHT ? x - w : x;
        clipped({left, top, left + w, top + px}, [&] { draw(text, left / g_w, top / g_h, px * kEm / g_h, packed(c), 0); });
    });
}
float scaled(float scale) { return kDefaultPx * (scale > 0 ? scale : 1); }

VISE_CALL void draw_rect(void*, float x, float y, float w, float h, float r, float g, float b, float a, float rounding) {
    if (finite(x, y, w, h, r, g, b, a) && w > 0 && h > 0) round_box({x, y, x + w, y + h}, rounding, packed({r, g, b, a}));
}
VISE_CALL void draw_outline(void*, float x, float y, float w, float h, float r, float g, float b, float a, float, float thickness) {
    if (!finite(x, y, w, h, r, g, b, a, thickness) || !(w > 0 && h > 0)) return;
    const float t = fminf(thickness > 1 ? thickness : 1, fminf(w, h) / 2);
    const uint32_t c = packed({r, g, b, a});
    box({x, y, x + w, y + t}, c), box({x, y + h - t, x + w, y + h}, c);
    box({x, y + t, x + t, y + h - t}, c), box({x + w - t, y + t, x + w, y + h - t}, c);
}
VISE_CALL void draw_line(void*, float x1, float y1, float x2, float y2, float r, float g, float b, float a, float thickness) {
    static const auto draw = vicehook_fn<void, float, float, float, float, float, uint32_t>("drawLine");
    if (!finite(x1, y1, x2, y2, r, g, b, a, thickness)) return;
    const float t = thickness > 1 ? thickness : 1;
    clipped({fminf(x1, x2) - t / 2, fminf(y1, y2) - t / 2, fmaxf(x1, x2) + t / 2, fmaxf(y1, y2) + t / 2},
            [&] { draw(x1 / g_w, y1 / g_h, x2 / g_w, y2 / g_h, t / g_h, packed({r, g, b, a})); });
}
VISE_CALL void draw_gradient(void*, float x, float y, float w, float h, float r0, float g0, float b0, float a0, float r1, float g1, float b1, float a1, int32_t way) {
    constexpr int kStrips = 16;
    if (!finite(x, y, w, h, r0, g0, b0, a0, r1, g1, b1, a1) || !(w > 0 && h > 0)) return;
    for (int i = 0; i < kStrips; i++) {
        const float from = static_cast<float>(i) / kStrips, to = static_cast<float>(i + 1) / kStrips;
        const uint32_t c = packed(mix({r0, g0, b0, a0}, {r1, g1, b1, a1}, static_cast<float>(i) / (kStrips - 1)));
        box(way == VISE_GRADIENT_VERTICAL ? Area{x, y + h * from, x + w, y + h * to} : Area{x + w * from, y, x + w * to, y + h}, c);
    }
}
VISE_CALL void text_scaled(void*, float x, float y, vise_str_view_t s, float scale, float r, float g, float b, float a, int32_t align) {
    write(x, y, s.data, s.len, scaled(scale), {r, g, b, a}, align);
}
VISE_CALL void measure_scaled(void*, vise_str_view_t s, float scale, float* w, float* h) { measure(s.data, s.len, scaled(scale), w, h); }
VISE_CALL void text_px(void*, float x, float y, vise_str_view_t s, float px, int32_t, float r, float g, float b, float a, int32_t align) {
    write(x, y, s.data, s.len, px, {r, g, b, a}, align);
}
VISE_CALL void measure_px(void*, vise_str_view_t s, float px, int32_t, float* w, float* h) { measure(s.data, s.len, px, w, h); }

VISE_CALL void push_clip(void*, float x, float y, float w, float h) {
    const Area now = clip_now();
    if (g_clips < kClips) g_clip[g_clips] = finite(x, y, w, h) ? crossed(now, {x, y, x + (w > 0 ? w : 0), y + (h > 0 ? h : 0)}) : now;
    g_clips++;
}
VISE_CALL void pop_clip(void*) { if (g_clips) g_clips--; }

Canvas* canvas(uint32_t id) { return id >= 1 && id <= kCanvases && g_canvases[id - 1].used ? &g_canvases[id - 1] : nullptr; }
VISE_CALL uint32_t create_canvas(void*, uint32_t w, uint32_t h) {
    if (!w || !h || w > kCanvasMost || h > kCanvasMost) return 0;
    static bool ready;
    for (Canvas& c : g_canvases) if (!ready) c.image = -1;
    ready = true;
    for (Canvas& c : g_canvases)
        if (!c.used) return c = {w, h, c.image, true, false}, static_cast<uint32_t>(&c - g_canvases) + 1;
    return 0;
}
VISE_CALL int update_canvas(void*, uint32_t id, const uint8_t* rgba, size_t size, uint32_t stride) {
    static const auto make = vicehook_fn<int, const uint32_t*, int, int>("createTextureFromPixels");
    static const auto change = vicehook_fn<int, int, const uint32_t*, int, int>("setTexturePixels");
    Canvas* const c = canvas(id);
    if (!c || !rgba) return 0;
    if (!stride) stride = c->w * 4;
    if (stride < c->w * 4 || size < static_cast<size_t>(stride) * (c->h - 1) + c->w * 4) return 0;
    uint32_t* const px = static_cast<uint32_t*>(malloc(static_cast<size_t>(c->w) * c->h * 4));
    if (!px) return 0;
    for (uint32_t y = 0; y < c->h; y++)
        for (uint32_t x = 0; x < c->w; x++) {
            const uint8_t* const p = rgba + static_cast<size_t>(y) * stride + x * 4;
            const uint32_t a = p[3];
            px[y * c->w + x] = a << 24 | (p[0] * a + 127) / 255 << 16 | (p[1] * a + 127) / 255 << 8 | (p[2] * a + 127) / 255;
        }
    const int w = static_cast<int>(c->w), h = static_cast<int>(c->h);
    bool ok;
    if (c->image >= 0) ok = change(c->image, px, w, h) != 0;
    else ok = (c->image = make(px, w, h)) >= 0;
    free(px);
    if (ok) c->filled = true;
    return ok;
}
int picture(int image, float x, float y, float w, float h, float a) {
    static const auto draw = vicehook_fn<void, int, float, float, float, float, float>("drawImage");
    if (image < 0 || !finite(x, y, w, h, a) || !(w > 0 && h > 0)) return 0;
    clipped({x, y, x + w, y + h}, [&] { draw(image, x / g_w, y / g_h, w / g_w, h / g_h, a < 0 ? 0 : a > 1 ? 1 : a); });
    return 1;
}
VISE_CALL int draw_canvas(void*, uint32_t id, float x, float y, float w, float h, float, float, float, float a) {
    const Canvas* const c = canvas(id);
    return c && c->filled ? picture(c->image, x, y, w, h, a) : 0;
}
VISE_CALL void destroy_canvas(void*, uint32_t id) { if (Canvas* const c = canvas(id)) c->used = false; }
VISE_CALL int no_backdrop(void*, uint32_t, float, float, float, float, float, float, float, float) { return 0; }

const vise_draw_api_v1 kDraw = {sizeof(vise_draw_api_v1), nullptr, 0, 0, draw_rect, draw_outline, draw_line, text_scaled, measure_scaled, text_px, measure_px,
                                draw_gradient, push_clip, pop_clip, create_canvas, update_canvas, draw_canvas, destroy_canvas, no_backdrop};

size_t length(const char* s) { return s ? strlen(s) : 0; }
float font_px(uint32_t font) { return font >= 1 && font <= static_cast<uint32_t>(g_font_count) ? g_fonts[font - 1] : kDefaultPx; }
float pushed_px() { return g_pushed_count ? font_px(g_pushed[g_pushed_count - 1]) : kDefaultPx; }
VISE_CALL int no_window(void*, const char*, float, float, float, float, uint32_t) { return 0; }
VISE_CALL void nothing(void*) {}
VISE_CALL void no_text(void*, const char*) {}
VISE_CALL int no_button(void*, const char*) { return 0; }
VISE_CALL int no_checkbox(void*, const char*, int*) { return 0; }
VISE_CALL int no_slider_float(void*, const char*, float*, float, float) { return 0; }
VISE_CALL int no_slider_int(void*, const char*, int*, int, int) { return 0; }
VISE_CALL void no_colour(void*, uint32_t, float, float, float, float) {}
VISE_CALL void no_colour_pop(void*, int) {}
VISE_CALL void luau_text(void*, float x, float y, const char* s, float r, float g, float b, float a) { write(x, y, s, length(s), pushed_px(), {r, g, b, a}, 0); }
VISE_CALL void luau_text_font(void*, float x, float y, const char* s, float r, float g, float b, float a, uint32_t font) {
    write(x, y, s, length(s), font ? font_px(font) : pushed_px(), {r, g, b, a}, 0);
}
VISE_CALL void luau_measure(void*, const char* s, uint32_t font, float* w, float* h) { measure(s, length(s), font ? font_px(font) : pushed_px(), w, h); }
VISE_CALL void luau_text_px(void*, float x, float y, const char* s, float px, int32_t, float r, float g, float b, float a, int32_t align) {
    write(x, y, s, length(s), px, {r, g, b, a}, align);
}
VISE_CALL void luau_measure_px(void*, const char* s, float px, int32_t, float* w, float* h) { measure(s, length(s), px, w, h); }
VISE_CALL int luau_image(void*, const char* path, float x, float y, float w, float h, float, float, float, float a) {
    static const auto open = vicehook_fn<int, const char*>("createTexture");
    if (!path) return 0;
    static constexpr char kScripts[] = "scripts/";
    char inside[512];
    int id = open(path);
    if (id < 0 && strlen(path) + sizeof kScripts <= sizeof inside) strcpy(inside, kScripts), strcat(inside, path), id = open(inside);
    return picture(id, x, y, w, h, a);
}
VISE_CALL uint32_t load_font(void*, const char* path, float px) {
    if (!path || !finite(px) || !(px > 0)) return 0;
    for (int i = 0; i < g_font_count; i++)
        if (g_fonts[i] == px) return static_cast<uint32_t>(i) + 1;
    if (g_font_count == kFonts) return 0;
    g_fonts[g_font_count++] = px;
    return static_cast<uint32_t>(g_font_count);
}
VISE_CALL int push_font(void*, uint32_t font) {
    if (font < 1 || font > static_cast<uint32_t>(g_font_count) || g_pushed_count == kPushed) return 0;
    g_pushed[g_pushed_count++] = font;
    return 1;
}
VISE_CALL void pop_font(void*) { if (g_pushed_count) g_pushed_count--; }
VISE_CALL void viewport(void*, float* w, float* h) {
    host_screen(&g_w, &g_h);
    if (w) *w = g_w;
    if (h) *h = g_h;
}
VISE_CALL int no_atlas(void*, float, float, float, float, float, float, float, float, float, float, float, float) { return 0; }

const vise_luau_ui_bridge_v1 kBridge = {
    sizeof(vise_luau_ui_bridge_v1), nullptr, no_window, nothing, no_text, no_button, no_checkbox, no_slider_float, no_slider_int, nothing, nothing,
    no_colour, no_colour_pop, draw_rect, luau_text, draw_line, luau_image, load_font, push_font, pop_font, luau_measure, luau_text_font,
    create_canvas, update_canvas, draw_canvas, destroy_canvas, viewport, push_clip, pop_clip, draw_outline, no_atlas, draw_gradient, luau_text_px, luau_measure_px};

}

const vise_draw_api_v1* vise_draw_begin() {
    static vise_draw_api_v1 now;
    host_screen(&g_w, &g_h);
    g_clips = g_pushed_count = 0;
    now = kDraw;
    now.viewport_width = g_w, now.viewport_height = g_h;
    return &now;
}
const vise_luau_ui_bridge_v1* vise_luau_bridge() { return &kBridge; }

}
}
