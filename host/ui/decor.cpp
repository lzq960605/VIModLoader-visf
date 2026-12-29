#include "decor.h"

#include <string.h>

#include "font.h"
#include "mask.h"
#include "overlay.h"
#include "screen.h"

namespace vp {
namespace ui {
namespace {

constexpr float kFar = 1e6f;
constexpr int kMostBands = 24, kCornerBands = 8;
bool sane(float v) { return v > -kFar && v < kFar; }
float least(float a, float b) { return a < b ? a : b; }
float most(float a, float b) { return a > b ? a : b; }

uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const float p = static_cast<float>(a >> shift & 255), q = static_cast<float>(b >> shift & 255);
        out |= static_cast<uint32_t>(p + (q - p) * t + 0.5f) << shift;
    }
    return out;
}
int apart(uint32_t a, uint32_t b) {
    int out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const int d = static_cast<int>(a >> shift & 255) - static_cast<int>(b >> shift & 255);
        out = d > out ? d : -d > out ? -d : out;
    }
    return out;
}

float bite(float r, float d) { return d >= r ? 0.f : r - __builtin_sqrtf(most(0.f, r * r - (r - d) * (r - d))); }

struct Shape {
    float x, y, along, side, r, line;
    uint32_t from, to;
    bool across;
    ScreenSize px;
};
void put(const Shape& s, float a0, float a1, float s0, float s1, uint32_t rgba) {
    if (a1 <= a0 || s1 <= s0) return;
    const float w = static_cast<float>(s.px.w), h = static_cast<float>(s.px.h);
    if (s.across) overlay_rect((s.x + a0) / w, (s.y + s0) / h, (a1 - a0) / w, (s1 - s0) / h, rgba);
    else overlay_rect((s.x + s0) / w, (s.y + a0) / h, (s1 - s0) / w, (a1 - a0) / h, rgba);
}
void bands(const Shape& s, float a0, float a1, int n) {
    if (a1 <= a0) return;
    const bool solid = s.line <= 0.f || s.line * 2.f >= s.side || s.line * 2.f >= s.along;
    for (int half = 0; half < (solid ? 1 : 2); half++) {
        for (int i = 0; i < n; i++) {
            const float from = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(n), to = a0 + (a1 - a0) * static_cast<float>(i + 1) / static_cast<float>(n);
            const float middle = (from + to) * 0.5f, edge = least(middle, s.along - middle), in = bite(s.r, edge);
            const uint32_t colour = mix(s.from, s.to, middle / s.along);
            if (solid || edge < s.line) {
                if (half == 0) put(s, from, to, in, s.side - in, colour);
                continue;
            }
            const float inner = s.line + bite(most(0.f, s.r - s.line), edge - s.line);
            if (half == 0) put(s, from, to, in, inner, colour);
            else put(s, from, to, s.side - inner, s.side - in, colour);
        }
    }
}

TextStyle g_styles[kTextStyles];
int g_style_count;
constexpr int kMostLines = 64;
constexpr size_t kMostText = 1024;
struct Line { const char* s; size_t n; };

struct Page {
    const TextStyle& style;
    float size, aspect;
    float width(const char* s, size_t n) const {
        char piece[kMostText + 1];
        n = n < kMostText ? n : kMostText;
        memcpy(piece, s, n), piece[n] = 0;
        float w = overlay_text_width(piece, size);
        for (size_t i = 0; style.tracking != 0.f && i < n; i++) w += (s[i] & 0xC0) == 0x80 ? 0.f : style.tracking * size / aspect;
        return w;
    }
    float line_height() const { return font_scale_of(size) * kLinePerScale * (style.line_spacing > 0.f ? style.line_spacing : 1.f); }
};

int split(const char* s, const Page& page, float room, Line out[kMostLines]) {
    int n = 0;
    while (n < kMostLines) {
        size_t whole = 0;
        while (s[whole] && s[whole] != '\n') whole++;
        size_t left = whole;
        const char* at = s;
        do {
            size_t take = left;
            if (room > 0.f && page.width(at, left) > room) {
                size_t fits = 0, space = 0;
                for (size_t i = 1; i <= left; i++) {
                    if (i < left && (at[i] & 0xC0) == 0x80) continue;
                    if (page.width(at, i) > room) break;
                    fits = i;
                    if (i < left && at[i] == ' ') space = i;
                }
                take = space ? space : fits ? fits : left;
            }
            out[n++] = {at, take};
            at += take, left -= take;
            while (left && *at == ' ') at++, left--;
        } while (left && n < kMostLines);
        s += whole;
        if (*s++ != '\n') break;
    }
    return n;
}

void piece(const Page& page, const Line& l, float x, float y, uint32_t rgba) {
    char text[kMostText + 1];
    const size_t n = l.n < kMostText ? l.n : kMostText;
    memcpy(text, l.s, n), text[n] = 0;
    if (page.style.tracking == 0.f) return overlay_text(text, x, y, page.size, rgba, 0);
    for (size_t i = 0; i < n && x < 1.f;) {
        size_t next = i + 1;
        while (next < n && (text[next] & 0xC0) == 0x80) next++;
        char one[8] = {};
        memcpy(one, text + i, next - i < 7 ? next - i : 7);
        const float w = overlay_text_width(one, page.size);
        if (x + w > 0.f && *one != ' ') overlay_text(one, x, y, page.size, rgba, 0);
        x += w + page.style.tracking * page.size / page.aspect;
        i = next;
    }
}
uint32_t fainter(uint32_t rgba, uint32_t by) { return (rgba & ~255u) | (rgba & 255) / by; }

