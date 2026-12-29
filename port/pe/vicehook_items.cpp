#include "../../host/core/items.h"
#include "../../host/core/money.h"
#include "../../host/core/spawn.h"
#include "../../host/core/tuning.h"
#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

constexpr uint64_t kInventoryOf = 0x5C09919CEC2DCB5Dull, kCountOf = 0x0368842118780FA2ull, kHasWeapon = 0x770BD74372134FD0ull, kStatInt = 0x37FD10C1898043D5ull;

int item_count(WorldRef ped, uint32_t item) {
    if (!item || !(ped.a || ped.b) || !tick_thread()) return -1;
    const uint32_t inventory = static_cast<uint32_t>(ask(kInventoryOf, ped.a, ped.b)[0]);
    return static_cast<int32_t>(ask(kCountOf, inventory, item, 1)[0]);
}
bool has_weapon(const WorldRef& ped, uint32_t weapon) { return ask(kHasWeapon, ped.a, ped.b, weapon, 0, 0)[0] & 0xff; }

enum { kExactly = 1, kWithAmmo = 2 };
int give(WorldRef ped, uint32_t item, uint32_t mode, uint32_t amount) {
    if (!item || !tick_thread() || !entity_there(ped)) return 0;
    const bool had = has_weapon(ped, item);
    const int before = item_count(ped, item);
    const EntityRef who = {ped.a, ped.b};
    const bool done = spawn_give(who, item, mode, amount);
    const bool has = has_weapon(ped, item), more = item_count(ped, item) > before;
    return mode == kWithAmmo ? has || more : done && ((has && !had) || more);
}
int give_weapon(WorldRef ped, uint32_t weapon) { return give(ped, weapon, kWithAmmo, ~0u); }
int give_item(WorldRef ped, uint32_t item, int count) { return count < 1 || count > 65535 ? 0 : give(ped, item, kExactly, static_cast<uint32_t>(count)); }

constexpr int kMostWheel = 32;
constexpr uint32_t kGoneMs = 3000, kAgainMs = 5000;
struct Wheel { uint32_t item; bool ours; uint32_t gone, tried; };
Wheel g_wheel[kMostWheel];
int g_wheel_count;
int wheel_of(uint32_t item) {
    for (int i = 0; i < g_wheel_count; i++)
        if (g_wheel[i].item == item) return i;
    return -1;
}
int wheel_add(uint32_t item) {
    if (!item || !tick_thread() || (wheel_of(item) < 0 && g_wheel_count == kMostWheel)) return 0;
    const WorldRef me = player();
    const bool had = has_weapon(me, item);
    if (!had && !give_weapon(me, item)) return 0;
    if (!has_weapon(me, item)) return 0;
    const int i = wheel_of(item);
    if (i < 0) g_wheel[g_wheel_count++] = {item, !had, 0, 0};
    return 1;
}
int wheel_remove(uint32_t item) {
    const int i = tick_thread() ? wheel_of(item) : -1;
    if (i < 0) return 0;
    const bool ours = g_wheel[i].ours;
    g_wheel[i] = g_wheel[--g_wheel_count];
    if (!ours || !has_weapon(player(), item)) return 1;
    constexpr uint32_t kUsed = 0x518E5C1C;
    ItemPlaces from;
    return item_stacks(item, 1, &from) == ItemResult::Ok && item_remove(item, kUsed, from) == ItemResult::Ok;
}
int wheel_has(uint32_t item) { return item && tick_thread() && has_weapon(player(), item); }
void wheel_keep(uint64_t at) {
    Wheel& w = g_wheel[at];
    const uint32_t now = host_ms();
    if (has_weapon(player(), w.item)) return void(w.gone = 0);
    if (!w.gone) w.gone = now ? now : 1;
    if (now - w.gone < kGoneMs || now - w.tried < kAgainMs) return;
    w.tried = now;
    give_weapon(player(), w.item);
}
void wheel_script() {
    constexpr uint32_t kEveryMs = 500;
    for (;; host_wait(kEveryMs))
        for (int i = 0; i < g_wheel_count; i++) wheel_keep(static_cast<uint64_t>(i));
}
void every_frame() {
    static bool started;
    if (g_wheel_count && !started) started = host_start_script(&wheel_script);
}

enum { kWallet, kStash, kChecking, kSavings };
int64_t money_get(int which) {
    int64_t amount = 0;
    if (!tick_thread()) return -1;
    if (which == kWallet) return money_balance(Account::Cash, &amount) == MoneyResult::Ok ? amount : -1;
    if (which == kChecking && money_balance(Account::BuckMe, &amount) == MoneyResult::Ok) return amount;
    static constexpr uint32_t kStats[][2] = {{0, 0}, {0xB2B08393, 0x25350E5C}, {0xF910BC27, 0xB3634B85}, {0x76EC53B8, 0xB3634B85}};
    if (which < kStash || which > kSavings) return -1;
    alignas(16) uint64_t id[4] = {kStats[which][0], kStats[which][1]};
    alignas(16) int64_t got[2] = {};
    return ask(kStatInt, id, got)[0] & 0xff ? static_cast<int32_t>(got[0]) : -1;
}
int money_add(int which, int64_t amount) {
    constexpr int64_t kMost = 999999999, kMostDeposit = 16777216;
    if (!tick_thread() || amount == 0 || amount < -kMost || amount > kMost) return 0;
    if (which != kWallet && which != kChecking) return 0;
    if (which == kChecking && (amount < 0 || amount > kMostDeposit)) return 0;
    const Account to = which == kWallet ? Account::Cash : Account::BuckMe;
    if (amount < 0) return money_take(to, -amount) == MoneyResult::Ok;
    int64_t fits = 0, given = 0;
    if (money_room(to, amount, &fits) != MoneyResult::Ok || fits < amount) return 0;
    return money_give(to, amount, &given) == MoneyResult::Ok && given == amount;
}

