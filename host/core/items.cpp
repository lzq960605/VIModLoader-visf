#include "items.h"

#include <stdio.h>

#include "game_hash.h"
#include "inventory.h"

namespace vp {
using namespace inventory;
namespace {

constexpr uint32_t kPlaces = sizeof(ItemPlaces::at) / sizeof(ItemPlace);
constexpr int64_t kMost = INT32_MAX;

bool same(const ItemId& x, const ItemId& y) { return x.a == y.a && x.b == y.b; }
bool usable(uint32_t item, int64_t amount) { return game().player && item && item != kHashMoney && amount > 0 && amount <= kMost; }

ItemResult ask(uint64_t find, uint32_t item, int64_t amount, ItemPlaces* out) {
    *out = {};
    if (!usable(item, amount)) return ItemResult::Off;
    const uint64_t inv = mine();
    if (!inv) return ItemResult::NotReady;
    const Search found(find, inv, item, amount, nullptr);
    for (uint32_t i = 0; found.ok && i < found.list.count && out->count < kPlaces; i++) {
        const Slot& s = found.list.data[i];
        if (s.slot && s.place.a && s.place.b && s.amount >= 0) out->at[out->count++] = s;
    }
    return out->count ? ItemResult::Ok : ItemResult::NoPlace;
}

bool agrees(const ItemPlaces& wanted, ItemPlaces now, bool removing) {
    for (uint32_t i = 0; i < wanted.count; i++) {
        const ItemPlace& w = wanted.at[i];
        bool found = false;
        for (uint32_t k = 0; k < now.count && !found; k++) {
            ItemPlace& n = now.at[k];
            found = removing ? same(n.item, w.item) && (w.item.a | w.item.b) : same(n.place, w.place) && n.slot == w.slot;
            found = found && w.amount > 0 && n.amount >= w.amount;
            if (found) n.amount -= w.amount;
        }
        if (!found) return false;
    }
    return true;
}

ItemResult change(uint32_t item, uint32_t reason, const ItemPlaces& wanted, bool removing) {
    int64_t total = 0;
    if (!wanted.count || wanted.count > kPlaces) return ItemResult::Off;
    for (uint32_t i = 0; i < wanted.count; i++) {
        if (wanted.at[i].amount < 0 || wanted.at[i].amount > kMost) return ItemResult::Off;
        total += wanted.at[i].amount;
    }
    ItemPlaces now;
    const ItemResult r = ask(removing ? game().find_removals : game().find_slots, item, total ? total : 1, &now);
    if (r != ItemResult::Ok) return r == ItemResult::NoPlace ? ItemResult::Moved : r;
    if (!agrees(wanted, now, removing)) return ItemResult::Moved;
    const uint64_t inv = mine(), tx = inv ? open(inv, reason) : 0;
    if (!tx) return ItemResult::Refused;
    bool all = true;
    for (uint32_t i = 0; i < wanted.count; i++) {
        const ItemPlace& w = wanted.at[i];
        if (removing) all = remove(tx, item, w.item, w.amount, reason) && all;
        else add(tx, item, w.amount, w, reason);
    }
    return finish(inv, tx, all) ? ItemResult::Ok : ItemResult::Refused;
}

ItemResult say(const char* what, uint32_t item, ItemResult r) {
    static const char* const kNames[] = {"hecho", "no se puede pedir", "el inventario no esta listo", "no tiene sitio", "el juego ya no dice lo mismo", "el juego no lo acepta"};
    if (!log()) return r;
    char line[96];
    snprintf(line, sizeof line, "objeto %08X: %s: %s", item, what, kNames[static_cast<int>(r)]);
    log()(line);
    return r;
}
}

ItemResult item_places(uint32_t item, int64_t amount, ItemPlaces* out) { return ask(game().find_slots, item, amount, out); }
ItemResult item_stacks(uint32_t item, int64_t amount, ItemPlaces* out) { return ask(game().find_removals, item, amount, out); }
ItemResult item_add(uint32_t item, uint32_t reason, const ItemPlaces& where) { return say("guardar", item, change(item, reason, where, false)); }
ItemResult item_remove(uint32_t item, uint32_t reason, const ItemPlaces& from) { return say("quitar", item, change(item, reason, from, true)); }

}
