#include "diskread.h"

#include <string.h>

namespace vp {
namespace {

DiskGame g_game;
DiskFacts g_facts;
int g_turn;
constexpr uint32_t kKept = 32;
DiskModel g_models[kKept];
uint32_t g_written, g_told;

constexpr uint32_t kTableFront = 0x20, kTable = 0x418, kRead = 0x68;
constexpr uint32_t kBody = 0x10;
constexpr int32_t kPiece = 0x4000;
constexpr int32_t kLeastHead = 0x1000;
constexpr int kAgain = 6;
constexpr int kTries = 400;
constexpr uint64_t kBreath = 1500000;
constexpr uint32_t kWaits = 500;
constexpr uint32_t kSystem = 0x8002;
constexpr uint32_t kPassing[] = {4, 5, 12, 14, 16, 35};

using Read = int64_t (*)(uint64_t disk, uint64_t file, int64_t at, uint64_t to, int32_t size);

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47) && p % 8 == 0; }
void add(uint32_t* n) { __atomic_fetch_add(n, 1, __ATOMIC_RELAXED); }

bool passing(int64_t result) {
    const uint32_t code = static_cast<uint32_t>(result);
    if (result >= 0 && result >> 16 != kSystem) return false;
    if (code >> 16 != kSystem) return false;
    for (const uint32_t one : kPassing)
        if ((code & 0xFFFF) == one) return true;
    return false;
}
bool some(int64_t result, int32_t size) { return result > 0 && result <= size; }

void note(int64_t result, int64_t where, uint64_t to, int32_t size, int32_t done) {
    if (__atomic_exchange_n(&g_turn, 1, __ATOMIC_ACQUIRE)) return;
    g_facts.code = static_cast<uint32_t>(result), g_facts.at = static_cast<uint64_t>(where), g_facts.to = to;
    g_facts.size = static_cast<uint32_t>(size), g_facts.done = static_cast<uint32_t>(done);
    __atomic_store_n(&g_turn, 0, __ATOMIC_RELEASE);
}

void breathe() {
    for (const uint64_t from = __builtin_ia32_rdtsc(); __builtin_ia32_rdtsc() - from < kBreath;) __builtin_ia32_pause();
}
uint64_t head_of(uint64_t to) { return at<uint64_t>(to + 8); }
bool sound(uint64_t head) { return head >> 28 == 5; }

uint32_t settle() {
    if (!g_game.begun || !g_game.done) return 0;
    const auto now = [](uint64_t p) { return __atomic_load_n(reinterpret_cast<const uint64_t*>(p), __ATOMIC_ACQUIRE); };
    const uint64_t mine = now(g_game.begun);
    uint32_t waits = 0;
    while (now(g_game.done) < mine) {
        if (waits == kWaits) return add(&g_facts.late), waits;
        waits++, breathe();
    }
    return waits;
}

int64_t complete(uint64_t disk, uint64_t file, int64_t where, uint64_t to, int32_t size) {
    const Read read = reinterpret_cast<Read>(g_game.read);
    const int64_t first = read(disk, file, where, to, size);
    add(&g_facts.reads);
    if (where == kBody) add(&g_facts.whole);
    if (first == size || size <= 0 || (!some(first, size) && !passing(first))) return first;
    int32_t done = some(first, size) ? static_cast<int32_t>(first) : 0;
    bool failed = !done;
    if (failed) add(&g_facts.broken), note(first, where, to, size, 0);
    for (int tries = 0; done < size && tries < kTries;) {
        const int32_t left = size - done, piece = left < kPiece ? left : kPiece;
        const int64_t got = read(disk, file, where + done, to + static_cast<uint32_t>(done), piece);
        if (some(got, piece)) {
            done += static_cast<int32_t>(got), tries = 0;
            continue;
        }
        if (!passing(got)) break;
        if (!failed) failed = true, add(&g_facts.broken), note(got, where, to, size, done);
        tries++, breathe();
    }
    if (failed && done == size) add(&g_facts.mended);
    return done ? done : first;
}

int64_t read_all(uint64_t disk, uint64_t file, int64_t where, uint64_t to, int32_t size) {
    const uint32_t waits = where == kBody ? settle() : 0;
    int64_t got = complete(disk, file, where, to, size);
    if (where != kBody || size < kLeastHead) return got;
    if (got == size && !sound(head_of(to))) {
        add(&g_facts.strange);
        for (int i = 0; i < kAgain && got == size && !sound(head_of(to)); i++) breathe(), got = complete(disk, file, where, to, size);
        if (got == size && sound(head_of(to))) add(&g_facts.cured);
    }
    const uint32_t n = __atomic_fetch_add(&g_written, 1, __ATOMIC_ACQ_REL);
    g_models[n % kKept] = {static_cast<uint32_t>(size), static_cast<uint32_t>(got), waits, to, got > 16 ? head_of(to) : 0};
    return got;
}

}

void disk_install(const DiskGame& game) { g_game = game, g_facts = {}, g_written = g_told = 0; }
DiskFacts disk_facts() { return g_facts; }
bool disk_next_model(DiskModel* out) {
    const uint32_t written = __atomic_load_n(&g_written, __ATOMIC_ACQUIRE);
    if (written == g_told) return false;
    if (written - g_told > kKept) g_told = written - kKept;
    return *out = g_models[g_told++ % kKept], true;
}

bool disk_guard(const char* path) {
    if (!g_game.get_device || !g_game.read || !path) return false;
    const uint64_t disk = reinterpret_cast<uint64_t (*)(const char*, uint32_t)>(g_game.get_device)(path, 1);
    if (!pointer(disk)) return false;
    alignas(16) static uint8_t copy[kTableFront + kTable];
    const uint64_t table = at<uint64_t>(disk), mine = reinterpret_cast<uint64_t>(copy + kTableFront), good = reinterpret_cast<uint64_t>(&read_all);
    if (table == mine) return true;
    if (!pointer(table) || at<uint64_t>(table + kRead) != g_game.read) return false;
    memcpy(copy, reinterpret_cast<const void*>(table - kTableFront), sizeof copy);
    memcpy(copy + kTableFront + kRead, &good, sizeof good);
    __atomic_store_n(reinterpret_cast<uint64_t*>(disk), mine, __ATOMIC_SEQ_CST);
    return true;
}

}
