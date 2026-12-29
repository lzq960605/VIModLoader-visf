#include <math.h>

#include "../../host/core/tuning.h"
#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

enum class Of { Nobody, Weather, Pair };
enum class Type { Int, Float, Byte, Word };
struct Field { const char* name; Of of; uint32_t at; Type type; };
constexpr Field kFields[] = {
    {"weather.snow_level", Of::Weather, 0x2C8, Type::Float}, {"weather.forced_type", Of::Weather, 0x8C, Type::Int}, {"weather.frozen", Of::Weather, 0x90, Type::Byte},
    {"weather.change_type", Of::Weather, 0x70, Type::Int}, {"weather.override_type", Of::Weather, 0x2D8, Type::Int}, {"weather.stay_after_change", Of::Weather, 0x85, Type::Byte},
    {"weather.releasing", Of::Weather, 0x86, Type::Byte}, {"weather.hold_until", Of::Weather, 0x88, Type::Int}, {"weather.scripted_type", Of::Weather, 0xA8, Type::Int},
    {"weather.day_offset", Of::Weather, 0, Type::Int}, {"weather.time_offset", Of::Weather, 4, Type::Float}, {"weather.season_count", Of::Weather, 0x400, Type::Word},
    {"weather.season", Of::Weather, 0x408, Type::Int}, {"weather.season_part", Of::Weather, 0x40C, Type::Int},
    {"relationship.value", Of::Pair, 0x17C, Type::Int}, {"relationship.range_high", Of::Pair, 0x188, Type::Int}, {"relationship.range_low", Of::Pair, 0x18C, Type::Int},
    {"relationship.blocked", Of::Pair, 0x191, Type::Byte},
};
constexpr const char* kUnknown[] = {
    "vehicle.top_speed_modifier", "vehicle.siren.state", "ped.knock_off_vehicle", "police.heat_tier", "police.known_look.appearance", "police.known_look.clothing",
    "police.known_look.vehicle", "vehicle.gearbox.gear_count", "vehicle.gearbox.current_gear", "vehicle.gearbox.target_gear", "vehicle.gearbox.first_forward_gear",
    "vehicle.gearbox.reverse_gear", "vehicle.gearbox.final_drive", "vehicle.gearbox.cvt", "vehicle.engine.speed", "vehicle.engine.idle_speed", "vehicle.engine.redline_speed",
    "ped.locomotion.low_0", "ped.locomotion.low_1", "ped.locomotion.low_2", "ped.locomotion.low_3", "ped.locomotion.high_0", "ped.locomotion.high_1",
    "ped.locomotion.high_2", "ped.locomotion.high_3", "inventory.weapon_carry_limit.long", "inventory.weapon_carry_limit.short", "inventory.weapon_carry_limit.third",
};
const Field* field_of(const char* name) {
    for (const Field& f : kFields)
        if (name && !strcmp(name, f.name)) return &f;
    return nullptr;
}
uint8_t* place(const Field* f) {
    if (!f || !tick_thread()) return nullptr;
    uint8_t* const base = f->of == Of::Weather ? world_weather() : reinterpret_cast<uint8_t*>(tuning_relationship());
    return base ? base + f->at : nullptr;
}

int info(const char* name, char* out, int cap) {
    if (const Field* const f = field_of(name)) {
        static const char* const kTypes[] = {"an int", "a float", "a byte", "a word"};
        Text t;
        t << kTypes[static_cast<int>(f->type)] << (f->of == Of::Weather ? " of the game's weather state (no entity)" : " of the game's relationship object (no entity)");
        return t.give(out, cap), 1;
    }
    for (const char* const no : kUnknown)
        if (name && !strcmp(name, no)) return give_text("unavailable: not found in the PS5 version of the game", out, cap), 0;
    return give_text("no game field of that name", out, cap), -1;
}
template <class T> T read(const uint8_t* at) { T v; memcpy(&v, at, sizeof v); return v; }
int get(WorldRef, const char* name, double* value) {
    const Field* const f = field_of(name);
    const uint8_t* const at = value ? place(f) : nullptr;
    if (!at) return 0;
    const double v = f->type == Type::Float ? static_cast<double>(read<float>(at)) : f->type == Type::Int ? read<int32_t>(at) : f->type == Type::Byte ? *at : read<uint16_t>(at);
    return number(v) ? *value = v, 1 : 0;
}
template <class T> int write(uint8_t* at, T v) {
    if (!host_writable(reinterpret_cast<uint64_t>(at), sizeof v)) return 0;
    memcpy(at, &v, sizeof v);
    return 1;
}
int set(WorldRef, const char* name, double value) {
    const Field* const f = field_of(name);
    uint8_t* const at = number(value) ? place(f) : nullptr;
    if (!at) return 0;
    if (f->type == Type::Float) return fabs(value) <= 3.4e38 && write(at, static_cast<float>(value));
    const double least = f->type == Type::Int ? INT32_MIN : 0., most = f->type == Type::Int ? INT32_MAX : f->type == Type::Byte ? 255. : 65535.;
    if (value < least || value > most) return 0;
    if (f->type == Type::Int) return write(at, static_cast<int32_t>(value));
    return f->type == Type::Byte ? write(at, static_cast<uint8_t>(value)) : write(at, static_cast<uint16_t>(value));
}
void* game_fn(const char*) { return nullptr; }

const Row kRows[] = {VP_ROW_AS("gameFieldInfo", info), VP_ROW_AS("gameFieldGet", get), VP_ROW_AS("gameFieldSet", set), VP_ROW_AS("gameFn", game_fn)};
bool can(const char* name) { return strcmp(name, "gameFn") != 0; }
}

const Family kFieldFamily = {table_of(kRows), &can, nullptr};

}
}
