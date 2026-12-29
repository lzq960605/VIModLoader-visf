#include "look.h"

#include <string.h>

namespace vp {
namespace {

LookGame g_game;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class F> F* fn(uint64_t p) { return reinterpret_cast<F*>(p); }
bool known() { return g_game.pieces != 0; }

constexpr uint64_t kModel = 0x20, kUsual = 0x2A;
uint64_t ped(const WorldRef& who) { return known() ? world_object(who, g_game.ped_class) : 0; }

struct Bucket { uint32_t room, count; uint64_t names, spare; uint64_t numbers; uint32_t gone_room, gone_count; uint64_t gone; uint8_t rest[0x28]; };
static_assert(sizeof(Bucket) == 0x58, "cubo de modelos");

struct Later { const void* context; uint64_t run, copy, drop; };
struct WearContext { uint32_t ped, outfit; uint8_t how, pad[3]; uint32_t none[2]; };
static_assert(sizeof(Later) == 32 && sizeof(WearContext) == 20, "ordenes del juego");

constexpr uint32_t kIndex = 0x1FFFF;
uint32_t pool_number(uint64_t who) {
    const uint64_t pool = at<uint64_t>(g_game.ped_pool);
    if (!pool) return kIndex;
    const uint64_t first = at<uint64_t>(pool), lives = at<uint64_t>(pool + 0x20);
    const uint32_t size = at<uint32_t>(pool + 8);
    if (!first || !lives || !size || who < first) return kIndex;
    const uint32_t i = static_cast<uint32_t>((who - first) / size) & kIndex;
    return (at<uint32_t>(lives + uint64_t{i} * 4) & ~kIndex) | i;
}
}

void look_install(const LookGame& game) { g_game = game; }

bool look_ped(const WorldRef& who) { return ped(who) != 0; }
uint64_t look_model_of(const WorldRef& who) {
    const uint64_t p = ped(who);
    return p ? at<uint64_t>(p + kModel) : 0;
}
uint64_t look_model(uint64_t name, uint32_t* number) {
    const uint32_t buckets = g_game.models ? at<uint32_t>(g_game.models + 4) : 0;
    if (!name || !buckets) return 0;
    const Bucket b = at<Bucket>(g_game.models + 8 + name % buckets * sizeof(Bucket));
    uint32_t i = 0;
    while (i < b.count && at<uint64_t>(b.names + uint64_t{i} * 8) != name) i++;
    if (i >= b.count) return 0;
    const uint32_t n = at<uint32_t>(b.numbers + uint64_t{i} * 4) & kNoModel;
    for (uint32_t k = 0; k < b.gone_count; k++)
        if ((at<uint32_t>(b.gone + uint64_t{k} * 4) & kNoModel) == n) return 0;
    const uint64_t there = at<uint64_t>(g_game.model_there), files = at<uint64_t>(g_game.model_files);
    if (n == kNoModel || !there || !files || !(at<uint8_t>(there + n / 8) >> n % 8 & 1)) return 0;
    if (number) *number = n;
    return at<uint64_t>(files + uint64_t{n} * at<uint32_t>(g_game.model_apart));
}
uint64_t look_pieces(uint32_t entity) { return known() && entity != kNobody ? fn<uint64_t(uint32_t)>(g_game.pieces)(entity) : 0; }

void look_take_off(uint32_t entity, const uint32_t* categories, uint32_t count, uint8_t how) {
    const uint64_t pieces = look_pieces(entity), info = pieces ? fn<uint64_t(uint32_t)>(g_game.ped_info)(entity) : 0;
    if (!info || !categories || !count) return;
    fn<void(uint64_t, const uint32_t*, uint32_t, uint32_t, void*)>(g_game.take_off)(pieces, categories, count, how ? how : at<uint8_t>(info + kUsual), nullptr);
}
void look_take_off_item(uint32_t entity, uint32_t item, uint32_t how) {
    if (look_pieces(entity)) fn<void(uint32_t, uint32_t, uint32_t)>(g_game.take_off_item)(entity, item, how);
}

void look_key(PieceKey* out, uint32_t item, uint32_t sex, uint32_t pack) {
    *out = {};
    if (known()) fn<void(PieceKey*, uint32_t, uint32_t, uint32_t)>(g_game.piece_key)(out, item, sex, pack);
}
bool look_ready(const PieceKey& key) {
    const PieceKey copy = key;
    return known() && fn<bool(const PieceKey*)>(g_game.piece_ready)(&copy);
}
bool look_load(const PieceKey& key) {
    if (!known()) return false;
    const PieceKey copy = key;
    alignas(16) const float nowhere[4] = {};
    const Later nothing = {};
    return fn<uint64_t(const PieceKey*, uint32_t, const float*, Later, Later)>(g_game.piece_load)(&copy, 0, nowhere, nothing, nothing) != 0;
}

void look_whole(PieceKey* out, uint32_t model, uint32_t which) {
    *out = {};
    if (known()) fn<void(PieceKey*, uint32_t, uint32_t)>(g_game.whole_key)(out, model, which);
}
uint64_t look_file(const PieceKey& key) {
    uint64_t low;
    uint32_t high;
    memcpy(&low, &key, 8), memcpy(&high, &key.body, 4);
    return known() ? fn<uint64_t(uint64_t, uint32_t)>(g_game.whole_file)(low, high) : 0;
}
bool look_put_on(const WorldRef& who, const PieceKey& key, uint8_t how, uint64_t mark) {
    const uint64_t p = ped(who);
    if (!p || !look_file(key)) return false;
    uint64_t low;
    uint32_t high;
    memcpy(&low, &key, 8), memcpy(&high, &key.body, 4);
    const Later nothing = {};
    return fn<bool(uint64_t, uint64_t, uint32_t, uint32_t, uint32_t, uint64_t, uint64_t, Later, Later)>(g_game.put_on)(p, low, high, how, 0, mark, 0, nothing, nothing);
}

uint32_t look_outfit(uint8_t kind, uint8_t* created) {
    uint32_t outfit = kNoOutfit;
    uint8_t is_new = 0;
    if (known()) fn<void(uint32_t*, uint8_t*, uint32_t)>(g_game.outfit_new)(&outfit, &is_new, kind);
    if (created) *created = is_new;
    return outfit;
}
bool look_tie(const WorldRef& who, uint32_t outfit, uint8_t how) {
    const uint64_t p = ped(who);
    return p && fn<bool(uint64_t, uint32_t, uint32_t)>(g_game.outfit_tie)(p, outfit, how);
}
void look_fill(uint32_t outfit, const WorldRef& who, const uint32_t* item) {
    const uint64_t p = ped(who);
    if (p) fn<void(uint32_t, uint64_t, const uint32_t*, uint64_t, uint64_t, uint32_t)>(g_game.outfit_fill)(outfit, p, item, 0, 0, 0);
}
bool look_wear(uint32_t outfit, const WorldRef& who, uint8_t how) {
    const uint64_t p = ped(who);
    const uint32_t number = p ? pool_number(p) : kIndex;
    if (number == kIndex) return false;
    const WearContext wear = {number, outfit, how, {}, {}};
    const Later built = {&wear, g_game.built, g_game.built_copy, g_game.nothing}, failed = {&outfit, g_game.failed, g_game.failed_copy, g_game.nothing};
    return fn<bool(uint32_t, uint32_t, Later, Later)>(g_game.outfit_build)(outfit, 1, built, failed);
}
bool look_outfit_load(uint32_t outfit) {
    constexpr uint32_t kFromScripts = 6;
    const Later nothing = {};
    return known() && (outfit & 0xFFFF) != 0xFFFF && fn<bool(uint32_t, uint32_t, Later, Later)>(g_game.outfit_build)(outfit, kFromScripts, nothing, nothing);
}
void look_drop(uint32_t outfit) {
    if (known() && (outfit & 0xFFFF) != 0xFFFF) fn<void(uint32_t)>(g_game.outfit_free)(outfit);
}

}
