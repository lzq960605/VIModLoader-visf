#include "extra.h"

#include <string.h>

#include "outside.h"
#include "watch.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kSize = 0x50, kRectAt = 0xc, kRectSize = 16;
constexpr int kNone = -1;

struct Sprite { uint8_t b[kSize]; };
struct Block {
    Sprite at[kExtraMax];
    int count;
    int mark;
    bool marked;
};
struct Blocks { Block at[2]; };
Outside<Blocks> g_blocks;
ExtraGame g_game;

using DrawOne = void (*)(const void* sprite, int32_t target, int32_t order);

uint32_t active() { return __atomic_load_n(reinterpret_cast<const uint32_t*>(g_game.active), __ATOMIC_ACQUIRE) & 1; }
uint8_t* sprite_at(uint32_t block, uint32_t i) {
    return reinterpret_cast<uint8_t*>(g_game.blocks + uint64_t{block} * g_game.stride + uint64_t{i} * kSize);
}
uint32_t* count_of(uint32_t block) {
    return reinterpret_cast<uint32_t*>(g_game.blocks + uint64_t{block} * g_game.stride + g_game.count_off);
}

void on_draw_one(const void* sprite, int32_t target, int32_t order) {
    static DrawOne original;
    if (!original) original = reinterpret_cast<DrawOne>(watch_original(g_game.draw_one));
    original(sprite, target, order);
    const uint64_t at = reinterpret_cast<uint64_t>(sprite) - g_game.blocks;
    if (at >= 2 * uint64_t{g_game.stride}) return;
    const Block& b = g_blocks->at[at / g_game.stride];
    if (b.mark == kNone || at % g_game.stride != static_cast<uint32_t>(b.mark) * kSize) return;
    for (int i = 0; i < b.count; i++) original(&b.at[i], target, order);
}

}

void extra_install(const ExtraGame& game) {
    g_game = game;
    for (Block& b : g_blocks->at) b.count = 0, b.mark = kNone;
}

bool extra_ready() {
    return g_game.draw_one && watch_function(g_game.draw_one, reinterpret_cast<uint64_t>(&on_draw_one)) == kWatchOn;
}

void extra_frame() {
    if (!g_game.draw_one) return;
    const uint32_t which = active();
    if (*count_of(which) != 0) return;
    g_blocks->at[which].count = 0;
    g_blocks->at[which].mark = kNone;
}

void extra_begin() {
    Block& b = g_blocks->at[active()];
    b.count = 0;
    b.marked = false;
}

void extra_take() {
    const uint32_t which = active();
    Block& b = g_blocks->at[which];
    uint32_t* const count = count_of(which);
    if (*count == 0) return;
    const uint32_t last = *count - 1;
    if (!b.marked) {
        b.marked = true;
        if (b.mark == kNone) { b.mark = static_cast<int>(last); return; }
        memcpy(sprite_at(which, static_cast<uint32_t>(b.mark)), sprite_at(which, last), kSize);
    } else {
        if (b.count >= kExtraMax) return;
        memcpy(&b.at[b.count++], sprite_at(which, last), kSize);
    }
    *count = last;
}

void extra_end() {
    const uint32_t which = active();
    const Block& b = g_blocks->at[which];
    if (!b.marked && b.mark != kNone) memset(sprite_at(which, static_cast<uint32_t>(b.mark)) + kRectAt, 0, kRectSize);
}

int extra_count() { return g_game.draw_one ? g_blocks->at[active()].count : 0; }

void extra_reset() {
    g_game = ExtraGame{};
    memset(static_cast<void*>(&*g_blocks), 0, sizeof *g_blocks);
}

}
}
