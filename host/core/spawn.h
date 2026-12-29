#pragma once
#include <stdint.h>

namespace vp {

enum class SpawnError : int {
    None = 0,
    NotInScript,
    NoProgram,
    NoToken,
    NoTask,
    NoRoot,
    Refused,
    Timeout,
};

struct SpawnDebug {
    uint64_t program;
    uint32_t ranges;
    uint32_t token;
    uint64_t task;
    int32_t root_thread;
    int32_t root_slot;
    uint32_t frames;
    SpawnError error;
    uint64_t object[8];
    uint64_t made;
};
SpawnDebug spawn_debug();

struct EntityRef { uint64_t a, b; };

bool spawn_vehicle(uint64_t model, const float pos[3], float heading, EntityRef* out);
bool spawn_object(uint64_t model, const float pos[3], EntityRef* out);
bool spawn_ped(uint64_t model, const float pos[3], float heading, EntityRef* out);
bool spawn_give(const EntityRef& who, uint32_t item, uint32_t mode, uint32_t amount);

using ThreadBase = uint64_t (*)();
void spawn_install(uint64_t root_table, ThreadBase thread_base);
uint64_t thread_base();

struct ScriptHold {
    void* table;
    int32_t slot;
};
bool script_hold(uint64_t object, ScriptHold* out);
uint64_t script_held(const ScriptHold& h);
void script_drop(ScriptHold* h);

constexpr uint32_t kTaskDone = 5, kTaskFaulted = 7;
uint32_t script_task_look(ScriptHold* job, uint64_t words[8]);

uint64_t script_program();
struct TypeRange { uint64_t module, unknown; uint32_t first, end; };
uint32_t script_ranges(uint64_t program, const TypeRange** out);
constexpr uint64_t kModuleTypes = 0x30, kTypeSize = 136, kTypeHash = 0x10;
uint64_t script_type(uint64_t program, uint64_t type_hash, uint32_t* token);

enum class SpawnState { Busy, Done, Failed };
bool spawn_ped_begin(uint64_t model, const float pos[3], float heading, ScriptHold* job);
SpawnState spawn_poll(ScriptHold* job, EntityRef* out);
uint32_t spawn_slots_free();

}
