#include "money.h"

#include <stddef.h>
#include <stdio.h>

#include "game_hash.h"
#include "inventory.h"

namespace vp {
using namespace inventory;
namespace {

constexpr uint64_t kAccountList = 0xb0, kAccountCount = 0xb8;

struct AccountRow { uint32_t hash, pad; uint8_t definition[24]; };
static_assert(sizeof(AccountRow) == 32 && offsetof(AccountRow, definition) == 8, "cuenta");
uint32_t account_hash(Account a) { return a == Account::BuckMe ? kHashBuckMe : kHashWallet; }

const void* definition(Account a) {
    const uint64_t tables = at<uint64_t>(game().accounts);
    if (!tables) return nullptr;
    const auto* row = reinterpret_cast<const AccountRow*>(at<uint64_t>(tables + kAccountList));
    for (uint32_t i = 0, n = at<uint16_t>(tables + kAccountCount); row && i < n; i++)
        if (row[i].hash == account_hash(a)) return row[i].definition;
    return nullptr;
}

MoneyResult say(const char* what, Account a, int64_t amount, MoneyResult r) {
    static const char* const kNames[] = {"hecho", "apagado", "el inventario no esta listo", "no hay bastante", "no cabe", "el juego no lo acepta"};
    if (!log()) return r;
    char line[160];
    snprintf(line, sizeof line, "dinero: %s %lld de %s: %s", what, static_cast<long long>(amount), a == Account::BuckMe ? "BuckMe" : "efectivo",
             kNames[static_cast<int>(r)]);
    log()(line);
    return r;
}

MoneyResult take(Account from, int64_t amount) {
    if (!game().player || amount < 1) return MoneyResult::Off;
    const uint64_t inv = mine();
    const void* def = inv ? definition(from) : nullptr;
    if (!def) return MoneyResult::NotReady;
    const Search found(game().find_removals, inv, kHashMoney, amount, def);
    int64_t there = 0;
    for (uint32_t i = 0; found.ok && i < found.list.count; i++) there += found.list.data[i].amount;
    if (there < amount) return MoneyResult::NotEnough;
    const uint64_t tx = open(inv, kHashSpend);
    if (!tx) return MoneyResult::Refused;
    int64_t left = amount;
    for (uint32_t i = 0; i < found.list.count && left > 0; i++) {
        const Slot& s = found.list.data[i];
        const int64_t part = s.amount < left ? s.amount : left;
        if (!s.slot || !s.place.a || !s.place.b || !s.item.a || !s.item.b || part <= 0) continue;
        if (remove(tx, kHashMoney, s.item, part, kHashSpend)) left -= part;
    }
    return finish(inv, tx, left == 0) ? MoneyResult::Ok : MoneyResult::Refused;
}

bool takes(const Slot& s) { return s.slot && s.place.a && s.place.b && s.amount > 0; }

MoneyResult give(Account to, int64_t amount, int64_t* given) {
    *given = 0;
    if (!game().player || amount < 1) return MoneyResult::Off;
    const uint64_t inv = mine();
    const void* def = inv ? definition(to) : nullptr;
    if (!def) return MoneyResult::NotReady;
    const Search found(game().find_slots, inv, kHashMoney, amount, def);
    const uint64_t tx = found.ok ? open(inv, kHashEarn) : 0;
    if (!tx) return MoneyResult::Refused;
    int64_t put = 0;
    for (uint32_t i = 0; i < found.list.count; i++) {
        const Slot& s = found.list.data[i];
        if (!takes(s)) continue;
        add(tx, kHashMoney, s.amount, s, kHashEarn);
        put += s.amount;
    }
    if (!finish(inv, tx, true)) return put ? MoneyResult::Refused : MoneyResult::Full;
    *given = put;
    return MoneyResult::Ok;
}
}

void money_install(const MoneyGame& game, void (*log)(const char*)) { install(game, log); }

MoneyResult money_balance(Account from, int64_t* amount) {
    *amount = 0;
    if (!game().player) return MoneyResult::Off;
    const uint64_t inv = mine();
    if (!inv) return MoneyResult::NotReady;
    *amount = fn<int64_t(uint64_t, uint32_t, uint32_t)>(game().count)(inv, kHashMoney, account_hash(from));
    return MoneyResult::Ok;
}

MoneyResult money_room(Account to, int64_t amount, int64_t* fits) {
    *fits = 0;
    if (!game().player || amount < 1) return MoneyResult::Off;
    const uint64_t inv = mine();
    const void* def = inv ? definition(to) : nullptr;
    if (!def) return MoneyResult::NotReady;
    const Search found(game().find_slots, inv, kHashMoney, amount, def);
    if (!found.ok) return MoneyResult::Refused;
    for (uint32_t i = 0; i < found.list.count; i++)
        if (takes(found.list.data[i])) *fits += found.list.data[i].amount;
    return MoneyResult::Ok;
}

MoneyResult money_take(Account from, int64_t amount) { return say("cobrar", from, amount, take(from, amount)); }
MoneyResult money_give(Account to, int64_t amount, int64_t* given) { return say("ingresar", to, amount, give(to, amount, given)); }

}
