#include "pc_world.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "../../host/core/look.h"
#include "../../host/core/shelf.h"
#include "abi.h"

extern "C" {
void nativeInit(uint64_t id);
uint64_t* nativeCall();
}

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
uint32_t clock_ms();
namespace {

constexpr uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull;
constexpr uint32_t kUnknownPlayer = 0x60001;
struct alignas(16) Object { uint8_t unknown[0x20]; uint64_t model; uint8_t gap[0x74]; uint32_t entity; uint8_t rest[0x730]; uint64_t self; uint8_t gap2[0x18]; uint8_t node[0x10]; };
static_assert(offsetof(Object, model) == 0x20 && offsetof(Object, entity) == 0x9C && offsetof(Object, node) == kPcPersonNode && offsetof(Object, node) - offsetof(Object, self) == 0x20 && sizeof(Object) == 0x800, "objeto");
constexpr int kObjects = 512;
Object g_objects[kObjects];
WorldRef g_refs[kObjects];
int g_next_object;

struct Pool { const Object* items; uint32_t size, capacity; uint64_t other[3]; const uint32_t* lives; uint32_t mask; };
static_assert(offsetof(Pool, lives) == 0x28, "almacen de PC");
uint32_t g_lives[kObjects];
const Pool g_pool = {g_objects, sizeof(Object), kObjects, {}, g_lives, 0};

WorldRef player_ref() {
    nativeInit(kPlayerPedId);
    const uint64_t* const me = nativeCall();
    return me ? WorldRef{me[0], me[1]} : WorldRef{};
}
bool same(const WorldRef& a, const WorldRef& b) { return a.a == b.a && a.b == b.b; }
uint64_t object_view(const WorldRef& who, uint32_t entity) {
    if (entity == kNobody) return 0;
    int i = same(who, player_ref()) ? 0 : -1;
    for (int k = 1; i < 0 && k < kObjects; k++)
        if (same(g_refs[k], who) && g_objects[k].entity == entity) i = k;
    if (i < 0) i = 1 + g_next_object++ % (kObjects - 1);
    Object& o = g_objects[i];
    memset(static_cast<void*>(&o), 0, sizeof o);
    o.entity = entity, o.self = reinterpret_cast<uint64_t>(&o);
    o.model = look_model_of(who);
    g_refs[i] = who;
    return reinterpret_cast<uint64_t>(&o);
}
uint64_t entity_object(const WorldRef* who) { return who ? object_view(*who, world_entity(*who)) : 0; }
uint64_t vehicle_object(const WorldRef* who) { return who ? object_view(*who, world_vehicle(*who)) : 0; }
const WorldRef* ref_of(uint64_t object) {
    const uint64_t first = reinterpret_cast<uint64_t>(g_objects), i = (object - first) / sizeof(Object);
    return object >= first && i < kObjects && object == first + i * sizeof(Object) && g_objects[i].entity ? &g_refs[i] : nullptr;
}

struct Categories { const uint32_t* first; uint32_t count; };
uint64_t pieces_of(uint32_t entity) { return look_pieces(entity); }
void take_off(uint64_t object, const Categories* what, void*, uint8_t how) {
    if (ref_of(object) && what) look_take_off(world_entity(*ref_of(object)), what->first, what->count, how);
}
void take_off_item(uint32_t entity, uint32_t item, uint32_t how) { look_take_off_item(entity, item, how); }
PieceKey* piece_key(PieceKey* out, uint32_t item, uint32_t sex, uint32_t pack) { return look_key(out, item, sex, pack), out; }
uint32_t piece_ready(const PieceKey* key) { return key && look_ready(*key); }
PieceKey* piece_load(PieceKey* out, const PieceKey* key) {
    constexpr PieceKey kRefused = {0, 0, 0x25, 4, 3, 0xFF};
    const PieceKey asked = *key;
    return *out = look_load(asked) ? asked : kRefused, out;
}

uint64_t model_info(uint64_t name, uint32_t* number, uint8_t) { return look_model(name, number); }
PieceKey* look_key_of(PieceKey* out, uint32_t model, uint32_t which) { return look_whole(out, model, which), out; }
uint64_t look_file_of(const PieceKey* key) { return key ? look_file(*key) : 0; }

struct Later { const void* context; uint64_t run, copy, drop; };
struct WearContext { uint32_t ped, outfit; uint8_t how, pad[3]; uint32_t none[2]; };
uint64_t g_image;
uint32_t put_on(uint64_t object, const PieceKey* key, uint8_t how, uint64_t mark, const Later* done, const Later* failed) {
    if (!ref_of(object) || !key) return 0;
    if ((done && done->run) || (failed && failed->run)) {
        logf("[pe] el mod quiere saber cuando acaba de vestirse alguien: aun no se le avisa, no se hace");
        return 0;
    }
    return look_put_on(*ref_of(object), *key, how, mark);
}
uint32_t* outfit_new(uint32_t* out, uint8_t* created, uint8_t kind) { return *out = look_outfit(kind, created), out; }
uint32_t outfit_tie(uint64_t object, uint32_t outfit, uint8_t how) { return ref_of(object) && look_tie(*ref_of(object), outfit, how); }
void outfit_fill(uint32_t outfit, uint64_t object, const uint32_t* item) {
    if (ref_of(object)) look_fill(outfit, *ref_of(object), item);
}
bool wear(const WearContext& c) {
    const uint32_t i = c.ped & 0x1FFFF;
    return i < kObjects && g_objects[i].entity && look_wear(c.outfit, g_refs[i], c.how);
}
uint32_t outfit_build(uint32_t outfit, uint8_t, const Later* built, const Later*) {
    if (!built || built->run != g_image + kPcOutfitBuilt) {
        logf("[pe] el mod monta un conjunto de ropa para algo que no conozco: no se hace");
        return 0;
    }
    WearContext c;
    memcpy(&c, built->context, sizeof c);
    return c.outfit == outfit && wear(c);
}
void outfit_built(const WearContext* c) { if (c) wear(*c); }
void outfit_free(uint32_t outfit) { look_drop(outfit); }

constexpr uint32_t kMostParts = 384;
struct Item { uint8_t head[0x10]; uint64_t about; uint8_t gap, alone, gap2[6]; uint32_t item; uint8_t rest[0x5C]; };
struct Parts { uint8_t unknown[0x2E0]; uint32_t kit; uint8_t gap[0x20]; uint32_t count; uint64_t items; uint8_t rest[0xF0]; };
static_assert(offsetof(Item, about) == 0x10 && offsetof(Item, alone) == 0x19 && offsetof(Item, item) == 0x20 && sizeof(Item) == 0x80, "pieza");
static_assert(offsetof(Parts, kit) == 0x2E0 && offsetof(Parts, count) == 0x304 && offsetof(Parts, items) == 0x308, "ficha de piezas");
struct PartsView {
    uint32_t entity;
    Parts parts;
    uint64_t list[kMostParts];
    Item items[kMostParts];
};
constexpr int kPartsViews = 4;
PartsView g_parts[kPartsViews];
int g_next_parts;

PartsView& parts_view(uint32_t entity) {
    for (PartsView& v : g_parts)
        if (v.entity == entity) return v;
    PartsView& v = g_parts[g_next_parts++ % kPartsViews];
    v.entity = entity;
    return v;
}
uint64_t parts_of(uint32_t entity) {
    static VehiclePart now[kMostParts];
    VehicleParts info;
    if (!world_vehicle_parts(entity, &info, now, kMostParts)) return 0;
    PartsView& v = parts_view(entity);
    const uint32_t n = info.count < kMostParts ? info.count : kMostParts;
    memset(static_cast<void*>(&v.parts), 0, sizeof v.parts);
    for (uint32_t i = 0; i < n; i++) {
        memset(static_cast<void*>(&v.items[i]), 0, sizeof v.items[i]);
        v.items[i].about = now[i].about, v.items[i].alone = now[i].alone, v.items[i].item = now[i].item;
        v.list[i] = reinterpret_cast<uint64_t>(&v.items[i]);
    }
    v.parts.kit = info.kit, v.parts.count = n, v.parts.items = reinterpret_cast<uint64_t>(v.list);
    return reinterpret_cast<uint64_t>(&v.parts);
}
void part_in(uint32_t* out, uint32_t entity, uint32_t slot) {
    if (out) *out = world_vehicle_part(entity, slot);
}

void fit_part(uint64_t file, const Item* part, uint32_t how, uint8_t also) {
    for (const PartsView& v : g_parts)
        if (part && v.entity && file == reinterpret_cast<uint64_t>(&v.parts)) {
            const uint32_t item = part->item;
            world_vehicle_fit(v.entity, item, how, also);
            return;
        }
}
struct NumberList { uint32_t room, count; uint32_t* data; };
constexpr uint32_t kMostNumbers = 4096;
uint32_t g_numbers[2][kMostNumbers];
int g_next_numbers;
template <class F> void number_list(NumberList* out, F fill) {
    if (!out) return;
    uint32_t* const data = g_numbers[g_next_numbers++ % 2];
    const uint32_t n = fill(data);
    *out = {kMostNumbers, n < kMostNumbers ? n : kMostNumbers, n ? data : nullptr};
}
void part_slots(uint32_t entity, NumberList* out) {
    number_list(out, [&](uint32_t* data) { return world_vehicle_slots(entity, data, kMostNumbers); });
}
void slot_parts(uint32_t entity, uint32_t slot, NumberList* out) {
    number_list(out, [&](uint32_t* data) { return world_vehicle_choices(entity, slot, data, kMostNumbers); });
}

struct Catalog { uint8_t unknown[0x14]; uint32_t count; const uint32_t* places; uint8_t sorted[8]; };
static_assert(offsetof(Catalog, count) == 0x14 && offsetof(Catalog, places) == 0x18, "catalogo");
Catalog g_catalog;
uint64_t g_catalog_id;
void show_catalog() {
    const uint64_t id = world_all_parts_id();
    if (!id || id == g_catalog_id) return;
    g_catalog_id = id;
    const uint32_t n = world_all_parts(nullptr, 0);
    const size_t places = (n * sizeof(uint32_t) + 0x7F) & ~size_t{0x7F}, size = 0x80 + places + n * sizeof(Item);
    uint8_t* const block = n ? static_cast<uint8_t*>(malloc(size + sizeof(VehiclePart) * n)) : nullptr;
    if (!block) return logf("[pe] sin catalogo de piezas de coche: %u piezas", n);
    memset(block, 0, size);
    VehiclePart* const parts = reinterpret_cast<VehiclePart*>(block + size);
    world_all_parts(parts, n);
    uint32_t* const at = reinterpret_cast<uint32_t*>(block + 0x80);
    Item* const items = reinterpret_cast<Item*>(block + 0x80 + places);
    for (uint32_t i = 0; i < n; i++) {
        items[i].about = parts[i].about, items[i].alone = parts[i].alone, items[i].item = parts[i].item;
        at[i] = static_cast<uint32_t>(reinterpret_cast<uint8_t*>(&items[i]) - block);
    }
    g_catalog.count = n, g_catalog.places = at;
    const uint64_t shown[2] = {reinterpret_cast<uint64_t>(&g_catalog), reinterpret_cast<uint64_t>(block)};
    memcpy(reinterpret_cast<void*>(g_image + kPcItemCatalog), shown, sizeof shown);
    logf("[pe] catalogo de piezas de coche: %u, %u KB", n, static_cast<uint32_t>(size >> 10));
}

uint8_t g_weather[kWeatherSize];
void sync_weather() {
    uint8_t* const game = world_weather();
    if (!game) return;
    uint8_t* const mod = reinterpret_cast<uint8_t*>(g_image + kPcWeather);
    for (uint32_t i = 0; i < kWeatherSize; i += 4) {
        if (memcmp(mod + i, g_weather + i, 4)) memcpy(game + i, mod + i, 4);
        else memcpy(mod + i, game + i, 4);
        memcpy(g_weather + i, mod + i, 4);
    }
}

void show_script_heap() {
    const uint64_t shown[2] = {world_script_heap(), world_script_heap_size()};
    memcpy(reinterpret_cast<void*>(g_image + kPcScriptHeap), &shown[0], 8);
    memcpy(reinterpret_cast<void*>(g_image + kPcScriptHeapSize), &shown[1], 8);
}

constexpr uint32_t kApart = 0xE0;
constexpr uint32_t kEvery = 10, kForget = 60000;
static_assert(kPoliceFiles * kApart <= kPcLowSize && kApart >= kPoliceFile, "las fichas no caben");
uint64_t g_low;
uint64_t g_ids[kPoliceFiles];
alignas(16) uint8_t g_was[kPoliceFiles][kPoliceFile];
bool g_asked;
uint32_t g_asked_at, g_done_at;

uint8_t* copy_at(uint32_t i) { return reinterpret_cast<uint8_t*>(g_low + i * kApart); }

void hand_over(uint32_t entity, uint32_t i) {
    for (uint32_t at = 0; at < kPoliceFile; at += 4) {
        uint32_t was, now;
        memcpy(&was, g_was[i] + at, 4), memcpy(&now, copy_at(i) + at, 4);
        if (was == now) continue;
        const bool done = world_police_change(entity, g_ids[i], at, was, now);
        static int told;
        if (told < 20) told++, logf("[pe] ficha de la policia: +%#x de %08X a %08X%s", at, was, now, done ? "" : ", pero el juego la habia cambiado");
    }
}
void show(uint32_t i, uint64_t id, const uint8_t* data) {
    g_ids[i] = id;
    memcpy(g_was[i], data, kPoliceFile);
    memcpy(copy_at(i), data, kPoliceFile);
}
void drop(uint32_t i) {
    g_ids[i] = 0;
    memset(g_was[i], 0, kPoliceFile);
    memset(copy_at(i), 0, kPoliceFile);
}
int index_of(const uint64_t* ids, uint32_t n, uint64_t id) {
    for (uint32_t i = 0; i < n; i++)
        if (ids[i] == id) return static_cast<int>(i);
    return -1;
}
void tell(const PoliceFiles& now) {
    static uint32_t before;
    if (now.count == before) return;
    before = now.count;
    uint32_t head[2] = {}, seen[2] = {}, tier[2] = {};
    if (now.count) memcpy(head, now.data[0], 8), memcpy(seen, now.data[0] + 0xC0, 8), memcpy(tier, now.data[0] + 0xD0, 8);
    static int told;
    if (told < 20) told++, logf("[pe] fichas de la policia: %u; la primera %u/%u, %u/%u, nivel %08X %08X", now.count, head[0], head[1], seen[0], seen[1], tier[0], tier[1]);
}
void update() {
    static PoliceFiles now;
    g_done_at = clock_ms();
    const uint32_t entity = world_entity(player_ref());
    for (uint32_t i = 0; i < kPoliceFiles; i++)
        if (g_ids[i]) hand_over(entity, i);
    if (!world_police_files(entity, &now)) now.count = 0;
    tell(now);
    for (uint32_t i = 0; i < kPoliceFiles; i++)
        if (g_ids[i] && index_of(now.id, now.count, g_ids[i]) < 0) drop(i);
    for (uint32_t k = 0; k < now.count; k++) {
        int i = index_of(g_ids, kPoliceFiles, now.id[k]);
        if (i < 0) i = index_of(g_ids, kPoliceFiles, 0);
        if (i >= 0) show(static_cast<uint32_t>(i), now.id[k], now.data[k]);
    }
    if (now.count) g_asked_at = g_done_at;
}
}

