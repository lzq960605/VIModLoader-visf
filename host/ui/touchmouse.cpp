#include "touchmouse.h"

namespace vp {
namespace {

constexpr float kSlowGain = 0.5f, kFastGain = 1.5f;
constexpr float kFastSpeed = 1200;
constexpr float kMinCut = 2.0f, kCutPerSpeed = 0.0007f;
constexpr float kSpeedMs = 80;
constexpr float kStill = 5;
constexpr uint32_t kStillMs = 150;
constexpr float kBrakeFrom = 900, kBrake = 0.25f;
constexpr float kOwedEnd = 0.5f;
constexpr int kFrameMs = 33, kMostMs = 100;
constexpr int kSlop = 40;
constexpr uint32_t kHoldMs = 300;
constexpr int kTapFrames = 3;
constexpr int kNotch = 60;
constexpr int kWheelStep = 120;
constexpr int kChordTravel = 200;
constexpr int kWakeTravel = 120;

enum class Click { Idle, Pending, Down, Tap, Spent };

constexpr Touch kNoTouch{0, {{kNoFinger, 0, 0}, {kNoFinger, 0, 0}}};
Touch g_before = kNoTouch;
Click g_click;
uint32_t g_since;
int g_moved, g_tap_left, g_wheel, g_travel;
struct Filter {
    bool stuck = true;
    float off_x, off_y;
    float lag_x, lag_y;
    float vel_x, vel_y, last;
    float rest_x, rest_y;
    uint32_t rest_since;
};
Filter g_filter;
uint32_t g_last_ms;
bool g_awake;
bool g_two;
Finger g_pressed_at = kNoTouch.finger[0];

int size(int v) { return v < 0 ? -v : v; }
bool moved_by(const Finger& f, int* dx, int* dy) {
    if (f.id == kNoFinger) return false;
    for (const Finger& b : g_before.finger)
        if (b.id == f.id) return *dx = f.x - b.x, *dy = f.y - b.y, true;
    return false;
}
float root(float v) {
    float r = v > 1 ? v : 1;
    for (int i = 0; i < 16; i++) r = (r + v / r) / 2;
    return v > 0 ? r : 0;
}
float gain(float speed) {
    float s = speed / kFastSpeed;
    s = s < 1 ? s : 1;
    return kSlowGain + (kFastGain - kSlowGain) * s * s * (3 - 2 * s);
}
bool slid_away(const Touch& t) {
    for (const Finger& f : t.finger)
        if (f.id != kNoFinger && f.id == g_pressed_at.id) return size(f.x - g_pressed_at.x) + size(f.y - g_pressed_at.y) >= kChordTravel;
    g_pressed_at = t.finger[t.finger[0].id == kNoFinger];
    return false;
}
bool outside(float x, float y) { return x > kStill || x < -kStill || y > kStill || y < -kStill; }

void pay(float dt, float* out_x, float* out_y) {
    Filter& f = g_filter;
    const float speed = root(f.vel_x * f.vel_x + f.vel_y * f.vel_y);
    const float tau = 1000 / (6.2832f * (kMinCut + kCutPerSpeed * speed)), part = dt / (dt + tau);
    *out_x = f.lag_x * part, *out_y = f.lag_y * part;
    f.lag_x -= *out_x, f.lag_y -= *out_y;
}
void follow(float dx, float dy, float dt, uint32_t ms, float* out_x, float* out_y) {
    Filter& f = g_filter;
    const float vx = dx * 1000 / dt, vy = dy * 1000 / dt;
    const float now = root(vx * vx + vy * vy);
    const bool braked = !f.stuck && f.last > kBrakeFrom && now < f.last * kBrake;
    f.last = now;
    float move_x = dx, move_y = dy;
    if (f.stuck) {
        f.off_x += dx, f.off_y += dy;
        if (!outside(f.off_x, f.off_y)) return;
        move_x = f.off_x, move_y = f.off_y, f.stuck = false, f.vel_x = vx, f.vel_y = vy;
        f.rest_x = f.rest_y = 0, f.rest_since = ms;
    } else {
        f.vel_x += (vx - f.vel_x) * dt / (dt + kSpeedMs), f.vel_y += (vy - f.vel_y) * dt / (dt + kSpeedMs);
    }
    const float k = gain(root(f.vel_x * f.vel_x + f.vel_y * f.vel_y));
    f.lag_x += move_x * k, f.lag_y += move_y * k;
    if (braked) *out_x = f.lag_x, *out_y = f.lag_y, f.lag_x = f.lag_y = 0;
    else pay(dt, out_x, out_y);
    f.rest_x += dx, f.rest_y += dy;
    if (outside(f.rest_x, f.rest_y)) f.rest_x = f.rest_y = 0, f.rest_since = ms;
    else if (ms - f.rest_since >= kStillMs) f = Filter{};
}
void coast(float dt, float* out_x, float* out_y) {
    Filter& f = g_filter;
    if (f.stuck) return;
    pay(dt, out_x, out_y);
    if (root(f.lag_x * f.lag_x + f.lag_y * f.lag_y) < kOwedEnd) f = Filter{};
}

}

Touch touch_read(const volatile uint8_t* at) {
    Touch t = kNoTouch;
    if (!at || !at[0]) return t;
    const auto word = [at](int off) { return at[off] | at[off + 1] << 8; };
    for (int i = 0; i < 2; i++) {
        const int from = 2 + i * 10;
        t.finger[i] = {at[from + 8], word(from), word(from + 2)};
        if (t.finger[i].id != kNoFinger && t.count < at[0]) t.count++;
    }
    return t;
}

bool touchmouse_awake() { return g_awake; }
bool touchmouse_wake(const Touch& t, bool click, bool chord) {
    if (g_awake) return true;
    if (!click || !chord) g_pressed_at = kNoTouch.finger[0];
    int far = 0;
    for (const Finger& f : t.finger) {
        int x, y;
        if (moved_by(f, &x, &y) && size(x) + size(y) > far) far = size(x) + size(y);
    }
    g_travel = t.count && !click ? g_travel + far : 0;
    if (g_travel >= kWakeTravel || (click && chord && slid_away(t))) g_awake = true, g_travel = 0;
    else g_before = t;
    return g_awake;
}

Mouse touchmouse_frame(const Touch& t, bool click, bool combo, uint32_t ms) {
    Mouse out{};
    out.touched = t.count > 0 || click;
    int dx = 0, dy = 0, sum_y = 0, followed = 0;
    for (const Finger& f : t.finger) {
        int x, y;
        if (!moved_by(f, &x, &y)) continue;
        followed++, sum_y += y;
        if (size(x) + size(y) > size(dx) + size(dy)) dx = x, dy = y;
    }
    g_before = t;
    const int since = g_last_ms ? static_cast<int>(ms - g_last_ms) : kFrameMs;
    const float dt = static_cast<float>(since <= 0 ? kFrameMs : since > kMostMs ? kMostMs : since);
    g_last_ms = ms;
    if (!t.count && (click || combo)) g_filter = Filter{};

    if (g_click == Click::Idle && click) g_click = combo ? Click::Spent : Click::Pending, g_since = ms, g_moved = 0, g_two = false;
    if (g_click == Click::Tap && (--g_tap_left <= 0 || click)) g_click = Click::Idle;
    if (g_click == Click::Pending || g_click == Click::Down) {
        if (t.count > 1) g_two = g_two || g_click == Click::Pending;
        if (combo) g_click = Click::Spent;
    }
    if (g_click == Click::Pending) {
        g_moved += size(dx) + size(dy);
        if (!click) g_click = Click::Tap, g_tap_left = kTapFrames;
        else if (g_moved > kSlop || ms - g_since >= kHoldMs) g_click = Click::Down;
        dx = dy = 0;
    } else if ((g_click == Click::Down || g_click == Click::Spent) && !click) {
        g_click = Click::Idle;
    }

    if (t.count > 1 && !click && g_click == Click::Idle) {
        if (followed) g_wheel -= sum_y / followed;
        for (; g_wheel >= kNotch; g_wheel -= kNotch) out.wheel += kWheelStep;
        for (; g_wheel <= -kNotch; g_wheel += kNotch) out.wheel -= kWheelStep;
        dx = dy = 0;
        g_filter = Filter{};
    } else if (t.count < 2) {
        g_wheel = 0;
    }

    if (g_click == Click::Pending || (g_click == Click::Down && !dx && !dy && g_filter.stuck)) {
        g_filter = Filter{};
    } else if (followed && !(t.count > 1 && !click && g_click == Click::Idle)) {
        follow(static_cast<float>(dx), static_cast<float>(dy), dt, ms, &out.dx, &out.dy);
    } else if (!t.count) {
        coast(dt, &out.dx, &out.dy);
    } else if (!followed) {
        g_filter = Filter{};
    }
    const bool held = g_click == Click::Down || g_click == Click::Tap;
    out.left = held && !g_two, out.right = held && g_two;
    return out;
}

void touchmouse_forget() {
    g_before = kNoTouch;
    g_click = Click::Idle, g_moved = g_tap_left = g_wheel = 0, g_two = false;
    g_filter = Filter{}, g_last_ms = 0;
    g_awake = false, g_travel = 0, g_pressed_at = kNoTouch.finger[0];
}

}
