#pragma once
#include <stdint.h>

namespace vp {

constexpr uint64_t kPcImageSize = 0x20000000ull;
constexpr uint32_t kPcRealSize = 0x0B06D000u;
constexpr uint32_t kPcHeaderSize = 0x1000;

uint64_t pc_translate(uint64_t address, uint64_t n);
bool pc_page_exists(uint64_t address);
bool pc_page_runs(uint64_t address);
uint64_t pc_next_page(uint64_t address);

constexpr uint32_t kPcBuild = 1794606036;
void pc_show_header();

void pc_place(uint64_t base);
void pc_known(uint32_t rva, uint32_t size);
void pc_code_page(uint32_t rva);

uint64_t pc_base();
uint64_t pc_size();
inline bool pc_holds(uint64_t address) { return address - pc_base() < pc_size(); }

}
