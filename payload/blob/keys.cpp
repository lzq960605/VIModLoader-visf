#include "keys.h"

#include "controls.h"
#include "host_api.h"
#include "keyask.h"
#include "notify.h"
#include "pad.h"
#include "padgate.h"
#include "pckeys.h"
#include "pcwords.h"
#include "spaced.h"
#include "tick.h"
#include "touchmouse.h"
#include "typing.h"

extern "C" {
void logLine(const char* text);
int snprintf(char* out, unsigned long n, const char* format, ...);
}

namespace vp {
namespace {
struct Key { uint32_t bit, vk; };
constexpr Key kKeys[] = {
    {0x40, 0xC3}, {0x20, 0xC4}, {0x80, 0xC5}, {0x10, 0xC6},
    {0x8, 0xC7}, {0x4, 0xC8}, {0x1, 0xC9}, {0x2, 0xCA},
    {0x1000, 0xCB}, {0x4000, 0xCC}, {0x8000, 0xCD}, {0x2000, 0xCE},
    {0x800, 0xCF}, {0x100, 0xD0}, {0x200, 0xD1}, {0x400, 0xD2}};
constexpr uint32_t kBlockedMs = 500;

KeyHandler g_handler;
bool (*g_muted)();
uint32_t g_told;
uint32_t g_before;
uint32_t g_blocked_at;
bool g_typed;
uint32_t g_typed_at;
bool g_blocked;
bool g_panel_long, g_panel_was;

bool g_polled;
uint16_t g_down;
uint16_t g_pressed[2];
void tell_pc_key(int i, bool up) {
    const uint16_t bit = static_cast<uint16_t>(1u << i);
    g_down = static_cast<uint16_t>(up ? g_down & ~bit : g_down | bit);
    if (!up) g_pressed[0] |= bit, g_pressed[1] |= bit;
    if (g_handler) g_handler(pckey(i).vk, 1, 0, 0, 0, up, up);
    if (g_handler && keyask_extra(i)) g_handler(keyask_extra(i), 1, 0, 0, 0, up, up);
}
void new_keys() {
    keyask_listened(g_handler != nullptr);
    const uint16_t fresh = keyask_frame();
    for (int i = 0; i < kPcKeyCount; i++) {
        if (!(fresh >> i & 1)) continue;
        const uint32_t vk = keyask_extra(i);
        char name[24], line[80];
        keyask_name(vk, name, sizeof name);
        snprintf(line, sizeof line, "[teclas] un mod usa %s: %s", name, pckey(i).shown);
        logLine(line);
        if (keyask_moves(vk)) continue;
        snprintf(line, sizeof line, "%s = %s", name, pckey(i).shown);
        ui::notify(line);
    }
}
constexpr uint32_t kCtrl = 0x11;
constexpr uint32_t kMouseButtons = kPadL2 | kPadR2;
void pc_keys(bool muted, bool mouse) {
    if (!g_handler && !g_polled) return;
    const uint32_t raw = mouse ? pad_raw() & ~kMouseButtons : pad_raw();
    const uint32_t now = (raw & ~kPadPanel) | (padgate_hidden() & kPadPanel);
    uint16_t down = 0, up = 0;
    if (muted || tick_after_stall()) {
        up = pckeys_forget(now);
    } else {
        const PcKeysFrame f = pckeys_frame(now, tick_ms());
        down = f.down, up = f.up;
        padgate_hide(f.hide);
        pad_take(f.take);
        if (f.panel && !mouse && (now & kPadPanel) && keys_mod_has_keyboard()) g_panel_long = true;
        else if (f.panel && !mouse) pad_give(kPadPanel), padgate_press(kPadPanel);
    }
    for (int i = 0; i < kPcKeyCount; i++) {
        if (up >> i & 1) tell_pc_key(i, true);
        if (down >> i & 1) tell_pc_key(i, false);
    }
}

const volatile uint8_t* g_touch;
bool (*g_mouse_wanted)();
void (*g_mouse_moved)(const HostMouse&);
uint32_t g_held;
void tell_typed(uint32_t vk, bool up) { if (g_handler) g_handler(vk, 1, 0, 0, 0, up, up); }
uint32_t g_shortcut;
uint32_t shortcut_frame(uint32_t held) {
    g_shortcut &= held;
    if (!touchmouse_awake() || !(held & kPadL2)) return 0;
    const uint32_t shown = pcword_shortcuts(), mine = (shown & kPcUndo ? kPadL1 : 0u) | (shown & kPcRedo ? kPadR1 : 0u), fresh = held & ~g_held & mine;
    g_shortcut |= fresh;
    return fresh & kPadL1 ? 'Z' : fresh ? 'Y' : 0;
}
void mouse_frame(bool on) {
    if (!on) {
        typing_combo(0, &tell_typed), g_shortcut = 0;
        if (touchmouse_awake()) g_mouse_moved({0, 0, 0, false, false, false, false, true, false});
        touchmouse_forget();
        return;
    }
    const uint32_t held = pad_raw() | padgate_hidden();
    typing_combo(shortcut_frame(held), &tell_typed);
    const uint32_t fresh = held & ~g_held & ~(kPadPanel | g_shortcut | (touchmouse_awake() ? kMouseButtons : 0));
    const Touch t = touch_read(g_touch);
    g_held = held;
    const bool chord = pckeys_chord();
    if (!touchmouse_wake(t, (held & kPadPanel) != 0, chord)) return;
    padgate_hide(kPadPanel | kMouseButtons | g_shortcut);
    pad_take(kPadPanel | kMouseButtons | g_shortcut);
    const Mouse m = touchmouse_frame(t, (held & kPadPanel) != 0, chord || fresh, tick_ms());
    const bool leaves = fresh && !m.touched;
    const uint32_t mine = leaves ? 0 : held;
    g_mouse_moved({m.dx, m.dy, m.wheel, m.left, m.right || (mine & kPadR2), m.touched, fresh != 0, false, (mine & kPadL2) && !typing_down(kCtrl)});
    if (leaves) touchmouse_forget();
}

bool g_writing;
void write_frame(uint32_t fresh, bool menu) {
    const bool panel = g_panel_long && !g_panel_was;
    g_panel_was = g_panel_long, g_panel_long = false;
    if (menu) return;
    g_writing = typing_frame({fresh, keys_mod_has_input(), panel}, &tell_typed);
    if (!g_writing) return;
    padgate_hide(~0u);
    pad_take(~0u);
}
}

void keys_set_mouse(bool (*wanted)(), void (*moved)(const HostMouse&)) { g_mouse_wanted = wanted, g_mouse_moved = moved; }
void keys_set_touch(const volatile uint8_t* touch) { g_touch = touch; }
void keys_set_handler(KeyHandler h) { g_handler = h; }
void keys_set_muted(bool (*muted)()) { g_muted = muted; }
void keys_note_blocked() { g_blocked = true, g_blocked_at = tick_ms(); }
void keys_note_keyboard() { g_typed = true, g_typed_at = tick_ms(); }
bool keys_mod_has_keyboard() { return g_typed && tick_ms() - g_typed_at < kBlockedMs; }
bool keys_mod_has_input() { return keys_mod_has_pad() || keys_mod_has_keyboard(); }
bool keys_mod_has_pad() { return g_blocked && tick_ms() - g_blocked_at < kBlockedMs; }

void keys_claim(uint32_t vk) { g_polled = true, keyask_claimed(vk); }
bool keys_held(uint32_t vk) {
    if (typing_down(vk)) return true;
    keyask_asked(vk);
    const int i = pckey_index(vk);
    if (i < 0) return false;
    g_polled = true;
    return g_down >> i & 1;
}
int keys_state(uint32_t vk) {
    if (typing_down(vk)) return 0x8001;
    keyask_asked(vk);
    const int i = pckey_index(vk);
    if (i < 0) return 0;
    g_polled = true;
    uint16_t& pressed = g_pressed[pckey(i).vk == vk ? 0 : 1];
    const int state = (g_down >> i & 1 ? 0x8000 : 0) | (pressed >> i & 1);
    pressed = static_cast<uint16_t>(pressed & ~(1u << i));
    return state;
}

void keys_frame() {
    spaced_frame();
    new_keys();
    const bool muted = (g_muted && g_muted()) || g_writing;
    const bool mouse = g_mouse_wanted && !muted && g_mouse_wanted();
    pc_keys(muted, mouse && touchmouse_awake());
    if (g_mouse_wanted) mouse_frame(mouse);
    const uint32_t now = pad_physical(), fresh = now & ~g_before;
    g_before = now;
    controls_frame(muted ? 0 : now);
    write_frame(fresh, muted && !g_writing);
    if (!g_handler) return;
    for (const Key& k : kKeys) {
        if ((fresh & k.bit) && !muted) {
            g_told |= k.bit;
            g_handler(k.vk, 1, 0, 0, 0, 0, 0);
        } else if ((g_told & k.bit) && !(now & k.bit)) {
            g_told &= ~k.bit;
            g_handler(k.vk, 1, 0, 0, 0, 1, 1);
        }
    }
}
}
