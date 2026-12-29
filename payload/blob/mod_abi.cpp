#include <stdint.h>
#include <string.h>

#include "all_natives.h"
#include "asked.h"
#include "../head.h"
#include "host_pad.h"
#include "images.h"
#include "keys.h"
#include "menu.h"
#include "notify.h"
#include "overlay.h"
#include "shapes.h"
#include "sheets.h"
#include "pad.h"
#include "padgate.h"
#include "pckeys.h"
#include "spaced.h"
#include "probe.h"
#include "spawn.h"
#include "spawn_ahead.h"
#include "tick.h"

extern "C" {
void logLine(const char* s);
void vp_impl_nativeInit(uint64_t a0);
void vp_impl_nativePush64(uint64_t a0);
uint64_t* vp_impl_nativeCall(void);
}

namespace {
struct Vec3Cells { float x, y, z, w; };

char* put(char* p, const char* s) {
    while (*s) *p++ = *s++;
    return p;
}
char* put_number(char* p, uint64_t v, uint32_t base) {
    char digits[24];
    int n = 0;
    do digits[n++] = "0123456789abcdef"[v % base]; while (v /= base);
    while (n > 0) *p++ = digits[--n];
    return p;
}

constexpr uint64_t kModelInGame = 0x8E930071290C4928ull;
constexpr uint64_t kModelLoaded = 0x622A2E49ED7C4747ull;
constexpr uint64_t kModelValid = 0xF848F103C6D37271ull;
constexpr uint64_t kRequestModel = 0x9DB903CF05D701C5ull;
bool is_true(uint64_t native, uint64_t model) {
    vp_impl_nativeInit(native);
    vp_impl_nativePush64(model);
    const uint64_t* const r = vp_impl_nativeCall();
    return r && static_cast<uint32_t>(r[0]) != 0;
}

void note_spawn(const char* what, uint64_t model, bool ok, uint32_t took) {
    constexpr uint32_t kGroup = 25;
    static uint32_t made, frames, slowest;
    const vp::SpawnDebug d = vp::spawn_debug();
    char line[200];
    char* p = put(line, "[spawn] ");
    if (!ok) {
        p = put(put_number(put(put(p, what), " 0x"), model, 16), ": no sale, motivo ");
        p = put(put_number(p, static_cast<uint32_t>(d.error), 10), ", estado ");
        p = put(put_number(p, d.object[2] >> 16 & 0xff, 10), ", frames ");
        p = put(put_number(p, d.frames, 10), is_true(kModelInGame, model) ? ", esta en el juego" : ", NO esta en el juego");
        p = put(p, is_true(kModelValid, model) ? ", valido" : ", NO valido");
        p = put(p, is_true(kModelLoaded, model) ? ", cargado" : ", sin cargar");
    } else {
        frames += took;
        if (took > slowest) slowest = took;
        if (++made < kGroup) return;
        p = put(put_number(p, made, 10), " creadas, frames de media ");
        p = put(put_number(p, frames / made, 10), ", la mas lenta ");
        p = put_number(p, slowest, 10);
        const vp::AheadStats a = vp::ahead_stats();
        p = put_number(put(p, "; por adelantado "), a.given, 10);
        p = put_number(put(p, ", borradas "), a.deleted, 10);
        made = frames = slowest = 0;
    }
    *p = '\0';
    logLine(line);
}

bool load_refused(uint64_t model) {
    constexpr int kTried = 32;
    constexpr int kLoadFrames = 90;
    static uint64_t tried[kTried];
    static int count;
    if (vp::spawn_debug().error != vp::SpawnError::Refused || is_true(kModelLoaded, model)) return false;
    if (!is_true(kModelInGame, model)) return vp::sheet_wanted(model), false;
    for (int i = 0; i < count && i < kTried; i++)
        if (tried[i] == model) return false;
    tried[count++ % kTried] = model;
    vp_impl_nativeInit(kRequestModel);
    vp_impl_nativePush64(model);
    vp_impl_nativePush64(0);
    vp_impl_nativeCall();
    for (int i = 0; i < kLoadFrames; i++) {
        if (is_true(kModelLoaded, model)) return logLine("[spawn] cargado a mano: lo intento otra vez"), true;
        if (!vp::vpHostWait()) return false;
    }
    return logLine("[spawn] pedido a mano y no se carga"), false;
}

bool given(uint32_t kind, uint64_t model, const vp::EntityRef& e, void* out, bool ok, uint64_t started) {
    static const char* const kNames[] = {"", "coche", "objeto", "persona"};
    if (out) memcpy(out, &e, sizeof e);
    if (ok) vp::probe_made(kind, model, e);
    note_spawn(kNames[kind], model, ok, static_cast<uint32_t>(vp::frame() - started));
    return ok;
}
}

