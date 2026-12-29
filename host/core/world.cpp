#include "world.h"

#include <string.h>

#include "shelf.h"

namespace vp {
namespace {

WorldGame g_game;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class F> F* fn(uint64_t p) { return reinterpret_cast<F*>(p); }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

constexpr uint64_t kEntityNumber = 0x9C, kIsClass = 0x10;
uint64_t object_of(const WorldRef& who) {
    if (!g_game.entity_object || !who.a) return 0;
    const WorldRef copy = who;
    const uint64_t object = fn<uint64_t(const WorldRef*)>(g_game.entity_object)(&copy);
    return pointer(object) ? object : 0;
}

constexpr uint64_t kKit = 0x2E0, kPartCount = 0x304, kPartList = 0x308;
constexpr uint64_t kItemAbout = 0x10, kItemAlone = 0x19, kItemNumber = 0x1C, kAboutSlot = 0x0C;
constexpr uint32_t kMostParts = 1024;
struct List { uint64_t file, items; uint32_t count; };
bool parts_of(uint32_t entity, List* out) {
    if (!g_game.vehicle_parts || entity == kNobody) return false;
    out->file = fn<uint64_t(uint32_t)>(g_game.vehicle_parts)(entity);
    if (!pointer(out->file)) return false;
    out->count = at<uint32_t>(out->file + kPartCount);
    out->items = at<uint64_t>(out->file + kPartList);
    return out->count <= kMostParts && (!out->count || pointer(out->items));
}
VehiclePart part_of(uint64_t item) {
    if (!pointer(item)) return {};
    const uint64_t about = at<uint64_t>(item + kItemAbout);
    return {at<uint32_t>(item + kItemNumber), pointer(about) ? at<uint32_t>(about + kAboutSlot) : 0, about, at<uint8_t>(item + kItemAlone)};
}
VehiclePart part_at(const List& l, uint32_t i) { return part_of(at<uint64_t>(l.items + i * 8)); }

constexpr uint32_t kMostInKit = 4096;
uint64_t catalog_item(const ShelfPlaces& c, uint32_t i) {
    const uint32_t place = at<uint32_t>(c.places + uint64_t{i} * 4);
    return place && at<uint8_t>(c.base + place + kItemAlone) == 1 ? c.base + place : 0;
}
uint64_t find_item(uint64_t pointer_at, uint32_t number) {
    const uint64_t item = shelf_find(pointer_at, number);
    return item && at<uint8_t>(item + kItemAlone) == 1 ? item : 0;
}

struct Loose {
    uint8_t* mark[kMostParts];
    uint8_t was[kMostParts];
    uint32_t count = 0;
    void set(uint64_t item) {
        if (!pointer(item) || count == kMostParts || at<uint8_t>(item + kItemAlone) == 1) return;
        mark[count] = reinterpret_cast<uint8_t*>(item + kItemAlone), was[count] = *mark[count];
        *mark[count++] = 1;
    }
    ~Loose() { while (count) count--, *mark[count] = was[count]; }
};

struct Span { uint64_t first; uint32_t count; };
Span span_at(uint64_t p, uint64_t count, uint64_t list) {
    const Span s = {at<uint64_t>(p + list), at<uint32_t>(p + count)};
    return pointer(s.first) && s.count <= kMostInKit ? s : Span{0, 0};
}
Span slots_of(uint64_t set) { const uint64_t about = at<uint64_t>(set + kItemAbout); return pointer(about) ? span_at(about, 0x14, 0x18) : Span{0, 0}; }
Span items_of(uint64_t set) { const uint64_t about = at<uint64_t>(set + kItemAbout); return pointer(about) ? span_at(about, 0x24, 0x28) : Span{0, 0}; }
bool has(const Span& s, uint32_t v) {
    for (uint32_t i = 0; i < s.count; i++)
        if (at<uint32_t>(s.first + i * 4) == v) return true;
    return false;
}
template <class F> void each_in(const Span& list, F f) {
    for (uint32_t i = 0; i < list.count; i++)
        if (const uint64_t one = at<uint64_t>(list.first + i * 8); pointer(one)) f(one);
}
Span kit_groups(uint64_t kit) { return span_at(kit, 0x4C, 0x50); }
Span kit_sets(uint64_t kit) { return span_at(kit, 0x5C, 0x60); }
Span group_sets(uint64_t group) { return span_at(group, 0x2C, 0x30); }
uint64_t kit_of(uint32_t entity) {
    List l;
    return parts_of(entity, &l) ? find_item(g_game.kit_catalog, at<uint32_t>(l.file + kKit)) : 0;
}
struct Few {
    uint32_t* out;
    uint32_t room, count;
    void add(uint32_t v) {
        for (uint32_t i = 0; i < count && i < room; i++) if (out[i] == v) return;
        if (count < room) out[count] = v;
        count++;
    }
};

struct Locked {
    Locked() { fn<void(uint64_t)>(g_game.lock_take)(g_game.police_lock); }
    ~Locked() { fn<void(uint64_t)>(g_game.lock_release)(g_game.police_lock); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
};
constexpr uint64_t kPoliceTable = 0x58, kGroup = 0x110, kInGroup = 16;
constexpr uint8_t kEmpty = 0x80;
constexpr uint32_t kMostGroups = 64, kMostInList = 8;

template <class F> bool each(uint64_t table, F f) {
    const uint32_t groups = at<uint32_t>(table);
    const uint64_t first = at<uint64_t>(table + 8);
    if (groups > kMostGroups || (groups && !pointer(first))) return true;
    for (uint32_t i = 0; i < groups * kInGroup; i++) {
        const uint64_t group = first + i / kInGroup * kGroup, k = i % kInGroup;
        if (at<uint8_t>(group + k) == kEmpty) continue;
        const uint64_t value = at<uint64_t>(group + kInGroup + k * 16 + 8);
        if (pointer(value) && !f(value)) return false;
    }
    return true;
}
template <class F> void each_file(uint64_t police, F f) {
    each(police + kPoliceTable, [&](uint64_t about) {
        return each(about, [&](uint64_t list) {
            const uint32_t n = at<uint32_t>(list + 4);
            const uint64_t files = at<uint64_t>(list + 8);
            for (uint32_t i = 0; pointer(files) && i < n && i < kMostInList; i++) {
                const uint64_t file = at<uint64_t>(files + i * 8);
                if (pointer(file) && !f(file)) return false;
            }
            return true;
        });
    });
}
uint64_t police_of(uint32_t entity) {
    if (!g_game.police_of || entity == kNobody) return 0;
    const uint64_t police = fn<uint64_t(uint32_t)>(g_game.police_of)(entity);
    return pointer(police) ? police : 0;
}
}

void world_install(const WorldGame& game) {
    g_game = game;
    shelf_install({{game.item_catalog, game.kit_catalog, game.colour_catalog}, game.item_base});
}

uint32_t world_entity(const WorldRef& who) {
    const uint64_t object = object_of(who);
    return object ? at<uint32_t>(object + kEntityNumber) : kNobody;
}
uint64_t world_object(const WorldRef& who, uint32_t what) {
    const uint64_t object = object_of(who);
    if (!object) return 0;
    const uint64_t is = at<uint64_t>(at<uint64_t>(object) + kIsClass);
    return fn<bool(uint64_t, uint32_t)>(is)(object, what) ? object : 0;
}
uint32_t world_vehicle(const WorldRef& who) {
    const uint64_t object = world_object(who, g_game.vehicle_class);
    return object ? at<uint32_t>(object + kEntityNumber) : kNobody;
}

bool world_vehicle_parts(uint32_t entity, VehicleParts* info, VehiclePart* out, uint32_t room) {
    List l;
    if (!parts_of(entity, &l)) return false;
    *info = {at<uint32_t>(l.file + kKit), l.count};
    for (uint32_t i = 0; i < l.count && i < room; i++) out[i] = part_at(l, i);
    return true;
}
uint32_t world_vehicle_part(uint32_t entity, uint32_t slot) {
    List l;
    if (!slot || !parts_of(entity, &l)) return 0;
    for (uint32_t i = 0; i < l.count; i++) {
        const VehiclePart p = part_at(l, i);
        if (p.slot == slot) return p.item;
    }
    return 0;
}

bool world_vehicle_fit(uint32_t entity, uint32_t item, uint32_t how, uint8_t also) {
    List l;
    const uint64_t what = g_game.fit_part && parts_of(entity, &l) ? find_item(g_game.item_catalog, item) : 0;
    if (!what) return false;
    fn<void(uint64_t, uint64_t, uint32_t, uint32_t)>(g_game.fit_part)(l.file, what, how, also);
    return true;
}
bool world_vehicle_unfit(uint32_t entity, uint32_t item) {
    List l;
    if (!g_game.unfit_part || !parts_of(entity, &l) || !find_item(g_game.item_catalog, item)) return false;
    fn<void(uint64_t, uint32_t, uint32_t)>(g_game.unfit_part)(l.file, item, 0);
    return true;
}
bool world_vehicle_add(uint32_t entity, uint32_t item) {
    List l;
    const uint64_t what = g_game.fit_part && parts_of(entity, &l) ? shelf_find(g_game.item_catalog, item) : 0;
    if (!what) return false;
    const uint8_t expand = at<uint8_t>(what + kItemAlone) == 1;
    Loose loose;
    for (uint32_t i = 0; i < l.count; i++) loose.set(at<uint64_t>(l.items + i * 8));
    fn<void(uint64_t, uint64_t, uint32_t, uint32_t)>(g_game.fit_part)(l.file, what, 0, expand);
    return true;
}
bool world_vehicle_remove(uint32_t entity, uint32_t item) {
    List l;
    const uint64_t what = g_game.unfit_part && parts_of(entity, &l) ? shelf_find(g_game.item_catalog, item) : 0;
    if (!what) return false;
    Loose loose;
    loose.set(what);
    fn<void(uint64_t, uint32_t, uint32_t)>(g_game.unfit_part)(l.file, item, 0);
    return true;
}
bool world_vehicle_takes(uint32_t entity, uint32_t item) {
    const uint32_t slot = part_of(find_item(g_game.item_catalog, item)).slot;
    const uint64_t kit = slot ? kit_of(entity) : 0;
    if (!kit) return false;
    bool found = false;
    const auto look = [&](uint64_t set) { found = found || (has(slots_of(set), slot) && has(items_of(set), item)); };
    each_in(kit_groups(kit), [&](uint64_t group) { if (has(slots_of(group), slot)) each_in(group_sets(group), look); });
    each_in(kit_sets(kit), look);
    return found;
}
uint32_t world_vehicle_slots(uint32_t entity, uint32_t* out, uint32_t room) {
    Few few = {out, room, 0};
    const auto add = [&](uint64_t set) {
        const Span s = slots_of(set);
        for (uint32_t i = 0; i < s.count; i++) few.add(at<uint32_t>(s.first + i * 4));
    };
    if (const uint64_t kit = kit_of(entity)) each_in(kit_groups(kit), add), each_in(kit_sets(kit), add);
    return few.count;
}
uint32_t world_vehicle_choices(uint32_t entity, uint32_t slot, uint32_t* out, uint32_t room) {
    Few few = {out, room, 0};
    const auto add = [&](uint64_t set) {
        if (!has(slots_of(set), slot)) return;
        const Span s = items_of(set);
        for (uint32_t i = 0; i < s.count; i++) {
            const uint32_t number = at<uint32_t>(s.first + i * 4);
            if (part_of(find_item(g_game.item_catalog, number)).slot == slot) few.add(number);
        }
    };
    const uint64_t kit = slot ? kit_of(entity) : 0;
    if (!kit) return 0;
    each_in(kit_groups(kit), [&](uint64_t group) { if (has(slots_of(group), slot)) each_in(group_sets(group), add); });
    each_in(kit_sets(kit), add);
    return few.count;
}
CatalogStates world_catalogs() { return {shelf_state(g_game.item_catalog), shelf_state(g_game.kit_catalog), shelf_state(g_game.colour_catalog)}; }
uint64_t world_all_parts_id() {
    ShelfPlaces c;
    return shelf_places(g_game.item_catalog, &c) ? c.places : 0;
}
uint32_t world_all_parts(VehiclePart* out, uint32_t room) {
    ShelfPlaces c;
    uint32_t n = 0;
    if (!shelf_places(g_game.item_catalog, &c)) return 0;
    for (uint32_t i = 0; i < c.count; i++) {
        const uint64_t item = catalog_item(c, i);
        if (!item) continue;
        if (out && n < room) out[n] = part_of(item);
        n++;
    }
    return n;
}

uint64_t world_script_heap() { return g_game.script_heap ? at<uint64_t>(g_game.script_heap) : 0; }
uint64_t world_script_heap_size() { return g_game.script_heap_size; }
uint64_t world_script_list_type() { return g_game.script_list_type; }
uint8_t* world_weather() { return reinterpret_cast<uint8_t*>(g_game.weather); }

bool world_police_files(uint32_t entity, PoliceFiles* out) {
    out->count = 0;
    const uint64_t police = police_of(entity);
    if (!police) return false;
    const Locked locked;
    each_file(police, [&](uint64_t file) {
        out->id[out->count] = file;
        memcpy(out->data[out->count], reinterpret_cast<const void*>(file), kPoliceFile);
        return ++out->count < kPoliceFiles;
    });
    return true;
}
bool world_police_change(uint32_t entity, uint64_t id, uint32_t where, uint32_t was, uint32_t now) {
    const uint64_t police = police_of(entity);
    if (!police || where % 4 || where >= kPoliceFile) return false;
    const Locked locked;
    bool done = false;
    each_file(police, [&](uint64_t file) {
        if (file != id) return true;
        done = __sync_bool_compare_and_swap(reinterpret_cast<uint32_t*>(file + where), was, now);
        return false;
    });
    return done;
}

}
