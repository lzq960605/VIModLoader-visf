#include "overlay_hold.h"

#include <string.h>

#include "outside.h"

namespace vp {
namespace ui {
namespace {

constexpr size_t kTracks = kOverlayMax + 96;
constexpr int kOwners = 16;
constexpr uint8_t kSteady = 4;

struct Track {
    Item item;
    uint64_t key;
    uint32_t seen_ms, seen_frame;
    uint16_t order;
    uint8_t steady;
    bool used, slow;
    bool alone;
    uint32_t turn;
};
constexpr size_t kChains = 2048;
constexpr uint16_t kEnd = 0xffff;
struct Tracks {
    Track at[kTracks];
    uint16_t first[kChains], next[kTracks];
};
Outside<Tracks> g_tracks;
uint32_t g_frame;
uint32_t g_turns[kOwners], g_drew[kOwners];

uint64_t mix(uint64_t h, uint64_t v) { return (h ^ v) * 1099511628211ull; }
uint64_t bits(float a, float b) {
    uint32_t v[2];
    memcpy(&v[0], &a, 4);
    memcpy(&v[1], &b, 4);
    return uint64_t{v[0]} << 32 | v[1];
}
int owner_of(const Item& it) { return it.owner & (kOwners - 1); }
uint64_t key_of(const Item& it) {
    uint64_t h = mix(14695981039346656037ull, static_cast<uint64_t>(it.kind) << 8 | static_cast<uint8_t>(it.owner));
    h = mix(mix(mix(h, bits(it.x, it.y)), bits(it.w, it.h)), it.rgba);
    h ^= h >> 29;
    if (it.kind == Kind::Image) {
        h = mix(h, static_cast<uint32_t>(it.image));
        for (size_t i = 0; it.align && i < 16; i++) h = mix(h, static_cast<uint8_t>(it.text[i]));
        return h;
    }
    if (it.kind != Kind::Text) return mix(h, bits(it.turn, 0.f));
    h = mix(h, it.align);
    for (const char* c = it.text; *c; c++) h = mix(h, static_cast<uint8_t>(*c));
    return h;
}

uint16_t* chain_of(uint64_t key) { return &g_tracks->first[(key ^ key >> 32) % kChains]; }
void chain_all(uint32_t now) {
    for (uint16_t& f : g_tracks->first) f = kEnd;
    for (size_t i = 0; i < kTracks; i++) {
        Track& t = g_tracks->at[i];
        if (t.used && now - t.seen_ms > kHoldMs) t.used = false;
        if (!t.used) continue;
        uint16_t* const first = chain_of(t.key);
        g_tracks->next[i] = *first, *first = static_cast<uint16_t>(i);
    }
}
Track* find(uint64_t key) {
    for (uint16_t i = *chain_of(key); i != kEnd; i = g_tracks->next[i])
        if (g_tracks->at[i].key == key) return &g_tracks->at[i];
    return nullptr;
}
Track* spare(size_t* from) {
    while (*from < kTracks)
        if (Track& t = g_tracks->at[(*from)++]; !t.used) return &t;
    return nullptr;
}

void note(const Item& it, uint16_t order, uint32_t now, size_t* from) {
    const uint64_t key = key_of(it);
    if (Track* const t = find(key)) {
        if (t->seen_frame == g_frame) return;
        if (t->seen_frame + 1 != g_frame) t->slow = now - t->seen_ms <= kHoldMs, t->steady = 0, t->alone = g_turns[owner_of(it)] - t->turn > 1;
        else if (t->steady < kSteady && ++t->steady == kSteady) t->slow = false;
        t->seen_ms = now, t->seen_frame = g_frame, t->order = order, t->turn = g_turns[owner_of(it)];
        return;
    }
    Track* const t = spare(from);
    if (!t) return;
    memcpy(&t->item, &it, sizeof it);
    t->key = key, t->seen_ms = now, t->seen_frame = g_frame, t->order = order, t->steady = 0, t->turn = g_turns[owner_of(it)];
    t->used = true, t->slow = t->alone = false;
    uint16_t* const first = chain_of(key);
    const uint16_t at = static_cast<uint16_t>(t - g_tracks->at);
    g_tracks->next[at] = *first, *first = at;
}

bool due(const Track& t, uint32_t now) {
    return t.used && t.slow && (t.alone || g_drew[owner_of(t.item)] != g_frame) && t.seen_frame != g_frame && now - t.seen_ms <= kHoldMs;
}
constexpr float kNear = 0.012f, kAlike = 0.002f;
float apart(float a, float b) { return a > b ? a - b : b - a; }
bool moved(const Item& now, const Item& was) {
    if (apart(now.x, was.x) > kNear || apart(now.y, was.y) > kNear || apart(now.w, was.w) > kAlike || apart(now.h, was.h) > kAlike) return false;
    return now.kind == Kind::Text ? !strcmp(now.text, was.text) : now.kind != Kind::Image || now.image == was.image;
}
bool taken(const List& l, size_t drawn, const Item& it) {
    for (size_t i = 0; i < drawn; i++) {
        const Item& o = l.items[i];
        if (o.kind == it.kind && o.owner == it.owner && ((o.x == it.x && o.y == it.y) || moved(o, it))) return true;
    }
    return false;
}

}

void hold_slow(List& shown, uint32_t now) {
    g_frame++;
    const size_t drawn = shown.count;
    size_t from = 0;
    chain_all(now);
    for (size_t i = 0; i < drawn; i++) {
        const int owner = owner_of(shown.items[i]);
        if (shown.items[i].owner >= 0 && g_drew[owner] != g_frame) g_drew[owner] = g_frame, g_turns[owner]++;
    }
    for (size_t i = 0; i < drawn; i++)
        if (shown.items[i].owner >= 0) note(shown.items[i], static_cast<uint16_t>(i), now, &from);

    static uint16_t late[kTracks];
    size_t n = 0;
    for (size_t i = 0; i < kTracks; i++) {
        if (!due(g_tracks->at[i], now) || taken(shown, drawn, g_tracks->at[i].item)) continue;
        late[n] = static_cast<uint16_t>(i);
        for (size_t at = n++; at > 0 && g_tracks->at[late[at - 1]].order > g_tracks->at[late[at]].order; at--) {
            const uint16_t before = late[at - 1];
            late[at - 1] = late[at], late[at] = before;
        }
    }
    for (size_t i = 0; i < n && shown.count < kOverlayMax; i++) shown.items[shown.count++] = g_tracks->at[late[i]].item;
}

void hold_reset() {
    memset(static_cast<void*>(&*g_tracks), 0, sizeof *g_tracks);
    g_frame = 0;
    memset(g_turns, 0, sizeof g_turns), memset(g_drew, 0, sizeof g_drew);
}

}
}
