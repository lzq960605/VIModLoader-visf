#include "images.h"

#include <string.h>

#include "assets.h"
#include "bc1.h"
#include "bc7.h"
#include "made_images.h"
#include "outside.h"
#include "soft_sheet.h"
#include "texobj.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kSide = 512;
constexpr uint32_t kBlock = 8, kSoftBlock = 16;
constexpr uint32_t kBaseBytes = kSide * kSide / 2;
constexpr uint32_t kTileBytes = 4096;
constexpr uint32_t kTileBlocksW = 32;
constexpr uint32_t kTileBlocksH = 16;
constexpr uint32_t kTilesPerRow = kSide / 4 / kTileBlocksW;
constexpr uint32_t kUnit = 32;
constexpr uint32_t kGrid = kSide / kUnit;
constexpr uint32_t kMostGrid = 1024 / kUnit;
constexpr uint32_t kUnitBlocks = kUnit / 4;
constexpr int kSlots = 640;
constexpr uint32_t kCutoutMax = 256;
constexpr uint32_t kCutoutSmall = 128;
constexpr size_t kSmallBytes = sizeof(CutoutHead) + kCutoutSmall / 4 * (kCutoutSmall / 4) * kSoftBlock;
constexpr size_t kBigBytes = sizeof(CutoutHead) + kCutoutMax / 4 * (kCutoutMax / 4) * kSoftBlock;
constexpr size_t kMadeBytes = sizeof(CutoutHead) + kMadeWide / 4 * (kMadeHigh / 4) * kSoftBlock;
constexpr int kStages = kFetches;
constexpr uint8_t kFormatBc1 = 71;
constexpr uint64_t kRestDraws = 3;
constexpr uint64_t kSoftDraws = 90;

constexpr int kLight = 1 << 24;

enum class SlotState : uint8_t { Empty, Loading, Ready };
struct Units { uint8_t x, y, w, h; };
struct Slot {
    SlotState state;
    int id;
    int fetch, stage;
    Units at;
    CutoutHead cut;
    uint64_t used;
    uint32_t version;
    bool soft;
    uint8_t first[kBlock];
};

Slot g_slots[kSlots];
struct Stages {
    alignas(16) uint8_t light[kMadeBytes];
    alignas(16) uint8_t small[kStages - 1][kSmallBytes];
    alignas(16) uint8_t big[kBigBytes];
};
Outside<Stages> g_stages;
bool g_stage_busy[kStages];
uint8_t* g_pixels;
uint8_t* g_soft;
uint64_t g_soft_used;
bool g_soft_wanted, g_soft_missing;
SpriteTex g_tex;
uint64_t g_draw;
ImageStats g_stats;

uint32_t side_of(bool soft) { return soft ? soft_sheet_side() : kSide; }
uint32_t bit(uint32_t v, int n) { return (v >> n) & 1u; }

uint32_t block_offset(uint32_t bx, uint32_t by) {
    const uint32_t in_tile = bit(bx, 0) << 3 | bit(by, 0) << 4 | bit(by, 1) << 5 | bit(bx, 1) << 6 | bit(bx, 2) << 7 |
                             bit(by, 2) << 8 | bit(bx, 3) << 9 | bit(by, 3) << 10 | bit(bx, 4) << 11;
    return (by / kTileBlocksH * kTilesPerRow + bx / kTileBlocksW) * kTileBytes + in_tile;
}

uint8_t* slot_block(const Slot& s, uint32_t bx, uint32_t by) {
    bx += s.at.x * kUnitBlocks, by += s.at.y * kUnitBlocks;
    return s.soft ? g_soft + block16_offset(bx, by, soft_sheet_side()) : g_pixels + block_offset(bx, by);
}

uint8_t* stage_memory(int stage) { return stage == kStages - 1 ? g_stages->big : g_stages->small[stage]; }

uint32_t blocks_in(uint32_t px) { return (px + 3) / 4; }

