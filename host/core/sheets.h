#pragma once
#include <stdint.h>

namespace vp {

void sheets_install(uint64_t table);

struct SheetEntry {
    uint64_t model;
    uint32_t sheet;
};
constexpr uint32_t kSheetNumber = (1u << 22) - 1;

bool sheet_known(uint64_t model);
uint32_t sheet_total();
int sheet_samples(SheetEntry* out, int most);
uint32_t sheet_room(uint64_t model);
bool sheet_put(const SheetEntry& e, void* memory);

void sheet_wanted(uint64_t model);
int sheet_take(uint64_t* out, int most);

struct SheetScan {
    uint64_t model;
    uint64_t last{};
    uint32_t times{};
    bool described{};
};
void sheet_scan(SheetScan* s, const uint64_t* words, uint32_t count, uint64_t at);

}
