#include "pc_script.h"

#include <stddef.h>
#include <string.h>

#include "../../host/core/game_clock.h"
#include "../../host/core/native_bridge.h"
#include "../../host/core/script_types.h"
#include "../../host/core/spawn.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "thread.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

struct Context { uint64_t table; uint8_t rest[0xF8]; };
struct Heap { uint8_t unknown[0x1610]; uint64_t slots; uint32_t pad, stride; uint8_t rest[0x100]; };
struct Block { uint8_t unknown[0x1470]; uint64_t heap, context; uint8_t rest[0x100]; };
static_assert(offsetof(Heap, slots) == 0x1610 && offsetof(Heap, stride) == 0x161C, "monton");
static_assert(offsetof(Block, heap) == 0x1470 && offsetof(Block, context) == 0x1478, "bloque");
constexpr int kMethodProgram = 4;
Context g_context;
Heap g_heap;
Block g_block;

constexpr uint32_t kMostRanges = 64;
constexpr uint64_t kFirst[] = {kObjectTask, kPedTask, kVehicleTask};
constexpr uint32_t kFirstCount = sizeof kFirst / sizeof kFirst[0];
struct Module { uint8_t unknown[kModuleTypes]; uint64_t types; };
struct Program { uint8_t unknown[0x144]; uint32_t count; uint64_t ranges; uint8_t rest[0x40]; };
static_assert(offsetof(Program, count) == 0x144 && offsetof(Program, ranges) == 0x148 && offsetof(Module, types) == 0x30, "programa");
struct View {
    uint64_t real;
    const TypeRange* from;
    uint32_t from_count;
    Program program;
    Module modules[kFirstCount];
    TypeRange ranges[kMostRanges];
    alignas(8) uint8_t types[kFirstCount][kTypeSize];
};
constexpr int kViews = 8;
View g_views[kViews];

void fill(View* v) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kFirstCount; i++) {
        uint32_t token;
        const uint64_t type = script_type(v->real, kFirst[i], &token);
        if (!type) continue;
        memcpy(v->types[i], reinterpret_cast<const void*>(type), kTypeSize);
        v->modules[i].types = reinterpret_cast<uint64_t>(v->types[i]);
        v->ranges[n++] = {reinterpret_cast<uint64_t>(&v->modules[i]), 0, token, token + 1};
    }
    logf("[pe] programa de guion %#llx: %u tablas de tipos; de crear cosas, %u de %u", static_cast<unsigned long long>(v->real), v->from_count, n, kFirstCount);
    for (uint32_t i = 0; i < v->from_count && n < kMostRanges; i++) v->ranges[n++] = v->from[i];
    v->program.count = n;
    v->program.ranges = reinterpret_cast<uint64_t>(v->ranges);
}
uint64_t view_of(uint64_t real) {
    const TypeRange* from;
    const uint32_t count = script_ranges(real, &from);
    if (!count) return 0;
    for (View& v : g_views) {
        if (v.real && v.real != real) continue;
        if (!v.real || v.from != from || v.from_count != count) v.real = real, v.from = from, v.from_count = count, fill(&v);
        return reinterpret_cast<uint64_t>(&v.program);
    }
    return real;
}

constexpr int kHeld = 32;
struct Held {
    ScriptHold job;
    bool used, makes;
    bool let_go;
    uint32_t order;
    alignas(16) uint64_t words[8];
};
Held g_held[kHeld];
uint64_t g_slots[kHeld];
uint32_t g_order;
PcScriptStats g_stats;
const uint64_t g_error[8] = {};

constexpr uint32_t kStrong = 0x80000002u;
uint32_t handle_of(int i) { return kStrong | static_cast<uint32_t>(i) << 4; }
int index_of(uint32_t handle) {
    const uint32_t i = handle >> 4 & 0xffffff;
    return i < kHeld && handle == handle_of(static_cast<int>(i)) && g_held[i].used && !g_held[i].let_go ? static_cast<int>(i) : -1;
}
void clear(int i) { g_held[i].used = false, g_slots[i] = 0; }