void publish(const Slot& s, uint32_t bw, uint32_t bh) {
    for (uint32_t by = 0; by < bh; by += 4)
        for (uint32_t bx = 0; bx < bw; bx++) tex_line(slot_block(s, bx, by));
    tex_fence();
}

void upload(Slot& s, const uint8_t* blocks, uint32_t bw, uint32_t bh, uint32_t row) {
    const uint32_t block = s.soft ? kSoftBlock : kBlock;
    memcpy(s.first, blocks, kBlock);
    for (uint32_t by = 0; by < bh; by++)
        for (uint32_t bx = 0; bx < bw; bx++) memcpy(slot_block(s, bx, by), blocks + (by * row + bx) * block, block);
    publish(s, bw, bh);
    g_stats.uploads++;
}

void upload_flat(Slot& s, const uint8_t* blocks, uint32_t bw, uint32_t bh) {
    const uint8_t flat = s.cut.opacity = s.cut.reserved[0];
    for (uint32_t by = 0; by < bh; by++)
        for (uint32_t bx = 0; bx < bw; bx++) {
            uint32_t px[16];
            uint8_t out[kBlock];
            bc7_decode(blocks + (by * bw + bx) * kSoftBlock, px);
            bc1_encode(px, flat > 1 ? flat / 2u : 1u, out);
            if (bx + by == 0) memcpy(s.first, out, kBlock);
            memcpy(slot_block(s, bx, by), out, kBlock);
        }
    publish(s, bw, bh);
    g_stats.uploads++;
}

uint32_t kind_of(const AssetEntry& e) { return e.kind & 0xffff; }
bool is_soft(const AssetEntry& e) { return kind_of(e) == kAssetSoft; }

bool units_of(const AssetEntry& e, Units* u, size_t most = kBigBytes) {
    if (e.kind == kAssetImage) {
        *u = {0, 0, static_cast<uint8_t>((e.w + kUnit - 1u) / kUnit), static_cast<uint8_t>((e.h + kUnit - 1u) / kUnit)};
        return e.size == kImageBytes && e.w != 0 && e.h != 0 && e.w <= kImageCellW && e.h <= kImageCellH;
    }
    if (kind_of(e) != kAssetCutout && !is_soft(e)) return false;
    *u = {0, 0, static_cast<uint8_t>(e.kind >> 16 & 0xff), static_cast<uint8_t>(e.kind >> 24)};
    return u->w != 0 && u->h != 0 && u->w <= kGrid && u->h <= kGrid && e.size <= most;
}

uint8_t* find_pixels(TexLookup lookup, SpriteTex tex) {
    const uint64_t obj = lookup(tex.dict, tex.tex);
    if (obj == 0) return nullptr;
    const uint64_t pixels = tex_field<uint64_t>(obj, kTexPixels);
    const uint32_t bytes = tex_field<uint32_t>(obj, kTexBytes);
    if (tex_field<uint16_t>(obj, kTexWidth) != kSide || tex_field<uint16_t>(obj, kTexHeight) != kSide ||
        tex_field<uint8_t>(obj, kTexFormat) != kFormatBc1 || pixels == 0 || bytes < kBaseBytes || bytes > 2 * kBaseBytes) {
        g_stats.rejected++;
        return nullptr;
    }
    return reinterpret_cast<uint8_t*>(pixels + bytes - kBaseBytes);
}

void forget_ready(bool soft) {
    for (Slot& s : g_slots)
        if (s.state == SlotState::Ready && s.soft == soft) s = Slot{};
}

bool reloaded() {
    for (const Slot& s : g_slots)
        if (s.state == SlotState::Ready && !s.soft && memcmp(slot_block(s, 0, 0), s.first, kBlock) != 0) return true;
    return false;
}

int plain(int id) { return id & ~kLight; }
bool is_light(int id) { return id >= 0 && (id & kLight); }
bool wants_soft(int id, const AssetEntry& e) { return is_soft(e) || is_light(id); }

