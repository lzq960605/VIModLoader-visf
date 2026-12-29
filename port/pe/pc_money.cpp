#include "pc_money.h"

#include <string.h>

#include "../../host/core/game_hash.h"
#include "../../host/core/items.h"
#include "../../host/core/money.h"
#include "abi.h"
#include "host_money.h"
#include "pc_world.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kSlotTag = 0x50C70000u, kChangeTag = 0xC4A6E001u;
constexpr uint64_t kPlaceTag = 0x1, kStackTag = 0x57AC0000ull;

struct Inventory { uint8_t unknown[0x0C]; uint32_t id; uint64_t storage; uint8_t more[0x180]; uint64_t query; uint8_t rest[0x60]; };
using Id = ItemId;
using Slot = ItemPlace;
struct SlotList { uint32_t room, count; Slot* data; };
struct Removal { uint64_t unknown[2]; uint32_t reason, flag; Id item; int64_t amount; uint32_t what, pad; uint64_t spare; };
struct Transaction {
    const uint64_t* table;
    uint8_t unknown[0x164];
    uint32_t changes;
    const uint64_t* steps;
    int64_t amount;
    Account account;
    bool in, live, mixed;
    uint32_t item, reason;
    ItemPlaces places;
    uint8_t rest[0x40];
};
struct Change { uint32_t tag; Account account; int64_t amount; uint32_t item; Id place; uint32_t slot; };
static_assert(sizeof(Change) <= 0x1E8, "lo que reserva un mod para un cambio");
static_assert(offsetof(Inventory, storage) == 0x10 && offsetof(Inventory, query) == 0x198, "fichas");
static_assert(sizeof(Slot) == 0x38 && offsetof(Slot, amount) == 0x20 && offsetof(Slot, slot) == 0x30, "hueco");
static_assert(offsetof(Removal, item) == 0x18 && offsetof(Removal, amount) == 0x28 && offsetof(Removal, what) == 0x30, "retirada");
static_assert(offsetof(Transaction, changes) == 0x16C && offsetof(Transaction, steps) == 0x170, "operacion");

constexpr bool kItemsKnown = VP_ITEMS_KNOWN;
constexpr int kTransactions = 8;
Transaction g_transactions[kTransactions];
int g_next;
uint32_t g_done;
uint64_t g_query[8];
const Account g_accounts[] = {Account::Cash, Account::BuckMe};
Inventory g_inventory;

int64_t balance(Account a) {
    int64_t v = 0;
    return money_balance(a, &v) == MoneyResult::Ok ? v : 0;
}
bool ready() {
    int64_t v;
    return money_balance(Account::BuckMe, &v) == MoneyResult::Ok;
}
const Account* account_of(const void* definition) {
    for (const Account& a : g_accounts)
        if (definition == &a) return &a;
    return nullptr;
}
Transaction* live(uint64_t at) {
    for (Transaction& t : g_transactions)
        if (at == reinterpret_cast<uint64_t>(&t) && t.live) return &t;
    return nullptr;
}

void hud(int64_t, int64_t, int64_t, int64_t) {}
int64_t bank() { return balance(Account::BuckMe); }
int64_t stash() { return 0; }
int64_t cash() { return balance(Account::Cash); }
int64_t total() { return bank() + cash(); }

uint32_t is_ready(uint32_t, uint64_t) { return ready(); }
uint64_t entity_from_handle(uint32_t handle) { return handle == g_inventory.id && ready() ? reinterpret_cast<uint64_t>(&g_inventory) : 0; }
uint64_t ped_entity(const uint64_t* ped) {
    const uint64_t object = ped ? pc_world_ped(ped) : 0;
    pc_money_player();
    return object;
}
int64_t inventory_cash(uint64_t inventory) { return inventory == reinterpret_cast<uint64_t>(&g_inventory) ? cash() : 0; }

const void* currency_def(uint32_t hash) { return hash == kHashWallet ? &g_accounts[0] : hash == kHashBuckMe ? &g_accounts[1] : nullptr; }
void for_each(uint64_t, const void*, void*) {}
uint64_t item_lookup(uint64_t, uint16_t, uint32_t, uint32_t) { return 0; }

