#include "wake.h"

#include <string.h>

#include "tick.h"

extern "C" {
void vp_impl_nativeInit(uint64_t id);
void vp_impl_nativePush64(uint64_t v);
uint64_t* vp_impl_nativeCall(void);
void logLine(const char* text);
int snprintf(char* out, unsigned long n, const char* format, ...);
}

namespace vp {
namespace {

constexpr uint64_t kSetVelocity = 0x91692E90E3664484, kExists = 0xD1F0E9882BD42914, kIsVehicle = 0xA03313B33C26950B;
constexpr uint64_t kCoords = 0x6C660BB25792A0F9, kNoSuperdummy = 0x2646BDFDE8E92878;

constexpr int kMax = 32, kMaxLines = 20;
constexpr float kMinSpeed = 3.f, kMoved = 0.2f;
constexpr uint32_t kPatienceMs = 200, kForgetMs = 1500;

struct Car {
    uint64_t ref[2];
    float from[3];
    uint32_t since_ms, ordered_ms;
    bool woken;
    bool looked;
};

Car g_cars[kMax];
int g_count, g_lines;

const uint64_t* call(uint64_t id, const uint64_t* ref, uint64_t extra, int n) {
    vp_impl_nativeInit(id);
    vp_impl_nativePush64(ref[0]);
    vp_impl_nativePush64(ref[1]);
    if (n == 3) vp_impl_nativePush64(extra);
    return vp_impl_nativeCall();
}
bool ask(uint64_t id, const Car& c) {
    const uint64_t* const r = call(id, c.ref, 0, 2);
    return r && (r[0] & 0xff) != 0;
}
bool where(const Car& c, float* at) {
    const uint64_t* const r = call(kCoords, c.ref, 0, 3);
    if (r) memcpy(at, r, 3 * sizeof(float));
    return r != nullptr;
}
bool moved(const float* a, const float* b) {
    float d = 0;
    for (int i = 0; i < 3; i++) d += (a[i] - b[i]) * (a[i] - b[i]);
    return d > kMoved * kMoved;
}
void note(const Car& c, const char* what) {
    if (g_lines >= kMaxLines) return;
    g_lines++;
    char line[96];
    snprintf(line, sizeof line, "[coches] %llx: %s", static_cast<unsigned long long>(c.ref[1]), what);
    logLine(line);
}

bool follow(Car& c, uint32_t now) {
    if (now - c.ordered_ms > kForgetMs || !ask(kExists, c)) return false;
    float at[3];
    if (!c.looked) {
        c.looked = ask(kIsVehicle, c) && where(c, c.from);
        return c.looked;
    }
    if (now - c.since_ms < kPatienceMs || !where(c, at)) return true;
    if (moved(at, c.from)) {
        if (c.woken) note(c, "estaba parado y ya se mueve");
        return false;
    }
    if (c.woken) return note(c, "sigue parado con la fisica puesta"), false;
    call(kNoSuperdummy, c.ref, 1, 3);
    c.woken = true;
    c.since_ms = now;
    return true;
}

}

void wake_args(uint64_t id, const uint64_t* args, size_t argc) {
    if (id != kSetVelocity || argc < 4) return;
    float v[3];
    memcpy(v, &args[2], sizeof v);
    if (v[0] * v[0] + v[1] * v[1] + v[2] * v[2] < kMinSpeed * kMinSpeed) return;
    const uint32_t now = tick_ms();
    for (int i = 0; i < g_count; i++)
        if (g_cars[i].ref[0] == args[0] && g_cars[i].ref[1] == args[1]) { g_cars[i].ordered_ms = now; return; }
    if (g_count < kMax) g_cars[g_count++] = Car{{args[0], args[1]}, {0.f, 0.f, 0.f}, now, now, false, false};
}

void wake_frame() {
    const uint32_t now = tick_ms();
    for (int i = 0; i < g_count;) {
        if (follow(g_cars[i], now)) i++;
        else g_cars[i] = g_cars[--g_count];
    }
}

}
