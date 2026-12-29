#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

enum class Btn : uint8_t { Up, Down, Ok, Back, Toggle, Count };
constexpr size_t kBtnCount = static_cast<size_t>(Btn::Count);

struct PadConfig {
    int pad_index;
    uint8_t debounce_frames;
    uint32_t control[kBtnCount];
};

using PadReader = bool (*)(int pad_index, uint32_t control, bool* pressed, void* user);

PadConfig pad_default_config();
void pad_configure(const PadConfig& cfg);
PadConfig pad_config();
void pad_bind(Btn b, uint32_t control);
void pad_set_index(int pad_index);

void pad_set_reader(PadReader r, void* user);

constexpr uint32_t kPadL2 = 0x1;
constexpr uint32_t kPadR2 = 0x2;
constexpr uint32_t kPadL1 = 0x4;
constexpr uint32_t kPadR1 = 0x8;
constexpr uint32_t kPadTriangle = 0x10;
constexpr uint32_t kPadCircle = 0x20;
constexpr uint32_t kPadCross = 0x40;
constexpr uint32_t kPadSquare = 0x80;
constexpr uint32_t kPadPanel = 0x100;
constexpr uint32_t kPadL3 = 0x200;
constexpr uint32_t kPadR3 = 0x400;
constexpr uint32_t kPadOptions = 0x800;
constexpr uint32_t kPadUp = 0x1000;
constexpr uint32_t kPadRight = 0x2000;
constexpr uint32_t kPadDown = 0x4000;
constexpr uint32_t kPadLeft = 0x8000;
constexpr uint32_t kPadArrows = kPadUp | kPadRight | kPadDown | kPadLeft;
struct PadState {
    const volatile uint32_t* buttons;
    const volatile uint8_t* connected;
};
void pad_set_state(PadState s);
uint32_t pad_physical();
uint32_t pad_raw();
void pad_take(uint32_t buttons);
void pad_give(uint32_t buttons);

void pad_poll();
void pad_ignore_held();
bool pad_connected();
bool pad_pressed(Btn b);
bool pad_just_pressed(Btn b);

bool btn_up();
bool btn_down();
bool btn_ok();
bool btn_back();
bool btn_toggle();

struct PadStats {
    uint64_t polls;
    uint64_t disconnected_polls;
    uint64_t presses;
};
PadStats pad_stats();

void pad_reset();

}