void look(int i) {
    Held& h = g_held[i];
    const uint32_t status = script_task_look(&h.job, h.words);
    if (h.job.table) return;
    const bool good = status == kTaskDone && h.words[4] == 0;
    (good ? g_stats.done : g_stats.refused)++;
    if (h.makes && status != kTaskDone) {
        h.words[2] = (h.words[2] & ~(uint64_t{0xff} << 16)) | uint64_t{kTaskDone} << 16;
        h.words[4] = reinterpret_cast<uint64_t>(g_error), h.words[5] = h.words[6] = 0;
    }
    if (!good) logf("[pe] una tarea pedida por el mod acabo mal: estado %u", status);
    else if (g_stats.done == 1 || g_stats.done % 10 == 0) logf("[pe] tareas del mod acabadas: %u", g_stats.done);
    if (h.let_go) clear(i);
}
int place() {
    int best = -1;
    for (int i = 0; i < kHeld; i++) {
        if (!g_held[i].used) return i;
        if (!g_held[i].job.table && (best < 0 || static_cast<int32_t>(g_held[i].order - g_held[best].order) < 0)) best = i;
    }
    return best;
}

uint64_t program(uint64_t) {
    while (clock_stands_in())
        if (!thread_yield(0)) return 0;
    const uint64_t real = script_program();
    if (!real || place() < 0 || spawn_slots_free() == 0) return 0;
    return view_of(real);
}
void pin(uint64_t* holder, uint64_t task) {
    if (!holder) return;
    *holder = 0;
    const int i = place();
    ScriptHold job;
    if (i < 0 || !script_hold(task, &job)) return;
    const uint64_t by = bridge_stats().last_id;
    Held& h = g_held[i];
    h = {job, true, by == kCreateObject || by == kCreatePed || by == kCreateVehicle, false, g_order++, {}};
    g_slots[i] = reinterpret_cast<uint64_t>(h.words) | uint64_t{1} << 56;
    *holder = handle_of(i);
    look(i);
}
void unpin(uint64_t* holder, uint64_t) {
    const int i = holder ? index_of(static_cast<uint32_t>(*holder)) : -1;
    if (i < 0) return;
    *holder = 0;
    if (g_held[i].job.table) g_held[i].let_go = true, g_slots[i] = 0;
    else clear(i);
}

}

void pc_script_frame() {
    for (int i = 0; i < kHeld; i++)
        if (g_held[i].used && g_held[i].job.table) look(i);
}

PcScriptStats pc_script_stats() {
    PcScriptStats s = g_stats;
    s.held = 0;
    for (const Held& h : g_held) s.held += h.used;
    return s;
}

void* pc_script_install(uint64_t image) {
    uint64_t table[kPcScriptMethods];
    for (uint64_t& method : table) method = image + kPcNothing;
    table[kMethodProgram] = image + kPcScriptProgram;
    memcpy(reinterpret_cast<void*>(image + kPcScriptTable), table, sizeof table);
    pc_known(kPcScriptTable, sizeof table);
    g_context.table = image + kPcScriptTable;
    g_heap.slots = reinterpret_cast<uint64_t>(g_slots), g_heap.stride = sizeof g_slots[0];
    g_block.heap = reinterpret_cast<uint64_t>(&g_heap), g_block.context = reinterpret_cast<uint64_t>(&g_context);
    return &g_block;
}

uint64_t pc_script_call(PcCall which) {
    switch (which) {
    case PcCall::ScriptProgram: return reinterpret_cast<uint64_t>(&Ms<&program>::call);
    case PcCall::Pin: return reinterpret_cast<uint64_t>(&Ms<&pin>::call);
    case PcCall::Unpin: return reinterpret_cast<uint64_t>(&Ms<&unpin>::call);
    default: return 0;
    }
}

}
}
