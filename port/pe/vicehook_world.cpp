#include "../../host/core/spawn.h"
#include "../../host/core/world_lists.h"
#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

enum { kPeds, kCars, kObjects, kPickups };

int get_all(int kind, WorldRef* out, int cap) {
    if (kind < kPeds || kind > kObjects || cap < 0 || (cap && !out) || !tick_thread()) return -1;
    return list_all(static_cast<vp::Kind>(kind), out, cap);
}
int pool_capacity(int kind, int* used, int* most) {
    int n, room;
    if (kind < kPeds || kind > kObjects || !list_size(static_cast<vp::Kind>(kind), &n, &room)) return 0;
    if (used) *used = n;
    if (most) *most = room;
    return 1;
}

struct Spawns { uint32_t thread, script; int vehicles, peds, objects; };
constexpr int kLimits[] = {120, 98, 0}, kMostScripts = 64;
constexpr uint64_t kIsMission = 0xB24B442EEC7E6F09ull, kOwner = 0x5B4D4934A2E49B9Eull, kThisThread = 0x9410969FAAADA3CBull, kNameOf = 0xCA4D7C2F8DB34762ull;
int tally(int only, Spawns out[kMostScripts]) {
    int scripts = 0;
    const WorldRef me = player();
    for (int kind = kPeds; kind <= kObjects; kind++) {
        const int n = only >= 0 && kind != only ? 0 : get_all(kind, nullptr, 0);
        if (n <= 0) continue;
        WorldRef* const all = static_cast<WorldRef*>(malloc(static_cast<size_t>(n) * sizeof(WorldRef)));
        if (!all) continue;
        int got = get_all(kind, all, n);
        if (got > n) got = n;
        for (int i = 0; i < got; i++) {
            if (same_entity(all[i], me) || !(ask(kIsMission, all[i].a, all[i].b)[0] & 0xff)) continue;
            const uint32_t thread = static_cast<uint32_t>(ask(kOwner, all[i].a, all[i].b)[0]);
            int at = 0;
            while (at < scripts && out[at].thread != thread) at++;
            if (!thread || at == kMostScripts) continue;
            if (at == scripts) out[scripts++] = {thread, static_cast<uint32_t>(ask(kNameOf, thread)[0]), 0, 0, 0};
            (kind == kCars ? out[at].vehicles : kind == kPeds ? out[at].peds : out[at].objects)++;
        }
        free(all);
    }
    return scripts;
}
int spawn_count(int kind, int* count, int* limit) {
    if (kind < kPeds || kind > kObjects || !tick_thread()) return 0;
    Spawns all[kMostScripts];
    const uint32_t me = static_cast<uint32_t>(ask(kThisThread)[0]);
    int mine = 0;
    for (int i = 0, n = tally(kind, all); i < n; i++)
        if (all[i].thread == me) mine = kind == kCars ? all[i].vehicles : kind == kPeds ? all[i].peds : all[i].objects;
    if (count) *count = mine;
    if (limit) *limit = kLimits[kind];
    return 1;
}
int spawn_counts(Spawns* out, int cap) {
    if (!tick_thread() || (cap > 0 && !out)) return -1;
    Spawns all[kMostScripts];
    const int n = tally(-1, all);
    for (int i = 0; i < n && i < cap; i++) out[i] = all[i];
    return n;
}

constexpr size_t kMostName = 64;
constexpr int kMostTags = 4096;
constexpr uint32_t kPruneMs = 1000;
struct Tag { WorldRef of; char owner[kMostName + 1]; };
Tag* g_tags;
int g_tag_count;
uint32_t g_pruned;

