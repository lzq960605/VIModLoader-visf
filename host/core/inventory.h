#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "items.h"
#include "money.h"

namespace vp {
namespace inventory {

using Slot = ItemPlace;
constexpr uint32_t kSlotsInside = 4, kSlotsMax = 64;
struct SlotList { uint32_t room, count; Slot* data; Slot inside[kSlotsInside]; };
static_assert(sizeof(Slot) == 0x38 && offsetof(Slot, item) == 0x10 && offsetof(Slot, amount) == 0x20 && offsetof(Slot, slot) == 0x30, "hueco");
static_assert(offsetof(SlotList, data) == 8 && offsetof(SlotList, inside) == 16, "lista de huecos");

template <typename T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <typename F> F* fn(uint64_t p) { return reinterpret_cast<F*>(p); }

void install(const MoneyGame& game, void (*log)(const char*));
const MoneyGame& game();
void (*log())(const char*);

uint64_t mine();

struct Search {
    SlotList list{kSlotsInside, 0, nullptr, {}};
    bool ok;
    Search(uint64_t find, uint64_t inv, uint32_t item, int64_t amount, const void* def);
    ~Search();
    Search(const Search&) = delete;
    Search& operator=(const Search&) = delete;
};

uint64_t open(uint64_t inv, uint32_t reason);
void add(uint64_t tx, uint32_t item, int64_t amount, const Slot& where, uint32_t reason);
bool remove(uint64_t tx, uint32_t item, const ItemId& which, int64_t amount, uint32_t reason);
bool finish(uint64_t inv, uint64_t tx, bool complete);

}
}
