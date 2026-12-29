#pragma once
#include <initializer_list>

#include "../../host/core/world.h"
#include "host_api.h"
#include "win.h"

namespace vp {
namespace pe {

struct Vec3 { float x, y, z, w; };

struct Family {
    Table table;
    bool (*can)(const char* name);
    void (*frame)();
};
inline bool cannot(const char*) { return false; }
extern const Family kInputFamily, kAboutFamily, kMenuFamily, kDrawFamily, kWorldFamily, kItemsFamily, kPedFamily, kCarFamily,
    kMapFamily, kHudFamily, kFieldFamily, kSoundFamily, kConfigFamily, kRayFamily, kStateFamily, kPoseFamily, kAbsentFamily;
int vicehook_can(const char* name);
void vicehook_frame();
bool tick_thread();

int give_text(const char* s, char* out, int cap);
size_t text_size(const char* s, size_t most);
inline bool good_text(const char* s, size_t most) { const size_t n = text_size(s, most); return n > 0 && n <= most; }
inline bool number(float v) { return v - v == 0.f; }
inline bool number(double v) { return v - v == 0.; }

struct Text {
    char* s = nullptr;
    size_t n = 0, room = 0;
    Text() = default;
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
    ~Text() { free(s); }
    Text& operator<<(const char* more);
    Text& operator<<(int64_t v);
    const char* c() const { return s ? s : ""; }
    int give(char* out, int cap) const { return give_text(c(), out, cap); }
};
char* keep_text(const char* s);

uint64_t* native_run(uint64_t id, const uint64_t* cells, int n);
inline uint64_t cell(uint64_t v) { return v; }
inline uint64_t cell(uint32_t v) { return v; }
inline uint64_t cell(int v) { return static_cast<uint32_t>(v); }
inline uint64_t cell(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }
template <class T> uint64_t cell(T* p) { return reinterpret_cast<uint64_t>(p); }
template <class... A> uint64_t* ask(uint64_t id, A... a) {
    const uint64_t cells[] = {cell(a)..., 0};
    return native_run(id, cells, sizeof...(A));
}
bool entity_there(WorldRef e);
inline bool same_entity(const WorldRef& a, const WorldRef& b) { return a.a == b.a && a.b == b.b; }
WorldRef player();

bool input_owned();
bool input_withheld(const void* address);

#define VP_ROW_MS(name, f) {name, reinterpret_cast<void*>(&f)}

}
}
