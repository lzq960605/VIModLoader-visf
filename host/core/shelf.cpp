#include "shelf.h"

#include <string.h>

namespace vp {
namespace {

constexpr uint64_t kCount = 0x14, kPlaces = 0x18, kInOrder = 0x20, kPending = 0x21, kItemNumber = 0x1C;
constexpr size_t kHeader = 0x30;
constexpr uint32_t kMost = 262144, kQuiet = 60;

struct Shelf {
    uint64_t seen, places;
    uint32_t count, quiet;
    uint32_t* sorted;
    bool tried, lendable;
    alignas(16) uint8_t copy[kHeader];
    uint64_t lent;
};
ShelfGame g_game;
Shelf g_shelves[kShelves];
ShelfStats g_stats;
void* (*g_take)(size_t);
void (*g_drop)(void*);

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class T> void put(uint8_t* p, uint64_t where, T v) { memcpy(p + where, &v, sizeof v); }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

enum : int { kNone, kReady, kWaiting, kNever };
int state(uint64_t catalog) { return at<uint8_t>(catalog + kInOrder) != 1 ? kNever : at<uint8_t>(catalog + kPending) == 1 ? kWaiting : kReady; }
bool read(uint64_t catalog, ShelfPlaces* out) {
    if (!pointer(catalog)) return false;
    *out = {at<uint64_t>(catalog + kPlaces), at<uint64_t>(g_game.base), at<uint32_t>(catalog + kCount)};
    return pointer(out->places) && pointer(out->base) && out->count && out->count <= kMost;
}
uint32_t place_at(const ShelfPlaces& p, uint32_t i) { return at<uint32_t>(p.places + uint64_t{i} * 4); }
uint32_t number_at(const ShelfPlaces& p, uint32_t place) { return place ? at<uint32_t>(p.base + place + kItemNumber) : 0; }

int which(uint64_t pointer_at) {
    for (int i = 0; i < kShelves; i++)
        if (pointer_at && g_game.pointers[i] == pointer_at) return i;
    return -1;
}
uint64_t catalog_of(const Shelf& s, int i) { return s.lent ? s.lent : at<uint64_t>(g_game.pointers[i]); }
bool same(const Shelf& s, uint64_t catalog, const ShelfPlaces& p) { return s.seen == catalog && s.places == p.places && s.count == p.count; }

void forget(Shelf* s) {
    if (s->sorted) g_drop(s->sorted);
    s->sorted = nullptr, s->tried = false, s->lendable = false, s->quiet = 0;
}

void sort(uint64_t* v, uint32_t n) {
    const auto sink = [&](uint32_t from, uint32_t end) {
        const uint64_t moving = v[from];
        for (uint32_t child; (child = from * 2 + 1) < end; from = child) {
            if (child + 1 < end && v[child + 1] > v[child]) child++;
            if (v[child] <= moving) break;
            v[from] = v[child];
        }
        v[from] = moving;
    };
    for (uint32_t i = n / 2; i-- > 0;) sink(i, n);
    for (uint32_t end = n; end-- > 1;) {
        const uint64_t top = v[0];
        v[0] = v[end], v[end] = top;
        sink(0, end);
    }
}

bool build(Shelf* s, uint64_t catalog, const ShelfPlaces& p) {
    uint64_t* const pairs = static_cast<uint64_t*>(g_take(uint64_t{p.count} * sizeof(uint64_t)));
    uint32_t* const sorted = static_cast<uint32_t*>(g_take(uint64_t{p.count} * sizeof(uint32_t)));
    if (!pairs || !sorted) {
        if (pairs) g_drop(pairs);
        if (sorted) g_drop(sorted);
        return false;
    }
    bool gaps = false;
    for (uint32_t i = 0; i < p.count; i++) {
        const uint32_t place = place_at(p, i);
        gaps = gaps || !place;
        pairs[i] = uint64_t{number_at(p, place)} << 32 | i;
    }
    sort(pairs, p.count);
    for (uint32_t i = 0; i < p.count; i++) sorted[i] = place_at(p, static_cast<uint32_t>(pairs[i]));
    g_drop(pairs);
    s->sorted = sorted;
    s->lendable = !gaps;
    memcpy(s->copy, reinterpret_cast<const void*>(catalog), kHeader);
    put(s->copy, kPlaces, reinterpret_cast<uint64_t>(sorted)), put(s->copy, kInOrder, uint8_t{1}), put(s->copy, kPending, uint8_t{0});
    g_stats.sorted++;
    return true;
}

uint64_t halves(const ShelfPlaces& p, uint32_t number) {
    uint32_t first = 0, end = p.count;
    while (first < end) {
        const uint32_t half = first + (end - first) / 2;
        if (number_at(p, place_at(p, half)) < number) first = half + 1;
        else end = half;
    }
    const uint32_t place = first < p.count ? place_at(p, first) : 0;
    return place && number_at(p, place) == number ? p.base + place : 0;
}
uint64_t one_by_one(const ShelfPlaces& p, uint32_t number) {
    g_stats.one_by_one++;
    for (uint32_t i = 0; i < p.count; i++) {
        const uint32_t place = place_at(p, i);
        if (place && number_at(p, place) == number) return p.base + place;
    }
    return 0;
}

}

void shelf_install(const ShelfGame& game) {
    shelf_take_back();
    for (Shelf& s : g_shelves) forget(&s), s = Shelf{};
    g_game = game;
    g_stats = {};
}
void shelf_memory(void* (*take)(size_t), void (*drop)(void*)) { g_take = take, g_drop = drop; }

bool shelf_frame() {
    if (!g_take || !g_drop) return false;
    bool done = false;
    for (int i = 0; i < kShelves; i++) {
        Shelf& s = g_shelves[i];
        ShelfPlaces p;
        const uint64_t catalog = g_game.pointers[i] ? catalog_of(s, i) : 0;
        if (!read(catalog, &p)) { forget(&s), s.seen = 0; continue; }
        if (!same(s, catalog, p)) { forget(&s), s.seen = catalog, s.places = p.places, s.count = p.count; continue; }
        if (s.tried || ++s.quiet < kQuiet) continue;
        s.tried = true;
        done = build(&s, catalog, p) || done;
    }
    return done;
}

bool shelf_places(uint64_t pointer_at, ShelfPlaces* out) {
    const int i = which(pointer_at);
    return i >= 0 && read(catalog_of(g_shelves[i], i), out);
}
uint64_t shelf_find(uint64_t pointer_at, uint32_t number) {
    const int i = which(pointer_at);
    ShelfPlaces p;
    if (!number || i < 0) return 0;
    const Shelf& s = g_shelves[i];
    const uint64_t catalog = catalog_of(s, i);
    if (!read(catalog, &p)) return 0;
    if (s.sorted && same(s, catalog, p)) return halves({reinterpret_cast<uint64_t>(s.sorted), p.base, p.count}, number);
    return state(catalog) == kReady ? halves(p, number) : one_by_one(p, number);
}

bool shelf_ready(uint64_t pointer_at) {
    const int i = which(pointer_at);
    ShelfPlaces p;
    if (i < 0) return false;
    const Shelf& s = g_shelves[i];
    const uint64_t catalog = catalog_of(s, i);
    return read(catalog, &p) && ((s.sorted && same(s, catalog, p)) || state(catalog) == kReady);
}

bool shelf_lend() {
    bool any = false;
    for (int i = 0; i < kShelves; i++) {
        Shelf& s = g_shelves[i];
        if (!s.lendable || s.lent) continue;
        const uint64_t catalog = at<uint64_t>(g_game.pointers[i]);
        ShelfPlaces p;
        if (!read(catalog, &p) || !same(s, catalog, p) || state(catalog) != kWaiting) continue;
        s.lent = catalog;
        __atomic_store_n(reinterpret_cast<uint64_t*>(g_game.pointers[i]), reinterpret_cast<uint64_t>(s.copy), __ATOMIC_RELEASE);
        g_stats.lent++;
        any = true;
    }
    return any;
}
void shelf_take_back() {
    for (int i = 0; i < kShelves; i++) {
        Shelf& s = g_shelves[i];
        if (!s.lent) continue;
        uint64_t ours = reinterpret_cast<uint64_t>(s.copy);
        __atomic_compare_exchange_n(reinterpret_cast<uint64_t*>(g_game.pointers[i]), &ours, s.lent, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
        s.lent = 0;
    }
}

ShelfStats shelf_stats() { return g_stats; }
int shelf_state(uint64_t pointer_at) {
    const int i = which(pointer_at);
    const uint64_t catalog = i >= 0 ? catalog_of(g_shelves[i], i) : 0;
    return pointer(catalog) ? state(catalog) : kNone;
}

}
