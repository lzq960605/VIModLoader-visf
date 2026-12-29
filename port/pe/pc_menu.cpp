#include "pc_menu.h"

#include <string.h>

#include "../../host/core/menuhooks.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "host_api.h"
#include "pc_code.h"
#include "thread.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint32_t kBinary = 0x30464252;
constexpr uint32_t kChosen = 0xB841988C;
constexpr uint32_t kLongMs = 100, kShortMs = 2;
constexpr uint8_t kJump = 0xE9;

uint64_t g_image;
bool g_asked, g_on;
const void* g_given;
bool g_passed;

using PcLayout = MsFn<uint64_t, void*, uint64_t, const void*, uint32_t, const char*, uint64_t>;
using PcEvent = MsFn<uint64_t, void*, uint32_t, const UiEvent*>;
uint64_t real_layout(void* reader, uint64_t, const void* data, uint32_t size, const char* name, uint64_t extra) {
    const LayoutFn real = menuhooks_layout();
    static int told;
    if (data != g_given && told < 4) told++, logf("[pe] un mod ha cambiado un diseno de pantalla: ahora, %u bytes", size);
    return real ? real(reader, data, size, name, extra) : 0;
}
uint64_t real_event(void* manager, uint32_t channel, const UiEvent* event) {
    const EventFn real = menuhooks_event();
    g_passed = true;
    return real ? real(manager, channel, event) : 0;
}
uint64_t buttons(void*, const void*) { return 0; }

uint32_t first_word(const void* p) {
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}
bool changed(uint32_t rva) { return g_image && (pc_hooked(rva) || *reinterpret_cast<const uint8_t*>(g_image + rva) == kJump); }

struct Layout { void* reader; const void* data; uint32_t size; const char* name; uint64_t extra, result; };
void mod_layout(void* p) {
    Layout& a = *static_cast<Layout*>(p);
    g_given = a.data;
    a.result = reinterpret_cast<PcLayout>(g_image + kPcLayout)(a.reader, 0, a.data, a.size, a.name, a.extra);
}
void tell(const void* data, uint32_t size) {
    constexpr int kFirst = 12, kMost = 80;
    static int seen, told;
    const uint32_t kind = first_word(data);
    if ((__atomic_fetch_add(&seen, 1, __ATOMIC_RELAXED) >= kFirst && kind != kBinary) || __atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) >= kMost) return;
    logf("[pe] diseno de pantalla: %08x, %u bytes", kind, size);
}
uint64_t on_layout(void* reader, const void* data, uint32_t size, const char* name, uint64_t extra) {
    if (data && size > sizeof kBinary) tell(data, size);
    if (data && size > sizeof kBinary && changed(kPcLayout) && first_word(data) == kBinary) {
        Layout a = {reader, data, size, name, extra, 0};
        if (thread_visit(kLongMs, &mod_layout, &a)) return a.result;
        logf("[pe] un diseno de pantalla de %u bytes ha pasado sin que lo vea el mod", size);
    }
    return real_layout(reader, 0, data, size, name, extra);
}

void tell_chosen(uint32_t channel, const UiEvent& e, bool kept) {
    constexpr int kFirst = 30;
    static int told;
    static uint32_t last_channel, last_who;
    if (e.what != kChosen || told >= kFirst || (channel == last_channel && e.who == last_who)) return;
    told++, last_channel = channel, last_who = e.who;
    logf("[pe] elegido en un menu: canal %08x, fila %08x%s", channel, e.who, kept ? ", se lo queda un mod" : "");
}

struct Event { void* manager; uint32_t channel; const UiEvent* event; uint64_t result; };
void mod_event(void* p) {
    Event& a = *static_cast<Event*>(p);
    g_passed = false;
    a.result = reinterpret_cast<PcEvent>(g_image + kPcEvent)(a.manager, a.channel, a.event);
    tell_chosen(a.channel, *a.event, !g_passed);
}
uint64_t on_event(void* manager, uint32_t channel, const UiEvent* event) {
    if (event && changed(kPcEvent)) {
        Event a = {manager, channel, event, 0};
        if (thread_visit(event->what == kChosen ? kLongMs : kShortMs, &mod_event, &a)) return a.result;
        menuhooks_unseen();
        static int lost;
        if (event->what == kChosen && lost < 10) lost++, logf("[pe] elegido en un menu: canal %08x, fila %08x, y ha pasado sin que lo vea el mod", channel, event->who);
    }
    return real_event(manager, channel, event);
}

}

void pc_menu_install(uint64_t image) { g_image = image, g_asked = g_on = false; }
uint64_t pc_menu_call(PcCall which) {
    switch (which) {
    case PcCall::MenuLayout: return reinterpret_cast<uint64_t>(&Ms<&real_layout>::call);
    case PcCall::MenuEvent: return reinterpret_cast<uint64_t>(&Ms<&real_event>::call);
    case PcCall::MenuButtons: return reinterpret_cast<uint64_t>(&Ms<&buttons>::call);
    default: return 0;
    }
}
bool pc_menu_opens(uint64_t at, uint64_t size) {
    if (!g_image || !menuhooks_known()) return false;
    constexpr uint32_t kSites[] = {kPcLayout, kPcEvent, kPcButtons};
    for (const uint32_t rva : kSites)
        if (at >= g_image + rva && size <= kPcMenuEntry && at + size <= g_image + rva + kPcMenuEntry) return true;
    return false;
}
void pc_menu_frame() {
    if (g_on || !(changed(kPcLayout) || changed(kPcEvent))) return;
    if (!g_asked) {
        g_asked = true;
        host_allow_pause();
        logf("[pe] un mod quiere su fila en el menu de pausa");
    }
    g_on = menuhooks_ask(&on_layout, &on_event);
    if (g_on) logf("[pe] menu de pausa: enganchado");
}

}
}