int tag_of(const WorldRef& e) {
    for (int i = 0; i < g_tag_count; i++)
        if (same_entity(g_tags[i].of, e)) return i;
    return -1;
}
void tag_drop(int i) { g_tags[i] = g_tags[--g_tag_count]; }
void prune() {
    for (int i = g_tag_count; i-- > 0;)
        if (!entity_there(g_tags[i].of)) tag_drop(i);
    g_pruned = host_ms();
}
int owner_set(WorldRef e, const char* owner) {
    if (!tick_thread() || text_size(owner, kMostName) > kMostName) return 0;
    const int have = tag_of(e);
    if (!owner || !*owner) return have >= 0 ? tag_drop(have), 1 : 0;
    if (!entity_there(e)) return 0;
    if (!g_tags) g_tags = static_cast<Tag*>(malloc(sizeof(Tag) * kMostTags));
    if (!g_tags) return 0;
    if (have < 0 && g_tag_count == kMostTags) prune();
    if (have < 0 && g_tag_count == kMostTags) return 0;
    Tag& t = g_tags[have >= 0 ? have : g_tag_count++];
    t.of = e;
    memcpy(t.owner, owner, strlen(owner) + 1);
    return 1;
}
int owner_get(WorldRef e, char* out, int cap) {
    give_text("", out, cap);
    const int i = tick_thread() ? tag_of(e) : -1;
    if (i < 0) return 0;
    if (!entity_there(e)) return tag_drop(i), 0;
    return give_text(g_tags[i].owner, out, cap);
}
int owned_by(const char* owner, WorldRef* out, int cap) {
    if (!tick_thread()) return 0;
    prune();
    int n = 0;
    for (int i = 0; i < g_tag_count; i++) {
        if (owner && *owner && strcmp(g_tags[i].owner, owner)) continue;
        if (out && n < cap) out[n] = g_tags[i].of;
        n++;
    }
    return n;
}

constexpr uint64_t kAirStart = 0x0B7E27F3006D85F6ull, kAirStrength = 0x3AB3C0C80248B363ull, kAirStop = 0x29CB6E04F1C0B50Dull, kAirNow = 0x6C1D4C2C58FAC6BDull;
int timecycle_set(uint32_t modifier, float strength) {
    constexpr int kTries = 10;
    if (!tick_thread() || !number(strength)) return 0;
    ask(kAirStart, modifier, 0.f), ask(kAirStrength, strength);
    for (int i = 0; i < kTries; i++) {
        thread_yield(0);
        if (static_cast<int32_t>(ask(kAirNow)[0]) >= 0) return 1;
    }
    return 0;
}
void timecycle_clear() { if (tick_thread()) ask(kAirStop), ask(kAirStrength, 1.f); }
int var_get(uint32_t var, float* value) { return value && air_get(var, value); }
int var_set(uint32_t var, float value) { return number(value) && air_set(var, value); }
void var_clear(uint32_t var) { air_clear(var); }

int script_list(uint32_t*, uint32_t*, int) { return -1; }
void* script_statics(uint32_t, uint32_t) { return nullptr; }
int script_call(uint32_t, uint32_t, const uint64_t*, int, uint64_t*, int) { return 0; }
int script_as(uint32_t, uint64_t, const uint64_t*, int, uint64_t*, int) { return 0; }

const Row kRows[] = {
    VP_ROW_AS("worldGetAll", get_all), VP_ROW_AS("poolCapacity", pool_capacity), VP_ROW_AS("scriptSpawnCount", spawn_count),
    VP_ROW_AS("scriptSpawnCounts", spawn_counts), VP_ROW_AS("entityOwnerSet", owner_set), VP_ROW_AS("entityOwnerGet", owner_get),
    VP_ROW_AS("entitiesOwnedBy", owned_by), VP_ROW_AS("timecycleSet", timecycle_set), VP_ROW_AS("timecycleClear", timecycle_clear),
    VP_ROW_AS("timecycleVarGet", var_get), VP_ROW_AS("timecycleVarSet", var_set), VP_ROW_AS("timecycleVarClear", var_clear),
    VP_ROW_AS("scriptList", script_list), VP_ROW_AS("scriptStatics", script_statics), VP_ROW_AS("scriptFunctionCall", script_call),
    VP_ROW_AS("scriptNativeAs", script_as),
};
bool can(const char* name) { return strcmp(name, "scriptList") && strcmp(name, "scriptStatics") && strcmp(name, "scriptFunctionCall") && strcmp(name, "scriptNativeAs"); }
void every_frame() {
    if (g_tag_count && host_ms() - g_pruned >= kPruneMs) prune();
    air_frame();
}
}

const Family kWorldFamily = {table_of(kRows), &can, &every_frame};

}
}
