#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ui_natives.h"

namespace vp {
namespace ui {

struct TexDicts { uint64_t count, buckets, entries, stride, pool; };
uint64_t texdict_find(const TexDicts& game, uint64_t dict, uint32_t* place);

constexpr int kOwnSmall = 7, kOwnLarge = 5, kOwnPlain = kOwnSmall + kOwnLarge, kOwnTextures = kOwnPlain + 1;
struct OwnGame {
    TexDicts dicts;
    SpriteTex like;
    void* (*take)(size_t);
    bool (*writable)(uint64_t at, uint64_t size);
    void (*say)(const char*);
};
void own_tex_install(const OwnGame& game);
bool own_tex_ready();
SpriteTex own_tex(int n);
uint64_t own_tex_lookup(uint64_t dict, uint32_t name);

}
}
