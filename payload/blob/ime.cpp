#include "ime.h"

#include <stddef.h>
#include <stdint.h>

#include "host_slots.h"
#include "typing.h"

extern "C" {
void logLine(const char* text);
int snprintf(char* out, unsigned long n, const char* format, ...);
}

namespace vp {
namespace {

template <class F>
F* at(uint64_t slot) { return *reinterpret_cast<F* const*>(slot); }
#define GAME(type, name) at<type>(VP_SLOT_##name)

constexpr uint32_t kMost = 200;
constexpr int kFinished = 2, kAccepted = 0;

struct Param {
    int32_t user;
    int32_t type;
    uint64_t languages;
    int32_t enter, method;
    void* filter;
    uint32_t option, most;
    uint16_t* text;
    float x, y;
    int32_t across, down;
    const uint16_t *hint, *title;
    uint8_t rest[16];
};
static_assert(offsetof(Param, option) == 0x20 && offsetof(Param, text) == 0x28 && offsetof(Param, title) == 0x48 && sizeof(Param) == 0x60);

uint16_t g_text[kMost + 1];

bool ime_open() {
    int user = -1;
    if (GAME(int(int*), sceUserServiceGetInitialUser)(&user) != 0) return logLine("[teclado] sin usuario"), false;
    g_text[0] = 0;
    Param p{};
    p.user = user, p.most = kMost, p.text = g_text;
    p.x = 960.f, p.y = 540.f, p.across = p.down = 1;
    const int rc = GAME(int(const void*, const void*), sceImeDialogInit)(&p, nullptr);
    if (rc == 0) return logLine("[teclado] abierto"), true;
    char line[64];
    snprintf(line, sizeof line, "[teclado] no se abre: %08x", static_cast<unsigned>(rc));
    logLine(line);
    return false;
}
Typed ime_poll() {
    const int status = GAME(int(), sceImeDialogGetStatus)();
    if (status == 1) return Typed::Running;
    if (status != kFinished) return Typed::Cancelled;
    int32_t result[4] = {-1, 0, 0, 0};
    const bool ok = GAME(int(void*), sceImeDialogGetResult)(result) == 0 && result[0] == kAccepted;
    GAME(int(), sceImeDialogTerm)();
    g_text[kMost] = 0;
    return ok ? Typed::Done : Typed::Cancelled;
}
const uint16_t* ime_text() { return g_text; }

struct Region { uint64_t begin, end, offset; int32_t protection; uint8_t rest[44]; };
static_assert(sizeof(Region) == 0x48);
bool has_code(uint64_t slot) {
    Region region{};
    const void* const to = *reinterpret_cast<void* const*>(slot);
    constexpr int kExecute = 4, kNoPermission = static_cast<int>(0x80020000u | 13);
    const int rc = to ? GAME(int(const void*, int, void*, size_t), sceKernelVirtualQuery)(to, 0, &region, sizeof region) : -1;
    if (rc == kNoPermission || (rc == 0 && (region.protection & kExecute))) return true;
    char line[128];
    snprintf(line, sizeof line, "[teclado] casilla %llx -> %p: respuesta %08x, permisos %x", static_cast<unsigned long long>(slot), to, static_cast<unsigned>(rc), static_cast<unsigned>(region.protection));
    logLine(line);
    return false;
}

}

void ime_install() {
    constexpr uint64_t kSlots[] = {VP_SLOT_sceImeDialogInit, VP_SLOT_sceImeDialogGetStatus, VP_SLOT_sceImeDialogGetResult, VP_SLOT_sceImeDialogTerm, VP_SLOT_sceUserServiceGetInitialUser};
    for (const uint64_t slot : kSlots)
        if (!has_code(slot)) return logLine("[teclado] el de la consola no esta: no se abrira");
    logLine("[teclado] el de la consola, a mano");
    typing_set({&ime_open, &ime_poll, &ime_text});
}

}
