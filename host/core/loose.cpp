#include "loose.h"

#include <stddef.h>
#include <string.h>

namespace vp {
namespace {

LooseGame g_game;

constexpr uint32_t kPagesAt = 0x25A8, kCountAt = 0x27A8, kRow = 0x30, kRowBits = 10, kRowMask = (1u << kRowBits) - 1;
constexpr uint32_t kMagic = 0x38 << 24 | 0x43 << 16 | 0x53 << 8 | 0x52;
constexpr uint32_t kPacked = 0x1F00;
constexpr uint32_t kNoEntry = 0xFFFF, kAnyKind = 0xFF, kKinds = 0x100;
constexpr uint32_t kHash32 = 0x2A8, kHash64 = 0x2B0, kKind = 0x2B8, kFind = 0x18;
constexpr uint32_t kOrder = 0x188, kTableFront = 0x20, kTable = 0x418;
constexpr uint32_t kRowKind = 0x28;
constexpr uint32_t kAdd = 0xE8;
constexpr uint32_t kSlots = 0x38, kSlotSize = 0x40, kFreeSlot = 0x50, kNames = 0x78, kFreeName = 0x94, kNameSize = 12, kNextName = 8;
constexpr uint32_t kNoMore = ~1u;
constexpr int kSpare = 16;
constexpr uint32_t kFirst = 0x8, kVersion = 0x2C, kKeyAt = 0x15;
constexpr uint32_t kNoLocal = (1u << 22) - 1, kNumber = (1u << 28) - 1;
constexpr uint32_t kShards = 503, kShardSize = 0xA0, kShardBits = 0x68, kLoadedBits = 0x16850;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }
uint64_t held(uint64_t where) { const uint64_t p = where ? at<uint64_t>(where) : 0; return pointer(p) ? p : 0; }
bool bit(uint64_t bits, uint32_t n) { return at<uint32_t>(bits + n / 32 * 4) >> n % 32 & 1; }
template <class R, class... A> R call(uint64_t object, uint32_t slot, A... a) {
    return reinterpret_cast<R (*)(uint64_t, A...)>(at<uint64_t>(at<uint64_t>(object) + slot))(object, a...);
}

struct Row { uint32_t magic, flags; uint64_t pages, size, time; const char* path; };
static_assert(sizeof(Row) == 0x28, "fila de PS5");
struct Key { uint32_t kind, unused; uint64_t hash; };

uint32_t local_number(uint64_t raw, uint64_t module, uint32_t handle) {
    const uint32_t hash = call<uint32_t>(raw, kHash32, handle);
    const uint64_t whole = call<uint64_t>(raw, kHash64, handle);
    const uint32_t wide = at<uint8_t>(at<uint64_t>(module) - kKeyAt) & 1u;
    const Key key = {3 + wide, 0, wide ? whole : hash};
    return call<uint32_t>(module, kFind, &key) & kNoLocal;
}

enum class Held { No, Asked, Loaded };
Held held_as(uint64_t manager, uint32_t index) {
    const uint64_t shard = at<uint64_t>(manager + index % kShards * kShardSize + kShardBits), loaded = at<uint64_t>(manager + kLoadedBits);
    if (!pointer(shard) || !pointer(loaded)) return Held::Asked;
    return bit(loaded, index) ? Held::Loaded : bit(shard, index / kShards) ? Held::Asked : Held::No;
}

bool let_go(uint64_t manager, uint32_t index, LooseFacts* facts, bool may_drop) {
    const Held now = held_as(manager, index);
    if (now == Held::No) return true;
    if (!may_drop || now != Held::Loaded || !g_game.can_drop || !g_game.drop || !g_game.uses) return false;
    facts->uses = reinterpret_cast<int32_t (*)(uint64_t, uint32_t)>(g_game.uses)(manager, index);
    if (!(reinterpret_cast<uint32_t (*)(uint32_t)>(g_game.can_drop)(index) & 0xFF)) return false;
    facts->dropped = reinterpret_cast<uint32_t (*)(uint64_t, uint32_t, void*)>(g_game.drop)(manager, index, nullptr) & 0xFF;
    return held_as(manager, index) == Held::No;
}

uint32_t version_of(uint64_t pages) { return (static_cast<uint32_t>(pages) & 0xF) << 4 | (static_cast<uint32_t>(pages >> 32) & 0xF); }

uint32_t order(uint64_t, uint32_t) { return 2; }
bool mend(uint64_t raw) {
    alignas(16) static uint8_t copy[kTableFront + kTable];
    const uint64_t table = at<uint64_t>(raw), mine = reinterpret_cast<uint64_t>(copy + kTableFront), good = reinterpret_cast<uint64_t>(&order);
    if (table == mine) return true;
    if (!g_game.order || !pointer(table) || at<uint64_t>(table + kOrder) != g_game.order) return false;
    memcpy(copy, reinterpret_cast<const void*>(table - kTableFront), sizeof copy);
    memcpy(copy + kTableFront + kOrder, &good, sizeof good);
    __atomic_store_n(reinterpret_cast<uint64_t*>(raw), mine, __ATOMIC_SEQ_CST);
    return true;
}

void fill(uint64_t row, const LooseFile& file) {
    const Row now = {kMagic, file.flags, file.pages, file.size, file.time, file.path};
    memcpy(reinterpret_cast<void*>(row), &now, sizeof now);
}

const char* pc_kind(const char* path) {
    const char* dot = nullptr;
    for (const char* c = path; *c; c++) dot = *c == '.' ? c : dot;
    return dot && dot[1] == 'z' && dot[2] ? dot + 2 : nullptr;
}
uint32_t kind_of(uint64_t raw, uint32_t handle, uint64_t row, const LooseFile& file) {
    const char* const pc = pc_kind(file.path);
    char name[16] = "m.p";
    if (!pc || at<uint8_t>(row + kRowKind) != kAnyKind || strlen(pc) > sizeof name - 4) return call<uint32_t>(raw, kKind, handle);
    memcpy(name + 3, pc, strlen(pc) + 1);
    const char** const path = reinterpret_cast<const char**>(row + offsetof(Row, path));
    *path = name;
    const uint32_t kind = call<uint32_t>(raw, kKind, handle);
    *path = file.path;
    if (kind < kAnyKind) *reinterpret_cast<uint8_t*>(row + kRowKind) = static_cast<uint8_t>(kind);
    return kind;
}

bool has_room(uint64_t base, uint32_t size, uint32_t next_at, uint32_t free) {
    for (int i = 0; i < kSpare; i++) {
        if (!pointer(base) || free >= kNoMore) return false;
        free = at<uint32_t>(base + uint64_t{free} * size + next_at);
    }
    return true;
}

Loose enlist(uint64_t module, uint32_t handle, const LooseFacts& facts) {
    const uint64_t add = at<uint64_t>(at<uint64_t>(module) + kAdd);
    if (!g_game.enlist || !add || !facts.wanted || (add != g_game.store_add && add != g_game.clip_add)) return Loose::NoSlot;
    if (!has_room(at<uint64_t>(module + kSlots), at<uint32_t>(module + kSlotSize), 0, at<uint32_t>(module + kFreeSlot)) ||
        !has_room(at<uint64_t>(module + kNames), kNameSize, kNextName, at<uint32_t>(module + kFreeName))) return Loose::Full;
    reinterpret_cast<uint32_t (*)(uint32_t)>(g_game.enlist)(handle);
    return Loose::Done;
}

}

