#include "surface.h"

#include <string.h>

#include "asked.h"
#include "bc7.h"
#include "page_sheet.h"
#include "surface_sheet.h"

namespace vp {
namespace ui {
namespace {

constexpr int kBlocksInTile = kTileBlocks * kTileBlocks;
constexpr int kMostCells = 600;
constexpr int kPatience = 12;
constexpr int kEmptyDraws = 60;

struct Tile {
    uint8_t bits[kTileBytes];
    uint64_t whole;
    uint32_t mark[kBlocksInTile];
    int slot, step;
};
struct Grid {
    Tile** cells;
    int w, h, cols, rows, count;
    int rough;
    int all() const { return cols * rows + rough; }
};
constexpr int kRough = 4;
int rough_cols(const Grid& g) { return (g.cols + kRough - 1) / kRough; }
int rough_for(const Grid& g) { return rough_cols(g) * ((g.rows + kRough - 1) / kRough); }
struct Place { float x, y, w, h, opacity; };
struct Surface {
    bool used, busy, closing;
    uint32_t z;
    Grid shown, next;
    Place place, want;
    int waited;
};

Surface g_all[kSurfaces];
uint32_t g_top;
int g_idle, g_hidden;
void* (*g_take)(size_t);
void (*g_give)(void*);
SurfaceStats g_stats;

bool has(const Grid& g, const Tile* t) {
    for (int i = 0; g.cells && i < g.all(); i++)
        if (g.cells[i] == t) return true;
    return false;
}
void drop(Grid* g, const Grid* keep, const Grid* and_keep = nullptr) {
    for (int i = 0; g->cells && i < g->all(); i++) {
        Tile* const t = g->cells[i];
        if (!t || (keep && has(*keep, t)) || (and_keep && has(*and_keep, t))) continue;
        sheet_give(t->slot);
        g_give(t);
    }
    if (g->cells) g_give(g->cells);
    *g = {};
}

enum Plan : uint8_t { kNothing, kWhole, kHalf };

struct Source {
    const uint32_t* px;
    int w, h, stride, rw, rh;
    void block(int x, int y, int step, uint32_t out[16]) const {
        const bool within = rw == w && x >= 0 && y >= 0 && x + 4 * step <= w && y + 4 * step <= h;
        const uint32_t* const line = px + static_cast<int64_t>(y) * stride + x;
        if (step == 1) {
            for (int i = 0; within && i < 4; i++) memcpy(out + i * 4, line + static_cast<int64_t>(i) * stride, 16);
            for (int i = 0; !within && i < 16; i++) out[i] = at(x + i % 4, y + i / 4);
            return;
        }
        constexpr uint32_t kPair = 255u << 16 | 255u, kHalf = 2u << 16 | 2u;
        const int apart = step / 2, in = step / 4;
        const int64_t down = int64_t{apart} * stride;
        for (int i = 0; i < 16; i++) {
            const int u = i % 4 * step + in, v = i / 4 * step + in;
            const uint32_t* const p = line + static_cast<int64_t>(v) * stride + u;
            const uint32_t a = within ? p[0] : at(x + u, y + v), b = within ? p[apart] : at(x + u + apart, y + v);
            const uint32_t c = within ? p[down] : at(x + u, y + v + apart), d = within ? p[down + apart] : at(x + u + apart, y + v + apart);
            const uint32_t low = (a & kPair) + (b & kPair) + (c & kPair) + (d & kPair) + kHalf;
            const uint32_t high = (a >> 8 & kPair) + (b >> 8 & kPair) + (c >> 8 & kPair) + (d >> 8 & kPair) + kHalf;
            out[i] = (low >> 2 & kPair) | (high >> 2 & kPair) << 8;
        }
    }
    uint64_t detail(int col, int row) const {
        const int x0 = col * kTileInner, y0 = row * kTileInner, x1 = x0 + 2 * kTileInner, y1 = y0 + 2 * kTileInner;
        constexpr uint32_t kFlat = 40;
        uint64_t sum = 0, flat = 0, all = 1;
        for (int y = y0; y + 1 < y1 && y + 1 < rh; y += 2)
            for (int x = x0; x + 1 < x1 && x + 1 < rw; x += 2) {
                const bool same = rw == w;
                const uint32_t* const p = px + static_cast<int64_t>(y) * stride + x;
                const uint32_t a = same ? p[0] : at(x, y), b = same ? p[1] : at(x + 1, y), c = same ? p[stride] : at(x, y + 1), d = same ? p[stride + 1] : at(x + 1, y + 1);
                uint32_t off = 0;
                for (int s = 8; s < 32; s += 16) {
                    const int i = static_cast<int>(a >> s & 255) - static_cast<int>(d >> s & 255), j = static_cast<int>(b >> s & 255) - static_cast<int>(c >> s & 255);
                    off += static_cast<uint32_t>(i * i + j * j);
                }
                sum += off, flat += off < kFlat, all++;
            }
        const uint64_t part = flat * 32 / all;
        return sum * part * part * part >> 10;
    }
    uint32_t at(int x, int y) const {
        x = x < 0 ? 0 : x >= rw ? rw - 1 : x, y = y < 0 ? 0 : y >= rh ? rh - 1 : y;
        if (rw == w) return px[static_cast<int64_t>(y) * stride + x];
        const int x0 = static_cast<int>(int64_t{x} * w / rw), x1 = static_cast<int>((int64_t{x} + 1) * w / rw), y0 = static_cast<int>(int64_t{y} * h / rh), y1 = static_cast<int>((int64_t{y} + 1) * h / rh);
        uint32_t sum[4] = {}, n = 0;
        for (int v = y0; v < (y1 > y0 ? y1 : y0 + 1); v++)
            for (int u = x0; u < (x1 > x0 ? x1 : x0 + 1); u++, n++)
                for (int c = 0; c < 4; c++) sum[c] += px[static_cast<int64_t>(v) * stride + u] >> (8 * c) & 255;
        uint32_t p = 0;
        for (int c = 0; c < 4; c++) p |= (sum[c] + n / 2) / n << (8 * c);
        return p;
    }
    struct Sum {
        uint64_t v[4] = {1, 2, 3, 4};
        void add(const uint32_t* p, int left) {
            for (; left >= 8; left -= 8, p += 8) {
                uint64_t in[4];
                memcpy(in, p, sizeof in);
                for (int i = 0; i < 4; i++) v[i] = stir(v[i], in[i]);
            }
            for (int i = 0; i < left; i++) v[i % 4] = stir(v[i % 4], p[i]);
        }
        uint64_t all() const { return stir(stir(stir(v[0], v[1]), v[2]), v[3]) | 1; }
    };
    uint64_t look(int x0, int y0, int side) const {
        if (rw != w) return 0;
        const int x1 = x0 + side < w ? x0 + side : w, y1 = y0 + side < h ? y0 + side : h;
        x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0;
        Sum sum;
        for (int y = y0; y < y1; y++) sum.add(px + static_cast<int64_t>(y) * stride + x0, x1 - x0);
        return sum.all();
    }
    static constexpr int kMostAcross = 72;
    void looks(int row, int cols, const uint8_t* plan, uint64_t* out, void (*breathe)()) const {
        constexpr int kBetween = 8;
        Sum sums[kMostAcross];
        const int from = row * kTileInner - 1, y0 = from < 0 ? 0 : from, y1 = from + kTileSide < h ? from + kTileSide : h;
        for (int y = y0; y < y1; y++) {
            if (breathe && (y - y0) % kBetween == 0) breathe();
            const uint32_t* const line = px + static_cast<int64_t>(y) * stride;
            for (int c = 0; c < cols; c++) {
                if (plan[c] != kWhole) continue;
                const int left = c * kTileInner - 1, x0 = left < 0 ? 0 : left, x1 = left + kTileSide < w ? left + kTileSide : w;
                sums[c].add(line + x0, x1 - x0);
            }
        }
        for (int c = 0; c < cols; c++) out[c] = plan[c] == kWhole ? sums[c].all() : 0;
    }
    static uint64_t stir(uint64_t h, uint64_t v) {
        constexpr uint64_t kMix = 18397679294719823053ull;
        h = (h ^ v) * kMix;
        return h ^ h >> 32;
    }
    bool seen(int col, int row) const {
        const int x0 = static_cast<int>(int64_t{col} * kTileInner * w / rw), y0 = static_cast<int>(int64_t{row} * kTileInner * h / rh);
        const int x1 = static_cast<int>((int64_t{col} + 1) * kTileInner * w / rw) + 1, y1 = static_cast<int>((int64_t{row} + 1) * kTileInner * h / rh) + 1;
        for (int y = y0; y < y1 && y < h; y++) {
            const uint32_t* const line = px + static_cast<int64_t>(y) * stride;
            uint32_t any = 0;
            for (int x = x0; x < x1 && x < w; x++) any |= line[x];
            if (any >> 24) return true;
        }
        return false;
    }
};
int cells_for(int n) { return (n + kTileInner - 1) / kTileInner; }

uint32_t mark_of(const uint32_t p[16]) {
    constexpr uint64_t kSeed = 11400714819323198485ull, kMix = 18397679294719823053ull;
    uint64_t h = kSeed;
    for (int i = 0; i < 16; i += 2) h = (h ^ (p[i] | uint64_t{p[i + 1]} << 32)) * kMix, h ^= h >> 32;
    return static_cast<uint32_t>(h) | 1;
}

Tile* build(const Source& s, int col, int row, int step, uint64_t whole, Tile* old, void (*breathe)()) {
    constexpr int kBetween = 4;
    if (old && old->step != step) old = nullptr;
    if (breathe) breathe();
    if (old && whole && old->whole == whole) return g_stats.same++, old;
    Tile* t = old;
    for (int b = 0; b < kBlocksInTile; b++) {
        if (breathe && b % (kTileBlocks * kBetween) == 0) breathe();
        uint32_t p[16];
        s.block(col * kTileInner + (b % kTileBlocks * 4 - 1) * step, row * kTileInner + (b / kTileBlocks * 4 - 1) * step, step, p);
        const uint32_t mark = mark_of(p);
        if (t && t->mark[b] == mark) continue;
        if (t == old) {
            t = static_cast<Tile*>(g_take(sizeof(Tile)));
            if (!t) return nullptr;
            if (old) memcpy(t, old, sizeof *t);
            else memset(t, 0, sizeof *t);
            t->slot = -1, t->step = step;
        }
        t->mark[b] = mark;
        bc7_encode(p, t->bits + b * 16);
        g_stats.blocks++;
    }
    if (t) t->whole = whole;
    return t;
}

int tiles_of_others(const Surface* me) {
    int n = 0;
    for (const Surface& s : g_all)
        if (s.used && &s != me) n += s.next.cells ? s.next.count : s.shown.count;
    return n;
}

bool halve(const Source& s, const Grid* last, int room, Grid* g, uint8_t plan[kMostCells], void (*breathe)()) {
    uint64_t detail[kMostCells / 2];
    uint8_t cells[kMostCells / 2];
    const int cols = (g->cols + 1) / 2, groups = cols * ((g->rows + 1) / 2);
    if (groups > kMostCells / 2) return false;
    const auto first = [&](int k) { return k / cols * 2 * g->cols + k % cols * 2; };
    int least = 0;
    for (int k = 0; k < groups; k++) {
        const int at = first(k), right = at % g->cols + 1 < g->cols, down = at / g->cols + 1 < g->rows;
        cells[k] = static_cast<uint8_t>(plan[at] + (right ? plan[at + 1] : 0) + (down ? plan[at + g->cols] : 0) + (right && down ? plan[at + g->cols + 1] : 0));
        least += cells[k] > 0;
    }
    if (least > room) return false;
    for (int k = 0; k < groups; k++) {
        const int at = first(k);
        if (breathe) breathe();
        detail[k] = cells[k] > 1 ? s.detail(at % g->cols, at / g->cols) : 0;
        if (last && last->cells[at] && last->cells[at]->step == 2) detail[k] /= 2;
    }
    while (g->count > room) {
        int k = -1;
        for (int i = 0; i < groups; i++)
            if (cells[i] > 1 && (k < 0 || detail[i] / (cells[i] - 1u) < detail[k] / (cells[k] - 1u))) k = i;
        if (k < 0) return false;
        const int at = first(k);
        if (at % g->cols + 1 < g->cols) plan[at + 1] = kNothing;
        if (at / g->cols + 1 < g->rows) plan[at + g->cols] = kNothing;
        if (at % g->cols + 1 < g->cols && at / g->cols + 1 < g->rows) plan[at + g->cols + 1] = kNothing;
        plan[at] = kHalf, g->count -= cells[k] - 1, cells[k] = 0, g_stats.halved++;
    }
    return true;
}

bool fit(Source* s, const Grid& last, int others, Grid* g, uint8_t plan[kMostCells], void (*breathe)()) {
    g_stats.halved = 0;
    constexpr int kEighths[] = {8, 7, 6, 5, 4, 3, 2};
    for (const int k : kEighths) {
        s->rw = (s->w * k + 7) / 8, s->rh = (s->h * k + 7) / 8;
        *g = {nullptr, s->rw, s->rh, cells_for(s->rw), cells_for(s->rh), 0, 0};
        for (int i = 0; i < g->cols * g->rows; i++) g->count += plan[i] = s->seen(i % g->cols, i / g->cols) ? kWhole : kNothing;
        if (g->count + others > kSurfaceSmallSlots / 2) sheet_large();
        const int room = sheet_slots() - others;
        const int rough = rough_for(*g), spare = room / 6 > rough ? room / 6 : rough, easy = room - (spare < room / 2 ? spare : room / 2);
        if (g->cols * g->rows > kMostCells) continue;
        const int both = room / 2, most = both * 5 >= g->count * 3 ? both : easy;
        const bool alike = last.cells && last.w == g->w && last.h == g->h;
        if (g->count > most && !halve(*s, alike ? &last : nullptr, most, g, plan, breathe)) continue;
        g_stats.shrunk += k != 8;
        return true;
    }
    return false;
}

void settle(Surface* s) {
    drop(&s->shown, &s->next);
    s->shown = s->next, s->next = {};
    s->place = s->want, s->waited = 0;
    g_stats.flips++;
}
int without_slot(const Grid& g, int from, int to) {
    int n = 0;
    for (int i = from; i < to; i++) n += g.cells[i] && g.cells[i]->slot < 0;
    return n;
}
bool give_slots(Grid* g, int from, int to) {
    if (without_slot(*g, from, to) > sheet_free(true)) return false;
    for (int i = from; i < to; i++) {
        Tile* const t = g->cells[i];
        if (!t || t->slot >= 0) continue;
        t->slot = sheet_take(true);
        sheet_write(t->slot, t->bits);
        g_stats.uploads++;
    }
    return true;
}
void bring(Surface* s) {
    Grid& g = s->next;
    const int cells = g.cols * g.rows;
    if (give_slots(&g, 0, cells)) return settle(s);
    if (g.rough && give_slots(&g, cells, g.all())) return g_stats.rough++, settle(s);
    if (++s->waited >= kPatience) g_stats.bare++, settle(s);
}
void finish(Grid* g) {
    const int cells = g->cols * g->rows;
    if (!give_slots(g, 0, cells)) return;
    for (int i = cells; i < g->all(); i++)
        if (Tile* const t = g->cells[i]) sheet_give(t->slot), g_give(t), g->cells[i] = nullptr;
    g->rough = 0;
}
template <class F> void each_tile(F f) {
    for (Surface& s : g_all) {
        Grid* const both[] = {&s.shown, &s.next};
        for (Grid* g : both)
            for (int i = 0; g->cells && i < g->all(); i++)
                if (g->cells[i]) f(g->cells[i]);
    }
}
void write_again(uint32_t lost) {
    g_stats.reloads++;
    each_tile([&](Tile* t) { if (t->slot >= 0 && lost >> sheet_number(t->slot) & 1) sheet_write(t->slot, t->bits); });
}
void leave_large() {
    int all = 0;
    for (const Surface& s : g_all) {
        if (s.busy || s.next.cells) return;
        all += s.shown.count;
    }
    if (all > kSurfaceSmallSlots / 2) return;
    each_tile([](Tile* t) {
        if (t->slot < kSurfaceSmallSlots) return;
        const int to = sheet_take(true);
        if (to < 0) return;
        if (to < kSurfaceSmallSlots) sheet_write(to, t->bits), sheet_give(t->slot), t->slot = to;
        else sheet_give(to);
    });
}
void draw_one(const Surface& s, SurfaceDraw draw) {
    const uint8_t alpha = static_cast<uint8_t>(s.place.opacity * 255.f + 0.5f);
    const Grid& g = s.shown;
    if (!alpha || !g.cells) return;
    const float px = s.place.w / static_cast<float>(g.w), py = s.place.h / static_cast<float>(g.h);
    for (int i = 0; i < g.cols * g.rows; i++) {
        const Tile* const own = g.cells[i];
        if (!own) continue;
        const int cx = i % g.cols, cy = i / g.cols;
        const Tile* const t = own->slot >= 0 ? own : g.rough ? g.cells[g.cols * g.rows + cy / kRough * rough_cols(g) + cx / kRough] : nullptr;
        if (!t || t->slot < 0) continue;
        const int col = cx * kTileInner, row = cy * kTileInner;
        const int side = kTileInner * own->step, w = g.w - col < side ? g.w - col : side, h = g.h - row < side ? g.h - row : side;
        const float across = static_cast<float>(w) / static_cast<float>(t->step), tall = static_cast<float>(h) / static_cast<float>(t->step);
        int x, y;
        sheet_corner(t->slot, &x, &y);
        const float whole = static_cast<float>(sheet_side(t->slot));
        const auto within = [&](int c) { return t == own ? 0.f : static_cast<float>(c % kRough * kTileInner) / static_cast<float>(t->step); };
        const float left = static_cast<float>(x + 1) + within(cx), top = static_cast<float>(y + 1) + within(cy);
        const UvRect uv = {left / whole, top / whole, (left + across) / whole, (top + tall) / whole};
        draw(sheet_texture(t->slot), s.place.x + static_cast<float>(col) * px, s.place.y + static_cast<float>(row) * py, static_cast<float>(w) * px, static_cast<float>(h) * py, uv, alpha);
    }
}
Surface* get(int id) { return id >= 0 && id < kSurfaces && g_all[id].used ? &g_all[id] : nullptr; }
bool any() {
    for (const Surface& s : g_all)
        if (s.used && (s.shown.count || s.next.count)) return true;
    return false;
}

bool visible() {
    for (const Surface& s : g_all)
        if (s.used && (s.shown.count || s.next.count) && (s.place.opacity > 0 || s.want.opacity > 0)) return true;
    return false;
}

}

void surface_install(const SpriteTex tex[kSurfaceTextures]) { sheet_install(tex); }
void surface_memory(void* (*take)(size_t), void (*give)(void*)) { g_take = take, g_give = give, sheet_memory(take, give); }

int surface_open() {
    if (!g_take) return -1;
    for (int i = 0; i < kSurfaces; i++)
        if (!g_all[i].used) return g_all[i] = Surface{}, g_all[i].used = true, g_all[i].z = ++g_top, i;
    return -1;
}
void surface_close(int id) {
    Surface* const s = get(id);
    if (!s) return;
    if (s->busy) { s->closing = true, s->want.opacity = s->place.opacity = 0; return; }
    drop(&s->next, &s->shown), drop(&s->shown, nullptr);
    *s = Surface{};
}
void surface_raise(int id) {
    if (Surface* const s = get(id)) s->z = ++g_top;
}
void surface_place(int id, float x, float y, float w, float h, float opacity) {
    Surface* const s = get(id);
    if (!s || s->closing) return;
    asked_place(id, x, y, w, h, opacity);
    s->want = {x, y, w, h, opacity < 0 ? 0 : opacity > 1 ? 1 : opacity};
    if (!s->next.cells) s->place = s->want;
    else s->place.opacity = s->want.opacity;
}

bool surface_put(int id, const uint32_t* px, int w, int h, int stride, void (*breathe)()) {
    Surface* const s = get(id);
    if (!s || s->busy || !px || w <= 0 || h <= 0 || stride < w) return false;
    asked_window(id, px, w, h, stride, g_take);
    Source from{px, w, h, stride, w, h};
    Grid g;
    uint8_t plan[kMostCells];
    s->busy = true;
    const bool fits = fit(&from, s->next.cells ? s->next : s->shown, tiles_of_others(s), &g, plan, breathe);
    s->busy = false;
    if (s->closing) return s->closing = false, surface_close(id), false;
    if (!fits) return false;
    const size_t bytes = static_cast<size_t>(g.cols * g.rows + rough_for(g)) * sizeof(Tile*);
    g.cells = static_cast<Tile**>(g_take(bytes));
    if (!g.cells) return g_stats.no_memory++, false;
    memset(g.cells, 0, bytes);
    s->busy = true;
    const Grid& last = s->next.cells ? s->next : s->shown;
    const bool alike = last.cells && last.w == g.w && last.h == g.h;
    bool ok = true;
    uint64_t whole[Source::kMostAcross];
    const bool by_lines = from.rw == from.w && g.cols <= Source::kMostAcross;
    for (int i = 0; ok && i < g.cols * g.rows; i++) {
        const int col = i % g.cols, row = i / g.cols, step = plan[i] == kHalf ? 2 : 1;
        if (by_lines && !col) from.looks(row, g.cols, plan + i, whole, breathe);
        if (plan[i] == kNothing) continue;
        const uint64_t sum = by_lines && step == 1 ? whole[col] : from.look(col * kTileInner - step, row * kTileInner - step, kTileSide * step);
        g.cells[i] = build(from, col, row, step, sum, alike ? last.cells[i] : nullptr, breathe);
        ok = g.cells[i] != nullptr;
    }
    if (ok && s->shown.cells && without_slot(g, 0, g.all()) > sheet_free(false)) {
        const int across = rough_cols(g), n = rough_for(g);
        g.rough = n;
        for (int i = 0; i < n; i++) g.cells[g.cols * g.rows + i] = build(from, i % across * kRough, i / across * kRough, kRough, 0, nullptr, breathe);
    }
    s->busy = false;
    if (!ok) g_stats.no_memory++;
    if (!ok || s->closing) {
        drop(&g, &s->shown, &s->next);
        if (s->closing) s->closing = false, surface_close(id);
        return false;
    }
    drop(&s->next, &s->shown, &g);
    s->next = g, s->waited = 0;
    return true;
}
bool surface_pending(int id) { const Surface* const s = get(id); return s && s->next.cells; }

void surface_paint(SurfaceDraw draw) {
    if (page_sheet_shown()) return;
    g_hidden = !any() || visible() ? 0 : g_hidden + 1;
    if (g_hidden == kEmptyDraws) surface_let_go();
    if (g_hidden >= kEmptyDraws) {
        for (Surface& s : g_all)
            if (s.used && s.next.cells && !s.busy) settle(&s);
        return;
    }
    if (!any()) {
        if (g_idle < kEmptyDraws && ++g_idle == kEmptyDraws) sheet_let_go();
        for (Surface& s : g_all)
            if (s.used && s.next.cells && !s.busy) settle(&s);
        return;
    }
    g_idle = 0;
    uint32_t lost;
    if (!sheet_ready(&lost)) return;
    if (lost) write_again(lost);
    leave_large();
    bool done[kSurfaces] = {};
    for (;;) {
        int next = -1;
        for (int i = 0; i < kSurfaces; i++)
            if (g_all[i].used && !done[i] && (next < 0 || g_all[i].z < g_all[next].z)) next = i;
        if (next < 0) return;
        done[next] = true;
        Surface& s = g_all[next];
        if (s.next.cells && !s.busy) bring(&s);
        if (s.shown.cells) finish(&s.shown);
        draw_one(s, draw);
    }
}

void surface_let_go() {
    each_tile([](Tile* t) { t->slot = -1; });
    sheet_let_go();
}

void surface_without(SpriteTex tex, bool gone) {
    if (sheet_is_without(tex) == gone) return;
    if (gone) surface_let_go();
    sheet_without(tex, gone);
}

SurfaceStats surface_stats() { return g_stats.slots = sheet_used(), g_stats; }
void surface_reset() {
    for (int i = 0; i < kSurfaces; i++) g_all[i].busy = false, surface_close(i);
    sheet_reset();
    g_stats = SurfaceStats{}, g_top = 0, g_idle = g_hidden = 0;
}

}
}