void pc_world_install(uint64_t image) {
    shelf_memory(&malloc, &free);
    g_image = image;
    g_low = image + kPcLowPage;
    memset(g_weather, 0, sizeof g_weather);
    if (const uint8_t* const game = world_weather()) memcpy(g_weather, game, sizeof g_weather);
    memcpy(reinterpret_cast<void*>(image + kPcWeather), g_weather, sizeof g_weather);
}
uint64_t pc_world_ped_pool() {
    for (int i = 0; i < kObjects; i++) g_lives[i] = 1u << 17;
    return reinterpret_cast<uint64_t>(&g_pool);
}
uint64_t pc_world_ped(const uint64_t* who) {
    const WorldRef ref = {who[0], who[1]};
    return look_ped(ref) || same(ref, player_ref()) ? object_view(ref, world_entity(ref)) : 0;
}
bool pc_world_who(uint64_t object, WorldRef* who) {
    const WorldRef* const r = ref_of(object);
    return r && (*who = *r, true);
}
uint64_t pc_world_player(uint32_t* number) {
    Object& me = g_objects[0];
    if (!me.entity) me.entity = kUnknownPlayer;
    *number = me.entity;
    return reinterpret_cast<uint64_t>(&me);
}

void pc_world_look(uint64_t from, uint64_t end) {
    if (!g_low || end <= g_low || from >= g_low + kPcLowSize) return;
    g_asked = true;
    g_asked_at = clock_ms();
    update();
}
void pc_world_read(uint64_t from, void* to, uint64_t n) {
    const uint64_t heap = world_script_heap(), ours = world_script_list_type(), theirs = g_image + kPcScriptListType;
    if (!g_image || !heap || from < heap || from >= heap + world_script_heap_size()) return;
    uint8_t* const out = static_cast<uint8_t*>(to);
    for (uint64_t at = -from & 7; at + 8 <= n; at += 8)
        if (!memcmp(out + at, &ours, 8)) memcpy(out + at, &theirs, 8);
}
void pc_world_frame() {
    if (g_image) show_catalog(), sync_weather(), show_script_heap();
    if (shelf_frame()) {
        const CatalogStates now = world_catalogs();
        logf("[pe] catalogos en orden (el juego: piezas %d, juegos %d, colores %d)", now.items, now.kits, now.colours);
    }
    if (!g_asked) return;
    const uint32_t now = clock_ms();
    if (now - g_asked_at > kForget) g_asked = false;
    else if (now - g_done_at >= kEvery) update();
}

