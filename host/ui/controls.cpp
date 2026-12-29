#include "controls.h"

#include <string.h>

#include "host_natives.h"
#include "pad.h"
#include "ui_natives.h"

namespace vp {
namespace {
using ui::joaat;

struct Control { uint32_t hash, button; };
constexpr Control kControls[] = {
    {joaat("INPUT_FRONTEND_UP"), kPadUp},           {joaat("INPUT_FRONTEND_DOWN"), kPadDown},
    {joaat("INPUT_FRONTEND_LEFT"), kPadLeft},       {joaat("INPUT_FRONTEND_RIGHT"), kPadRight},
    {joaat("INPUT_FRONTEND_ACCEPT"), kPadCross},    {joaat("INPUT_FRONTEND_CANCEL"), kPadCircle},
    {joaat("INPUT_FRONTEND_X"), kPadSquare},        {joaat("INPUT_FRONTEND_Y"), kPadTriangle},
    {joaat("INPUT_FRONTEND_RDOWN"), kPadCross},     {joaat("INPUT_FRONTEND_RRIGHT"), kPadCircle},
    {joaat("INPUT_FRONTEND_RLEFT"), kPadSquare},    {joaat("INPUT_FRONTEND_RUP"), kPadTriangle},
    {joaat("INPUT_FRONTEND_LB"), kPadL1},           {joaat("INPUT_FRONTEND_RB"), kPadR1},
    {joaat("INPUT_FRONTEND_LT"), kPadL2},           {joaat("INPUT_FRONTEND_RT"), kPadR2},
    {joaat("INPUT_FRONTEND_LS"), kPadL3},           {joaat("INPUT_FRONTEND_RS"), kPadR3},
    {joaat("INPUT_FRONTEND_PAUSE"), kPadOptions},   {joaat("INPUT_FRONTEND_SELECT"), kPadPanel},
};

enum class Ask : uint8_t { Pressed, Released, JustPressed, JustReleased, Amount, Count };
struct Question { const char* native; Ask ask; };
constexpr Question kQuestions[] = {
    {"IS_CONTROL_PRESSED", Ask::Pressed},           {"IS_CONTROL_RELEASED", Ask::Released},
    {"IS_CONTROL_JUST_PRESSED", Ask::JustPressed},  {"IS_CONTROL_JUST_RELEASED", Ask::JustReleased},
    {"GET_CONTROL_NORMAL", Ask::Amount},            {"GET_CONTROL_UNBOUND_NORMAL", Ask::Amount},
};
constexpr int kQuestionCount = sizeof kQuestions / sizeof kQuestions[0];

bool (*g_in_front)();
uint32_t g_now, g_before;

Ask ask_of(uint64_t id) {
    static uint64_t ids[kQuestionCount];
    static bool known;
    for (int i = 0; i < kQuestionCount && !known; i++) {
        const vp_host_nat* const row = vp_host_native_by_name(kQuestions[i].native);
        ids[i] = row ? row->id : 0;
    }
    known = true;
    for (int i = 0; i < kQuestionCount; i++)
        if (ids[i] == id) return kQuestions[i].ask;
    return Ask::Count;
}
}

uint32_t controls_button(uint32_t control) {
    for (const Control& c : kControls)
        if (c.hash == control) return c.button;
    return 0;
}

void controls_set_window(bool (*in_front)()) { g_in_front = in_front; }
void controls_frame(uint32_t held) { g_before = g_now, g_now = held; }

void controls_result(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret) {
    if (argc < 2 || !g_in_front) return;
    const Ask ask = ask_of(id);
    if (ask == Ask::Count || !g_in_front()) return;
    const uint32_t button = controls_button(static_cast<uint32_t>(args[1]));
    if (!button) return;
    const bool now = (g_now & button) != 0, before = (g_before & button) != 0;
    const float amount = now ? 1.f : 0.f;
    switch (ask) {
    case Ask::Pressed: ret[0] = now; break;
    case Ask::Released: ret[0] = !now; break;
    case Ask::JustPressed: ret[0] = now && !before; break;
    case Ask::JustReleased: ret[0] = !now && before; break;
    default: ret[0] = 0, memcpy(ret, &amount, sizeof amount);
    }
}
}
