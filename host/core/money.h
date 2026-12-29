#pragma once
#include <stdint.h>

namespace vp {

struct MoneyGame {
    uint64_t player;
    uint64_t owner_of;
    uint64_t count;
    uint64_t accounts;
    uint64_t find_removals, find_slots;
    uint64_t open, commit, abort, destroy;
    uint64_t remove, removal_type;
    uint64_t make_change, add_change, free_change, new_id;
    uint64_t release;
};
void money_install(const MoneyGame& game, void (*log)(const char*));

enum class Account { Cash, BuckMe };
enum class MoneyResult { Ok, Off, NotReady, NotEnough, Full, Refused };

MoneyResult money_balance(Account from, int64_t* amount);
MoneyResult money_take(Account from, int64_t amount);
MoneyResult money_room(Account to, int64_t amount, int64_t* fits);
MoneyResult money_give(Account to, int64_t amount, int64_t* given);

}