extern "C" {
void vp_impl_scriptRegister(uint64_t a0, void* a1);
void vp_impl_scriptUnregister(uint64_t a0);
void vp_impl_scriptWait(uint64_t a0);
int vp_impl_menuPageAdd(uint64_t a0, void* a1);
int vp_impl_menuItemAdd(uint64_t a0, void* a1);
void vp_impl_nativeInit(uint64_t a0);
void vp_impl_nativePush64(uint64_t a0);
uint64_t* vp_impl_nativeCall(void);
void vp_impl_showNotification(void* a0);

void scriptRegister(void* m, void (*main)()) { vp_impl_scriptRegister((uint64_t)m, (void*)main); }
void scriptUnregister(void* m) { vp_impl_scriptUnregister((uint64_t)m); }
void scriptWait(uint32_t ms) {
    vp::ui::layer_end();
    vp_impl_scriptWait(ms);
}
int menuPageAdd(void* m, const char* t) { return vp_impl_menuPageAdd((uint64_t)m, (void*)t); }
int menuItemAdd(int page, const void* item) { return vp_impl_menuItemAdd((uint64_t)page, (void*)item); }
void nativeInit(uint64_t id) { vp_impl_nativeInit(id); }
void nativePush64(uint64_t v) { vp_impl_nativePush64(v); }
uint64_t* nativeCall() { return vp_impl_nativeCall(); }
void showNotification(const char* s) { if (s) vp_impl_showNotification((void*)s); }
int nativeExists(uint64_t id) { return vp::any_native_va(id) != 0; }

int spawnVehicle(uint64_t model, Vec3Cells pos, float heading, void* out) {
    vp::EntityRef e{};
    const uint64_t started = vp::frame();
    bool ok = vp::spawn_vehicle(model, &pos.x, heading, &e);
    if (!ok && load_refused(model)) ok = vp::spawn_vehicle(model, &pos.x, heading, &e);
    return given(VP_THING_CAR, model, e, out, ok, started);
}
int spawnObject(uint64_t model, Vec3Cells pos, void* out) {
    vp::EntityRef e{};
    const uint64_t started = vp::frame();
    bool ok = vp::spawn_object(model, &pos.x, &e);
    if (!ok && load_refused(model)) ok = vp::spawn_object(model, &pos.x, &e);
    return given(VP_THING_OBJECT, model, e, out, ok, started);
}
int spawnPed(uint64_t model, Vec3Cells pos, float heading, void* out) {
    vp::EntityRef e{};
    const uint64_t started = vp::frame();
    bool ok = vp::ahead_ped(model, &pos.x, heading, &e);
    if (!ok && load_refused(model)) ok = vp::spawn_ped(model, &pos.x, heading, &e);
    return given(VP_THING_PED, model, e, out, ok, started);
}

extern __attribute__((visibility("hidden"))) VpHead g_head;
extern __attribute__((visibility("hidden"))) char vp_log_text[VP_LOG_SIZE];

void logLine(const char* s) {
    if (!s) return;
    uint64_t at = g_head.log_total;
    for (; *s; s++) vp_log_text[at++ % VP_LOG_SIZE] = *s;
    vp_log_text[at++ % VP_LOG_SIZE] = '\n';
    __atomic_store_n(&g_head.log_total, at, __ATOMIC_RELEASE);
}

void drawRect(float x, float y, float w, float h, uint32_t rgba) {
    vp::ui::asked(vp::ui::Ask::Rect, 0, 0, rgba, x, y, w, h);
    vp::ui::overlay_rect(x, y, w, h, rgba);
}
void drawText(const char* s, float x, float y, float size, uint32_t rgba, int align) {
    if (!s) return;
    char shown[256];
    if (!vp::spaced_one(s) || !vp::spaced_drawn(s, x, y, size)) s = vp::pckeys_text(s, shown, sizeof shown);
    vp::ui::asked(vp::ui::Ask::Text, 0, align, rgba, x, y, 0.f, size, s, s ? static_cast<uint32_t>(strlen(s)) : 0);
    vp::ui::overlay_text(s, x, y, size, rgba, align);
}
void drawPoly(const float* xy, int n, uint32_t rgba) {
    vp::ui::asked(vp::ui::Ask::Poly, n, 0, rgba, 0.f, 0.f, 0.f, 0.f, xy, xy && n > 0 ? static_cast<uint32_t>(n) * 8 : 0);
    vp::ui::shape_poly(xy, n, rgba);
}
void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    vp::ui::asked(vp::ui::Ask::Line, 0, 0, rgba, x1, y1, x2, y2, &width, sizeof width);
    vp::ui::shape_line(x1, y1, x2, y2, width, rgba);
}
void preloadTextures(const int* ids, int n) {
    for (int i = 0; ids && i < n; i++) vp::ui::image_prepare(ids[i]);
}
int createTexture(const char* path) {
    const int id = path ? vp::ui::image_open(path) : -1;
    if (path) vp::ui::asked(vp::ui::Ask::Name, id, 0, 0, 0.f, 0.f, 0.f, 0.f, path, static_cast<uint32_t>(strlen(path)));
    return id;
}
void drawImage(int id, float x, float y, float w, float h, float opacity) {
    vp::ui::asked(vp::ui::Ask::Image, id, 0, 0, x, y, w, h, &opacity, sizeof opacity);
    vp::ui::overlay_image(id, x, y, w, h, opacity);
}
void blockGameInput(uint32_t what) {
    constexpr uint32_t kKeyboard = 1, kPadNav = 2;
    if (what & kKeyboard) vp::keys_note_keyboard();
    if (!(what & kPadNav)) return;
    vp::keys_note_blocked();
    vp::padgate_hide(vp::kPadArrows | vp::kPadCross | vp::kPadCircle);
}
void keyboardHandlerRegister(void* fn) { vp::keys_set_handler(reinterpret_cast<vp::KeyHandler>(fn)); }
void keyboardHandlerUnregister(void*) { vp::keys_set_handler(nullptr); }
#ifndef VP_HAS_WIN32
void* getGameBase() { return nullptr; }
#endif
uint32_t getGameVersion() { return 0; }
uint32_t getHookVersion() { return 0x002300; }

