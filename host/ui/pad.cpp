#include "pad.h"

#include <string.h>

#include "padgate.h"
#include "ui_natives.h"

namespace vp {
namespace {

struct BtnState {
    bool stable;
    bool candidate;
    uint8_t run;
    bool just;
};

PadConfig g_cfg;
bool g_cfg_set;
PadReader g_reader;
void* g_reader_user;
PadState g_state;
BtnState g_btn[kBtnCount];
bool g_connected;
bool g_ignore_held;
uint32_t g_muted;
PadStats g_stats;

size_t idx(Btn b) { return static_cast<size_t>(b); }

bool native_reader(int pad_index, uint32_t control, bool* pressed, void*) {
    if (!ui::nat_usable(ui::Nat::IsControlPressed)) return false;
    const uint64_t args[2] = {ui::cell_i(pad_index), ui::cell_u(control)};
    uint64_t ret[ui::kRetCells];
    if (ui::nat_call(ui::Nat::IsControlPressed, args, 2, ret) != ui::CallStatus::Ok)
        return false;
    *pressed = (ret[0] & 0xffu) != 0;
    return true;
}

uint32_t buttons_now() { return *g_state.buttons | padgate_hidden(); }

bool read_state(bool raw[kBtnCount]) {
    static constexpr uint32_t kMask[kBtnCount] = {kPadUp, kPadDown, kPadCross, kPadCircle, kPadR3};
    if (*g_state.connected == 0) return false;
    const uint32_t now = pad_physical();
    for (size_t i = 0; i < kBtnCount; i++) raw[i] = (now & kMask[i]) != 0;
    return true;
}

const PadConfig& cfg() {
    if (!g_cfg_set) {
        g_cfg = pad_default_config();
        g_cfg_set = true;
    }
    return g_cfg;
}

bool read_controls(bool raw[kBtnCount]) {
    const PadConfig& c = cfg();
    const PadReader reader = g_reader ? g_reader : native_reader;
    void* user = g_reader ? g_reader_user : nullptr;
    for (size_t i = 0; i < kBtnCount; i++) {
        raw[i] = false;
        if (!reader(c.pad_index, c.control[i], &raw[i], user)) return false;
    }
    return true;
}

void clear_states() { memset(g_btn, 0, sizeof g_btn); }

void step(BtnState& s, bool raw, uint8_t debounce) {
    s.just = false;
    if (raw == s.stable) {
        s.run = 0;
        return;
    }
    if (s.run == 0 || s.candidate != raw) {
        s.candidate = raw;
        s.run = 0;
    }
    if (++s.run < debounce) return;
    s.stable = raw;
    s.run = 0;
    s.just = raw;
}

}

PadConfig pad_default_config() {
    PadConfig c{};
    c.pad_index = 0;
    c.debounce_frames = 1;
    c.control[idx(Btn::Up)] = ui::joaat("INPUT_FRONTEND_UP");
    c.control[idx(Btn::Down)] = ui::joaat("INPUT_FRONTEND_DOWN");
    c.control[idx(Btn::Ok)] = ui::joaat("INPUT_FRONTEND_ACCEPT");
    c.control[idx(Btn::Back)] = ui::joaat("INPUT_FRONTEND_CANCEL");
    c.control[idx(Btn::Toggle)] = ui::joaat("INPUT_FRONTEND_RS");
    return c;
}

void pad_configure(const PadConfig& c) {
    g_cfg = c;
    if (g_cfg.debounce_frames == 0) g_cfg.debounce_frames = 1;
    g_cfg_set = true;
    clear_states();
}

PadConfig pad_config() { return cfg(); }

void pad_bind(Btn b, uint32_t control) {
    cfg();
    g_cfg.control[idx(b)] = control;
    g_btn[idx(b)] = BtnState{};
}

void pad_set_index(int pad_index) {
    cfg();
    g_cfg.pad_index = pad_index;
    clear_states();
}

void pad_set_reader(PadReader r, void* user) {
    g_reader = r;
    g_reader_user = user;
}

void pad_set_state(PadState s) { g_state = s; }

uint32_t pad_physical() {
    if (!g_state.buttons || *g_state.connected == 0) return 0;
    const uint32_t now = buttons_now();
    g_muted &= now;
    return now & ~g_muted;
}

uint32_t pad_raw() { return g_state.buttons && *g_state.connected != 0 ? buttons_now() : 0; }

void pad_take(uint32_t buttons) { g_muted |= buttons & pad_raw(); }
void pad_give(uint32_t buttons) { g_muted &= ~buttons; }

void pad_ignore_held() {
    g_ignore_held = true;
    if (g_state.buttons) g_muted = buttons_now();
}

void pad_poll() {
    const PadConfig& c = cfg();
    g_stats.polls++;

    bool raw[kBtnCount];
    const bool ok = !g_reader && g_state.buttons ? read_state(raw) : read_controls(raw);
    g_connected = ok;
    if (!ok) {
        g_stats.disconnected_polls++;
        clear_states();
        return;
    }
    if (g_ignore_held) {
        g_ignore_held = false;
        for (size_t i = 0; i < kBtnCount; i++) g_btn[i] = BtnState{raw[i], raw[i], 0, false};
        return;
    }
    for (size_t i = 0; i < kBtnCount; i++) {
        step(g_btn[i], raw[i], c.debounce_frames);
        if (g_btn[i].just) g_stats.presses++;
    }
}

bool pad_connected() { return g_connected; }
bool pad_pressed(Btn b) { return g_connected && g_btn[idx(b)].stable; }
bool pad_just_pressed(Btn b) { return g_connected && g_btn[idx(b)].just; }

bool btn_up() { return pad_just_pressed(Btn::Up); }
bool btn_down() { return pad_just_pressed(Btn::Down); }
bool btn_ok() { return pad_just_pressed(Btn::Ok); }
bool btn_back() { return pad_just_pressed(Btn::Back); }
bool btn_toggle() { return pad_just_pressed(Btn::Toggle); }

PadStats pad_stats() { return g_stats; }

void pad_reset() {
    g_cfg_set = false;
    g_reader = nullptr;
    g_reader_user = nullptr;
    g_state = PadState{nullptr, nullptr};
    g_connected = false;
    g_ignore_held = false;
    g_muted = 0;
    clear_states();
    memset(&g_stats, 0, sizeof g_stats);
}

}
