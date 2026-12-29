#include "menuhooks.h"

#include <string.h>

#include "watch.h"

namespace vp {
namespace {

MenuGame g_game;
LayoutFn g_layout;
EventFn g_event;

constexpr uint32_t kText = 'R' | 'B' << 8 | 'F' << 16 | '0' << 24;
constexpr uint32_t kFront = 0x20, kTable = 0x200, kOpen = 0x10;
constexpr char kDisk[] = "memory:$";
constexpr size_t kDiskSize = sizeof kDisk - 1, kLongest = 256;
constexpr int kSpare = 4;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

using OpenFn = uint64_t (*)(void* disk, const char* path, uint32_t only_read);
struct Reading { const void* data; const char* tail; char path[kLongest]; bool read, mine; };
struct Spare { uint8_t* bytes; uint32_t room; };
Spare g_spare[kSpare];
uint32_t g_next;
OpenFn g_open;
alignas(16) uint8_t g_table[kFront + kTable];

int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 16; }
bool parse(const char* path, uint64_t* where, uint32_t* size, const char** tail) {
    for (size_t i = 0; i < kDiskSize; i++) if (path[i] != kDisk[i]) return false;
    const char* p = path + kDiskSize;
    if (p[0] == '0' && p[1] == 'x') p += 2;
    uint64_t v = 0, n = 0;
    for (; digit(*p) < 16; p++) v = v << 4 | static_cast<uint64_t>(digit(*p));
    if (*p++ != ',') return false;
    for (; digit(*p) < 10 && n < (1u << 30); p++) n = n * 10 + static_cast<uint64_t>(digit(*p));
    *where = v, *size = static_cast<uint32_t>(n), *tail = p;
    return *p == ',' && pointer(v) && n > sizeof kText && n < (1u << 30);
}
void compose(Reading* r, uint64_t where, uint32_t size) {
    char* to = r->path;
    memcpy(to, kDisk, kDiskSize), to += kDiskSize;
    for (int shift = 44; shift >= 0; shift -= 4) *to++ = "0123456789abcdef"[where >> shift & 15];
    *to++ = ',';
    char digits[12];
    int n = 0;
    do digits[n++] = static_cast<char>('0' + size % 10); while (size /= 10);
    while (n) *to++ = digits[--n];
    const size_t left = sizeof r->path - static_cast<size_t>(to - r->path) - 1, tail = strlen(r->tail);
    memcpy(to, r->tail, tail < left ? tail : left), to[tail < left ? tail : left] = '\0';
}
uint64_t read_these(void* reader, const void* data, uint32_t size, const char*, uint64_t) {
    Reading& r = *static_cast<Reading*>(reader);
    if (r.read || !data) return 1;
    r.read = true;
    if (data == r.data) return 1;
    Spare& s = g_spare[__atomic_fetch_add(&g_next, 1u, __ATOMIC_RELAXED) % kSpare];
    if (s.room < size) {
        uint8_t* const more = static_cast<uint8_t*>(g_game.memory(size));
        if (!more) return 0;
        s = {more, size};
    }
    memcpy(s.bytes, data, size), compose(&r, reinterpret_cast<uint64_t>(s.bytes), size);
    r.mine = true;
    return 1;
}
uint64_t open_memory(void* disk, const char* path, uint32_t only_read) {
    const LayoutFn seen = __atomic_load_n(&g_layout, __ATOMIC_ACQUIRE);
    uint64_t where = 0;
    uint32_t size = 0;
    Reading r;
    r.read = r.mine = false;
    if (seen && path && parse(path, &where, &size, &r.tail) && at<uint32_t>(where) == kText) {
        r.data = reinterpret_cast<const void*>(where);
        seen(&r, r.data, size, "", 0);
    }
    return g_open(disk, r.mine ? r.path : path, only_read);
}
bool find_disk() {
    if (g_open) return true;
    const uint64_t disk = reinterpret_cast<uint64_t (*)(const char*, uint32_t)>(g_game.disk_of)("memory:", 1), table = pointer(disk) ? at<uint64_t>(disk) : 0;
    const uint64_t open = pointer(table) ? at<uint64_t>(table + kOpen) : 0, mine = reinterpret_cast<uint64_t>(&open_memory);
    if (!pointer(open)) return false;
    memcpy(g_table, reinterpret_cast<const void*>(table - kFront), sizeof g_table);
    memcpy(g_table + kFront + kOpen, &mine, sizeof mine);
    g_open = reinterpret_cast<OpenFn>(open);
    __atomic_store_n(reinterpret_cast<uint64_t*>(disk), reinterpret_cast<uint64_t>(g_table + kFront), __ATOMIC_SEQ_CST);
    return true;
}

bool g_unseen;
struct Passing { bool passed; };
uint64_t pass_it(void* manager, uint32_t, const UiEvent*) { return static_cast<Passing*>(manager)->passed = true, 1; }
bool taken(uint32_t channel, const UiEvent* event) {
    const EventFn seen = __atomic_load_n(&g_event, __ATOMIC_ACQUIRE);
    if (!seen || !channel) return false;
    Passing p = {false};
    __atomic_store_n(&g_unseen, false, __ATOMIC_RELEASE);
    seen(&p, channel, event);
    return !p.passed;
}

struct Message { UiEvent event; uint32_t rest[2]; };
constexpr int kHeard = 32;
constexpr uint32_t kLasts = 3;
struct Heard { uint64_t mark; uint32_t until; bool kept; };
Heard g_heard[kHeard];
uint32_t g_next_heard, g_looks;

uint64_t mark_of(uint32_t channel, const Message& m) {
    constexpr uint32_t kStart = 2166136261u, kPrime = 16777619u;
    uint32_t words[sizeof m / 4], h = kStart;
    memcpy(words, &m, sizeof m);
    for (const uint32_t w : words) h = (h ^ w) * kPrime, h ^= h >> 15;
    return static_cast<uint64_t>(channel) << 32 | h | 1;
}
void remember(uint64_t mark, bool kept) {
    Heard& h = g_heard[g_next_heard++ % kHeard];
    h.until = g_looks + kLasts, h.kept = kept;
    __atomic_store_n(&h.mark, mark, __ATOMIC_RELEASE);
}
bool taken_once(uint32_t channel, const Message& m) {
    const uint64_t mark = mark_of(channel, m);
    for (Heard& h : g_heard) {
        const bool now = static_cast<int32_t>(h.until - __atomic_load_n(&g_looks, __ATOMIC_ACQUIRE)) >= 0;
        uint64_t was = mark;
        if (__atomic_load_n(&h.mark, __ATOMIC_ACQUIRE) != mark) continue;
        const bool kept = h.kept;
        if (__atomic_compare_exchange_n(&h.mark, &was, 0, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED) && now) return kept;
    }
    return taken(channel, &m.event);
}

constexpr uint64_t kReturn = 8, kEntry = 0x20, kEntryBack = 4;
void told(uint64_t scope, bool late) {
    const uint64_t sender = at<uint64_t>(scope);
    if (!pointer(sender)) return;
    const uint64_t entry = at<uint64_t>(late ? sender - g_game.told.late_entry : scope - kEntry);
    if (!pointer(entry)) return;
    UiEvent* const event = reinterpret_cast<UiEvent*>(late ? sender - g_game.told.late_kept : at<uint64_t>(sender - g_game.told.kept));
    if (!pointer(reinterpret_cast<uint64_t>(event))) return;
    const uint32_t channel = at<uint32_t>(entry - kEntryBack);
    if (!(late ? taken_once(channel, at<Message>(reinterpret_cast<uint64_t>(event))) : taken(channel, event))) return;
    event->what = 0;
}

constexpr uint64_t kPeek = 972925714940333820ull, kPop = 824501532232113302ull;
uint64_t g_taken;

void peeked(NativeCtx* ctx, uint64_t) {
    if (ctx->argc < 2 || !(ctx->ret[0] & 0xFF) || !pointer(ctx->args[1])) return;
    const uint32_t channel = static_cast<uint32_t>(ctx->args[0]);
    const Message m = at<Message>(ctx->args[1]);
    const uint64_t mark = mark_of(channel, m);
    if (__atomic_load_n(&g_taken, __ATOMIC_ACQUIRE) != mark && !taken_once(channel, m)) return;
    __atomic_store_n(&g_taken, mark, __ATOMIC_RELEASE);
    memset(reinterpret_cast<void*>(ctx->args[1]), 0, sizeof m.event.what);
}
void popped(NativeCtx* ctx, uint64_t) {
    uint64_t was = __atomic_load_n(&g_taken, __ATOMIC_ACQUIRE);
    if (ctx->argc && was >> 32 == static_cast<uint32_t>(ctx->args[0])) __atomic_compare_exchange_n(&g_taken, &was, 0, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
}

constexpr uint64_t kLock = 0x10, kGroups = 0x30, kGroupsAt = 0x38, kGroupSize = 0x210, kStride = 24;
constexpr int kInGroup = 16, kChannels = 1024, kFresh = 32;
constexpr uint32_t kSane = 1u << 16;
struct Channel { uint32_t id, unused, room, count, head, unused2; uint64_t messages; };
struct Until { uint32_t id, room, end, count; };
struct Fresh { uint32_t channel; uint64_t where; Message message; };
Until g_until[kChannels];
int g_channels, g_found;
bool g_looked;

Until* until_of(uint32_t id) {
    for (int i = 1; i <= g_channels; i++) {
        const int here = (g_found + i) % g_channels;
        if (g_until[here].id == id) return &g_until[g_found = here];
    }
    if (g_channels == kChannels) return nullptr;
    g_until[g_channels] = {id, 0, 0, 0};
    return &g_until[g_channels++];
}
int look_channel(const Channel& c, Fresh* out, int n) {
    if (!c.room || c.room > kSane || c.count > c.room || c.head >= c.room || (c.count && !pointer(c.messages))) return n;
    Until* const u = until_of(c.id);
    if (!u) return n;
    const uint32_t end = (c.head + c.count) % c.room;
    uint32_t fresh = u->room == c.room ? (end + c.room - u->end) % c.room : c.count > u->count ? c.count - u->count : 0;
    if (fresh > c.count) fresh = c.count;
    *u = {c.id, c.room, end, c.count};
    for (uint32_t i = c.count - fresh; g_looked && i < c.count && n < kFresh; i++) {
        const uint64_t where = c.messages + (c.head + i) % c.room * kStride;
        out[n++] = {c.id, where, at<Message>(where)};
    }
    return n;
}
template <class Each> void each_channel(uint64_t manager, Each each) {
    const uint32_t groups = at<uint32_t>(manager + kGroups);
    const uint64_t table = at<uint64_t>(manager + kGroupsAt);
    if (!groups || groups > kSane || !pointer(table)) return;
    for (uint64_t g = 0; g < groups; g++)
        for (uint64_t i = 0; i < kInGroup; i++)
            if (at<int8_t>(table + g * kGroupSize + i) >= 0) each(at<Channel>(table + g * kGroupSize + kInGroup + i * sizeof(Channel)));
}
void void_it(uint64_t manager, const Fresh& f) {
    each_channel(manager, [&](const Channel& c) {
        if (c.id != f.channel || !pointer(c.messages) || f.where < c.messages || f.where >= c.messages + c.room * kStride) return;
        const Message now = at<Message>(f.where);
        if (!memcmp(&now, &f.message, sizeof now)) memset(reinterpret_cast<void*>(f.where), 0, sizeof now.event.what);
    });
}
struct Locked {
    uint64_t lock;
    explicit Locked(uint64_t manager) : lock(manager + kLock) { reinterpret_cast<void (*)(uint64_t)>(g_game.queue.take)(lock); }
    ~Locked() { reinterpret_cast<void (*)(uint64_t)>(g_game.queue.release)(lock); }
};
static_assert(sizeof(Channel) == 0x20 && sizeof(Message) == 20, "la cola del juego");

bool ask_by_data(LayoutFn layout, EventFn event) {
    __atomic_store_n(&g_layout, layout, __ATOMIC_RELEASE);
    __atomic_store_n(&g_event, event, __ATOMIC_RELEASE);
    return find_disk() && watch_add_inner(kPeek, &peeked) && watch_add_inner(kPop, &popped);
}

}

void menuhooks_install(const MenuGame& game) {
    g_game = game, g_layout = nullptr, g_event = nullptr, g_open = nullptr, g_taken = 0, g_channels = g_found = 0, g_looked = false, memset(g_heard, 0, sizeof g_heard);
}
bool menuhooks_known() { return g_game.by_data ? g_game.disk_of && g_game.memory : g_game.layout && g_game.event; }
bool menuhooks_ask(LayoutFn layout, EventFn event) {
    if (!menuhooks_known()) return false;
    if (g_game.by_data) return ask_by_data(layout, event);
    return watch_function(g_game.layout, reinterpret_cast<uint64_t>(layout)) == kWatchOn &&
           watch_function(g_game.event, reinterpret_cast<uint64_t>(event)) == kWatchOn;
}
LayoutFn menuhooks_layout() { return g_game.by_data ? &read_these : reinterpret_cast<LayoutFn>(watch_original(g_game.layout)); }
EventFn menuhooks_event() { return g_game.by_data ? &pass_it : reinterpret_cast<EventFn>(watch_original(g_game.event)); }

void menuhooks_unseen() { __atomic_store_n(&g_unseen, true, __ATOMIC_RELEASE); }
void menuhooks_look() {
    if (!g_game.by_data || !g_game.queue.manager || !__atomic_load_n(&g_event, __ATOMIC_ACQUIRE)) return;
    const uint64_t manager = at<uint64_t>(g_game.queue.manager);
    if (!pointer(manager)) return;
    Fresh fresh[kFresh];
    int n = 0;
    { const Locked hold(manager); each_channel(manager, [&](const Channel& c) { n = look_channel(c, fresh, n); }); }
    __atomic_add_fetch(&g_looks, 1u, __ATOMIC_ACQ_REL);
    g_looked = true;
    for (int i = 0; i < n; i++) {
        if (!fresh[i].message.event.what) continue;
        const bool kept = taken(fresh[i].channel, &fresh[i].message.event);
        if (!__atomic_load_n(&g_unseen, __ATOMIC_ACQUIRE)) remember(mark_of(fresh[i].channel, fresh[i].message), kept);
        if (!kept) continue;
        const Locked hold(manager);
        void_it(manager, fresh[i]);
    }
}

__attribute__((noinline)) void menuhooks_begin(uint64_t runner, uint32_t first) {
    if (reinterpret_cast<uint64_t>(__builtin_return_address(0)) == g_game.told.scope) {
        const uint64_t scope = at<uint64_t>(reinterpret_cast<uint64_t>(__builtin_frame_address(0)));
        const uint64_t back = at<uint64_t>(scope + kReturn);
        if (back == g_game.told.event || back == g_game.told.late) told(scope, back == g_game.told.late);
    }
    reinterpret_cast<void (*)(uint64_t, uint32_t)>(g_game.told.begin)(runner, first);
}

}