void loose_install(const LooseGame& game) { g_game = game; }

Loose loose_put(const LooseFile& file, LooseFacts* facts, bool may_drop) {
    *facts = {};
    facts->pages = file.pages, facts->size = file.size, facts->version = version_of(file.pages);
    if (!(file.flags & 0xFF) || (file.flags & kPacked) != kPacked) return Loose::BadFile;
    if (pc_kind(file.path) && file.pages >> 32 & ~uint64_t{0xF}) return Loose::Graphics;
    const uint64_t raw = held(g_game.raw), manager = held(g_game.manager), handles = held(g_game.handles), resources = held(g_game.resources);
    if (!raw || !manager || !handles || !resources || !g_game.get_entry || !g_game.modules || !mend(raw)) return Loose::Off;
    const uint32_t handle = reinterpret_cast<uint32_t (*)(uint64_t, const char*, uint32_t, uint32_t)>(g_game.get_entry)(raw, file.path, 1, kAnyKind) & kNoEntry;
    if (handle == kNoEntry || handle >= at<uint32_t>(raw + kCountAt)) return Loose::NoFile;
    const uint64_t page = at<uint64_t>(raw + kPagesAt + uint64_t{handle >> kRowBits} * 8);
    if (!pointer(page)) return Loose::NoFile;
    const uint64_t row = page + uint64_t{handle & kRowMask} * kRow;
    facts->handle = handle;
    if (at<const char*>(row + offsetof(Row, path)) != file.path) fill(row, file);

    const uint32_t kind = kind_of(raw, handle, row, file);
    const uint64_t module = kind < kKinds - 1 ? held(g_game.modules + uint64_t{kind} * 8) : 0;
    if (!module) return Loose::BadKind;
    facts->wanted = at<uint32_t>(module + kVersion);
    if (facts->wanted && facts->wanted != facts->version) return Loose::BadKind;
    uint32_t local = local_number(raw, module, handle);
    if (local == kNoLocal && may_drop) {
        const Loose r = enlist(module, handle, *facts);
        if (r != Loose::Done) return r;
        local = local_number(raw, module, handle);
        facts->added = local != kNoLocal;
    }
    if (local == kNoLocal) return Loose::NoSlot;
    const uint32_t index = (local + at<uint32_t>(module + kFirst)) & kNumber;
    facts->index = index, facts->before = at<uint32_t>(handles + uint64_t{index} * 4);
    if (facts->before == handle) return facts->before = facts->added ? 0 : handle, Loose::Done;
    if ((facts->before & kNoEntry) == kNoEntry || !bit(resources, index)) return Loose::NoSlot;
    if (!let_go(manager, index, facts, may_drop)) return Loose::Busy;
    __atomic_store_n(reinterpret_cast<uint32_t*>(handles + uint64_t{index} * 4), handle, __ATOMIC_SEQ_CST);
    return Loose::Done;
}

bool loose_holds(const LooseFacts& facts) {
    const uint64_t handles = held(g_game.handles);
    return handles && at<uint32_t>(handles + uint64_t{facts.index} * 4) == facts.handle;
}

const char* loose_text(Loose r) {
    switch (r) {
        case Loose::Done: return "puesto";
        case Loose::Busy: return "en uso, se pondra al soltarlo";
        case Loose::Off: return "no se sabe como en esta version del juego";
        case Loose::NoFile: return "el juego no puede abrirlo";
        case Loose::BadFile: return "no es un recurso sin comprimir";
        case Loose::BadKind: return "clase o version que el juego no admite";
        case Loose::NoSlot: return "el juego no tiene ninguno con ese nombre";
        case Loose::Full: return "nuevo, y al juego no le caben mas de su clase";
        case Loose::Graphics: return "es de PC y lleva mallas o texturas: hay que adaptarlo a PS5";
    }
    return "";
}

}
