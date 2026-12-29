#include "sheets.h"

#include <string.h>

namespace vp {
namespace {

uint64_t g_table;

constexpr uint32_t kDrawers = 0x4, kFirst = 0x8, kDrawer = 0x58;
constexpr uint32_t kLiveCount = 0x4, kLive = 0x8, kListed = 0x48, kListedCount = 0x50;
constexpr uint32_t kMostDrawers = 1u << 20, kSpare = 32, kMostListed = 0xFFFF - kSpare;
struct Listed { uint64_t model; uint32_t sheet, unused; };

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

uint32_t drawers() {
    const uint32_t n = g_table ? at<uint32_t>(g_table + kDrawers) : 0;
    return n > kMostDrawers ? 0 : n;
}
uint64_t drawer_of(uint64_t model, uint32_t count) { return g_table + kFirst + model % count * kDrawer; }

struct List { const Listed* first; uint32_t count; };
List listed(uint64_t drawer) {
    const uint64_t first = at<uint64_t>(drawer + kListed);
    return pointer(first) ? List{reinterpret_cast<const Listed*>(first), at<uint16_t>(drawer + kListedCount)} : List{};
}
uint32_t place_of(const List& l, uint64_t model) {
    uint32_t from = 0, to = l.count;
    while (from < to) {
        const uint32_t half = from + (to - from) / 2;
        if (l.first[half].model < model) from = half + 1;
        else to = half;
    }
    return from;
}
bool points(uint32_t sheet) { return (sheet & kSheetNumber) != kSheetNumber; }

constexpr int kWaiting = 16, kSeen = 256;
uint64_t g_waiting[kWaiting], g_seen[kSeen];
int g_waits, g_saw;

}

void sheets_install(uint64_t table) { g_table = table, g_waits = g_saw = 0; }

bool sheet_known(uint64_t model) {
    const uint32_t count = drawers();
    if (!count) return true;
    const uint64_t drawer = drawer_of(model, count), live = at<uint64_t>(drawer + kLive);
    const uint32_t lives = pointer(live) ? at<uint32_t>(drawer + kLiveCount) : 0;
    for (uint32_t i = 0; i < lives; i++) if (at<uint64_t>(live + uint64_t{i} * 8) == model) return true;
    const List l = listed(drawer);
    const uint32_t i = place_of(l, model);
    return i < l.count && l.first[i].model == model && points(l.first[i].sheet);
}

uint32_t sheet_total() {
    uint32_t total = 0;
    const uint32_t count = drawers();
    for (uint32_t i = 0; i < count; i++) total += listed(g_table + kFirst + uint64_t{i} * kDrawer).count;
    return total;
}

int sheet_samples(SheetEntry* out, int most) {
    const uint32_t count = drawers();
    int n = 0;
    for (int i = 0; count && i < most; i++) {
        const uint32_t from = static_cast<uint32_t>(uint64_t{count} * static_cast<uint32_t>(i) / static_cast<uint32_t>(most));
        const uint32_t to = static_cast<uint32_t>(uint64_t{count} * (static_cast<uint32_t>(i) + 1) / static_cast<uint32_t>(most));
        for (uint32_t d = from; d < to; d++) {
            const List l = listed(g_table + kFirst + uint64_t{d} * kDrawer);
            if (!l.count || !points(l.first[0].sheet)) continue;
            out[n++] = {l.first[0].model, l.first[0].sheet};
            break;
        }
    }
    return n;
}

uint32_t sheet_room(uint64_t model) {
    const uint32_t count = drawers();
    return count ? static_cast<uint32_t>((listed(drawer_of(model, count)).count + kSpare) * sizeof(Listed)) : 0;
}

bool sheet_put(const SheetEntry& e, void* memory) {
    const uint32_t count = drawers();
    if (!count || !memory || !e.model || !points(e.sheet) || sheet_known(e.model)) return false;
    const uint64_t drawer = drawer_of(e.model, count);
    const List was = listed(drawer);
    if (was.count > kMostListed) return false;
    const uint32_t i = place_of(was, e.model), room = was.count + kSpare;
    const bool there = i < was.count && was.first[i].model == e.model;
    Listed* const now = static_cast<Listed*>(memory);
    memset(now, 0, room * sizeof(Listed));
    const uint32_t rest = was.count - i - there;
    if (i) memcpy(now, was.first, i * sizeof(Listed));
    now[i] = {e.model, e.sheet, 0};
    if (rest) memcpy(now + i + 1, was.first + i + there, rest * sizeof(Listed));
    __atomic_store_n(reinterpret_cast<uint64_t*>(drawer + kListed), reinterpret_cast<uint64_t>(now), __ATOMIC_SEQ_CST);
    __atomic_store_n(reinterpret_cast<uint32_t*>(drawer + kListedCount), room << 16 | (was.count + !there), __ATOMIC_SEQ_CST);
    return true;
}

void sheet_wanted(uint64_t model) {
    if (!(model >> 32) || g_waits == kWaiting || sheet_known(model)) return;
    const int seen = g_saw < kSeen ? g_saw : kSeen;
    for (int i = 0; i < seen; i++) if (g_seen[i] == model) return;
    g_seen[g_saw++ % kSeen] = model;
    g_waiting[g_waits++] = model;
}

int sheet_take(uint64_t* out, int most) {
    const int n = g_waits < most ? g_waits : most;
    memcpy(out, g_waiting, static_cast<size_t>(n) * sizeof *out);
    memmove(g_waiting, g_waiting + n, static_cast<size_t>(g_waits - n) * sizeof *out);
    g_waits -= n;
    return n;
}

void sheet_scan(SheetScan* s, const uint64_t* words, uint32_t count, uint64_t at) {
    constexpr uint64_t kNear = 8;
    for (uint32_t i = 0; i < count; i++) {
        if (words[i] != s->model) continue;
        const uint64_t here = at + i + 1;
        s->described = s->described || (s->last && here - s->last <= kNear);
        s->last = here, s->times++;
    }
}

}
