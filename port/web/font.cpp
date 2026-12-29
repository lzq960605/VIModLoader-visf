#include "font.h"

#include <math.h>
#include <stdlib.h>

#include <unordered_map>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../ref/stb/stb_truetype.h"
#pragma clang diagnostic pop

namespace web {
namespace {

constexpr size_t kMostGlyphs = 1500;
constexpr float kSlant = 0.25f;
constexpr float kMono = 0.55f;

struct Face { int weight; stbtt_fontinfo info; float unit; Cut cut; };
std::vector<Face>& faces() { static std::vector<Face>* f = new std::vector<Face>; return *f; }

const Face* face(int weight) {
    const Face* best = nullptr;
    const int want = weight <= 500 ? 400 : weight <= 600 ? 600 : 700;
    for (const Face& f : faces()) if (f.cut == Cut::Plain && (!best || abs(f.weight - want) < abs(best->weight - want))) best = &f;
    return best;
}

constexpr uint16_t kPosterWide[] = {
    176, 270, 370, 626, 547, 693, 576, 185, 313, 313, 281, 533, 168, 294, 185, 396, 536, 381, 502, 530, 500, 537, 542, 392,
    535, 542, 202, 202, 533, 533, 533, 525, 775, 508, 552, 554, 553, 416, 398, 551, 555, 288, 331, 537, 380, 717, 542, 546,
    502, 546, 539, 517, 461, 547, 523, 814, 482, 473, 397, 282, 396, 282, 483, 552, 333, 504, 520, 495, 520, 511, 289, 519,
    524, 274, 280, 478, 274, 771, 523, 511, 519, 518, 358, 471, 305, 522, 437, 669, 434, 448, 351, 370, 271, 370, 525};
struct Stretch { const Face* face; float wide, tall, x; };

struct Drawn { uint32_t code; float width; const char* d; };
constexpr Drawn kDrawn[] = {
    {0x25b6, 0.99f, "M.17 -.72L.83 -.36L.17 0Z"}, {0x25c0, 0.99f, "M.83 -.72L.17 -.36L.83 0Z"},
    {0x232b, 1.2f, "M.36 -.72H1.12V0H.36L.06 -.36ZM.40 -.65L.15 -.36L.40 -.07H1.05V-.65ZM.52 -.56L.70 -.41L.88 -.56L.93 -.51L.76 -.36L.93 -.21L.88 -.16L.70 -.31L.52 -.16L.47 -.21L.64 -.36L.47 -.51Z"},
    {0x2713, 0.8f, "M.08 -.33L.15 -.40L.31 -.22L.66 -.68L.74 -.62L.32 -.07Z"},
    {0x2715, 0.9f, "M.13 -.66L.20 -.73L.45 -.48L.70 -.73L.77 -.66L.52 -.41L.77 -.16L.70 -.09L.45 -.34L.20 -.09L.13 -.16L.38 -.41Z"},
    {0x25cb, 0.9f, "M.80 -.41A.35 .35 0 1 1 .10 -.41A.35 .35 0 1 1 .80 -.41ZM.71 -.41A.26 .26 0 1 0 .19 -.41A.26 .26 0 1 0 .71 -.41Z"},
    {0x25a1, 0.9f, "M.14 -.72H.76V-.10H.14ZM.23 -.63V-.19H.67V-.63Z"},
    {0x25b3, 0.9f, "M.45 -.80L.84 -.12H.06ZM.45 -.62L.215 -.21H.685Z"},
    {0x2212, 0.684f, "M.09 -.38H.594V-.31H.09Z"},
    {0x2190, 1.f, "M.10 -.35L.36 -.61L.41 -.56L.235 -.385H.90V-.315H.235L.41 -.14L.36 -.09Z"},
    {0x2192, 1.f, "M.90 -.35L.64 -.61L.59 -.56L.765 -.385H.10V-.315H.765L.59 -.14L.64 -.09Z"},
    {0x2191, 0.7f, "M.35 -.72L.09 -.46L.14 -.41L.315 -.585V0H.385V-.585L.56 -.41L.61 -.46Z"},
    {0x2193, 0.7f, "M.35 0L.09 -.26L.14 -.31L.315 -.135V-.72H.385V-.135L.56 -.31L.61 -.26Z"}};
const Drawn* drawn(uint32_t c) {
    if (c == 0x2714) c = 0x2713;
    for (const Drawn& d : kDrawn) if (d.code == c) return &d;
    return nullptr;
}
uint32_t plain_char(uint32_t c) { return c == 0xa0 || c == 0x202f || c == 0x2009 ? ' ' : c == 0x2011 ? '-' : c; }
bool unseen(uint32_t c) { return c == 0x200b || c == 0x200d || c == 0xfe0f || c == 0xfeff || c < 32; }

struct Char { int glyph; float width; };
const Char& measured(const Face& f, uint32_t c) {
    static std::unordered_map<uint64_t, Char>* all = new std::unordered_map<uint64_t, Char>;
    const uint64_t key = static_cast<uint64_t>(f.weight) << 32 | static_cast<uint64_t>(f.cut) << 48 | c;
    const auto it = all->find(key);
    if (it != all->end()) return it->second;
    Char m{stbtt_FindGlyphIndex(&f.info, static_cast<int>(c)), 0};
    if (const Drawn* d = m.glyph ? nullptr : drawn(c)) m.width = d->width;
    else {
        int w = 0, left;
        stbtt_GetGlyphHMetrics(&f.info, m.glyph, &w, &left);
        m.width = static_cast<float>(w) * f.unit;
    }
    return (*all)[key] = m;
}

Stretch fit_of(uint32_t c, const Style& s, float* width) {
    constexpr float kLike = 0.935f, kSquashed = 0.67f;
    constexpr float kPosterTall = 0.921f, kPosterLike = 1.074f, kLeast = 0.8f, kMost = 1.15f;
    const Face* const plain = face(s.weight);
    if (!plain) return {};
    if (s.cut == Cut::Plain) return *width = measured(*plain, c).width, Stretch{plain, 1, 1, 0};
    for (const Face& f : faces()) {
        if (f.cut != s.cut) continue;
        const Char& m = measured(f, c);
        if (!m.glyph) break;
        if (s.cut == Cut::Narrow) return *width = m.width * kLike, Stretch{&f, kLike, 1, 0};
        const bool known = c - ' ' < sizeof kPosterWide / sizeof *kPosterWide;
        *width = known ? static_cast<float>(kPosterWide[c - ' ']) / 1000 : m.width * kPosterLike;
        const float wide = m.width > 0 ? fminf(fmaxf(*width / m.width, kLeast), kMost) : 1;
        return {&f, wide, kPosterTall, (*width - m.width * wide) / 2};
    }
    return *width = measured(*plain, c).width * kSquashed, Stretch{plain, kSquashed, 1, 0};
}

std::unordered_map<uint64_t, Mask>& kept() { static auto* k = new std::unordered_map<uint64_t, Mask>; return *k; }

}

bool font_add(int weight, const uint8_t* ttf, Cut cut) {
    Face f{weight, {}, 0, cut};
    if (!stbtt_InitFont(&f.info, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) return false;
    f.unit = stbtt_ScaleForMappingEmToPixels(&f.info, 1);
    faces().push_back(f);
    return true;
}

float char_width(uint32_t c, const Style& s) {
    c = plain_char(c);
    float width = 0;
    if (unseen(c) || !fit_of(c, s, &width).face) return 0;
    return (s.mono ? kMono : width) * s.font + s.spacing;
}
float text_width(const std::string& s, const Style& st) {
    float w = 0;
    for (const char *p = s.data(), *e = p + s.size(); p < e;) w += char_width(next_char(&p, e), st);
    return w;
}
Rise font_rise(Cut cut) {
    return cut == Cut::Poster ? Rise{0.96f, 0.26f} : cut == Cut::Narrow ? Rise{0.83f, 0.37f} : Rise{kFontUp, kFontDown};
}
float line_height(const Style& s) {
    return s.line < 0 ? font_up(s) + font_down(s) : s.line_times ? s.line * s.font : s.line;
}

void glyph_path(uint32_t c, const Style& s, const Matrix& place, Path* out) {
    c = plain_char(c);
    float width = 0;
    const Stretch fit = unseen(c) ? Stretch{} : fit_of(c, s, &width);
    const Face* const f = fit.face;
    if (!f) return;
    const Char& m = measured(*f, c);
    Matrix k{s.font * fit.wide, 0, s.italic ? -kSlant * s.font : 0, s.font * fit.tall, fit.x * s.font, 0};
    if (s.mono) k.e = (kMono - m.width) / 2 * s.font;
    k = place.then(k);
    if (!m.glyph) {
        if (const Drawn* d = drawn(c)) { svg_path(d->d, k, out); return; }
    }
    stbtt_vertex* v = nullptr;
    const int n = stbtt_GetGlyphShape(&f->info, m.glyph, &v);
    const auto at = [&](int x, int y) { return k.at(static_cast<float>(x) * f->unit, static_cast<float>(-y) * f->unit); };
    for (int i = 0; i < n; i++) {
        const stbtt_vertex& p = v[i];
        if (p.type == STBTT_vmove) out->move(at(p.x, p.y));
        else if (p.type == STBTT_vline) out->line(at(p.x, p.y));
        else if (p.type == STBTT_vcurve) out->quad(at(p.cx, p.cy), at(p.x, p.y));
        else out->cubic(at(p.cx, p.cy), at(p.cx1, p.cy1), at(p.x, p.y));
    }
    stbtt_FreeShape(&f->info, v);
}

const Mask* glyph(uint32_t c, const Style& s, float sx, float sy, float x) {
    const int quarter = static_cast<int>((x - floorf(x)) * 4) & 3;
    const Face* f = face(s.weight);
    if (!f) return nullptr;
    const uint64_t size = static_cast<uint64_t>(s.font * sy * 32 + 0.5f) & 0xffff, wide = static_cast<uint64_t>(sx / sy * 128 + 0.5f) & 0x3ff;
    const uint64_t key = static_cast<uint64_t>(c & 0x1fffff) | static_cast<uint64_t>(quarter) << 21 | size << 23 | wide << 39 | static_cast<uint64_t>(f->weight / 100) << 49 |
                         static_cast<uint64_t>(s.italic) << 53 | static_cast<uint64_t>(s.mono) << 54 | static_cast<uint64_t>(s.cut) << 55;
    const auto it = kept().find(key);
    if (it != kept().end()) return it->second.w ? &it->second : nullptr;
    Path p;
    glyph_path(c, s, Matrix{sx, 0, 0, sy, static_cast<float>(quarter) / 4 + 0.125f, 0}, &p);
    Mask& m = kept()[key];
    if (!p.pts.empty()) fill(p, -4096, -4096, 4096, 4096, &m);
    return m.w ? &m : nullptr;
}
void fonts_trim() { if (kept().size() > kMostGlyphs) kept().clear(); }

}
