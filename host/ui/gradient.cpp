#include "gradient.h"

namespace vp {
namespace ui {
namespace {

constexpr size_t kFewest = 4;
constexpr float kTouch = 1.6f;
constexpr float kSame = 0.6f;
constexpr float kOff = 3.5f;
constexpr float kStep = 7.f;
constexpr float kSolid = 250.f;

float distance(float a, float b) { return a > b ? a - b : b - a; }

bool on_line(const Rgba& first, const Rgba& last, const Rgba& c, float t) {
    const auto near = [t](uint8_t a, uint8_t b, uint8_t v) {
        return distance(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t, static_cast<float>(v)) <= kOff;
    };
    return near(first.r, last.r, c.r) && near(first.g, last.g, c.g) && near(first.b, last.b, c.b) && near(first.a, last.a, c.a);
}

size_t breaks_line(const Elem* const* e, size_t n) {
    for (size_t i = 1; i + 1 < n; i++)
        if (!on_line(e[0]->colour, e[n - 1]->colour, e[i]->colour, static_cast<float>(i) / static_cast<float>(n - 1))) return i;
    return n;
}

size_t in_a_row(const Elem* const* e, size_t n, ScreenSize size, bool vertical) {
    const float along = static_cast<float>(vertical ? size.h : size.w), across = static_cast<float>(vertical ? size.w : size.h);
    const auto start = [&](const Elem& r) { return (vertical ? r.y : r.x) * along; };
    const auto length = [&](const Elem& r) { return (vertical ? r.h : r.w) * along; };
    const auto side = [&](const Elem& r) { return (vertical ? r.x : r.y) * across; };
    const auto depth = [&](const Elem& r) { return (vertical ? r.w : r.h) * across; };
    size_t i = 1;
    for (; i < n; i++) {
        const Elem &a = *e[i - 1], &b = *e[i];
        if (b.kind != Kind::Rect || b.layer != a.layer || b.turn != 0.f) break;
        if (distance(side(a), side(b)) > kSame || distance(depth(a), depth(b)) > kSame) break;
        if (distance(start(a) + length(a), start(b)) > kTouch || start(b) <= start(a)) break;
        if (i > 1 && distance(length(a), length(*e[0])) > kTouch) break;
    }
    return i;
}

}

size_t gradient_at(const Elem* const* e, size_t n, ScreenSize size, Gradient* out) {
    if (n < kFewest || e[0]->kind != Kind::Rect || e[0]->turn != 0.f) return 0;
    const size_t across = in_a_row(e, n, size, false), down = across >= kFewest ? 0 : in_a_row(e, n, size, true);
    size_t run = across > down ? across : down;
    while (run >= kFewest && breaks_line(e, run) != run) run--;
    if (run < kFewest) return 0;
    const Elem &a = *e[0], &b = *e[run - 1];
    out->vertical = down > across;
    out->x = a.x, out->y = a.y;
    out->w = out->vertical ? a.w : b.x + b.w - a.x;
    out->h = out->vertical ? b.y + b.h - a.y : a.h;
    out->from = a.colour, out->to = b.colour;
    return run;
}

int gradient_layers(const Gradient& g, GradientLayer out[kGradientLayers]) {
    const float a = g.from.a, b = g.to.a;
    float most = 0.f;
    const float apart[3] = {distance(g.from.r, g.to.r), distance(g.from.g, g.to.g), distance(g.from.b, g.to.b)};
    for (const float d : apart) most = d > most ? d : most;
    if (a >= kSolid && b >= kSolid && most > kStep) {
        out[0] = {g.x, g.y, g.w, g.h, g.from, 255.f, 255.f};
        out[1] = {g.x, g.y, g.w, g.h, g.to, 0.f, b};
        return 2;
    }
    const int parts = static_cast<int>(most / kStep) + 1;
    if (parts <= kGradientLayers) {
        for (int i = 0; i < parts; i++) {
            const float n = static_cast<float>(parts), t = (static_cast<float>(i) + 0.5f) / n, at = static_cast<float>(i) / n;
            const auto mix = [t](uint8_t p, uint8_t q) { return static_cast<uint8_t>(static_cast<float>(p) + (static_cast<float>(q) - static_cast<float>(p)) * t + 0.5f); };
            const Rgba c{mix(g.from.r, g.to.r), mix(g.from.g, g.to.g), mix(g.from.b, g.to.b), 255};
            out[i] = {g.vertical ? g.x : g.x + g.w * at, g.vertical ? g.y + g.h * at : g.y, g.vertical ? g.w : g.w / n, g.vertical ? g.h / n : g.h, c, a + (b - a) * at, a + (b - a) * (at + 1.f / n)};
        }
        return parts;
    }
    const float half = (a + b) / 1020.f, middle = 255.f * half / (1.f - half), rest = (2.f * middle - a) * 0.75f;
    out[0] = {g.x, g.y, g.w, g.h, g.from, a, rest > 0.f ? rest : 0.f};
    out[1] = {g.x, g.y, g.w, g.h, g.to, 0.f, b};
    return 2;
}

}
}
