#include "../../host/core/look.h"
#include "vicehook.h"

extern "C" int spawnPed(uint64_t model, vp::pe::Vec3 pos, float heading, void* out);

namespace vp {
namespace pe {
namespace {

struct Worn { uint32_t item, category; };
struct WornKey { uint32_t item, category; uint8_t key[12]; uint32_t has; };
constexpr uint32_t kCountAt = 0x160, kBlocksAt = 0x168, kPieceSize = 0x28, kPerBlock = 3, kItemAt = 0x50, kCategoryAt = 0x54, kMostPieces = 512;
constexpr uint32_t kGenderAt = 0x264, kOtherGender = 0xF6A70676;
constexpr uint8_t kAllDetails = 0x0F, kKeyEnd = 0xFF;
constexpr int kMostCategories = 64, kChangeFrames = 60, kLoadFrames = 360;
constexpr uint64_t kPutOn = 0x33E80177B03DA5B6ull;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }

struct Pieces { uint64_t list; uint32_t count; };
bool pieces_of(const WorldRef& who, Pieces* out) {
    if (!tick_thread() || !look_ped(who)) return false;
    out->list = look_pieces(world_entity(who));
    out->count = out->list ? at<uint32_t>(out->list + kCountAt) : 0;
    return out->list && out->count <= kMostPieces;
}
uint64_t piece_at(const Pieces& p, uint32_t i) { return at<uint64_t>(p.list + kBlocksAt + i / kPerBlock * 8) + i % kPerBlock * kPieceSize; }
Worn worn_at(const Pieces& p, uint32_t i) {
    const uint64_t about = at<uint64_t>(piece_at(p, i));
    return about ? Worn{at<uint32_t>(about + kItemAt), at<uint32_t>(about + kCategoryAt)} : Worn{0, 0};
}

int worn(WorldRef who, Worn* out, int cap) {
    Pieces p;
    if (cap < 0 || (cap && !out) || !pieces_of(who, &p)) return -1;
    for (uint32_t i = 0; i < p.count && static_cast<int>(i) < cap; i++) out[i] = worn_at(p, i);
    return static_cast<int>(p.count);
}
bool key_of(const WorldRef& who, uint64_t piece, uint32_t item, uint8_t key[12]) {
    const uint64_t model = look_model_of(who), pack_at = at<uint64_t>(piece + 8);
    if (!model || !item) return false;
    const uint32_t gender = at<uint32_t>(model + kGenderAt), pack = pack_at > 0xffff ? at<uint32_t>(pack_at + 4) : 0;
    PieceKey k;
    look_key(&k, item, gender && gender != kOtherGender, pack);
    k.detail = kAllDetails;
    if (k.item != item || k.end != kKeyEnd) return false;
    memcpy(key, &k, sizeof k);
    return true;
}
int worn_keys(WorldRef who, WornKey* out, int cap) {
    Pieces p;
    if (cap < 0 || (cap && !out) || !pieces_of(who, &p)) return -1;
    for (uint32_t i = 0; i < p.count && static_cast<int>(i) < cap; i++) {
        const Worn w = worn_at(p, i);
        out[i] = {w.item, w.category, {}, 0};
        out[i].has = key_of(who, piece_at(p, i), w.item, out[i].key);
    }
    return static_cast<int>(p.count);
}

int wears(const WorldRef& who, uint32_t item, const uint32_t* categories, int count) {
    Pieces p;
    if (!pieces_of(who, &p)) return -1;
    int n = 0;
    for (uint32_t i = 0; i < p.count; i++) {
        const Worn w = worn_at(p, i);
        n += item && w.item == item;
        for (int c = 0; c < count; c++) n += w.category == categories[c];
    }
    return n;
}
int gone(const WorldRef& who, uint32_t item, const uint32_t* categories, int count) {
    for (int i = 0; i < kChangeFrames; i++) {
        if (wears(who, item, categories, count) == 0) return 1;
        thread_yield(0);
    }
    return 0;
}
int worn_remove(WorldRef who, uint32_t item) {
    if (!item || wears(who, item, nullptr, 0) < 1) return 0;
    look_take_off_item(world_entity(who), item, 0);
    return gone(who, item, nullptr, 0);
}
int worn_remove_categories(WorldRef who, const uint32_t* categories, int count) {
    if (!categories || count < 1 || count > kMostCategories) return 0;
    uint32_t mine[kMostCategories];
    memcpy(mine, categories, static_cast<size_t>(count) * 4);
    if (wears(who, 0, mine, count) < 1) return 0;
    look_take_off(world_entity(who), mine, static_cast<uint32_t>(count), 0);
    return gone(who, 0, mine, count);
}
int worn_equip(WorldRef who, const uint8_t* key) {
    PieceKey k;
    if (!key) return 0;
    memcpy(&k, key, sizeof k);
    const int has = k.item && k.end == kKeyEnd ? wears(who, k.item, nullptr, 0) : -1;
    if (has) return has > 0;
    if (!look_ready(k) && !look_load(k)) return 0;
    for (int i = 0; !look_ready(k); i++) {
        if (i == kLoadFrames) return 0;
        thread_yield(0);
    }
    uint64_t low;
    uint32_t high;
    memcpy(&low, &k, 8), memcpy(&high, &k.body, 4);
    ask(kPutOn, who.a, who.b, low, high, 1);
    for (int i = 0; i < kChangeFrames; i++) {
        if (wears(who, k.item, nullptr, 0) > 0) return 1;
        thread_yield(0);
    }
    return 0;
}

constexpr uint64_t kNewOutfit = 0xF3C87E2F9F2FF6B1ull, kCopy = 0xB50C7619AE6B8700ull, kLookOf = 0xAFA09F8BEEEE7FB7ull, kLoaded = 0xFCB8DFE9665755DBull, kFree = 0x8D7FC24751107432ull;
bool good_outfit(uint32_t outfit) { return outfit && (outfit & 0xFFFF) != 0xFFFF; }
void outfit_release(uint32_t outfit) { if (good_outfit(outfit) && tick_thread()) ask(kFree, outfit); }
uint32_t outfit_save(WorldRef who) {
    if (!tick_thread() || !look_ped(who)) return 0;
    const uint32_t outfit = static_cast<uint32_t>(ask(kNewOutfit)[0]);
    if (!good_outfit(outfit)) return 0;
    if (ask(kCopy, who.a, who.b, outfit)[0] & 0xff) return outfit;
    return ask(kFree, outfit), 0;
}
int outfit_apply(WorldRef who, uint32_t outfit) {
    constexpr int kAskedFrames = 300, kHadFrames = 60;
    if (!good_outfit(outfit) || !tick_thread() || !look_ped(who)) return 0;
    const int most = look_outfit_load(outfit) ? kAskedFrames : kHadFrames;
    const uint64_t* const r = ask(kLookOf, outfit);
    const uint64_t look = r[0];
    const uint32_t end = static_cast<uint32_t>(r[1]);
    for (int i = 0; !(ask(kLoaded, look, end)[0] & 0xff); i++) {
        if (i == most) return 0;
        thread_yield(0);
    }
    return (ask(kPutOn, who.a, who.b, look, end, 0)[0] & 0xff) != 0;
}
int spawn_dressed(uint64_t model, Vec3 pos, float heading, uint32_t outfit, WorldRef* out) {
    return out && ::spawnPed(model, pos, heading, out) && outfit_apply(*out, outfit);
}

int dressed(WorldRef*, int) { return -1; }
int body(WorldRef, void*, int) { return -1; }
int body_set(WorldRef, uint32_t, float) { return 0; }

const Row kRows[] = {
    VP_ROW_AS("pedWorn", worn), VP_ROW_AS("pedWornKeys", worn_keys), VP_ROW_AS("pedWornRemove", worn_remove),
    VP_ROW_AS("pedWornRemoveCategories", worn_remove_categories), VP_ROW_AS("pedWornEquip", worn_equip), VP_ROW_AS("outfitSave", outfit_save),
    VP_ROW_AS("outfitRelease", outfit_release), VP_ROW_AS("outfitApply", outfit_apply), VP_ROW_AS("spawnPedOutfit", spawn_dressed),
    VP_ROW_AS("pedsDressed", dressed), VP_ROW_AS("pedBody", body), VP_ROW_AS("pedBodySet", body_set),
};
bool can(const char* name) { return strcmp(name, "pedsDressed") && strcmp(name, "pedBody") && strcmp(name, "pedBodySet"); }
}

const Family kPedFamily = {table_of(kRows), &can, nullptr};

}
}
