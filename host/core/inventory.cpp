#include "inventory.h"

namespace vp {
namespace inventory {
namespace {

constexpr uint64_t kPlayerHandle = 0x9c, kOwnerInventory = 0x18, kInventoryStore = 0x10, kStoreReady = 0x70, kChangeCount = 0x16c;

struct Removal { uint64_t type, zero; uint32_t reason, flag; ItemId item; int64_t amount; uint32_t what, pad; uint64_t spare; };
static_assert(offsetof(Removal, reason) == 0x10 && offsetof(Removal, item) == 0x18 && offsetof(Removal, amount) == 0x28 &&
              offsetof(Removal, what) == 0x30, "retirada");

MoneyGame g_game;
void (*g_log)(const char*);
}

void install(const MoneyGame& game, void (*log)(const char*)) { g_game = game, g_log = log; }
const MoneyGame& game() { return g_game; }
void (*log())(const char*) { return g_log; }

uint64_t mine() {
    const uint64_t player = at<uint64_t>(g_game.player);
    const uint32_t handle = player ? at<uint32_t>(player + kPlayerHandle) : 0;
    const uint64_t owner = handle ? fn<uint64_t(uint32_t)>(g_game.owner_of)(handle) : 0;
    const uint64_t inv = owner ? at<uint64_t>(owner + kOwnerInventory) : 0;
    const uint64_t store = inv ? at<uint64_t>(inv + kInventoryStore) : 0;
    return store && at<uint64_t>(store + kStoreReady) ? inv : 0;
}

Search::Search(uint64_t find, uint64_t inv, uint32_t item, int64_t amount, const void* def) {
    list.data = list.inside;
    ok = (fn<uint32_t(uint64_t, uint32_t, int64_t, SlotList*, const void*, void*)>(find)(inv, item, amount, &list, def, nullptr) & 0xff) &&
         list.data && list.count && list.count <= kSlotsMax;
}
Search::~Search() {
    if (list.data && list.data != list.inside) fn<void(void*)>(g_game.release)(list.data);
}

uint64_t open(uint64_t inv, uint32_t reason) { return fn<uint64_t(uint64_t, uint32_t, uint32_t, uint32_t)>(g_game.open)(inv, 0, reason, 0); }

void add(uint64_t tx, uint32_t item, int64_t amount, const Slot& where, uint32_t reason) {
    alignas(16) uint8_t change[0x200] = {};
    fn<void(void*, uint32_t, int64_t, const Slot*, uint32_t, uint32_t, uint32_t, ItemId, uint64_t, uint32_t)>(g_game.make_change)(
        change, item, amount, &where, where.slot, 0, reason, at<ItemId>(g_game.new_id), 0, 1);
    fn<void(uint64_t, void*, uint32_t)>(g_game.add_change)(tx, change, 0);
    fn<void(void*)>(g_game.free_change)(change);
}

bool remove(uint64_t tx, uint32_t item, const ItemId& which, int64_t amount, uint32_t reason) {
    const Removal r{g_game.removal_type, 0, reason, 0, which, amount, item, 0, 0};
    return fn<uint32_t(uint64_t, const Removal*, uint32_t)>(g_game.remove)(tx, &r, 0) & 0xff;
}

bool finish(uint64_t inv, uint64_t tx, bool complete) {
    const bool any = at<uint32_t>(tx + kChangeCount) != 0;
    if (complete && any && (fn<uint32_t(uint64_t, uint64_t)>(g_game.commit)(inv, tx) & 0xff)) return true;
    if (any) fn<void(uint64_t)>(g_game.abort)(tx);
    fn<void(uint64_t)>(g_game.destroy)(tx);
    return false;
}

}
}
