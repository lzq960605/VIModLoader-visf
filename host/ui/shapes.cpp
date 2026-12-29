#include "shapes.h"

#include "overlay.h"
#include "screen.h"

namespace vp {
namespace ui {
namespace {

constexpr float kFar = 1e6f;
constexpr float kSame = 0.5f;
struct Point { float x, y; };
struct Row { float at[kShapePoints]; int count; };

bool sane(const float* v, int n) {
    for (int i = 0; i < n; i++)
        if (!(v[i] >= -kFar && v[i] <= kFar)) return false;
    return true;
}
float absolute(float v) { return v < 0.f ? -v : v; }
int floor_of(float v) {
    const int i = static_cast<int>(v);
    return static_cast<float>(i) > v ? i - 1 : i;
}

Row cut(const Point* p, int n, float y) {
    Row r;
    r.count = 0;
    for (int i = 0; i < n; i++) {
        const Point a = p[i], b = p[(i + 1) % n];
        if ((a.y <= y) == (b.y <= y)) continue;
        const float x = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y);
        int k = r.count++;
        for (; k > 0 && r.at[k - 1] > x; k--) r.at[k] = r.at[k - 1];
        r.at[k] = x;
    }
    return r;
}
bool same(const Row& a, const Row& b) {
    if (a.count != b.count) return false;
    for (int i = 0; i < a.count; i++)
        if (absolute(a.at[i] - b.at[i]) >= kSame) return false;
    return true;
}

struct View {
    float c, s;
    float along, across;
    Point low, high;
};
Point seen(const View& v, float x, float y) { return {(x * v.c + y * v.s) * v.along, (y * v.c - x * v.s) * v.across}; }
View view_of(float dx, float dy, ScreenSize px) {
    const float w = static_cast<float>(px.w), h = static_cast<float>(px.h), length = __builtin_sqrtf(dx * dx + dy * dy);
    View v{};
    v.c = dx / length, v.s = dy / length;
    v.along = __builtin_sqrtf(v.c * v.c * w * w + v.s * v.s * h * h), v.across = w * h / v.along;
    v.low = v.high = {0.f, 0.f};
    for (int i = 1; i < 4; i++) {
        const Point p = seen(v, static_cast<float>(i & 1), static_cast<float>(i >> 1));
        v.low = {p.x < v.low.x ? p.x : v.low.x, p.y < v.low.y ? p.y : v.low.y};
        v.high = {p.x > v.high.x ? p.x : v.high.x, p.y > v.high.y ? p.y : v.high.y};
    }
    return v;
}

float turn_of(const View& v) {
    float t = -v.s / (1.f + v.c);
    for (int i = 0; i < 2; i++) t = t / (1.f + __builtin_sqrtf(1.f + t * t));
    const float q = t * t;
    return 8.f * t * (1.f + q * (-1.f / 3.f + q * (1.f / 5.f + q * (-1.f / 7.f + q / 9.f))));
}

void strip(const Row& r, float top, float bottom, const View& v, uint32_t rgba) {
    const float h = (bottom - top) / v.across, y = 0.5f * (top + bottom) / v.across;
    for (int i = 0; i + 1 < r.count; i += 2) {
        const float left = r.at[i] > v.low.x ? r.at[i] : v.low.x, right = r.at[i + 1] < v.high.x ? r.at[i + 1] : v.high.x;
        if (right - left < kSame) continue;
        const float w = (right - left) / v.along, x = 0.5f * (left + right) / v.along;
        overlay_rect(x * v.c - y * v.s - 0.5f * w, x * v.s + y * v.c - 0.5f * h, w, h, rgba, turn_of(v));
    }
}

int changes(const Point* p, int n, float top, float bottom) {
    int count = 0;
    Row last = cut(p, n, top + 0.5f);
    for (float y = top + 1.f; y + 0.5f < bottom; y += 1.f) {
        const Row now = cut(p, n, y + 0.5f);
        if (!same(now, last)) count++, last = now;
    }
    return count;
}

struct Span { float low, high; };
Span span_of(const Point* p, int n) {
    Span s = {p[0].y, p[0].y};
    for (int i = 1; i < n; i++) s.low = p[i].y < s.low ? p[i].y : s.low, s.high = p[i].y > s.high ? p[i].y : s.high;
    return s;
}

void fill(const Point* p, int n, Span at, int count, const View& v, uint32_t rgba) {
    const float step = static_cast<float>(1 + count / kShapeStrips);
    Row open = cut(p, n, at.low + 0.5f * (at.low + step < at.high ? step : at.high - at.low));
    float from = at.low;
    for (float y = at.low + step; y < at.high; y += step) {
        const Row now = cut(p, n, 0.5f * (y + (y + step < at.high ? y + step : at.high)));
        if (same(now, open)) continue;
        strip(open, from, y, v, rgba);
        open = now, from = y;
    }
    strip(open, from, at.high, v, rgba);
}

View slimmest(const float* xy, int n, ScreenSize px, float* thick) {
    View best{};
    for (int i = 0; i < n; i++) {
        const int k = (i + 1) % n;
        float dx = xy[2 * k] - xy[2 * i], dy = xy[2 * k + 1] - xy[2 * i + 1];
        if (dx == 0.f && dy == 0.f) continue;
        if (dx < 0.f) dx = -dx, dy = -dy;
        const View v = view_of(dx, dy, px);
        Point p[kShapePoints];
        for (int j = 0; j < n; j++) p[j] = seen(v, xy[2 * j], xy[2 * j + 1]);
        const Span s = span_of(p, n);
        if (best.along == 0.f || s.high - s.low < *thick) best = v, *thick = s.high - s.low;
    }
    return best;
}

constexpr int kPlain = 2;
constexpr float kSlimmer = 0.75f;

void draw(const float* xy, int n, uint32_t rgba) {
    const ScreenSize px = screen_size();
    const float h = static_cast<float>(px.h);
    const View flat = view_of(1.f, 0.f, px);
    Point p[kShapePoints];
    for (int i = 0; i < n; i++) p[i] = seen(flat, xy[2 * i], xy[2 * i + 1]);
    Span at = span_of(p, n);
    const float tall = at.high - at.low;
    if (at.high <= 0.f || at.low >= h) return;
    at.low = at.low < 0.f ? 0.f : static_cast<float>(floor_of(at.low + 0.5f));
    at.high = at.high > h ? h : static_cast<float>(floor_of(at.high + 0.5f));
    const int count = at.high > at.low ? changes(p, n, at.low, at.high) : 0;
    if (count > kPlain && overlay_turns()) {
        float thick = 0.f;
        const View v = slimmest(xy, n, px, &thick);
        if (v.along > 0.f && v.s != 0.f && thick < tall * kSlimmer) {
            for (int i = 0; i < n; i++) p[i] = seen(v, xy[2 * i], xy[2 * i + 1]);
            Span turned = span_of(p, n);
            turned = {turned.low > v.low.y ? turned.low : v.low.y, turned.high < v.high.y ? turned.high : v.high.y};
            if (turned.high <= turned.low) return;
            return fill(p, n, turned, changes(p, n, turned.low, turned.high), v, rgba);
        }
    }
    if (at.high > at.low) fill(p, n, at, count, flat, rgba);
}

}

void shape_poly(const float* xy, int n, uint32_t rgba) {
    if (!xy || n < 3 || n > kShapePoints || !sane(xy, 2 * n)) return;
    draw(xy, n, rgba);
}

void shape_line(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    const float all[] = {x1, y1, x2, y2, width};
    if (!sane(all, 5)) return;
    const ScreenSize px = screen_size();
    const float w = static_cast<float>(px.w), h = static_cast<float>(px.h);
    const Point a = {x1 * w, y1 * h}, b = {x2 * w, y2 * h};
    const float dx = b.x - a.x, dy = b.y - a.y, length = __builtin_sqrtf(dx * dx + dy * dy);
    if (length <= 0.f) return;
    const float half = (width * h < 1.f ? 1.f : width * h) * 0.5f;
    const float nx = -dy / length * half, ny = dx / length * half;
    if (absolute(dy) < kSame) {
        const float left = a.x < b.x ? a.x : b.x;
        return overlay_rect(left / w, (a.y - half) / h, absolute(dx) / w, 2.f * half / h, rgba);
    }
    const float xy[8] = {(a.x + nx) / w, (a.y + ny) / h, (b.x + nx) / w, (b.y + ny) / h, (b.x - nx) / w, (b.y - ny) / h, (a.x - nx) / w, (a.y - ny) / h};
    draw(xy, 4, rgba);
}

}
}