bool fill(SlotList* out, Account a, int64_t amount) {
    const uint32_t which = static_cast<uint32_t>(a);
    out->data[0] = {{kPlaceTag, kPlaceTag}, {kStackTag + which, kPlaceTag}, amount, 0, kSlotTag + which, 0};
    out->count = 1;
    return true;
}
const Account* wanted(uint32_t item, int64_t amount, const SlotList* out, const void* definition) {
    return item == kHashMoney && amount > 0 && out && out->data && out->room ? account_of(definition) : nullptr;
}
bool any_item(uint32_t item, const SlotList* out, const void* definition) {
    return kItemsKnown && item != kHashMoney && !definition && out && out->data && out->room;
}
uint8_t copy(const ItemPlaces& from, SlotList* out) {
    out->count = from.count < out->room ? from.count : out->room;
    memcpy(out->data, from.at, out->count * sizeof(Slot));
    return 1;
}
uint8_t find_slots(uint64_t, uint32_t item, int64_t amount, SlotList* out, const void* definition, const void*) {
    ItemPlaces places;
    if (any_item(item, out, definition)) return item_places(item, amount, &places) == ItemResult::Ok && copy(places, out);
    const Account* const a = wanted(item, amount, out, definition);
    int64_t fits = 0;
    return a && money_room(*a, amount, &fits) == MoneyResult::Ok && fill(out, *a, fits);
}
uint8_t find_removals(uint64_t, uint32_t item, int64_t amount, SlotList* out, const void* definition, const void*) {
    ItemPlaces places;
    if (any_item(item, out, definition)) return item_stacks(item, amount, &places) == ItemResult::Ok && copy(places, out);
    const Account* const a = wanted(item, amount, out, definition);
    if (!a || *a == Account::Cash) return 0;
    const int64_t have = balance(*a);
    return have > 0 && fill(out, *a, have < amount ? have : amount);
}

void remove_transaction(uint64_t tx, uint32_t) {
    if (Transaction* const t = live(tx)) t->live = false;
}
void nothing() {}
uint64_t new_transaction(uint64_t, uint32_t reason, uint8_t, uint32_t) {
    static const uint64_t table[] = {reinterpret_cast<uint64_t>(&Ms<&nothing>::call), reinterpret_cast<uint64_t>(&Ms<&nothing>::call),
                                     reinterpret_cast<uint64_t>(&Ms<&nothing>::call), reinterpret_cast<uint64_t>(&Ms<&remove_transaction>::call)};
    Transaction& t = g_transactions[g_next++ % kTransactions];
    memset(static_cast<void*>(&t), 0, sizeof t);
    static const uint64_t blank[0x200 / 8] = {};
    static const uint64_t one = reinterpret_cast<uint64_t>(blank), steps[] = {one, one, one, one, one, one, one, one};
    t.table = table;
    t.steps = steps;
    t.live = true;
    t.reason = reason;
    return reinterpret_cast<uint64_t>(&t);
}
bool note(uint64_t tx, Account a, bool in, int64_t amount) {
    Transaction* const t = live(tx);
    if (!t || amount <= 0) return false;
    if (t->changes && (t->item || t->account != a || t->in != in)) t->mixed = true;
    t->account = a, t->in = in, t->amount += amount, t->changes++;
    return true;
}
bool note_item(uint64_t tx, uint32_t item, bool in, const ItemPlace& where) {
    constexpr uint32_t most = sizeof(ItemPlaces::at) / sizeof(ItemPlace);
    Transaction* const t = live(tx);
    if (!kItemsKnown || !t || where.amount <= 0) return false;
    if (t->places.count == most || (t->changes && (t->item != item || t->in != in))) t->mixed = true;
    else t->places.at[t->places.count++] = where;
    t->item = item, t->in = in, t->changes++;
    return true;
}
void make_change(void* change, uint32_t item, int64_t amount, const Id* place, uint32_t slot, uint8_t, uint32_t, const void*, uint64_t, uint8_t) {
    if (!change) return;
    if (item != kHashMoney) {
        if (item && place) *static_cast<Change*>(change) = {kChangeTag, Account::Cash, amount, item, *place, slot};
        return;
    }
    for (const Account& a : g_accounts)
        if (slot == kSlotTag + static_cast<uint32_t>(a)) *static_cast<Change*>(change) = {kChangeTag, a, amount, 0, {}, 0};
}
uint8_t add_change(uint64_t tx, const void* change, uint8_t) {
    const Change* const c = static_cast<const Change*>(change);
    if (!c || c->tag != kChangeTag) return 0;
    return c->item ? note_item(tx, c->item, true, {c->place, {}, c->amount, 0, c->slot, 0}) : note(tx, c->account, true, c->amount);
}
void free_change(void*) {}
uint8_t remove_item(uint64_t tx, const Removal* r, uint8_t) {
    if (!r || !r->what) return 0;
    if (r->what != kHashMoney) return note_item(tx, r->what, false, {{}, r->item, r->amount, 0, 0, 0});
    for (const Account& a : g_accounts)
        if (a != Account::Cash && r->item.a == kStackTag + static_cast<uint32_t>(a)) return note(tx, a, false, r->amount);
    return 0;
}
bool carry_out(const Transaction& t) {
    int64_t given = 0;
    if (t.mixed || !t.changes) return false;
    if (t.item) return (t.in ? item_add(t.item, t.reason, t.places) : item_remove(t.item, t.reason, t.places)) == ItemResult::Ok;
    return (t.in ? money_give(t.account, t.amount, &given) : money_take(t.account, t.amount)) == MoneyResult::Ok;
}
void commit(uint64_t, uint32_t* transaction, uint64_t* tx) {
    Transaction* const t = tx ? live(*tx) : nullptr;
    if (!t) return;
    t->live = false;
    *tx = 0;
    if (carry_out(*t) && transaction) *transaction = ++g_done & 0x7fffffffu;
}
bool hand_over(uint32_t item, int64_t amount, uint32_t reason) {
    int64_t given = 0;
    ItemPlaces places;
    if (item == kHashMoney) return amount > 0 && money_give(Account::Cash, amount, &given) == MoneyResult::Ok;
    return kItemsKnown && item_places(item, amount, &places) == ItemResult::Ok && item_add(item, reason, places) == ItemResult::Ok;
}
void pay(uint64_t, uint32_t* transaction, uint32_t item, int64_t amount, uint32_t reason, const uint8_t*) {
    if (hand_over(item, amount, reason) && transaction) *transaction = ++g_done & 0x7fffffffu;
}
void free_memory(void*) {}

}

