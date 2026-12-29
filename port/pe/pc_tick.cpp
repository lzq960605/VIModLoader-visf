#include "pc_tick.h"

#include <string.h>

#include "../win32/pcimage.h"
#include "abi.h"
#include "host_api.h"
#include "pc_camera.h"
#include "pc_player.h"
#include "pc_script.h"
#include "thread.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint32_t kNumberAt = 0x40, kStateAt = 0x48, kNumber = 1;
struct Script { uint8_t bytes[0x800]; } g_script;
struct Data { uint64_t scripts, list[1], self; uint16_t count; uint8_t first; };
static_assert(sizeof(Data) <= kPcUpdateDataSize, "datos de la actualizacion");

uint64_t g_image;
bool g_running;

template <class T> T peek(uint64_t at) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(at), sizeof v);
    return v;
}
template <class T> void put(uint32_t rva, T v) { memcpy(reinterpret_cast<void*>(g_image + rva), &v, sizeof v); }
void aim(uint32_t at, uint32_t to, uint32_t end) { put(at, static_cast<int32_t>(to - end)); }
void aim(uint32_t at, uint32_t to) { aim(at, to, at + 4); }

struct Scope { uint64_t words[3], block; };
void enter(uint64_t script, uint64_t, Scope* scope, uint32_t) {
    if (scope) scope->block = script ? script : reinterpret_cast<uint64_t>(&g_script);
}
void leave(Scope* scope) {
    if (scope) scope->block = 0;
}
uint64_t find(uint32_t number) { return number == kNumber ? reinterpret_cast<uint64_t>(&g_script) : 0; }

bool changed() {
    return g_image && peek<int32_t>(g_image + kPcFrameCall + 1) != static_cast<int32_t>(kPcScriptUpdate - (kPcFrameCall + 5));
}
bool any_changed() { return changed() || pc_player_changed() || pc_camera_changed(); }
void run() {
    if (!thread_enter(thread_game())) return;
    host_runs_paused();
    while (!any_changed())
        if (!thread_yield(0)) return;
    logf("[pe] un mod se ha enganchado a %s", changed() ? "la actualizacion de guiones" : pc_player_changed() ? "PLAYER_PED_ID" : "la camara");
    do {
        if (changed()) reinterpret_cast<MsFn<void, void*>>(g_image + kPcFrameTask)(&g_script);
        if (pc_player_changed() && !host_in_pause()) pc_player_turn();
        if (!host_in_pause()) pc_camera_turn();
    } while (thread_yield(0));
}

constexpr uint32_t kPage = 0x1000, kSparePages = kPcSpareSize / kPage;
uint32_t g_spare[kSparePages];

}

void pc_tick_install(uint64_t image) {
    constexpr uint32_t u = kPcScriptUpdate, d = kPcUpdateData;
    g_image = image;
    const uint32_t number = kNumber;
    memcpy(g_script.bytes + kNumberAt, &number, sizeof number);

    const uint64_t script = reinterpret_cast<uint64_t>(&g_script);
    put(d + offsetof(Data, scripts), image + d + offsetof(Data, list));
    put(d + offsetof(Data, list), script);
    put(d + offsetof(Data, self), image + d + offsetof(Data, self));
    put(d + offsetof(Data, count), uint16_t{1}), put(d + offsetof(Data, first), uint8_t{0});
    pc_known(d, kPcUpdateDataSize);

    aim(u + 0x11, kPcNothing), aim(u + 0x16, kPcNothing);
    aim(u + 0x1C, d + offsetof(Data, first), u + 0x21), aim(u + 0x23, d + offsetof(Data, first), u + 0x28);
    aim(u + 0x2D, d + offsetof(Data, scripts)), aim(u + 0x35, d + offsetof(Data, count));
    put(u + 0x71, kNumberAt), put(u + 0x7A, kStateAt);
    aim(u + 0x114, kPcUpdateEnter), aim(u + 0x13B, kPcUpdateLeave);
    aim(kPcUpdateEnter + 0x22, kPcNothing), aim(kPcUpdateEnter + 0x2A, kPcUpdateFind);
    aim(kPcUpdateLeave + 0x0D, d + offsetof(Data, self));
    aim(kPcUpdateFind + 0x16, d);
    aim(kPcFrameCall + 1, u);
}

uint64_t pc_tick_call(PcCall which) {
    switch (which) {
    case PcCall::ScriptEnter: return reinterpret_cast<uint64_t>(&Ms<&enter>::call);
    case PcCall::ScriptLeave: return reinterpret_cast<uint64_t>(&Ms<&leave>::call);
    case PcCall::PlayerRef: return pc_player_call(which);
    case PcCall::ScriptFind: return reinterpret_cast<uint64_t>(&Ms<&find>::call);
    default: return 0;
    }
}

void pc_tick_watch() {
    static bool told;
    if (g_running || (g_running = host_start_script(&run)) || told) return;
    told = true;
    logf("[pe] no cabe el turno de los mods enganchados al juego");
}
void pc_tick_frame() {
    if (!g_running && any_changed()) pc_tick_watch();
    pc_camera_frame();
}

bool pc_tick_opens(uint64_t at, uint64_t n) {
    const uint64_t from = g_image + kPcFrameCall;
    return pc_player_opens(at, n) || pc_camera_opens(at, n) || (g_image && at >= from && n <= 5 && at + n <= from + 5);
}

void* pc_spare_take(uint64_t wanted, uint64_t n) {
    constexpr uint64_t kReach = 0x7fff0000;
    if (!g_image || !n || n > kPcSpareSize) return nullptr;
    const uint32_t pages = static_cast<uint32_t>((n + kPage - 1) / kPage);
    for (uint32_t free = 0, i = 0; i < kSparePages; i++) {
        free = g_spare[i] ? 0 : free + 1;
        if (free < pages) continue;
        const uint32_t first = i + 1 - pages;
        const uint64_t at = g_image + kPcSpare + uint64_t{first} * kPage;
        if (wanted && (at > wanted ? at - wanted : wanted - at) > kReach) return nullptr;
        for (uint32_t p = first; p <= i; p++) g_spare[p] = first + 1;
        return reinterpret_cast<void*>(at);
    }
    return nullptr;
}
bool pc_spare_give(const void* p) {
    const uint64_t offset = reinterpret_cast<uint64_t>(p) - (g_image + kPcSpare);
    if (!g_image || offset >= kPcSpareSize || offset % kPage) return false;
    const uint32_t first = static_cast<uint32_t>(offset / kPage);
    if (g_spare[first] != first + 1) return false;
    for (uint32_t i = first; i < kSparePages && g_spare[i] == first + 1; i++) g_spare[i] = 0;
    return true;
}
bool pc_spare_holds(uint64_t at, uint64_t n) {
    const uint64_t offset = at - (g_image + kPcSpare);
    if (!g_image || offset >= kPcSpareSize || n > kPcSpareSize - offset) return false;
    for (uint64_t p = offset / kPage; p <= (offset + (n ? n - 1 : 0)) / kPage; p++)
        if (!g_spare[p]) return false;
    return true;
}

}
}
