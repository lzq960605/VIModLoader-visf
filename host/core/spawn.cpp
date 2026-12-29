#include "spawn.h"

#include <string.h>

#include "game_clock.h"
#include "native_bridge.h"
#include "script_types.h"
#include "tick.h"

namespace vp {
namespace {

constexpr uint64_t kLowestPointer = 1u << 16;
constexpr uint64_t kUserEnd = 1ull << 47;
constexpr uint32_t kMaxFrames = 300;

constexpr int64_t kTlsContext = -0x180;
constexpr int64_t kTlsRootThread = -0x12ac;
constexpr uint64_t kContextTop = 0x48;
constexpr uint64_t kFrameSize = 0x38;
constexpr uint64_t kFrameProgram = 0x08;
constexpr uint64_t kFrameActive = 0x18;
constexpr int kMaxFramesWalk = 256;

constexpr uint64_t kProgramRangeCount = 0x144;
constexpr uint64_t kProgramRanges = 0x148;
constexpr uint32_t kMaxRanges = 256;
constexpr uint32_t kMaxTypes = 1u << 20;
constexpr int32_t kMaxRootThreads = 512;

static_assert(sizeof(TypeRange) == 24, "entrada de la tabla de tipos");

struct RootTable {
    uint32_t unknown;
    int32_t slot_count;
    uint64_t* slots;
    uint32_t capacity;
    uint32_t head;
    uint32_t tail;
    uint32_t pad;
    uint32_t* turn;
    uint32_t* free_slot;
};
static_assert(sizeof(RootTable) == 0x30, "tabla de raices");

struct Root {
    RootTable* table;
    int32_t slot;
};

uint64_t g_tables;
ThreadBase g_thread_base;
SpawnDebug g_dbg;

uint64_t game_thread_base() {
    uint64_t v;
    __asm__ volatile("movq %%fs:0, %0" : "=r"(v));
    return v;
}

}
uint64_t thread_base() { return g_thread_base ? g_thread_base() : game_thread_base(); }
namespace {

template <typename T>
T at(uint64_t p) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(p), sizeof v);
    return v;
}

bool plausible(uint64_t p) { return p >= kLowestPointer && p < kUserEnd && p % 4 == 0; }

uint64_t current_program() {
    const uint64_t ctx = at<uint64_t>(thread_base() + static_cast<uint64_t>(kTlsContext));
    if (!plausible(ctx)) return 0;
    uint64_t frame = at<uint64_t>(ctx + kContextTop);
    for (int i = 0; i < kMaxFramesWalk && plausible(frame); i++, frame -= kFrameSize)
        if (at<uint64_t>(frame + kFrameActive) != 0) return at<uint64_t>(frame + kFrameProgram);
    return 0;
}

}
uint32_t script_ranges(uint64_t program, const TypeRange** out) {
    const uint64_t ranges = at<uint64_t>(program + kProgramRanges);
    const uint32_t count = at<uint32_t>(program + kProgramRangeCount);
    g_dbg.ranges = count;
    *out = reinterpret_cast<const TypeRange*>(ranges);
    return plausible(ranges) && count <= kMaxRanges ? count : 0;
}