const uint8_t* lighten(const uint8_t* blocks, bool soft, uint32_t bw, uint32_t bh, uint32_t row) {
    uint8_t* const out = g_stages->light;
    for (uint32_t by = 0; by < bh; by++)
        for (uint32_t bx = 0; bx < bw; bx++) {
            uint32_t px[16];
            const uint8_t* const from = blocks + (by * row + bx) * (soft ? kSoftBlock : kBlock);
            soft ? bc7_decode(from, px) : bc1_decode(from, px);
            for (uint32_t& p : px) {
                const uint32_t a = p >> 24, r = (p >> 16 & 255) * a / 255, g = (p >> 8 & 255) * a / 255, b = (p & 255) * a / 255;
                const uint32_t top = r > g ? (r > b ? r : b) : (g > b ? g : b);
                p = top << 24 | r << 16 | g << 8 | b;
            }
            bc7_encode(px, out + (by * bw + bx) * kSoftBlock);
        }
    return out;
}
void upload_light(Slot& s, const uint8_t* blocks, bool soft, uint32_t bw, uint32_t bh, uint32_t row) {
    const uint8_t* const light = lighten(blocks, soft, bw, bh, row);
    if (s.soft) return s.cut.opacity = 255, upload(s, light, bw, bh, bw);
    s.cut.reserved[0] = 255;
    upload_flat(s, light, bw, bh);
}

bool place(Slot& s, const uint8_t* body, const AssetEntry& e) {
    if (kind_of(e) == kAssetImage) {
        s.cut = {0, 0, e.w, e.h, 255, {}};
        const uint32_t row = kImageCellW / 4, rows = kImageCellH / 4, bw = s.at.w * kUnitBlocks, bh = s.at.h * kUnitBlocks;
        if (is_light(s.id)) return upload_light(s, body, false, bw < row ? bw : row, bh < rows ? bh : rows, row), true;
        upload(s, body, bw < row ? bw : row, bh < rows ? bh : rows, row);
        return true;
    }
    memcpy(&s.cut, body, sizeof s.cut);
    const uint32_t bw = blocks_in(s.cut.w), bh = blocks_in(s.cut.h);
    if (bw == 0 || bh == 0 || bw > s.at.w * kUnitBlocks || bh > s.at.h * kUnitBlocks || e.size != sizeof s.cut + bw * bh * (is_soft(e) ? kSoftBlock : kBlock))
        return false;
    if (is_light(s.id)) return upload_light(s, body + sizeof s.cut, is_soft(e), bw, bh, bw), true;
    if (is_soft(e) && !s.soft) return upload_flat(s, body + sizeof s.cut, bw, bh), true;
    upload(s, body + sizeof s.cut, bw, bh, bw);
    return true;
}

void collect(Slot& s) {
    const FetchState got = fetch_take(s.fetch);
    if (got == kFetchWanted) return;
    g_stage_busy[s.stage] = false;
    if (s.soft && !g_soft) return static_cast<void>(s = Slot{});
    if (got == kFetchDone && place(s, stage_memory(s.stage), *asset_at(plain(s.id)))) {
        s.state = SlotState::Ready;
        return;
    }
    g_stats.failed++;
    s = Slot{};
}

