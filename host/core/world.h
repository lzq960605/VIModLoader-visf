#pragma once
#include <stdint.h>

namespace vp {

struct WorldGame {
    uint64_t entity_object;
    uint32_t vehicle_class;
    uint64_t vehicle_parts;
    uint64_t police_of;
    uint64_t police_lock, lock_take, lock_release;
    uint64_t fit_part, unfit_part;
    uint64_t item_catalog, kit_catalog, item_base;
    uint64_t colour_catalog;
    uint64_t weather;
    uint64_t script_heap, script_list_type;
    uint64_t script_heap_size;
};
void world_install(const WorldGame& game);

struct WorldRef { uint64_t a, b; };
constexpr uint32_t kNobody = 0;
uint64_t world_object(const WorldRef& who, uint32_t what);
uint32_t world_entity(const WorldRef& who);
uint32_t world_vehicle(const WorldRef& who);

struct VehiclePart {
    uint32_t item, slot;
    uint64_t about;
    uint8_t alone;
};
struct VehicleParts { uint32_t kit, count; };
bool world_vehicle_parts(uint32_t entity, VehicleParts* info, VehiclePart* out, uint32_t room);
uint32_t world_vehicle_part(uint32_t entity, uint32_t slot);
bool world_vehicle_fit(uint32_t entity, uint32_t item, uint32_t how, uint8_t also);
bool world_vehicle_unfit(uint32_t entity, uint32_t item);
bool world_vehicle_add(uint32_t entity, uint32_t item);
bool world_vehicle_remove(uint32_t entity, uint32_t item);
uint32_t world_vehicle_slots(uint32_t entity, uint32_t* out, uint32_t room);
uint32_t world_vehicle_choices(uint32_t entity, uint32_t slot, uint32_t* out, uint32_t room);
bool world_vehicle_takes(uint32_t entity, uint32_t item);
uint32_t world_all_parts(VehiclePart* out, uint32_t room);
struct CatalogStates { int items, kits, colours; };
CatalogStates world_catalogs();
uint64_t world_all_parts_id();

constexpr uint32_t kWeatherSize = 0x410, kSnowAt = 0x2C8;
uint8_t* world_weather();

uint64_t world_script_heap();
uint64_t world_script_heap_size();
uint64_t world_script_list_type();

constexpr uint32_t kPoliceFile = 0xD8;
constexpr uint32_t kPoliceFiles = 16;
struct PoliceFiles {
    uint64_t id[kPoliceFiles];
    alignas(16) uint8_t data[kPoliceFiles][kPoliceFile];
    uint32_t count;
};
bool world_police_files(uint32_t entity, PoliceFiles* out);
bool world_police_change(uint32_t entity, uint64_t id, uint32_t at, uint32_t was, uint32_t now);

}
