#include <math.h>
#include <string.h>

#include "../web/font.h"
#include "gdip.h"
#include "host_api.h"
#include "win.h"

extern "C" const uint8_t vp_letters_400[], vp_letters_600[], vp_letters_700[], vp_letters_narrow[], vp_letters_poster[];

namespace vp {
namespace pe {
namespace gdip {
namespace {

constexpr float kMargin = 1.f / 6;

struct Family : Thing { uint16_t weight; bool mono; web::Cut cut; };
struct Font : Thing { web::Style style; };
struct Format : Thing { int align = 0, line_align = 0, flags = 0, trimming = 1; };

void letters_ready() {
    static bool done;
    if (done) return;
    done = true;
    web::font_add(400, vp_letters_400), web::font_add(600, vp_letters_600), web::font_add(700, vp_letters_700);
    web::font_add(600, vp_letters_narrow, web::Cut::Narrow), web::font_add(400, vp_letters_poster, web::Cut::Poster);
}
bool has(const wchar_t* name, const char* what) {
    for (; *name; name++) {
        int i = 0;
        while (what[i] && (name[i] | 32) == what[i]) i++;
        if (!what[i]) return true;
    }
    return false;
}

int GdipCreateFontFamilyFromName(const wchar_t* name, void*, void** out) {
    if (!name || !out) return kBadParameter;
    *out = nullptr;
    if (has(name, "mdl") || has(name, "icons") || has(name, "symbol") || has(name, "emoji")) return kNoFamily;
    letters_ready();
    Family* const f = new Family;
    f->weight = has(name, "semibold") || has(name, "demi") ? 600 : has(name, "bold") || has(name, "black") ? 700 : 400;
    const bool poster = has(name, "impact") || has(name, "haettenschweiler") || has(name, "anton") || has(name, "bebas") || has(name, "league gothic");
    f->cut = poster ? web::Cut::Poster : has(name, "condensed") || has(name, "narrow") ? web::Cut::Narrow : web::Cut::Plain;
    f->mono = has(name, "consol") || has(name, "mono") || has(name, "courier");
    return give(f, Is::Family, out);
}
int GdipDeleteFontFamily(void* p) { return drop<Family>(p, Is::Family); }
int GdipCreateFont(void* family, float size, int style, int unit, void** out) {
    enum { kBold = 1, kItalic = 2, kPoint = 3 };
    const Family* const f = as<Family>(family, Is::Family);
    if (!f || !(size > 0)) return kBadParameter;
    Font* const n = new Font;
    n->style.font = unit == kPoint ? size * 96 / 72 : size;
    n->style.weight = style & kBold ? 700 : f->weight, n->style.italic = (style & kItalic) != 0, n->style.mono = f->mono, n->style.cut = f->mono ? web::Cut::Plain : f->cut;
    return give(n, Is::Font, out);
}
int GdipDeleteFont(void* p) { return drop<Font>(p, Is::Font); }

int GdipCreateStringFormat(int flags, uint16_t, void** out) {
    Format* const f = new Format;
    f->flags = flags;
    return give(f, Is::Format, out);
}
int GdipDeleteStringFormat(void* p) { return drop<Format>(p, Is::Format); }
template <int Format::*What> int set(void* p, int v) {
    Format* const f = as<Format>(p, Is::Format);
    return f ? f->*What = v, kOk : kBadParameter;
}

struct Text { const wchar_t* s; int n; };
uint32_t next(const Text& t, int* i) {
    const uint32_t c = static_cast<uint16_t>(t.s[(*i)++]);
    if (c - 0xd800 < 0x400 && *i < t.n && static_cast<uint16_t>(t.s[*i]) - 0xdc00u < 0x400) return 0x10000 + ((c - 0xd800) << 10) + (static_cast<uint16_t>(t.s[(*i)++]) - 0xdc00);
    return c;
}
float width_of(uint32_t c, const Font& f) { return web::char_width(c, f.style); }
float up_of(const Font& f) { return f.style.font * web::font_rise(f.style.cut).up; }
float high_of(const Font& f) { return f.style.font * (web::font_rise(f.style.cut).up + web::font_rise(f.style.cut).down); }
struct Line { int from, to; float width; bool dots; };
constexpr int kLines = 64;
constexpr uint32_t kDots = 0x2026;
enum { kNoWrap = 0x1000, kNoClip = 0x4000 };

int lines_of(const Text& t, const Font& f, const Format& how, float room, Line out[kLines]) {
    const bool wrap = room > 0 && !(how.flags & kNoWrap), dots = how.trimming >= 3;
    int n = 0, at = 0;
    while (at < t.n && n < kLines) {
        Line l{at, at, 0, false};
        int space = -1, i = at;
        float before_space = 0, before_dots = 0;
        int dots_at = at;
        const float dot = dots ? width_of(kDots, f) : 0;
        bool full = false;
        while (i < t.n && t.s[i] != '\n') {
            const int here = i;
            const uint32_t c = next(t, &i);
            if (c == '\r') continue;
            const float w = width_of(c, f);
            if (c == ' ') space = here, before_space = l.width;
            if (room > 0 && l.width + w > room + 0.01f && (dots || wrap) && c != ' ') { full = true; i = here; break; }
            l.width += w, l.to = i;
            if (l.width + dot <= room) before_dots = l.width, dots_at = i;
        }
        if (full && wrap && space > at) l.to = space, l.width = before_space, i = space + 1;
        else if (full && wrap && l.to > at) {}
        else if (full) {
            l.to = dots_at, l.width = before_dots + dot, l.dots = true;
            while (i < t.n && t.s[i] != '\n') i++;
        }
        out[n++] = l;
        at = i < t.n && t.s[i] == '\n' ? i + 1 : i > at ? i : at + 1;
    }
    return n;
}
Text text_from(const wchar_t* s, int n) {
    if (n < 0)
        for (n = 0; s[n];) n++;
    return {s, n};
}

struct Shown {
    static constexpr int kMost = 200;
    wchar_t room[kMost * 2];
    Text t;
    bool changed = false;
    explicit Shown(const Text& from, bool key = false) : t(from) {
        bool any = false;
        for (int i = 0; i < from.n && !any; i++) any = (from.s[i] >= 'A' && from.s[i] <= 'Z') || (from.s[i] >= 0x2190 && from.s[i] <= 0x2193);
        if (!any || from.n > kMost) return;
        char plain[kMost * 3 + 1], named[kMost * 6];
        int n = 0;
        for (int i = 0; i < from.n; i++) {
            const uint32_t c = static_cast<uint16_t>(from.s[i]);
            if (!c || (c >= 0xd800 && c < 0xe000)) return;
            if (c < 0x80) plain[n++] = static_cast<char>(c);
            else if (c < 0x800) plain[n++] = static_cast<char>(0xc0 | c >> 6), plain[n++] = static_cast<char>(0x80 | (c & 63));
            else plain[n++] = static_cast<char>(0xe0 | c >> 12), plain[n++] = static_cast<char>(0x80 | (c >> 6 & 63)), plain[n++] = static_cast<char>(0x80 | (c & 63));
        }
        plain[n] = 0;
        const char* const to = key ? host_key_name(plain, named, sizeof named, true) : host_button_names(plain, named, sizeof named, true);
        if (to == plain) return;
        int size = 0;
        for (const uint8_t* p = reinterpret_cast<const uint8_t*>(to); *p;) {
            if (size == kMost * 2) return;
            const uint32_t c = *p < 0x80 ? *p : *p < 0xe0 ? (*p & 31u) << 6 | (p[1] & 63u) : (*p & 15u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u);
            p += *p < 0x80 ? 1 : *p < 0xe0 ? 2 : 3;
            room[size++] = static_cast<wchar_t>(c);
        }
        t = {room, size}, changed = true;
    }
};

struct RectF { float x, y, w, h; };
const Format kPlain{};

void box_on(web::Path* p, const web::Matrix& m, float x, float y, float w, float h) {
    p->move(m.at(x, y)), p->line(m.at(x + w, y)), p->line(m.at(x + w, y + h)), p->line(m.at(x, y + h)), p->close();
}
void draw_key(Graphics& g, const Text& name, const Font& f, const RectF& box, const Ink& ink) {
    const float side = fminf(box.w, box.h > 0 ? box.h : box.w), x = box.x + (box.w - side) / 2, y = box.y + ((box.h > 0 ? box.h : side) - side) / 2;
    const web::Matrix m = g.device();
    const float u = side / 32;
    web::Path panel;
    box_on(&panel, m, x + 5 * u, y + 2 * u, 22 * u, 12 * u);
    box_on(&panel, m, x + 7 * u, y + 4 * u, 18 * u, 8 * u);
    fill(g, panel, ink, true);
    web::Path rest;
    box_on(&rest, m, x + 12 * u, y + 16.5f * u, 8 * u, 2 * u);
    box_on(&rest, m, x + 15 * u, y + 15 * u, 2 * u, 1.5f * u);
    box_on(&rest, m, x + 15 * u, y + 18.5f * u, 2 * u, 1.5f * u);
    struct Shape { const char* name; uint32_t drawn; };
    constexpr Shape kShapes[] = {{"Triangle", 0x25B3}, {"Circle", 0x25CB}, {"X", 0x2715}, {"Square", 0x25A1}};
    char word[10] = {};
    for (int i = 6; i < name.n && i < 15; i++) word[i - 6] = static_cast<char>(name.s[i]);
    if (!strcmp(word, "Options")) {
        for (int k = 0; k < 3; k++) box_on(&rest, m, x + 9 * u, y + (21.5f + 3.5f * k) * u, 14 * u, 2 * u);
        fill(g, rest, ink, false);
        return;
    }
    fill(g, rest, ink, false);
    uint32_t letters[10];
    int n = 0;
    for (const Shape& shape : kShapes)
        if (!strcmp(word, shape.name)) letters[n++] = shape.drawn;
    if (!n)
        for (; word[n]; n++) letters[n] = static_cast<uint8_t>(word[n]);
    web::Style small = f.style;
    small.font = 13 * u, small.weight = 700, small.cut = web::Cut::Plain;
    float wide = 0;
    for (int i = 0; i < n; i++) wide += web::char_width(letters[i], small);
    const float squeeze = wide > 28 * u ? 28 * u / wide : 1;
    float at = x + (side - wide * squeeze) / 2;
    for (int i = 0; i < n; i++) {
        web::Path p;
        web::glyph_path(letters[i], small, m.then({squeeze, 0, 0, 1, at, y + 31 * u}), &p);
        fill(g, p, ink, false);
        at += web::char_width(letters[i], small) * squeeze;
    }
}

constexpr int kKeyLetters = 12;
float light(uint32_t c) { return (.3f * static_cast<float>(c >> 16 & 255) + .59f * static_cast<float>(c >> 8 & 255) + .11f * static_cast<float>(c & 255)) / 255; }
float line_width(const Text& t, const Font& f) {
    float wide = 0;
    for (int i = 0; i < t.n;) wide += width_of(next(t, &i), f);
    return wide;
}
bool on_a_key(const Graphics& g, const Text& t, const Font& f, const RectF& box, uint32_t color) {
    const Patch& k = g.last;
    if (!t.n || t.n > kKeyLetters || k.color >> 24 < 240 || color >> 24 < 200 || fabsf(light(k.color) - light(color)) < .4f) return false;
    const web::Matrix m = g.device();
    const float size = f.style.font * fabsf(m.d), wide = line_width(t, f) * fabsf(m.a), w = k.x1 - k.x0, h = k.y1 - k.y0;
    if (h < size || h > 2.6f * size || w < wide || w > wide + 1.7f * size) return false;
    const web::Pt mid = m.at(box.x + box.w / 2, box.y + box.h / 2);
    return fabsf(mid.x - (k.x0 + k.x1) / 2) <= size / 2 && fabsf(mid.y - (k.y0 + k.y1) / 2) <= size / 2;
}

int GdipDrawString(void* h, const wchar_t* s, int n, void* font, const RectF* box, void* format, void* brush) {
    Graphics* const g = as<Graphics>(h, Is::Graphics);
    const Font* f = as<Font>(font, Is::Font);
    const Brush* const b = as<Brush>(brush, Is::Brush);
    const Format* const given = as<Format>(format, Is::Format);
    if (!g || !f || !b || !s || !box) return kBadParameter;
    const Format& how = given ? *given : kPlain;
    const Text mine = text_from(s, n);
    const bool key = on_a_key(*g, mine, *f, *box, b->color);
    const Shown shown(mine, key);
    const Text& t = shown.t;
    Font smaller = *f;
    if (key && shown.changed && box->w > 0) {
        const float wide = line_width(t, *f) + 2.2f * f->style.font * kMargin;
        if (wide > box->w) smaller.style.font *= fmaxf(box->w / wide, .6f), f = &smaller;
    }
    const float margin = f->style.font * kMargin, room = box->w > 0 ? box->w - 2 * margin : 0;
    if (shown.changed && mine.n <= 3 && box->w > 0 && t.n > 6 && t.s[0] == 'T' && t.s[5] == '+') {
        float wide = 0;
        for (int i = 0; i < t.n;) wide += width_of(next(t, &i), *f);
        if (wide > room && box->w < 2.5f * f->style.font) {
            web::fonts_trim();
            draw_key(*g, t, *f, *box, {multiplied(b->color), nullptr, nullptr});
            return kOk;
        }
    }
    Line lines[kLines];
    const int count = lines_of(t, *f, how, box->w > 0 && room <= 0 ? 0.01f : room, lines);
    const float high = high_of(*f), up = up_of(*f);
    const float spare = box->h - high * static_cast<float>(count);
    float y = box->y + (how.line_align == 1 ? spare / 2 : how.line_align == 2 ? spare : 0);

    const web::Matrix m = g->device();
    const bool upright = m.upright() && m.a > 0 && m.d > 0;
    const Ink ink{multiplied(b->color), nullptr, nullptr};
    int from = 0, to = 1 << 20;
    if (upright && box->w > 0 && !(how.flags & kNoClip)) from = static_cast<int>(floorf(m.at(box->x, 0).x)), to = static_cast<int>(ceilf(m.at(box->x + box->w, 0).x));
    web::fonts_trim();
    for (int k = 0; k < count; k++, y += high) {
        const Line& l = lines[k];
        if (box->h > 0 && k > 0 && y >= box->y + box->h) break;
        const float left = box->w > 0 || how.align == 0 ? margin : 0;
        float x = box->x + (how.align == 1 ? (box->w - l.width) / 2 : how.align == 2 ? box->w - l.width - left : left);
        for (int i = l.from; i < l.to || (i == l.to && l.dots);) {
            const bool dots = i >= l.to;
            const uint32_t c = dots ? (i++, kDots) : next(t, &i);
            if (upright) {
                const web::Pt at = m.at(x, y + up);
                const float line = floorf(at.y + 0.5f);
                if (const web::Mask* const letter = web::glyph(c, f->style, m.a, m.d, at.x)) paint(*g, *letter, static_cast<int>(floorf(at.x)), static_cast<int>(line), ink, false, from, to);
            } else {
                web::Path p;
                web::glyph_path(c, f->style, m.then({1, 0, 0, 1, x, y + up}), &p);
                fill(*g, p, ink, false);
            }
            x += width_of(c, *f);
            thread_breathe();
        }
    }
    return kOk;
}
int GdipMeasureString(void* h, const wchar_t* s, int n, void* font, const RectF* box, void* format, RectF* out, int* fitted, int* line_count) {
    const Font* const f = as<Font>(font, Is::Font);
    const Format* const given = as<Format>(format, Is::Format);
    if (!as<Graphics>(h, Is::Graphics) || !f || !s || !box || !out) return kBadParameter;
    const Format& how = given ? *given : kPlain;
    const Shown shown(text_from(s, n));
    const Text& t = shown.t;
    const float margin = f->style.font * kMargin;
    Line lines[kLines];
    const int count = lines_of(t, *f, how, box->w > 0 ? fmaxf(box->w - 2 * margin, 0.01f) : 0, lines);
    float wide = 0;
    for (int i = 0; i < count; i++) wide = fmaxf(wide, lines[i].width);
    const float w = count ? wide + 2 * margin : 0, high = high_of(*f) * static_cast<float>(count);
    *out = {box->x + (how.align == 1 ? (box->w - w) / 2 : how.align == 2 ? box->w - w : 0), box->y + (how.line_align == 1 ? (box->h - high) / 2 : how.line_align == 2 ? box->h - high : 0), w, high};
    if (fitted) {
        const int fit = count ? lines[count - 1].to : 0, all = text_from(s, n).n;
        *fitted = !shown.changed ? fit : fit >= t.n ? all : fit < all ? fit : all;
    }
    if (line_count) *line_count = count;
    return kOk;
}

const Row kRows[] = {
    VP_ROW(GdipCreateFontFamilyFromName), VP_ROW(GdipDeleteFontFamily), VP_ROW(GdipCreateFont), VP_ROW(GdipDeleteFont), VP_ROW(GdipCreateStringFormat),
    VP_ROW(GdipDeleteStringFormat), VP_ROW_AS("GdipSetStringFormatAlign", set<&Format::align>), VP_ROW_AS("GdipSetStringFormatLineAlign", set<&Format::line_align>),
    VP_ROW_AS("GdipSetStringFormatFlags", set<&Format::flags>), VP_ROW_AS("GdipSetStringFormatTrimming", set<&Format::trimming>), VP_ROW(GdipDrawString), VP_ROW(GdipMeasureString),
};
const Table kTable = table_of(kRows);

}
}

const Table* gdiplus_text_table() { return &gdip::kTable; }

}
}
