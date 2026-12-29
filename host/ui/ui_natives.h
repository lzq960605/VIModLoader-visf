#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace vp {
struct NativeTarget;
}

namespace vp {
namespace ui {

enum class Nat : uint8_t {
    GetAspectRatio,
    GetActualScreenResolution,
    IsControlPressed,
    DisableControlAction,
    SpriteDict,
    SetRenderTarget,
    Count
};
constexpr size_t kNatCount = static_cast<size_t>(Nat::Count);

enum class Grade : uint8_t { Listo, Probable };

struct NatInfo {
    Nat key;
    const char* name;
    uint8_t argc;
    Grade grade;
};

const NatInfo& nat_info(Nat n);
const char* grade_name(Grade g);

struct NativeIf {
    bool (*resolve)(const char* name, uint64_t* id, void* user);
    bool (*call)(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, void* user);
    size_t max_argc;
    void* user;
};

NativeIf bridge_native_if();

bool host_bridge_resolve(uint64_t id, vp::NativeTarget* out);
void install_host_resolver();

void set_native_if(const NativeIf* nif);
size_t natives_resolve_all();

void nat_force(Nat n, bool on);
bool nat_resolved(Nat n);
bool nat_pending(Nat n);
bool nat_usable(Nat n);

enum class CallStatus : uint8_t {
    Ok,
    Pending,
    NotUsable,
    TooManyArgs,
    Failed,
};
const char* call_status_name(CallStatus s);

constexpr size_t kRetCells = 16;
CallStatus nat_call(Nat n, const uint64_t* args, size_t argc, uint64_t* ret);

struct NatStats {
    uint64_t calls_ok;
    uint64_t refused;
    uint64_t failed;
};
NatStats nat_stats(Nat n);

inline uint64_t cell_i(int64_t v) { return static_cast<uint64_t>(v); }
inline uint64_t cell_u(uint32_t v) { return v; }
inline uint64_t cell_u64(uint64_t v) { return v; }
inline uint64_t cell_b(bool v) { return v ? 1u : 0u; }
inline uint64_t cell_p(const void* p) { return reinterpret_cast<uintptr_t>(p); }
inline uint64_t cell_f(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}
inline float cell_to_f(uint64_t c) {
    uint32_t bits = static_cast<uint32_t>(c);
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

constexpr uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

constexpr size_t kSpriteArgc = 15;
struct SpriteTex {
    uint64_t dict;
    uint32_t tex;
};
constexpr bool sprite_tex_set(SpriteTex t) { return t.dict != 0 && t.tex != 0; }

struct UvRect {
    float u0, v0, u1, v1;
};
void sprite_args(SpriteTex t, float x, float y, float w, float h, const UvRect& uv, uint8_t r,
                 uint8_t g, uint8_t b, uint8_t a, uint64_t out[kSpriteArgc], float turn = 0.f);
void sprite_rect_args(SpriteTex t, float x, float y, float w, float h, uint8_t r, uint8_t g,
                      uint8_t b, uint8_t a, uint64_t out[kSpriteArgc]);

void natives_reset();

}
}