bool overlap(const Units& a, const Units& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

constexpr uint16_t kReserved = 0xffff;
struct Board { uint16_t cell[kMostGrid][kMostGrid]; };
void fill_board(Board* b, bool soft) {
    *b = Board{};
    if (soft) b->cell[side_of(true) / kUnit - 1][side_of(true) / kUnit - 1] = kReserved;
    for (int i = 0; i < kSlots; i++) {
        const Slot& s = g_slots[i];
        if (s.state == SlotState::Empty || s.soft != soft) continue;
        for (uint32_t y = s.at.y; y < s.at.y + s.at.h; y++)
            for (uint32_t x = s.at.x; x < s.at.x + s.at.w; x++) b->cell[y][x] = static_cast<uint16_t>(i + 1);
    }
}

bool find_room_by(Units* want, bool soft, bool may_evict, uint32_t dx, uint32_t dy) {
    bool found = false;
    uint64_t best = 0;
    const Units size = *want;
    static Board board;
    fill_board(&board, soft);
    const uint32_t grid = side_of(soft) / kUnit;
    for (uint32_t y = 0; y + size.h <= grid; y += dy)
        for (uint32_t x = 0; x + size.w <= grid; x += dx) {
            const Units at = {static_cast<uint8_t>(x), static_cast<uint8_t>(y), size.w, size.h};
            bool free = true, movable = true;
            uint64_t used = 0;
            for (uint32_t cell = 0; cell < uint32_t{size.w} * size.h; cell++) {
                const uint16_t who = board.cell[y + cell / size.w][x + cell % size.w];
                if (who == 0) continue;
                if (who == kReserved) { free = movable = false; break; }
                const Slot& s = g_slots[who - 1];
                free = false;
                movable = movable && s.state == SlotState::Ready && g_draw - s.used >= kRestDraws;
                used = s.used > used ? s.used : used;
            }
            if (free) return *want = at, true;
            if (!may_evict || !movable || (found && used >= best)) continue;
            *want = at, best = used, found = true;
        }
    return found;
}

bool find_room(Units* want, bool soft, bool may_evict) {
    const Units size = *want;
    return find_room_by(want, soft, may_evict, size.w, size.h) || find_room_by(want, soft, may_evict, 1, 1);
}

bool find_place(Units* want, bool* soft, bool may_evict) {
    if (find_room(want, *soft, may_evict)) return true;
    return *soft && may_evict && find_room(want, *soft = false, may_evict);
}

int free_stage(size_t bytes) {
    for (int i = bytes > kSmallBytes ? kStages - 1 : 0; i < kStages; i++)
        if (!g_stage_busy[i]) return i;
    return -1;
}

void drop_under(const Units& at, bool soft) {
    for (Slot& s : g_slots)
        if (s.state != SlotState::Empty && s.soft == soft && overlap(at, s.at)) s = Slot{};
}

Slot* free_slot() {
    Slot* oldest = nullptr;
    for (Slot& s : g_slots) {
        if (s.state == SlotState::Empty) return &s;
        if (s.state == SlotState::Ready && g_draw - s.used >= kRestDraws && (!oldest || s.used < oldest->used)) oldest = &s;
    }
    if (oldest) *oldest = Slot{};
    return oldest;
}

bool soft_settled(bool wanted) {
    if (!wanted) return true;
    g_soft_used = g_draw, g_soft_wanted = true;
    return g_soft || g_soft_missing;
}

bool put_made(int id, const Made& m, bool may_evict) {
    Units at;
    if (!units_of(m.entry, &at, kMadeBytes)) return false;
    if (!soft_settled(true)) return false;
    bool soft = g_soft != nullptr;
    if (!find_place(&at, &soft, may_evict)) return false;
    drop_under(at, soft);
    Slot* const slot = free_slot();
    if (!slot) return false;
    Slot* old = nullptr;
    for (Slot& s : g_slots)
        if (s.state != SlotState::Empty && s.id == id) old = &s;
    *slot = Slot{SlotState::Ready, id, 0, 0, at, {}, g_draw, m.version, soft, {}};
    if (old) *old = Slot{};
    if (!place(*slot, m.body, m.entry)) return *slot = Slot{}, false;
    return true;
}

void start_loading(int id, bool may_evict) {
    if (Made made; made_find(plain(id), &made)) return static_cast<void>(put_made(id, made, may_evict));
    const AssetEntry& e = *asset_at(plain(id));
    Units at;
    const int stage = free_stage(e.size);
    if (stage < 0 || !units_of(e, &at)) return;
    if (!soft_settled(wants_soft(id, e))) return;
    bool soft = wants_soft(id, e) && g_soft;
    if (!find_place(&at, &soft, may_evict)) return;
    Slot* const slot = free_slot();
    const int fetch = slot ? fetch_begin(plain(id), stage_memory(stage)) : -1;
    if (fetch < 0) return;
    drop_under(at, soft);
    g_stage_busy[stage] = true;
    *slot = Slot{SlotState::Loading, id, fetch, stage, at, {}, g_draw, 0, soft, {}};
}

void sync_soft() {
    bool lost = false;
    if (g_draw - g_soft_used > kSoftDraws) forget_ready(true), soft_sheet_let_go(), g_soft = nullptr, g_soft_wanted = false;
    else g_soft = soft_sheet_take(&lost), g_soft_missing = !g_soft;
    if (lost) g_stats.reloads++, forget_ready(true);
}

Slot* slot_of(int id) {
    for (Slot& s : g_slots)
        if (s.state != SlotState::Empty && s.id == id) return &s;
    return nullptr;
}

}

