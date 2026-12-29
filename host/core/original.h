#pragma once
#include <stdint.h>

namespace vp {

struct OriginalGame {
    uint64_t packs;
    uint64_t modules;
    uint64_t handles;
    uint32_t (*before)(uint32_t index);
};
void original_install(const OriginalGame& game);

struct Original {
    uint32_t handle;
    uint32_t stored;
    uint64_t pages;
    uint64_t pack, file, start;
    uint64_t table{};
    uint32_t number{};
};
bool original_find(uint32_t kind, uint32_t hash32, uint64_t hash64, Original* out);
uint32_t original_count(uint32_t kind);
bool original_at(uint32_t kind, uint32_t n, Original* out);
struct OriginalName { uint32_t hash32; uint64_t hash64; };
OriginalName original_name(const Original& from);
int64_t original_read(const Original& from, uint64_t at, void* out, uint32_t size);

}
