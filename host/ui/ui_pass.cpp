#include "ui_pass.h"

#include <stddef.h>
#include <string.h>

#include "spawn.h"
#include "watch.h"

namespace vp {
namespace ui {
namespace {

constexpr size_t kPhaseSize = 0x770, kCameraSize = 0x730;
constexpr int64_t kTlsDraw = -0x28;
constexpr uint64_t kSection = 8;
constexpr uint64_t kSectionNode = 0x12108;
constexpr uint32_t kScriptsSection = 0x12;

struct Target {
    uint64_t view;
    uint64_t depth;
    int32_t id;
    uint8_t flags;
    uint8_t pad[3];
};
static_assert(sizeof(Target) == 0x18, "forma leida en el codigo del juego");

struct alignas(64) Phase {
    uint8_t base[kPhaseSize];
    uint8_t camera[kCameraSize];
    Target* targets;
    uint32_t unknown;
    uint32_t count;
};
static_assert(offsetof(Phase, camera) == 0x770 && offsetof(Phase, targets) == 0xea0 && offsetof(Phase, count) == 0xeac,
              "forma leida en el codigo del juego");

using PassFn = void (*)(void* phase);

constexpr uint32_t kCopies = 4;
constexpr size_t kPhaseHead = offsetof(Phase, targets);
alignas(64) uint8_t g_phases[kCopies][kPhaseHead];
uint32_t g_captured;

PassGame g_game;
TargetView g_view;
int32_t g_target;
uint32_t g_age;
constexpr uint32_t kMaxAge = 10;

template <typename T> T at(uint64_t p) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(p), sizeof v);
    return v;
}
void put_u32(uint64_t p, uint32_t v) { memcpy(reinterpret_cast<void*>(p), &v, sizeof v); }

void repeat_scripts(uint64_t view, int32_t id) {
    const uint32_t captured = __atomic_load_n(&g_captured, __ATOMIC_ACQUIRE);
    const uint64_t draw = at<uint64_t>(thread_base() + static_cast<uint64_t>(kTlsDraw));
    if (!draw || !captured) return;
    Target targets[] = {{0, 0, 0, 0, {}}, {view, view, id, 0, {}}};
    Phase phase;
    memcpy(&phase, g_phases[(captured - 1) % kCopies], kPhaseHead);
    phase.targets = targets;
    phase.unknown = 0;
    phase.count = sizeof targets / sizeof targets[0];

    const uint64_t node = at<uint64_t>(draw + kSectionNode);
    const uint32_t section = at<uint32_t>(draw + kSection), node_section = node ? at<uint32_t>(node + kSection) : 0;
    put_u32(draw + kSection, kScriptsSection);
    reinterpret_cast<PassFn>(watch_original(g_game.scripts))(&phase);
    put_u32(draw + kSection, section);
    if (node) put_u32(node + kSection, node_section);
}

void on_scripts_pass(void* phase) {
    const uint32_t captured = __atomic_load_n(&g_captured, __ATOMIC_RELAXED);
    memcpy(g_phases[captured % kCopies], phase, kPhaseHead);
    __atomic_store_n(&g_captured, captured + 1, __ATOMIC_RELEASE);
    reinterpret_cast<PassFn>(watch_original(g_game.scripts))(phase);
}

void on_ui_pass(void* phase) {
    reinterpret_cast<PassFn>(watch_original(g_game.ui))(phase);
    const int32_t id = __atomic_load_n(&g_target, __ATOMIC_ACQUIRE);
    const bool alive = id && __atomic_fetch_add(&g_age, 1, __ATOMIC_ACQ_REL) < kMaxAge;
    const uint64_t view = alive && g_view ? g_view(id) : 0;
    if (view) repeat_scripts(view, id);
}

}

void ui_pass_install(const PassGame& game, TargetView view) {
    g_game = game;
    g_view = view;
}

bool ui_pass_ready() {
    if (!g_game.scripts || !g_game.ui) return false;
    const bool scripts = watch_function(g_game.scripts, reinterpret_cast<uint64_t>(&on_scripts_pass)) == kWatchOn;
    return scripts && watch_function(g_game.ui, reinterpret_cast<uint64_t>(&on_ui_pass)) == kWatchOn;
}

void ui_pass_repeat(int32_t id) {
    __atomic_store_n(&g_age, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_target, id, __ATOMIC_RELEASE);
}

void ui_pass_reset() {
    g_game = PassGame{};
    g_view = nullptr;
    g_target = 0;
    g_age = 0;
    g_captured = 0;
}

}
}
