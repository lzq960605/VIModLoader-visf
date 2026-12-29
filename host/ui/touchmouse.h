#pragma once
#include <stdint.h>

namespace vp {

constexpr uint8_t kNoFinger = 0xff;
struct Finger { uint8_t id; int x, y; };
struct Touch { int count; Finger finger[2]; };
Touch touch_read(const volatile uint8_t* at);

struct Mouse {
    float dx, dy;
    int wheel;
    bool left, right;
    bool touched;
};
Mouse touchmouse_frame(const Touch& t, bool click, bool combo, uint32_t ms);
bool touchmouse_wake(const Touch& t, bool click, bool chord = false);
bool touchmouse_awake();
void touchmouse_forget();

}
