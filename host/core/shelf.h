#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr int kShelves = 3;
struct ShelfGame {
    uint64_t pointers[kShelves];
    uint64_t base;
};
void shelf_install(const ShelfGame& game);
void shelf_memory(void* (*take)(size_t), void (*drop)(void*));
bool shelf_frame();

struct ShelfPlaces { uint64_t places, base; uint32_t count; };
bool shelf_places(uint64_t pointer_at, ShelfPlaces* out);
uint64_t shelf_find(uint64_t pointer_at, uint32_t number);
bool shelf_ready(uint64_t pointer_at);

bool shelf_lend();
void shelf_take_back();

struct ShelfStats { uint32_t sorted, lent, one_by_one; };
ShelfStats shelf_stats();
int shelf_state(uint64_t pointer_at);

}
