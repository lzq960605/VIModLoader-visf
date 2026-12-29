#include "pool.h"

#include <string.h>

namespace vp {
namespace {

struct Piece {
    size_t size, before;
    uint32_t mark, owner;
    size_t spare;
};
struct Hole : Piece { Hole *next, *prev; };
constexpr size_t kAlign = 16, kHead = sizeof(Piece), kSmallest = sizeof(Hole);
static_assert(kHead == 32 && kSmallest == 48, "multiplos de 16");
constexpr uint32_t kUsed = 0x5u << 28 | 0xA11C, kFree = 0x5u << 28 | 0xF4EE;
constexpr int kBins = 40;

struct Owner { char name[24]; bool taken; PoolStats stats; };

uint8_t* g_base;
size_t g_size;
Hole* g_bins[kBins];
Owner g_owners[kPoolOwners];
uint32_t g_bad;
bool g_locked;

struct Lock {
    Lock() { while (__atomic_exchange_n(&g_locked, true, __ATOMIC_ACQUIRE)) while (__atomic_load_n(&g_locked, __ATOMIC_RELAXED)) __asm__ volatile("pause"); }
    ~Lock() { __atomic_store_n(&g_locked, false, __ATOMIC_RELEASE); }
};

uint8_t* bytes(void* p) { return static_cast<uint8_t*>(p); }
int bin_of(size_t size) { return 63 - __builtin_clzll(size); }
bool owns(int owner) { return owner >= 0 && owner < kPoolOwners && g_owners[owner].taken; }

bool same_name(const char (&kept)[24], const char* name) {
    for (size_t i = 0; i + 1 < sizeof kept; i++) {
        if (kept[i] != name[i]) return false;
        if (!name[i]) return true;
    }
    return true;
}

Piece* after(Piece* p) {
    uint8_t* const next = bytes(p) + p->size;
    return next < g_base + g_size ? reinterpret_cast<Piece*>(next) : nullptr;
}
Piece* prior(Piece* p) { return p->before ? reinterpret_cast<Piece*>(bytes(p) - p->before) : nullptr; }

void unlink(Piece* p) {
    Hole* const h = static_cast<Hole*>(p);
    (h->prev ? h->prev->next : g_bins[bin_of(h->size)]) = h->next;
    if (h->next) h->next->prev = h->prev;
}
void make_hole(Piece* p, size_t size) {
    Hole* const h = static_cast<Hole*>(p);
    Hole*& first = g_bins[bin_of(size)];
    h->size = size, h->mark = kFree, h->next = first, h->prev = nullptr;
    if (first) first->prev = h;
    first = h;
    if (Piece* const n = after(h)) n->before = size;
}
void cut(Piece* p, size_t size) {
    const size_t rest = p->size - size;
    if (rest < kSmallest) return;
    p->size = size;
    Piece* const tail = after(p);
    Piece* const next = reinterpret_cast<Piece*>(bytes(tail) + rest);
    tail->before = size;
    if (bytes(next) < g_base + g_size && next->mark == kFree) {
        unlink(next);
        const size_t both = rest + next->size;
        next->mark = 0;
        return make_hole(tail, both);
    }
    make_hole(tail, rest);
}
void give_back(Piece* p) {
    size_t size = p->size;
    p->mark = 0;
    if (Piece* const n = after(p); n && n->mark == kFree) unlink(n), size += n->size, n->mark = 0;
    if (Piece* const b = prior(p); b && b->mark == kFree) unlink(b), size += b->size, p = b;
    make_hole(p, size);
}

size_t room_for(size_t n) {
    if (n > g_size) return 0;
    const size_t size = (n + kHead + kAlign - 1) & ~(kAlign - 1);
    return size < kSmallest ? kSmallest : size;
}
Piece* find_hole(size_t size) {
    for (int b = bin_of(size); b < kBins; b++)
        for (Hole* h = g_bins[b]; h; h = h->next) if (h->size >= size) return h;
    return nullptr;
}
void count(Owner& o, size_t more, size_t less) {
    o.stats.used += more - less;
    if (o.stats.used > o.stats.peak) o.stats.peak = o.stats.used;
}
void* refuse(Owner& o) { return o.stats.refused++, nullptr; }

void* take(int owner, size_t n) {
    Owner& o = g_owners[owner];
    const size_t size = room_for(n);
    Piece* const p = size && size <= o.stats.limit - o.stats.used ? find_hole(size) : nullptr;
    if (!p) return refuse(o);
    unlink(p);
    cut(p, size);
    if (p->size > o.stats.limit - o.stats.used) return give_back(p), refuse(o);
    p->mark = kUsed, p->owner = static_cast<uint32_t>(owner);
    count(o, p->size, 0), o.stats.pieces++;
    return bytes(p) + kHead;
}
Piece* used_piece(void* at) {
    uint8_t* const p = bytes(at);
    if (!g_base || p < g_base + kHead || p >= g_base + g_size || (p - g_base) % kAlign) return nullptr;
    Piece* const piece = reinterpret_cast<Piece*>(p - kHead);
    return piece->mark == kUsed && owns(static_cast<int>(piece->owner)) ? piece : nullptr;
}
void drop(Piece* p) {
    Owner& o = g_owners[p->owner];
    count(o, 0, p->size), o.stats.pieces--;
    give_back(p);
}
bool resize(Piece* p, size_t size) {
    Owner& o = g_owners[p->owner];
    const size_t was = p->size;
    Piece* const n = after(p);
    if (size > was) {
        if (!n || n->mark != kFree || was + n->size < size) return false;
        const size_t rest = was + n->size - size, end = rest < kSmallest ? size + rest : size;
        if (end - was > o.stats.limit - o.stats.used) return false;
        unlink(n);
        n->mark = 0, p->size = was + n->size;
        if (Piece* const m = after(p)) m->before = p->size;
    }
    cut(p, size);
    count(o, p->size, was);
    return true;
}

}

bool pool_install(void* memory, size_t size) {
    Lock lock;
    const uintptr_t from = (reinterpret_cast<uintptr_t>(memory) + kAlign - 1) & ~(kAlign - 1);
    const size_t lost = from - reinterpret_cast<uintptr_t>(memory);
    g_base = nullptr, g_size = 0, g_bad = 0;
    memset(g_bins, 0, sizeof g_bins), memset(g_owners, 0, sizeof g_owners);
    if (!memory || size < lost + kSmallest) return false;
    g_base = reinterpret_cast<uint8_t*>(from), g_size = (size - lost) & ~(kAlign - 1);
    Piece* const all = reinterpret_cast<Piece*>(g_base);
    all->before = 0;
    make_hole(all, g_size);
    return true;
}

int pool_owner(const char* name, size_t limit) {
    Lock lock;
    int spare = -1;
    for (int i = kPoolOwners - 1; i >= 0; i--) {
        if (!g_owners[i].taken) spare = i;
        else if (same_name(g_owners[i].name, name)) return i;
    }
    if (spare < 0 || !g_base) return -1;
    Owner& o = g_owners[spare];
    memset(&o, 0, sizeof o);
    for (size_t i = 0; i + 1 < sizeof o.name && name[i]; i++) o.name[i] = name[i];
    o.taken = true, o.stats.limit = limit;
    return spare;
}

void* pool_alloc(int owner, size_t n) {
    Lock lock;
    return owns(owner) ? take(owner, n) : nullptr;
}

bool pool_free(void* p) {
    if (!p) return true;
    Lock lock;
    Piece* const piece = used_piece(p);
    if (!piece) return g_bad++, false;
    drop(piece);
    return true;
}

void* pool_realloc(int owner, void* p, size_t n) {
    if (!p) return pool_alloc(owner, n);
    Lock lock;
    Piece* const piece = used_piece(p);
    if (!piece || static_cast<int>(piece->owner) != owner) return g_bad++, nullptr;
    const size_t size = room_for(n);
    if (!size) return refuse(g_owners[owner]);
    if (resize(piece, size)) return p;
    void* const other = take(owner, n);
    if (!other) return nullptr;
    memcpy(other, p, piece->size - kHead);
    drop(piece);
    return other;
}

void pool_release(int owner) {
    Lock lock;
    if (!owns(owner)) return;
    for (Piece* p = reinterpret_cast<Piece*>(g_base); p;) {
        const bool mine = p->mark == kUsed && static_cast<int>(p->owner) == owner;
        Piece* const joined = mine && prior(p) && prior(p)->mark == kFree ? prior(p) : p;
        if (mine) drop(p);
        p = after(joined);
    }
    g_owners[owner].taken = false;
}

bool pool_stats(int owner, PoolStats* out) {
    Lock lock;
    if (!owns(owner)) return false;
    *out = g_owners[owner].stats;
    return true;
}

size_t pool_largest_free() {
    Lock lock;
    for (int b = kBins - 1; b >= 0; b--) {
        size_t most = 0;
        for (const Hole* h = g_bins[b]; h; h = h->next) most = h->size > most ? h->size : most;
        if (most) return most - kHead;
    }
    return 0;
}

uint32_t pool_bad_frees() { return __atomic_load_n(&g_bad, __ATOMIC_RELAXED); }

bool pool_check() {
    Lock lock;
    size_t at = 0, before = 0, used[kPoolOwners] = {}, holes = 0, listed = 0;
    for (bool last_free = false; at < g_size;) {
        const Piece* const p = reinterpret_cast<const Piece*>(g_base + at);
        const bool free = p->mark == kFree;
        if ((!free && p->mark != kUsed) || p->before != before || p->size < kSmallest || p->size % kAlign || p->size > g_size - at) return false;
        if (free && last_free) return false;
        if (free) holes++;
        else if (!owns(static_cast<int>(p->owner))) return false;
        else used[p->owner] += p->size;
        last_free = free, before = p->size, at += p->size;
    }
    for (int b = 0; b < kBins; b++)
        for (const Hole* h = g_bins[b]; h; h = h->next, listed++) if (h->mark != kFree || bin_of(h->size) != b || listed > holes) return false;
    for (int i = 0; i < kPoolOwners; i++) if (g_owners[i].taken && g_owners[i].stats.used != used[i]) return false;
    return at == g_size && listed == holes;
}

}
