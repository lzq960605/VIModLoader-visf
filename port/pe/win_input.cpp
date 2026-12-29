#include "host_api.h"
#include "win.h"
#include "win_gdi.h"

extern "C" int getPadState(void* out);

namespace vp {
namespace pe {
namespace {

int16_t GetAsyncKeyState(int vk) {
    if (vk == 0x10 || vk == 0xA0) return static_cast<int16_t>(window_shift() ? 0x8000 : 0);
    return static_cast<int16_t>(vk == 1 || vk == 2 ? window_mouse_button(vk) : host_key(static_cast<uint32_t>(vk)));
}
uint32_t SendInput(uint32_t, void*, int) { return set_error(kErrAccess), 0; }

constexpr uint32_t kNotConnected = 1167;
struct Pad { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
struct PadState { uint32_t packet; Pad pad; };
uint32_t g_changed_at;
bool g_unanswered;
uint32_t XInputGetState(uint32_t player, PadState* out) {
    static PadState last;
    if (player != 0 || !out) return kNotConnected;
    Pad now{};
    getPadState(&now);
    if (memcmp(&now, &last.pad, sizeof now)) {
        if (now.buttons & ~last.pad.buttons) g_changed_at = clock_ms(), g_unanswered = true;
        last.pad = now, last.packet++;
    }
    *out = last;
    if (window_has_focus()) input_hide_from_game();
    return 0;
}
uint32_t XInputSetState(uint32_t player, void*) { return player ? kNotConnected : 0; }
uint32_t XInputGetCapabilities(uint32_t player, uint32_t, uint8_t* out) {
    if (player != 0) return kNotConnected;
    memset(out, 0, 20);
    out[0] = 1, out[1] = 1;
    return 0;
}

int OpenClipboard(void*) { return answer(false, kErrAccess); }
int CloseClipboard() { return 1; }
int EmptyClipboard() { return 1; }
void* GetClipboardData(uint32_t) { return nullptr; }
void* SetClipboardData(uint32_t, void*) { return nullptr; }
uint32_t DragQueryFileW(void*, uint32_t, wchar_t*, uint32_t) { return 0; }

const Row kRows[] = {
    VP_ROW(GetAsyncKeyState), VP_ROW_AS("GetKeyState", GetAsyncKeyState), VP_ROW(SendInput), VP_ROW(XInputGetState), VP_ROW(XInputSetState), VP_ROW(XInputGetCapabilities),
    VP_ROW(OpenClipboard), VP_ROW(CloseClipboard), VP_ROW(EmptyClipboard), VP_ROW(GetClipboardData), VP_ROW(SetClipboardData), VP_ROW(DragQueryFileW),
};
const Table kTable = table_of(kRows);

}

const Table* input_table() { return &kTable; }
void input_hide_from_game() { host_hide_pad(~0u); }
void input_note() { g_changed_at = clock_ms(), g_unanswered = true; }
bool input_waiting() {
    constexpr uint32_t kMost = 1000;
    return g_unanswered && clock_ms() - g_changed_at < kMost;
}
bool input_answered(uint32_t* ms) {
    const bool first = g_unanswered;
    *ms = clock_ms() - g_changed_at, g_unanswered = false;
    return first;
}

}
}