void line(const Page& page, const Line& l, float x, float y, float top, float height) {
    const TextStyle& s = page.style;
    static constexpr float kAround[8][2] = {{0.7f, 0.7f}, {-0.7f, 0.7f}, {0.7f, -0.7f}, {-0.7f, -0.7f}, {1.f, 0.f}, {-1.f, 0.f}, {0.f, 1.f}, {0.f, -1.f}};
    const float per_x = 1.f / page.aspect;
    if (s.shadow_rgba & 255) {
        const float sx = x + s.shadow_x * per_x, sy = y + s.shadow_y, spread = s.shadow_blur * 0.5f + s.outline;
        const int copies = spread > 0.f ? 4 : 0;
        for (int i = 0; i < copies; i++) piece(page, l, sx + kAround[i][0] * spread * per_x, sy + kAround[i][1] * spread, fainter(s.shadow_rgba, s.shadow_blur > 0.f ? 3 : 1));
        piece(page, l, sx, sy, fainter(s.shadow_rgba, s.shadow_blur > 0.f ? 2 : 1));
    }
    if (s.outline > 0.f && (s.outline_rgba & 255)) {
        const float px = s.outline * static_cast<float>(screen_size().h);
        for (int i = 0; i < (px > 1.5f ? 8 : 4); i++) piece(page, l, x + kAround[i][0] * s.outline * per_x, y + kAround[i][1] * s.outline, s.outline_rgba);
    }
    if (!s.bottom || s.bottom == s.rgba) return piece(page, l, x, y, s.rgba);
    constexpr int kBands = 4;
    const float line_h = page.line_height();
    for (int i = 0; i < kBands; i++) {
        const float at = y + line_h * static_cast<float>(i) / kBands;
        clip_begin(-1.f, at, 3.f, line_h / kBands);
        piece(page, l, x, y, mix(s.rgba, s.bottom, least(1.f, most(0.f, (at + line_h / kBands * 0.5f - top) / height))));
        clip_end();
    }
}

}

void decor_gradient(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float radius, float line) {
    const float all[] = {x, y, w, h, radius, line};
    for (const float v : all)
        if (!sane(v)) return;
    if (w <= 0.f || h <= 0.f) return;
    const ScreenSize px = screen_size();
    const float pw = static_cast<float>(px.w), ph = static_cast<float>(px.h), wide = w * pw, high = h * ph;
    Shape s = {x * pw, y * ph, across ? wide : high, across ? high : wide, 0.f, line * ph, from, to, across, px};
    s.r = least(most(radius, 0.f) * ph, least(wide, high) * 0.5f);
    if (s.line > 0.f && s.line < 1.f) s.line = 1.f;
    const int change = apart(from, to) / 4, straight = change < 1 ? 1 : change > kMostBands ? kMostBands : change < 6 ? 6 : change;
    const float corner = most(s.r, s.line > 0.f ? s.line : 0.f);
    const int corners = corner <= 0.f ? 0 : s.r <= 0.f ? 1 : corner < kCornerBands ? static_cast<int>(corner + 1.f) : kCornerBands;
    if (corners) bands(s, 0.f, corner, corners);
    bands(s, corner, s.along - corner, straight);
    if (corners) bands(s, s.along - corner, s.along, corners);
}

int text_style(const void* style) {
    uint32_t size;
    if (!style) return -1;
    memcpy(&size, style, sizeof size);
    if (size < 8) return -1;
    TextStyle s = {};
    memcpy(static_cast<void*>(&s), style, size < sizeof s ? size : sizeof s);
    s.size = sizeof s;
    const float all[] = {s.text_size, s.outline, s.shadow_x, s.shadow_y, s.shadow_blur, s.tracking, s.line_spacing};
    for (const float v : all)
        if (!sane(v)) return -1;
    for (int i = 0; i < g_style_count; i++)
        if (!memcmp(&g_styles[i], &s, sizeof s)) return i;
    if (g_style_count == kTextStyles) return -1;
    memcpy(static_cast<void*>(&g_styles[g_style_count]), &s, sizeof s);
    return g_style_count++;
}

void text_styled(const char* text, float x, float y, float w, float h, int style) {
    if (style >= 0 && style < g_style_count) text_drawn(text, x, y, w, h, g_styles[style]);
}
void text_drawn(const char* text, float x, float y, float w, float h, const TextStyle& s) {
    if (!text || !*text || !sane(x) || !sane(y) || !sane(w) || !sane(h)) return;
    const ScreenSize px = screen_size();
    const float smallest = 6.f / static_cast<float>(px.h);
    Page page = {s, most(s.text_size, smallest), static_cast<float>(px.w) / static_cast<float>(px.h)};
    static Line lines[kMostLines];
    const float room = w > 0.f && s.fit != kFitLine ? w : 0.f;
    int n = split(text, page, room, lines);
    while (s.fit == kFitShrink && w > 0.f && h > 0.f && page.size > smallest && page.line_height() * static_cast<float>(n) > h) {
        page.size = most(page.size * 0.92f, smallest);
        n = split(text, page, room, lines);
    }
    const float height = page.line_height() * static_cast<float>(n);
    for (int i = 0; i < n; i++) {
        const float wide = s.align == 1 || s.align == 2 ? page.width(lines[i].s, lines[i].n) : 0.f, part = s.align == 1 ? 0.5f : 1.f;
        const float left = s.align == 1 || s.align == 2 ? x + ((w > 0.f ? w : 0.f) - wide) * part : x;
        line(page, lines[i], left, y + page.line_height() * static_cast<float>(i), y, height);
    }
}

void decor_reset() { g_style_count = 0; }

}
}
