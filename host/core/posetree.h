#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

struct TreeGame {
    uint64_t entity_part, blend_method, bone_of;
    uint32_t track_move, track_turn, track_size;
    void* (*memory)(size_t);
    uint64_t cloth_method, node_bases;
};
struct Place { uint16_t move, turn, size, link[2]; };
static_assert(sizeof(Place) == 10, "como los lee el juego");
constexpr uint16_t kPlaceShared = 0x8000, kPlaceWhere = 0x7FFF;
constexpr uint32_t kMostPlaces = 1024;
constexpr int kMostTrees = 192;

using TreeSeen = void (*)(uint64_t skeleton, float* values, const Place* places, uint32_t bones);

void posetree_install(const TreeGame& game, TreeSeen seen);
bool posetree_known();
void posetree_begin();
enum class TreeFollow { None, Seen, Settled };
TreeFollow posetree_follow(uint64_t object, uint64_t skeleton, bool settle = false);
void posetree_end();
struct TreeStats { uint32_t on, seen, busy, odd; };
TreeStats posetree_stats();
struct TreeView { uint32_t phase, values, seen, above, cloths; };
uint32_t posetree_views(uint64_t skeleton, TreeView* out, uint32_t most);
uint32_t skeleton_bones(uint64_t skeleton);

}
