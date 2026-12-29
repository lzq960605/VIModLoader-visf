#include "pc_camera.h"

#include <string.h>

#include "../../host/core/camera.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "host_api.h"
#include "pc_script.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
uint32_t clock_ms();
namespace {

constexpr uint32_t kCallSize = 5, kSlots = 6, kUpdateSlot = 5;
constexpr uint32_t kOpenSize = 9;
constexpr uint32_t kNumbersAt = 0x80;
constexpr uint32_t kFields[] = {kCameraOnce, kCameraRequest};
constexpr int kFieldCount = 2, kRequest = 1;

uint64_t g_image;
bool g_used;
uint64_t g_component;
struct alignas(16) Copy { uint8_t bytes[kCameraSize]; } g_copies[2];
int g_now;
int32_t g_seen[kFieldCount];

struct Asked { int32_t want = kViewNone, saved = kViewNone; bool wrote = false, restoring = false; uint32_t since = 0; } g_asked;

int32_t get(uint32_t field) { int32_t v; memcpy(&v, g_copies[g_now].bytes + field, sizeof v); return v; }
void set(uint32_t field, int32_t v) { memcpy(g_copies[g_now].bytes + field, &v, sizeof v); }
void set_functions(uint64_t v) { memcpy(g_copies[g_now].bytes, &v, sizeof v); }

bool may_tell() {
    constexpr int kMost = 60;
    static int told;
    return told < kMost && ++told;
}

void give() {
    for (int i = 0; i < kFieldCount; i++) {
        const int32_t asked = get(kFields[i]);
        if (asked == g_seen[i] || !camera_ask(g_component, kFields[i], g_seen[i], asked)) continue;
        if (may_tell()) logf("[pe] camara: se pide la vista %d (antes %d)%s", asked, g_seen[i], i == kRequest ? "" : ", un frame");
        g_seen[i] = asked;
    }
}
void take() {
    const int32_t before = get(kCameraMode);
    memcpy(g_copies[g_now].bytes + kNumbersAt, reinterpret_cast<const void*>(g_component + kNumbersAt), kCameraSize - kNumbersAt);
    for (int i = 0; i < kFieldCount; i++) g_seen[i] = get(kFields[i]);
    if (get(kCameraMode) != before && may_tell()) logf("[pe] camara: el juego pasa de la vista %d a la %d", before, get(kCameraMode));
}
void change_to(uint64_t component) {
    set_functions(0);
    if (g_component) g_now ^= 1;
    g_component = component;
    if (component) {
        memcpy(g_copies[g_now].bytes + kCameraMode, reinterpret_cast<const void*>(component + kCameraMode), sizeof(int32_t));
        set_functions(g_image + kPcCameraFunctions);
    }
    if (!may_tell()) return;
    if (component) logf("[pe] camara: componente %llx, vista %d", static_cast<unsigned long long>(component), get(kCameraMode));
    else logf("[pe] camara: el juego ya no tiene el componente");
}

void asked_frame() {
    constexpr uint32_t kRestoreMs = 3000;
    Asked& a = g_asked;
    if (a.want != kViewNone) {
        if (!a.wrote) a.saved = get(kCameraRequest), a.wrote = true;
        set(kCameraRequest, a.want);
    } else if (a.restoring) {
        const bool done = get(kCameraMode) == kViewThird || clock_ms() - a.since > kRestoreMs;
        set(kCameraRequest, done ? a.saved : kViewThird);
        if (done) a = {};
    }
}

}

void pc_camera_install(uint64_t image) {
    g_image = image;
    const uint64_t at = image + kPcCameraFunctions;
    for (uint32_t i = 0; i < kSlots; i++) {
        const uint64_t function = image + (i == kUpdateSlot ? kPcCameraUpdate : kPcNothing);
        memcpy(reinterpret_cast<void*>(at + i * sizeof function), &function, sizeof function);
    }
    pc_known(kPcCameraFunctions, kSlots * 8);
}

bool pc_camera_changed() {
    if (!g_image) return false;
    int32_t now;
    memcpy(&now, reinterpret_cast<const void*>(g_image + kPcCameraCall + 1), sizeof now);
    return now != static_cast<int32_t>(kPcCameraSwitch - (kPcCameraCall + kCallSize));
}
bool pc_camera_opens(uint64_t at, uint64_t n) {
    const uint64_t from = g_image + kPcCameraCall;
    return g_image && at >= from && n <= kOpenSize && at + n <= from + kOpenSize;
}

void pc_camera_frame() {
    if (!g_used && !(g_used = pc_camera_changed())) return;
    const uint64_t component = camera_component(&host_readable);
    if (component != g_component) change_to(component);
    else if (component) give();
    if (!component) return;
    take();
    asked_frame();
    give();
}

void pc_camera_turn() {
    if (g_component && pc_camera_changed()) reinterpret_cast<MsFn<void, void*>>(g_image + kPcCameraUpdate)(&g_copies[g_now]);
}

int pc_camera_mode() {
    if (!camera_known()) return -2;
    if (!g_used) g_used = true, pc_camera_frame();
    return g_component ? get(kCameraMode) : -1;
}
int pc_camera_mode_set(int view) {
    if (view != kViewNone && view != kViewThird && view != kViewFirst) return logf("[pe] cameraViewModeSet: no hay vista %d", view), 0;
    if (!camera_known()) return 0;
    if (view == kViewNone) {
        g_asked.restoring = g_asked.wrote, g_asked.since = clock_ms();
    } else {
        g_used = true, g_asked.restoring = false;
    }
    g_asked.want = view;
    return 1;
}

}
}