int story_cash() {
    constexpr int64_t kCheat = 250000;
    int64_t given = 0;
    return tick_thread() && money_give(Account::Cash, kCheat, &given) == MoneyResult::Ok;
}

constexpr int kStats = 4, kMostChanged = 256;
struct Changed { uint32_t weapon; int stat; float was; };
Changed g_changed[kMostChanged];
int g_changed_count;
int stat_of(const char* name) {
    static const char* const kNames[kStats] = {"accuracy_spread", "recoil_accuracy_max", "recoil_error_time", "recoil_recovery_rate"};
    for (int i = 0; name && i < kStats; i++)
        if (!strcmp(name, kNames[i])) return i;
    return -1;
}
float* stat_at(uint32_t weapon, int stat) {
    const TuningGame& g = tuning_game();
    const uint32_t at[kStats] = {g.spread, g.bloom, g.bloom + 4u, g.recovery};
    const bool known = stat >= 0 && (stat != 2 || g.recovery == g.bloom + 8);
    const uint64_t sheet = known && tick_thread() ? tuning_weapon(weapon) : 0;
    return sheet ? reinterpret_cast<float*>(sheet + at[stat]) : nullptr;
}
int stat_get(uint32_t weapon, const char* stat, float* value) {
    const float* const at = value ? stat_at(weapon, stat_of(stat)) : nullptr;
    return at && number(*at) ? *value = *at, 1 : 0;
}
int stat_set(uint32_t weapon, const char* name, float value) {
    const int stat = stat_of(name);
    float* const at = value >= 0.f && value <= 100.f ? stat_at(weapon, stat) : nullptr;
    if (!at || !host_writable(reinterpret_cast<uint64_t>(at), sizeof *at)) return 0;
    bool known = false;
    for (int i = 0; i < g_changed_count; i++) known = known || (g_changed[i].weapon == weapon && g_changed[i].stat == stat);
    if (!known && g_changed_count == kMostChanged) return 0;
    if (!known) g_changed[g_changed_count++] = {weapon, stat, *at};
    *at = value;
    return 1;
}
int stat_clear(uint32_t weapon, const char* name) {
    const int only = stat_of(name);
    if ((name && only < 0) || !tick_thread()) return 0;
    int back = 0;
    for (int i = g_changed_count; i-- > 0;) {
        const Changed c = g_changed[i];
        if ((weapon && c.weapon != weapon) || (only >= 0 && c.stat != only)) continue;
        if (float* const at = stat_at(c.weapon, c.stat)) *at = c.was;
        g_changed[i] = g_changed[--g_changed_count], back++;
    }
    return back > 0;
}

int wardrobe(WorldRef, uint32_t*, int) { return -1; }
uint32_t award_grant(uint32_t) { return 0; }
int no_one(uint32_t) { return 0; }
int no_two(uint32_t, uint32_t) { return 0; }
int no_three(uint32_t, uint32_t, uint32_t) { return 0; }
int shop_items(uint32_t, uint32_t*, int) { return -1; }
int ammo(WorldRef, void*, int) { return -1; }
int ammo_set(WorldRef, uint32_t, int, int) { return 0; }

const Row kRows[] = {
    VP_ROW_AS("giveWeapon", give_weapon), VP_ROW_AS("giveItem", give_item), VP_ROW_AS("itemCount", item_count), VP_ROW_AS("moneyGet", money_get),
    VP_ROW_AS("moneyAdd", money_add), VP_ROW_AS("addStoryCash", story_cash), VP_ROW_AS("wheelItemAdd", wheel_add), VP_ROW_AS("wheelItemRemove", wheel_remove), VP_ROW_AS("wheelItemHas", wheel_has),
    VP_ROW_AS("weaponStatGet", stat_get), VP_ROW_AS("weaponStatSet", stat_set), VP_ROW_AS("weaponStatClear", stat_clear),
    VP_ROW_AS("wardrobeItems", wardrobe), VP_ROW_AS("itemAwardGrant", award_grant), VP_ROW_AS("shopItemAdd", no_three), VP_ROW_AS("shopItemRemove", no_three),
    VP_ROW_AS("shopItems", shop_items), VP_ROW_AS("itemInfoAdd", no_two), VP_ROW_AS("itemInfoRemove", no_one), VP_ROW_AS("itemInfoHas", no_one),
    VP_ROW_AS("awardAdd", no_three), VP_ROW_AS("awardRemove", no_one), VP_ROW_AS("awardHas", no_one), VP_ROW_AS("itemPriceAdd", no_two),
    VP_ROW_AS("itemPriceRemove", no_one), VP_ROW_AS("itemPriceHas", no_one), VP_ROW_AS("pedAmmo", ammo), VP_ROW_AS("pedAmmoSet", ammo_set),
};
bool can(const char* name) {
    for (const char* yes : {"giveWeapon", "giveItem", "itemCount", "moneyGet", "moneyAdd", "addStoryCash", "wheelItemAdd", "wheelItemRemove", "wheelItemHas", "weaponStatGet", "weaponStatSet", "weaponStatClear"})
        if (!strcmp(name, yes)) return true;
    return false;
}
}

const Family kItemsFamily = {table_of(kRows), &can, &every_frame};

}
}
