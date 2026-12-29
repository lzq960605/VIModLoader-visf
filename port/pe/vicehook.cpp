#include "host_api.h"
#include "pc_camera.h"
#include "pc_text.h"
#include "pc_world.h"
#include "pcimage.h"
#include "vicehook.h"
#include "../../host/core/tick.h"
#include "../../host/core/savehold.h"

extern "C" {
void nativeInit(uint64_t id);
void nativePush64(uint64_t v);
uint64_t* nativeCall();
int nativeExists(uint64_t id);
int spawnVehicle(uint64_t model, vp::pe::Vec3 pos, float heading, void* out);
int spawnObject(uint64_t model, vp::pe::Vec3 pos, void* out);
int spawnPed(uint64_t model, vp::pe::Vec3 pos, float heading, void* out);
void logLine(const char* s);
int gameInView();
void* getGameBase();
int phoneAppAdd(uint32_t id, uint64_t icon);
int phoneAppRemove(uint32_t id);
int phoneAppShown(uint32_t id);
int phoneHomeApps(uint32_t* out, int cap);
int phoneHomeStatus(uint32_t* ids, uint32_t* flags, int cap);
int phoneHomeGeneration();
uint32_t phoneFocusedApp();
int phoneScreenShow(int layer);
int phoneScreenOpen();
int eventSubscribe(void* module, const char* name, void (*handler)(const char*, const char*, void*), void* ctx);
int eventUnsubscribe(int id);
int eventEmit(const char* name, const char* json);
}