uint64_t pc_money_player() {
    uint32_t number;
    const uint64_t player = pc_world_player(&number);
    g_inventory.id = number;
    g_inventory.storage = g_inventory.query = reinterpret_cast<uint64_t>(g_query);
    return player;
}

uint64_t pc_money_call(PcCall which) {
    static const uint64_t calls[] = {
        0, reinterpret_cast<uint64_t>(&Ms<&hud>::call), reinterpret_cast<uint64_t>(&Ms<&bank>::call), reinterpret_cast<uint64_t>(&Ms<&stash>::call),
        reinterpret_cast<uint64_t>(&Ms<&cash>::call), reinterpret_cast<uint64_t>(&Ms<&total>::call), reinterpret_cast<uint64_t>(&Ms<&is_ready>::call),
        reinterpret_cast<uint64_t>(&Ms<&currency_def>::call), reinterpret_cast<uint64_t>(&Ms<&for_each>::call), reinterpret_cast<uint64_t>(&Ms<&item_lookup>::call),
        reinterpret_cast<uint64_t>(&Ms<&entity_from_handle>::call), reinterpret_cast<uint64_t>(&Ms<&ped_entity>::call), reinterpret_cast<uint64_t>(&Ms<&inventory_cash>::call),
        reinterpret_cast<uint64_t>(&Ms<&pay>::call), reinterpret_cast<uint64_t>(&Ms<&new_transaction>::call), reinterpret_cast<uint64_t>(&Ms<&find_slots>::call),
        reinterpret_cast<uint64_t>(&Ms<&make_change>::call), reinterpret_cast<uint64_t>(&Ms<&add_change>::call), reinterpret_cast<uint64_t>(&Ms<&free_change>::call),
        reinterpret_cast<uint64_t>(&Ms<&commit>::call), reinterpret_cast<uint64_t>(&Ms<&free_memory>::call), reinterpret_cast<uint64_t>(&Ms<&find_removals>::call),
        reinterpret_cast<uint64_t>(&Ms<&remove_item>::call)};
    static_assert(sizeof calls / sizeof calls[0] == static_cast<size_t>(PcCall::Count), "una por funcion, en el orden de PcCall");
    return calls[static_cast<int>(which)];
}

}
}
