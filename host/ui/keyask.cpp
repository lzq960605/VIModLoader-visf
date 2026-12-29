#include "keyask.h"

#include <stdio.h>
#include <string.h>

#include "pad.h"
#include "pckeys.h"

namespace vp {
namespace {

constexpr int kKeys = 256;
constexpr uint8_t kSteady = 15;
constexpr int kSweep = 12;

struct Natural { uint8_t vk; uint32_t button; };
constexpr Natural kNatural[] = {
    {0x26, kPadUp},   {0x27, kPadRight}, {0x28, kPadDown},   {0x25, kPadLeft},   {0x0D, kPadCross},  {0x1B, kPadCircle}, {0x20, kPadSquare}, {0x09, kPadTriangle}, {0x08, kPadCircle},
    {0x68, kPadUp},   {0x66, kPadRight}, {0x62, kPadDown},   {0x64, kPadLeft},   {0x65, kPadCross},  {0x60, kPadCircle}};
constexpr uint32_t kOrder[] = {kPadOptions, kPadR3, kPadR2, kPadL2, kPadR1, kPadL1, kPadLeft, kPadDown, kPadRight, kPadUp, kPadSquare, kPadTriangle, kPadCross, kPadCircle, kPadL3};
static_assert(sizeof kOrder / sizeof kOrder[0] == kPcKeyCount, "un sitio por boton");

struct Name { uint8_t vk; const char* text; };
constexpr Name kNames[] = {{0x08, "Backspace"}, {0x09, "Tab"}, {0x0D, "Enter"}, {0x13, "Pause"}, {0x14, "Caps Lock"}, {0x1B, "Esc"}, {0x20, "Space"}, {0x21, "Page Up"},
                           {0x22, "Page Down"}, {0x23, "End"}, {0x25, "Left"}, {0x26, "Up"}, {0x27, "Right"}, {0x28, "Down"}, {0x2C, "Print Screen"}, {0x2E, "Delete"},
                           {0x6A, "Num *"}, {0x6B, "Num +"}, {0x6D, "Num -"}, {0x6E, "Num ."}, {0x6F, "Num /"}, {0x90, "Num Lock"}, {0x91, "Scroll Lock"}};

bool g_now[kKeys];
uint8_t g_frames[kKeys];
uint8_t g_extra[kPcKeyCount];
bool g_listened;

bool is_key(uint32_t vk) {
    if (vk < 0x08 || vk >= 0xFF || (vk >= 0xC3 && vk <= 0xDA)) return false;
    return !(vk >= 0x10 && vk <= 0x12) && !(vk >= 0x5B && vk <= 0x5D) && !(vk >= 0xA0 && vk <= 0xA5);
}
int slot_of(uint32_t button) {
    for (int i = 0; i < kPcKeyCount; i++)
        if (pckey(i).button == button) return i;
    return -1;
}
bool steady(uint32_t vk) { return g_frames[vk] >= kSteady; }
bool taken(int slot) { return g_extra[slot] || steady(pckey(slot).vk); }
const Natural* natural(uint32_t vk) {
    for (const Natural& n : kNatural)
        if (n.vk == vk) return &n;
    return nullptr;
}

int place(uint32_t vk) {
    const Natural* const n = natural(vk);
    if (n) {
        const int slot = slot_of(n->button);
        return taken(slot) ? -1 : slot;
    }
    for (const uint32_t button : kOrder)
        if (!taken(slot_of(button))) return slot_of(button);
    return -1;
}
bool has_button(uint32_t vk) {
    for (int i = 0; i < kPcKeyCount; i++)
        if (pckey(i).vk == vk || g_extra[i] == vk) return true;
    return false;
}

}

void keyask_asked(uint32_t vk) { if (vk < kKeys && is_key(vk)) g_now[vk] = true; }
void keyask_named(uint32_t vk) { if (g_listened) keyask_asked(vk); }
void keyask_listened(bool someone) { g_listened = someone; }
void keyask_claimed(uint32_t vk) { if (vk < kKeys && is_key(vk)) g_now[vk] = true, g_frames[vk] = kSteady; }

uint16_t keyask_frame() {
    int asked = 0;
    for (const bool now : g_now) asked += now;
    const bool counts = asked && asked <= kSweep;
    uint16_t fresh = 0;
    for (uint32_t vk = 0; counts && vk < kKeys; vk++)
        if (g_now[vk] && !steady(vk)) g_frames[vk]++;
    for (uint32_t vk = 0; asked && vk < kKeys; vk++) {
        if (!g_now[vk] || !steady(vk) || has_button(vk)) continue;
        const int slot = place(vk);
        if (slot < 0) continue;
        g_extra[slot] = static_cast<uint8_t>(vk);
        fresh = static_cast<uint16_t>(fresh | 1u << slot);
    }
    if (asked) memset(g_now, 0, sizeof g_now);
    return fresh;
}

uint32_t keyask_extra(int slot) { return g_extra[slot]; }
int keyask_slot(uint32_t vk) {
    for (int i = 0; vk && i < kPcKeyCount; i++)
        if (g_extra[i] == vk) return i;
    return -1;
}
bool keyask_moves(uint32_t vk) { return natural(vk) != nullptr; }

void keyask_name(uint32_t vk, char* out, uint32_t room) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return void(snprintf(out, room, "%c", static_cast<char>(vk)));
    if (vk >= 0x60 && vk <= 0x69) return void(snprintf(out, room, "Num %u", vk - 0x60));
    for (const Name& n : kNames)
        if (n.vk == vk) return void(snprintf(out, room, "%s", n.text));
    snprintf(out, room, "Key %u", vk);
}

void keyask_reset() {
    memset(g_now, 0, sizeof g_now), memset(g_frames, 0, sizeof g_frames), memset(g_extra, 0, sizeof g_extra);
    g_listened = false;
}

}