namespace vp {
namespace pe {
namespace {

constexpr int kScripts = 32;
using Main = MsFn<void>;
Main g_mains[kScripts];
uint32_t g_next, g_count;

void run_script() {
    if (g_next == g_count) return;
    Main const main = g_mains[g_next++ % kScripts];
    if (thread_enter(thread_game())) main();
}
void script_register(void*, Main main) {
    if (!main) return;
    if (g_count - g_next == kScripts || !host_start_script(&run_script)) return logf("[pe] no cabe otro guion");
    g_mains[g_count++ % kScripts] = main;
    module_note_script(reinterpret_cast<const void*>(main));
    if (clock_skipped_ms()) logf("[pe] arranque: %u ms de espera ahorrados", clock_skipped_ms());
    logf("[pe] guion registrado");
}
void script_unregister(void*) {}
void script_wait(uint32_t ms) { thread_yield(ms); }

constexpr uint64_t kMostMemory = 64ull << 20;
int mem_read(const void* from, void* to, uint64_t n) {
    if (!to || n == 0 || n > kMostMemory) return 0;
    const uint64_t at = pc_translate(reinterpret_cast<uint64_t>(from), n);
    if (!at || !host_readable(at, n)) return 0;
    memcpy(to, reinterpret_cast<const void*>(at), n);
    pc_world_read(at, to, n);
    return 1;
}
int mem_write(void* to, const void* from, uint64_t n) {
    const uint64_t p = reinterpret_cast<uint64_t>(to);
    if (!from || n == 0 || n > kMostMemory || pc_holds(p) || !host_writable(p, n)) return 0;
    memcpy(to, from, n);
    return 1;
}
using EventFn = MsFn<void, const char*, const char*, void*>;
struct Subscriber { EventFn fn; void* ctx; int id; };
Subscriber g_subscribers[8];
void on_event(const char* name, const char* json, void* at) {
    const Subscriber& s = *static_cast<const Subscriber*>(at);
    if (s.fn && thread_enter(thread_game())) s.fn(name, json, s.ctx);
}
int event_subscribe(void* module, const char* name, EventFn fn, void* ctx) {
    for (Subscriber& s : g_subscribers) {
        if (s.fn || !fn) continue;
        s = {fn, ctx, ::eventSubscribe(module, name, &on_event, &s)};
        if (s.id == 0) s.fn = nullptr;
        return s.id;
    }
    return 0;
}
int event_unsubscribe(int id) {
    for (Subscriber& s : g_subscribers)
        if (s.fn && s.id == id) return s.fn = nullptr, ::eventUnsubscribe(id);
    return 0;
}
int native_watch(uint64_t id, void*) { return logf("[pe] nativeWatch 0x%llx: no para las DLL", static_cast<unsigned long long>(id)), 0; }

int autosave_running() { return -1; }

constexpr uint32_t kMostParts = 1024;
int vehicle_parts(WorldRef vehicle, uint32_t* out, int cap) {
    static VehiclePart now[kMostParts];
    VehicleParts info;
    if (!world_vehicle_parts(world_vehicle(vehicle), &info, now, kMostParts)) return -1;
    for (uint32_t i = 0; out && i < info.count && static_cast<int>(i) < cap; i++) out[i] = now[i].item;
    return static_cast<int>(info.count);
}
int add_vehicle_part(WorldRef vehicle, uint32_t part) { return world_vehicle_add(world_vehicle(vehicle), part); }
int remove_vehicle_part(WorldRef vehicle, uint32_t part) { return world_vehicle_remove(world_vehicle(vehicle), part); }
int part_fits(WorldRef vehicle, uint32_t part) { return world_vehicle_takes(world_vehicle(vehicle), part) ? 1 : -1; }

const Row kRows[] = {
    VP_ROW_AS("scriptRegister", script_register), VP_ROW_AS("scriptRegisterAdditionalThread", script_register),
    VP_ROW_AS("scriptUnregister", script_unregister), VP_ROW_AS("scriptWait", script_wait), VP_ROW_AS("nativeInit", ::nativeInit),
    VP_ROW_AS("nativePush64", text_push), VP_ROW_AS("nativeCall", text_call), VP_ROW_AS("nativeExists", ::nativeExists),
    VP_ROW_AS("spawnVehicle", ::spawnVehicle), VP_ROW_AS("spawnObject", ::spawnObject), VP_ROW_AS("spawnPed", ::spawnPed),
    VP_ROW_AS("logLine", ::logLine), VP_ROW_AS("autosaveRunning", autosave_running), VP_ROW_AS("gameInView", ::gameInView),
    VP_ROW_AS("getGameBase", ::getGameBase), VP_ROW_AS("memRead", mem_read), VP_ROW_AS("memWrite", mem_write), VP_ROW_AS("phoneAppAdd", ::phoneAppAdd),
    VP_ROW_AS("phoneAppRemove", ::phoneAppRemove), VP_ROW_AS("phoneAppShown", ::phoneAppShown), VP_ROW_AS("phoneHomeApps", ::phoneHomeApps),
    VP_ROW_AS("phoneHomeStatus", ::phoneHomeStatus), VP_ROW_AS("phoneHomeGeneration", ::phoneHomeGeneration),
    VP_ROW_AS("phoneFocusedApp", ::phoneFocusedApp), VP_ROW_AS("phoneScreenShow", ::phoneScreenShow), VP_ROW_AS("phoneScreenOpen", ::phoneScreenOpen),
    VP_ROW_AS("eventSubscribe", event_subscribe), VP_ROW_AS("eventUnsubscribe", event_unsubscribe), VP_ROW_AS("eventEmit", ::eventEmit),
    VP_ROW_AS("nativeWatch", native_watch), VP_ROW_AS("getVehicleParts", vehicle_parts), VP_ROW_AS("addVehiclePart", add_vehicle_part),
    VP_ROW_AS("removeVehiclePart", remove_vehicle_part), VP_ROW_AS("vehicleModFits", part_fits), VP_ROW_AS("holdGameSaves", saves_hold),
    VP_ROW_AS("dropHeldSaves", saves_drop), VP_ROW_AS("cameraViewMode", pc_camera_mode), VP_ROW_AS("cameraViewModeSet", pc_camera_mode_set),
};
const Family kBaseFamily = {table_of(kRows), nullptr, nullptr};
const Family* const kFamilies[] = {&kBaseFamily, &kInputFamily, &kAboutFamily, &kMenuFamily, &kDrawFamily, &kWorldFamily, &kItemsFamily,
                                   &kPedFamily, &kCarFamily, &kMapFamily, &kStateFamily, &kHudFamily, &kFieldFamily, &kSoundFamily, &kConfigFamily, &kRayFamily,
                                   &kPoseFamily, &kAbsentFamily};
constexpr int kMostRows = 400;
Row g_rows[kMostRows];
Table g_table;

const Family* family_of(const char* name) {
    for (const Family* f : kFamilies)
        if (find_row(f->table, name)) return f;
    return nullptr;
}

}

int vicehook_can(const char* name) {
    const Family* const f = name ? family_of(name) : nullptr;
    return !f ? -1 : !f->can || f->can(name) ? 1 : 0;
}
void vicehook_frame() {
    static uint64_t last = ~0ull;
    if (last == frame()) return;
    last = frame();
    for (const Family* f : kFamilies)
        if (f->frame) f->frame();
}
const Table* vicehook_table() {
    if (g_table.count) return &g_table;
    size_t n = 0;
    for (const Family* f : kFamilies)
        for (size_t i = 0; i < f->table.count && n < kMostRows; i++) g_rows[n++] = f->table.rows[i];
    g_table = {g_rows, n};
    return &g_table;
}

bool tick_thread() { return in_tick(); }
size_t text_size(const char* s, size_t most) {
    size_t n = 0;
    while (s && n <= most && s[n]) n++;
    return n;
}
int give_text(const char* s, char* out, int cap) {
    const size_t whole = strlen(s);
    if (!out || cap <= 0) return static_cast<int>(whole);
    size_t n = whole < static_cast<size_t>(cap) ? whole : static_cast<size_t>(cap) - 1;
    while (n < whole && n > 0 && (s[n] & 0xC0) == 0x80) n--;
    memcpy(out, s, n), out[n] = 0;
    return static_cast<int>(whole);
}
char* keep_text(const char* s) {
    const size_t n = strlen(s) + 1;
    char* const mine = static_cast<char*>(malloc(n));
    if (mine) memcpy(mine, s, n);
    return mine;
}
Text& Text::operator<<(const char* more) {
    const size_t add = strlen(more);
    if (n + add + 1 > room) {
        const size_t want = (n + add + 1) * 2;
        char* const bigger = static_cast<char*>(malloc(want));
        if (!bigger) return *this;
        if (s) memcpy(bigger, s, n);
        free(s);
        s = bigger, room = want;
    }
    memcpy(s + n, more, add + 1);
    n += add;
    return *this;
}
Text& Text::operator<<(int64_t v) {
    char digits[24];
    snprintf(digits, sizeof digits, "%lld", static_cast<long long>(v));
    return *this << digits;
}
uint64_t* native_run(uint64_t id, const uint64_t* cells, int n) {
    ::nativeInit(id);
    for (int i = 0; i < n; i++) ::nativePush64(cells[i]);
    return ::nativeCall();
}
bool entity_there(WorldRef e) { return (e.a || e.b) && (ask(0xD1F0E9882BD42914ull, e.a, e.b)[0] & 0xff); }
WorldRef player() {
    const uint64_t* const r = ask(0x6471F11FF69D8A77ull);
    return {r[0], r[1]};
}

}
}