struct VhPadCells { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
int getPadState(void* out) {
    if (!out) return 0;
    static const struct { uint32_t game; uint16_t x; } kMap[] = {
        {0x1000, 0x0001}, {0x4000, 0x0002}, {0x8000, 0x0004}, {0x2000, 0x0008},
        {0x800, 0x0010}, {0x100, 0x0020}, {0x200, 0x0040}, {0x400, 0x0080},
        {0x4, 0x0100}, {0x8, 0x0200}, {0x40, 0x1000}, {0x20, 0x2000}, {0x80, 0x4000}, {0x10, 0x8000}};
    const uint32_t now = vp::pad_physical();
    VhPadCells p{};
    for (const auto& m : kMap)
        if (now & m.game) p.buttons |= m.x;
    const volatile float* axis = reinterpret_cast<const volatile float*>(VP_PAD_AXES);
    auto stick = [](float v) { return static_cast<int16_t>((v < -1.f ? -1.f : v > 1.f ? 1.f : v) * 32767.f); };
    p.lx = stick(axis[0]), p.ly = stick(-axis[1]);
    p.rx = stick(axis[2]), p.ry = stick(-axis[3]);
    p.lt = now & 0x1 ? 255 : 0;
    p.rt = now & 0x2 ? 255 : 0;
    memcpy(out, &p, sizeof p);
    return 1;
}
}