uint64_t script_type(uint64_t program, uint64_t type_hash, uint32_t* token) {
    static uint64_t cached_program, cached_hash, cached_record;
    static uint32_t cached_token;
    if (program == cached_program && type_hash == cached_hash) return *token = cached_token, cached_record;
    const TypeRange* ranges;
    *token = 0;
    for (uint32_t i = 0, count = script_ranges(program, &ranges); i < count; i++) {
        const TypeRange r = ranges[i];
        if (!plausible(r.module) || r.end <= r.first || r.end - r.first > kMaxTypes) continue;
        const uint64_t types = at<uint64_t>(r.module + kModuleTypes);
        if (!plausible(types)) continue;
        for (uint32_t k = 0; k < r.end - r.first; k++) {
            if (at<uint64_t>(types + k * kTypeSize + kTypeHash) != type_hash) continue;
            cached_program = program;
            cached_hash = type_hash;
            cached_token = r.first + k;
            cached_record = types + k * kTypeSize;
            return *token = cached_token, cached_record;
        }
    }
    return 0;
}
namespace {

bool root_take(uint64_t object, Root* out) {
    const int32_t thread = at<int32_t>(thread_base() + static_cast<uint64_t>(kTlsRootThread));
    g_dbg.root_thread = thread;
    if (g_tables == 0 || thread < 0 || thread >= kMaxRootThreads) return false;
    RootTable* t = reinterpret_cast<RootTable*>(g_tables) + thread;
    const uint32_t capacity = __atomic_load_n(&t->capacity, __ATOMIC_ACQUIRE);
    if (capacity == 0) return false;
    for (;;) {
        uint32_t head = __atomic_load_n(&t->head, __ATOMIC_ACQUIRE);
        if (head == __atomic_load_n(&t->tail, __ATOMIC_ACQUIRE)) return false;
        const uint32_t cell = head & (capacity - 1);
        if (__atomic_load_n(&t->turn[cell], __ATOMIC_ACQUIRE) != head + 1) continue;
        if (!__atomic_compare_exchange_n(&t->head, &head, head + 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            continue;
        const int32_t slot = static_cast<int32_t>(t->free_slot[cell]);
        __atomic_exchange_n(&t->turn[cell], head + capacity, __ATOMIC_ACQ_REL);
        __atomic_store_n(&t->slots[slot], object, __ATOMIC_RELEASE);
        *out = {t, slot};
        return true;
    }
}

void root_drop(const Root& r) {
    RootTable* t = r.table;
    __atomic_store_n(&t->slots[r.slot], uint64_t{0}, __ATOMIC_SEQ_CST);
    for (;;) {
        uint32_t tail = __atomic_load_n(&t->tail, __ATOMIC_ACQUIRE);
        if (tail - __atomic_load_n(&t->head, __ATOMIC_ACQUIRE) >= t->capacity) return;
        const uint32_t cell = tail & (t->capacity - 1);
        if (__atomic_load_n(&t->turn[cell], __ATOMIC_ACQUIRE) != tail) continue;
        if (!__atomic_compare_exchange_n(&t->tail, &tail, tail + 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            continue;
        t->free_slot[cell] = static_cast<uint32_t>(r.slot);
        __atomic_exchange_n(&t->turn[cell], tail + 1, __ATOMIC_ACQ_REL);
        return;
    }
}

bool fail(SpawnError e) {
    g_dbg.error = e;
    return false;
}

bool begin(uint64_t task, ScriptHold* job) {
    g_dbg.task = task;
    if (!plausible(task)) return fail(SpawnError::NoTask);
    if (!script_hold(task, job)) return fail(SpawnError::NoRoot);
    g_dbg.root_slot = job->slot;
    return true;
}

bool finish(uint64_t task, EntityRef* out) {
    ScriptHold job;
    if (!begin(task, &job)) return false;
    for (uint32_t i = 0; i < kMaxFrames; i++) {
        g_dbg.frames = i;
        const SpawnState now = spawn_poll(&job, out);
        if (now != SpawnState::Busy) return now == SpawnState::Done;
        if (!vpHostWait()) return fail(SpawnError::NotInScript);
    }
    return fail(SpawnError::Timeout);
}

uint32_t prepare(uint64_t type_hash, EntityRef* out) {
    const uint64_t made = g_dbg.made;
    g_dbg = SpawnDebug{};
    g_dbg.made = made;
    g_dbg.root_thread = g_dbg.root_slot = -1;
    *out = {0, 0};
    if (!in_script() || in_call()) {
        fail(SpawnError::NotInScript);
        return 0;
    }
    while (clock_stands_in())
        if (!vpHostWait()) return fail(SpawnError::NotInScript), 0;
    g_dbg.program = current_program();
    if (!plausible(g_dbg.program)) {
        fail(SpawnError::NoProgram);
        return 0;
    }
    script_type(g_dbg.program, type_hash, &g_dbg.token);
    if (g_dbg.token == 0) fail(SpawnError::NoToken);
    return g_dbg.token;
}

uint64_t invoke(uint64_t native, const uint64_t* cells, int n) {
    vp_impl_nativeInit(native);
    for (int i = 0; i < n; i++) vp_impl_nativePush64(cells[i]);
    return vp_impl_nativeCall()[0];
}

}

void spawn_install(uint64_t root_table, ThreadBase base) {
    g_tables = root_table;
    g_thread_base = base;
}

SpawnDebug spawn_debug() { return g_dbg; }

bool script_hold(uint64_t object, ScriptHold* out) {
    Root r{nullptr, 0};
    const bool ok = plausible(object) && root_take(object, &r);
    *out = {ok ? r.table : nullptr, r.slot};
    return ok;
}

uint32_t spawn_slots_free() {
    const int32_t thread = at<int32_t>(thread_base() + static_cast<uint64_t>(kTlsRootThread));
    if (g_tables == 0 || thread < 0 || thread >= kMaxRootThreads) return 0;
    const RootTable* t = reinterpret_cast<const RootTable*>(g_tables) + thread;
    return __atomic_load_n(&t->tail, __ATOMIC_ACQUIRE) - __atomic_load_n(&t->head, __ATOMIC_ACQUIRE);
}

uint64_t script_held(const ScriptHold& h) {
    return h.table ? __atomic_load_n(&static_cast<RootTable*>(h.table)->slots[h.slot], __ATOMIC_ACQUIRE) : 0;
}

void script_drop(ScriptHold* h) {
    if (h->table) root_drop({static_cast<RootTable*>(h->table), h->slot});
    h->table = nullptr;
}

uint64_t script_program() {
    const uint64_t program = in_script() && !in_call() ? current_program() : 0;
    return plausible(program) ? program : 0;
}

uint32_t script_task_look(ScriptHold* job, uint64_t words[8]) {
    const uint64_t now = script_held(*job);
    if (!plausible(now)) return 0;
    memcpy(words, reinterpret_cast<const void*>(now), 8 * sizeof words[0]);
    const uint32_t status = (words[2] >> 16) & 0xff;
    if (status >= kTaskDone && status <= kTaskFaulted) script_drop(job);
    return status;
}

SpawnState spawn_poll(ScriptHold* job, EntityRef* out) {
    const uint32_t status = script_task_look(job, g_dbg.object);
    if (status < kTaskDone || status > kTaskFaulted) return SpawnState::Busy;
    *out = {g_dbg.object[5], g_dbg.object[6]};
    if (status != kTaskDone || g_dbg.object[4] != 0 || (out->a == 0 && out->b == 0)) {
        *out = {0, 0};
        fail(SpawnError::Refused);
        return SpawnState::Failed;
    }
    g_dbg.made++;
    return SpawnState::Done;
}

bool spawn_vehicle(uint64_t model, const float pos[3], float heading, EntityRef* out) {
    const uint32_t token = prepare(kVehicleTask, out);
    if (token == 0) return false;
    uint64_t c[14] = {model, 0, 0, uint64_t{UINT32_MAX} << 32};
    memcpy(&c[4], pos, 12);
    memcpy(&c[6], &heading, 4);
    c[7] = 1u << 16 | 1u << 8;
    const float minus_one = -1.f;
    memcpy(reinterpret_cast<char*>(&c[10]) + 4, &minus_one, 4);
    c[13] = token;
    return finish(invoke(kCreateVehicle, c, 14), out);
}

bool spawn_object(uint64_t model, const float pos[3], EntityRef* out) {
    const uint32_t token = prepare(kObjectTask, out);
    if (token == 0) return false;
    uint64_t c[11] = {model, 0, 0, 0, 1, 0, 0, 0, 0, 0, token};
    memcpy(&c[1], pos, 12);
    return finish(invoke(kCreateObject, c, 11), out);
}

namespace {
uint64_t ask_ped(uint64_t model, const float pos[3], float heading, EntityRef* out) {
    const uint32_t token = prepare(kPedTask, out);
    if (token == 0) return 0;
    uint64_t c[14] = {model, 0, 0, 0, 1, 0, 1, 0, 0, static_cast<uint32_t>(-15793149), 1, 0, 0, token};
    memcpy(&c[1], pos, 12);
    memcpy(&c[3], &heading, 4);
    return invoke(kCreatePed, c, 14);
}
}

bool spawn_ped_begin(uint64_t model, const float pos[3], float heading, ScriptHold* job) {
    EntityRef none;
    const uint64_t task = ask_ped(model, pos, heading, &none);
    return task != 0 && begin(task, job);
}

bool spawn_ped(uint64_t model, const float pos[3], float heading, EntityRef* out) {
    const uint64_t task = ask_ped(model, pos, heading, out);
    if (g_dbg.error != SpawnError::None || !finish(task, out)) return false;
    const uint64_t show[3] = {out->a, out->b, 1};
    invoke(kSetEntityVisible, show, 3);
    return true;
}

bool spawn_give(const EntityRef& who, uint32_t item, uint32_t mode, uint32_t amount) {
    constexpr uint64_t kGiveTask = 10221009039942077604ull, kGive = 17778253761069679763ull;
    constexpr uint32_t kReason = 3839837909u;
    EntityRef made;
    const uint32_t token = item ? prepare(kGiveTask, &made) : 0;
    if (token == 0) return false;
    const uint32_t about[12] = {0, 0, 0, 0, item, 0, mode, amount, 0, kReason, 0, 0};
    uint64_t c[10] = {who.a, who.b, 0, 0, 0, 0, 0, 0, 0, token};
    memcpy(&c[2], about, sizeof about);
    return finish(invoke(kGive, c, 10), &made);
}

}
