#pragma once
#include <unordered_map>

#include "base.h"

namespace web {

struct Color {
    uint8_t r = 0, g = 0, b = 0, a = 0;
    bool operator==(const Color& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
    bool operator!=(const Color& o) const { return !(*this == o); }
};

struct Len {
    float px = 0, pct = 0;
    bool set = false;
    bool operator==(const Len& o) const { return px == o.px && pct == o.pct && set == o.set; }
    bool definite(float base) const { return set && (pct == 0 || base >= 0); }
    float of(float base) const { return px + (pct != 0 ? pct * base / 100 : 0); }
};
inline Len px(float v) { return {v, 0, true}; }

enum class Display : uint8_t { Inline, Block, InlineBlock, Flex, InlineFlex, Grid, InlineGrid, Table, Row, RowGroup, Cell, Contents, None };
enum class Position : uint8_t { Static, Relative, Absolute, Fixed };
enum class Align : uint8_t { Auto, Stretch, Start, End, Center, Baseline, Between, Around, Evenly };
enum class VAlign : uint8_t { Baseline, Middle, Top, Bottom, Length };
enum class Fit : uint8_t { Fill, Cover, Contain, None };
enum class Case : uint8_t { None, Upper, Lower, Capital };
enum class Line : uint8_t { None, Solid, Dashed };
enum Side { kTop, kRight, kBottom, kLeft };

struct Shadow {
    float x, y, blur, spread;
    Color color;
    bool inset;
    bool operator==(const Shadow& o) const { return x == o.x && y == o.y && blur == o.blur && spread == o.spread && color == o.color && inset == o.inset; }
};
struct Stop { Color color; Len at; };
struct Backdrop {
    std::vector<Stop> stops;
    float angle = 180;
    bool radial = false;
    std::string url;
    Len x, y, w, h;
    bool repeat = true;
    Fit fit = Fit::None;
};
struct Track {
    enum Kind : uint8_t { Fixed, Fr, Auto } kind;
    Len len;
    float fr;
};
struct Turn {
    enum Kind : uint8_t { Move, Scale, Rotate } kind;
    Len x, y;
};
struct Span { int start = 0, end = 0, span = 1; };
struct Change { Atom what; float seconds, delay; };

struct Vars { mutable int refs = 0; std::unordered_map<Atom, std::string> of; };

enum class Cut : uint8_t { Plain, Narrow, Poster };

struct Style {
    mutable int refs = 0;
    Ref<const Vars> vars;
    Color color{0, 0, 0, 255};
    float font = 16, spacing = 0;
    float line = -1;
    bool line_times = false;
    uint16_t weight = 400;
    Cut cut = Cut::Plain;
    bool italic = false, mono = false, hidden = false, tabular = false;
    Align text_align = Align::Start;
    Case text_case = Case::None;
    bool nowrap = false, keep_spaces = false;
    bool list_marker = true;

    Display display = Display::Inline;
    Position position = Position::Static;
    bool border_box = false, clip = false, scrolls = false, ellipsis = false, has_z = false;
    Len w, h, min_w, min_h, max_w, max_h;
    bool fit_w = false, fit_h = false;
    bool break_any = false;
    Len margin[4] = {px(0), px(0), px(0), px(0)}, pad[4] = {px(0), px(0), px(0), px(0)}, inset[4];
    float border[4] = {3, 3, 3, 3};
    Line border_line[4] = {};
    Color border_color[4];
    bool border_current[4] = {true, true, true, true};
    Len radius[4] = {px(0), px(0), px(0), px(0)};
    float outline = 0, outline_gap = 0;
    Color outline_color;
    Color back;
    std::vector<Backdrop> layers;
    std::vector<Shadow> shadows;
    float opacity = 1, ratio = 0;
    int z = 0;
    Fit fit = Fit::Fill;
    std::vector<Turn> turns;

    bool column = false, reverse = false, wrap = false;
    Align justify = Align::Auto, align = Align::Auto, content = Align::Auto, align_self = Align::Auto, justify_items = Align::Auto,
          justify_self = Align::Auto;
    float grow = 0, shrink = 1;
    Len basis;
    bool basis_content = false;
    float gap_x = 0, gap_y = 0;
    std::vector<Track> cols, rows;
    Span col, row;
    int order = 0;

    VAlign valign = VAlign::Baseline;
    float valign_px = 0;
    bool underline = false;
    float underline_gap = 0;
    int clamp = 0;
    bool plain = false;
    std::string words;
    bool has_words = false;
    std::vector<Change> changes;
    Atom motion = 0;
    float motion_time = 0, motion_delay = 0;
    bool motion_forever = false, motion_back = false, motion_even = false;

    float side(int i) const { return border_line[i] == Line::None ? 0 : border[i]; }
};
using StyleRef = Ref<const Style>;

inline bool is_inline(Display d) { return d == Display::Inline || d == Display::InlineBlock || d == Display::InlineFlex || d == Display::InlineGrid; }
inline bool is_flex(Display d) { return d == Display::Flex || d == Display::InlineFlex; }
inline bool is_grid(Display d) { return d == Display::Grid || d == Display::InlineGrid; }

struct Units { float em, rem; };
bool parse_color(const std::string& s, Color current, Color* out);
bool parse_len(const std::string& s, const Units& u, Len* out);
std::vector<std::string> split(const std::string& s, char by);
bool apply(Style* s, const Style& parent, Atom prop, const std::string& value, const Units& u);
bool parse_motion(const std::string& v, Style* s);
void parse_turns(const std::string& v, const Units& u, std::vector<Turn>* out);

}