int image_open(const char* path) {
    const int id = asset_find(path);
    const AssetEntry* e = asset_at(id);
    Units u;
    return e && units_of(*e, &u) ? id : -1;
}

int image_light(int id) { return id < 0 ? id : id | kLight; }

bool image_size(int id, uint16_t* w, uint16_t* h) {
    id = id < 0 ? id : plain(id);
    if (Made m; made_find(id, &m)) return *w = m.w, *h = m.h, true;
    const AssetEntry* e = asset_at(id);
    Units u;
    if (!e || !units_of(*e, &u)) return false;
    *w = e->w, *h = e->h;
    return true;
}

void images_sync(TexLookup lookup, SpriteTex tex) {
    g_draw++;
    uint8_t* const pixels = lookup && sprite_tex_set(tex) ? find_pixels(lookup, tex) : nullptr;
    if (pixels != g_pixels) forget_ready(false);
    g_pixels = pixels, g_tex = tex;
    if (g_soft || g_soft_wanted) sync_soft();
    if (!g_pixels) return;
    if (reloaded()) g_stats.reloads++, forget_ready(false);
    for (Slot& s : g_slots)
        if (s.state == SlotState::Loading) collect(s);
}

bool image_ready(int id) {
    const Slot* const s = g_pixels ? slot_of(id) : nullptr;
    return s && s->state == SlotState::Ready;
}

void image_prepare(int id) {
    uint16_t w, h;
    if (g_pixels && image_size(id, &w, &h) && !slot_of(id)) start_loading(id, false);
}

bool image_part(int id, ImagePart* out) {
    uint16_t w = 0, h = 0;
    if (!g_pixels || !image_size(id, &w, &h)) return false;
    Slot* s = slot_of(id);
    Made made;
    const bool is_made = made_find(plain(id), &made);
    if (is_made && (!s || s->version != made.version) && put_made(id, made, true)) s = slot_of(id);
    if (!s) return is_made ? void() : start_loading(id, true), false;
    s->used = g_draw;
    if (s->soft) g_soft_used = g_draw;
    if (s->state != SlotState::Ready) return false;
    const float left = static_cast<float>(s->at.x * kUnit), top = static_cast<float>(s->at.y * kUnit);
    const float cw = s->cut.w, ch = s->cut.h, side = static_cast<float>(side_of(s->soft));
    out->tex = s->soft ? soft_sheet_texture() : g_tex;
    out->uv = {(left + 0.5f) / side, (top + 0.5f) / side, (left + cw - 0.5f) / side, (top + ch - 0.5f) / side};
    out->x = static_cast<float>(s->cut.x) / static_cast<float>(w), out->y = static_cast<float>(s->cut.y) / static_cast<float>(h);
    out->w = cw / static_cast<float>(w), out->h = ch / static_cast<float>(h);
    if (is_made) out->w = out->h = 1.f;
    out->opacity = static_cast<float>(s->cut.opacity) / 255.f;
    return true;
}

ImageStats image_stats() { return g_stats; }

void images_reset() {
    for (Slot& s : g_slots) s = Slot{};
    for (bool& busy : g_stage_busy) busy = false;
    g_pixels = g_soft = nullptr;
    g_soft_used = 0, g_soft_wanted = g_soft_missing = false;
    g_draw = 0;
    g_stats = ImageStats{};
}

}
}