uint64_t pc_world_call(PcCall which) {
    switch (which) {
    case PcCall::EntityObject: return reinterpret_cast<uint64_t>(&Ms<&entity_object>::call);
    case PcCall::VehicleObject: return reinterpret_cast<uint64_t>(&Ms<&vehicle_object>::call);
    case PcCall::PartsOf: return reinterpret_cast<uint64_t>(&Ms<&parts_of>::call);
    case PcCall::PartIn: return reinterpret_cast<uint64_t>(&Ms<&part_in>::call);
    case PcCall::ModelInfo: return reinterpret_cast<uint64_t>(&Ms<&model_info>::call);
    case PcCall::LookKey: return reinterpret_cast<uint64_t>(&Ms<&look_key_of>::call);
    case PcCall::LookFile: return reinterpret_cast<uint64_t>(&Ms<&look_file_of>::call);
    case PcCall::PutOn: return reinterpret_cast<uint64_t>(&Ms<&put_on>::call);
    case PcCall::FitPart: return reinterpret_cast<uint64_t>(&Ms<&fit_part>::call);
    case PcCall::PartSlots: return reinterpret_cast<uint64_t>(&Ms<&part_slots>::call);
    case PcCall::SlotParts: return reinterpret_cast<uint64_t>(&Ms<&slot_parts>::call);
    case PcCall::PiecesOf: return reinterpret_cast<uint64_t>(&Ms<&pieces_of>::call);
    case PcCall::TakeOff: return reinterpret_cast<uint64_t>(&Ms<&take_off>::call);
    case PcCall::TakeOffItem: return reinterpret_cast<uint64_t>(&Ms<&take_off_item>::call);
    case PcCall::PieceKeyOf: return reinterpret_cast<uint64_t>(&Ms<&piece_key>::call);
    case PcCall::PieceReady: return reinterpret_cast<uint64_t>(&Ms<&piece_ready>::call);
    case PcCall::PieceLoad: return reinterpret_cast<uint64_t>(&Ms<&piece_load>::call);
    case PcCall::OutfitNew: return reinterpret_cast<uint64_t>(&Ms<&outfit_new>::call);
    case PcCall::OutfitTie: return reinterpret_cast<uint64_t>(&Ms<&outfit_tie>::call);
    case PcCall::OutfitFill: return reinterpret_cast<uint64_t>(&Ms<&outfit_fill>::call);
    case PcCall::OutfitBuild: return reinterpret_cast<uint64_t>(&Ms<&outfit_build>::call);
    case PcCall::OutfitBuilt: return reinterpret_cast<uint64_t>(&Ms<&outfit_built>::call);
    case PcCall::OutfitFree: return reinterpret_cast<uint64_t>(&Ms<&outfit_free>::call);
    default: return 0;
    }
}

}
}
