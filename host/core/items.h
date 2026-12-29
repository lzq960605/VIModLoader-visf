#pragma once
#include <stdint.h>

namespace vp {

struct ItemId { uint64_t a, b; };
struct ItemPlace {
    ItemId place;
    ItemId item;
    int64_t amount;
    uint64_t other;
    uint32_t slot, pad;
};
struct ItemPlaces { ItemPlace at[4]; uint32_t count; };

enum class ItemResult { Ok, Off, NotReady, NoPlace, Moved, Refused };

ItemResult item_places(uint32_t item, int64_t amount, ItemPlaces* out);
ItemResult item_stacks(uint32_t item, int64_t amount, ItemPlaces* out);
ItemResult item_add(uint32_t item, uint32_t reason, const ItemPlaces& where);
ItemResult item_remove(uint32_t item, uint32_t reason, const ItemPlaces& from);

}
