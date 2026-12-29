#pragma once
#include <stdint.h>

namespace vp {

struct LooseGame {
    uint64_t raw;
    uint64_t get_entry;
    uint64_t modules;
    uint64_t manager;
    uint64_t handles;
    uint64_t resources;
    uint64_t order;
    uint64_t can_drop;
    uint64_t drop;
    uint64_t uses;
    uint64_t store_add;
    uint64_t clip_add;
    uint64_t enlist;
};
void loose_install(const LooseGame& game);

enum class Loose {
    Done,
    Busy,
    Off,
    NoFile,
    BadFile,
    BadKind,
    NoSlot,
    Full,
    Graphics,
};
struct LooseFacts { uint32_t handle, index, before, version, wanted; uint64_t pages, size; int32_t uses; bool dropped, added; };
struct LooseFile { const char* path; uint32_t flags; uint64_t pages, size, time; };
Loose loose_put(const LooseFile& file, LooseFacts* facts, bool may_drop = true);
bool loose_holds(const LooseFacts& facts);
const char* loose_text(Loose r);

}
