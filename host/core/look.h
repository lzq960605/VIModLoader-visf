#pragma once
#include <stdint.h>

#include "world.h"

namespace vp {

struct LookGame {
    uint32_t ped_class;
    uint64_t models;
    uint64_t model_there, model_files, model_apart;
    uint64_t whole_key, whole_file, put_on;
    uint64_t ped_info, pieces;
    uint64_t take_off, take_off_item;
    uint64_t piece_key, piece_ready, piece_load;
    uint64_t outfit_new, outfit_tie, outfit_free, outfit_fill, outfit_build;
    uint64_t built, built_copy, failed, failed_copy, nothing;
    uint64_t ped_pool;
};
void look_install(const LookGame& game);

struct PieceKey {
    uint32_t item, pack;
    uint8_t body, flags, detail, end;
};
static_assert(sizeof(PieceKey) == 12, "nombre de una prenda");

bool look_ped(const WorldRef& who);
constexpr uint32_t kNoModel = (1u << 22) - 1;
uint64_t look_model_of(const WorldRef& who);
uint64_t look_model(uint64_t name, uint32_t* number);
uint64_t look_pieces(uint32_t entity);
void look_take_off(uint32_t entity, const uint32_t* categories, uint32_t count, uint8_t how);
void look_take_off_item(uint32_t entity, uint32_t item, uint32_t how);
void look_key(PieceKey* out, uint32_t item, uint32_t sex, uint32_t pack);
bool look_ready(const PieceKey& key);
bool look_load(const PieceKey& key);

void look_whole(PieceKey* out, uint32_t model, uint32_t which);
uint64_t look_file(const PieceKey& key);
bool look_put_on(const WorldRef& who, const PieceKey& key, uint8_t how, uint64_t mark);

constexpr uint32_t kNoOutfit = ~0u;
uint32_t look_outfit(uint8_t kind, uint8_t* created);
bool look_tie(const WorldRef& who, uint32_t outfit, uint8_t how);
void look_fill(uint32_t outfit, const WorldRef& who, const uint32_t* item);
bool look_wear(uint32_t outfit, const WorldRef& who, uint8_t how);
bool look_outfit_load(uint32_t outfit);
void look_drop(uint32_t outfit);

}
