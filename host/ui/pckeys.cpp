#include "pckeys.h"

#include <string.h>

#include "keyask.h"
#include "pad.h"
#include "padwords.h"
#include "pcwords.h"

namespace vp {
namespace {

constexpr uint32_t kLongMs = 500;
constexpr PcKey kKeys[kPcKeyCount] = {
    {kPadUp, 0x70, "F1", "Touch+Up"},          {kPadRight, 0x71, "F2", "Touch+Right"},  {kPadDown, 0x72, "F3", "Touch+Down"},
    {kPadLeft, 0x73, "F4", "Touch+Left"},      {kPadTriangle, 0x74, "F5", "Touch+Triangle"}, {kPadCircle, 0x75, "F6", "Touch+Circle"},
    {kPadCross, 0x76, "F7", "Touch+X"},        {kPadSquare, 0x77, "F8", "Touch+Square"}, {kPadL1, 0x78, "F9", "Touch+L1"},
    {kPadR1, 0x79, "F10", "Touch+R1"},         {kPadL2, 0x7A, "F11", "Touch+L2"},       {kPadR2, 0x7B, "F12", "Touch+R2"},
    {kPadL3, 0x2D, "Insert", "Touch+L3"},      {kPadR3, 0x24, "Home", "Touch+R3"},
    {kPadOptions, 0x48, "H", "Touch+Options"}};
constexpr int kFunctionKeys = 12;

uint32_t mask_of_all() {
    uint32_t all = 0;
    for (const PcKey& k : kKeys) all |= k.button;
    return all;
}

uint32_t g_before, g_since;
uint32_t g_mine;
bool g_holding, g_used;

uint16_t keys_of(uint32_t buttons) {
    uint16_t keys = 0;
    for (int i = 0; i < kPcKeyCount; i++)
        if (buttons & kKeys[i].button) keys = static_cast<uint16_t>(keys | 1u << i);
    return keys;
}

bool part_of_word(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c & 0x80) || c == '_'; }

bool after_plus(const char* s, size_t at) {
    while (at && s[at - 1] == ' ') at--;
    return at && s[at - 1] == '+';
}
bool letter_is_key(const char* s, size_t at) {
    const char before = at ? s[at - 1] : 0, after = s[at + 1];
    if (!before && !after) return true;
    if ((before == '[' && after == ']') || (before == '(' && after == ')')) return true;
    return padword_after_press(s, at) || (after == ':' && s[at + 2] == ' ' && part_of_word(s[at + 3]) && !(s[at + 3] >= '0' && s[at + 3] <= '9') && (!before || before == ' '));
}

const PcKey* letter_at(const char* s, size_t at) {
    if (s[at] < 'A' || s[at] > 'Z' || part_of_word(s[at + 1]) || s[at + 1] == '-' || s[at + 1] == '~' || s[at + 1] == '\'') return nullptr;
    if (at && (part_of_word(s[at - 1]) || s[at - 1] == '-' || s[at - 1] == '~' || s[at - 1] == '\'')) return nullptr;
    if (at > 1 && s[at - 1] == ' ' && s[at - 2] >= '0' && s[at - 2] <= '9') return nullptr;
    if (after_plus(s, at)) return nullptr;
    const uint32_t vk = static_cast<uint32_t>(s[at]);
    if (vk == 'H') return keyask_named(vk), &kKeys[pckey_index(vk)];
    const bool of_pad = vk == 'A' || vk == 'B' || vk == 'X' || vk == 'Y';
    if (of_pad || !letter_is_key(s, at)) return nullptr;
    if (padword_after_press(s, at)) keyask_named(vk);
    const int slot = keyask_slot(vk);
    return slot < 0 ? nullptr : &kKeys[slot];
}

const PcKey* key_at(const char* s, size_t at) {
    if (s[at] != 'F' || (at && (part_of_word(s[at - 1]) || s[at - 1] == '-'))) return nullptr;
    size_t n = 1;
    while (s[at + n] >= '0' && s[at + n] <= '9') n++;
    if (n == 1 || part_of_word(s[at + n]) || s[at + n] == '-') return nullptr;
    for (int i = 0; i < kFunctionKeys; i++)
        if (strlen(kKeys[i].name) == n && !memcmp(kKeys[i].name, s + at, n)) return i || (!at && !s[n]) ? keyask_named(kKeys[i].vk), &kKeys[i] : nullptr;
    return nullptr;
}

}

const PcKey& pckey(int i) { return kKeys[i]; }
int pckey_index(uint32_t vk) {
    for (int i = 0; i < kPcKeyCount; i++)
        if (kKeys[i].vk == vk) return i;
    return keyask_slot(vk);
}

PcKeysFrame pckeys_frame(uint32_t now, uint32_t ms) {
    static const uint32_t kAll = mask_of_all();
    const uint32_t fresh = now & ~g_before, gone = g_mine & ~now;
    g_before = now;
    PcKeysFrame out{};
    if (fresh & kPadPanel) g_holding = true, g_used = false, g_since = ms;
    if (g_holding && !(now & kPadPanel)) {
        g_holding = false;
        out.panel = !g_used && ms - g_since < kLongMs;
    }
    if (g_holding) {
        const uint32_t with = fresh & kAll;
        out.down = keys_of(with);
        g_mine |= with;
        if (with) g_used = true;
        out.panel = !g_used && ms - g_since >= kLongMs;
    }
    out.up = keys_of(gone);
    g_mine &= ~gone;
    out.hide = kPadPanel | g_mine | (g_holding ? kAll & ~now : 0);
    out.take = (now & kPadPanel) | g_mine;
    return out;
}

bool pckeys_chord() { return g_holding && g_used; }
uint16_t pckeys_forget(uint32_t now) {
    const uint16_t held = keys_of(g_mine);
    g_before = now, g_mine = 0, g_holding = g_used = false;
    return held;
}

namespace {
size_t without_separator(const char* s, size_t n) {
    const auto spaces = [&] { while (n && s[n - 1] == ' ') n--; };
    spaces();
    if (n >= 2 && !memcmp(s + n - 2, "\xC2\xB7", 2)) n -= 2, spaces();
    return n;
}
}

const char* pckeys_text(const char* s, char* out, size_t room, bool symbols) {
    if (!s) return s;
    if (symbols) padword_label(s);
    size_t n = 0;
    bool changed = false, dropped = false;
    for (size_t at = 0; s[at];) {
        const PcKey* const named = key_at(s, at);
        const PcKey* const key = named ? named : letter_at(s, at);
        const PadWord* const pad = key ? nullptr : padword_at(s, at, symbols);
        const PcWord pc = key || pad ? PcWord{nullptr, 0} : pcword_at(s, at, symbols);
        const char* const from = key ? key->shown : pad ? (symbols ? pad->symbol : pad->word) : pc.text ? pc.text : s + at;
        const size_t len = key || pad || pc.text ? strlen(from) : 1;
        const size_t gone = named ? strlen(key->name) : pad ? strlen(pad->xbox) : pc.text ? pc.gone : 1;
        if (n + len >= room) return s;
        memcpy(out + n, from, len);
        n += len, at += gone;
        changed = changed || key || pad || pc.text;
        dropped = pc.text && !*pc.text;
    }
    if (dropped) n = without_separator(out, n);
    if (symbols && n > 4 && out[n - 1] == ']' && out[n - 2] >= 'A' && out[n - 2] <= 'Z' && out[n - 3] == '[' && out[n - 4] == ' ') n -= 4, changed = true;
    out[n] = 0;
    return changed ? out : s;
}

const char* pckeys_key(const char* s, char* out, size_t room, bool symbols) {
    const char* whole = pcword_shortcut(s);
    if (!whole) whole = pcword_exact(s, symbols);
    if (whole) return strlen(whole) < room ? static_cast<const char*>(memcpy(out, whole, strlen(whole) + 1)) : s;
    size_t n = 0;
    for (const char* p = s; *p;) {
        const char* end = p;
        while (*end && *end != '+' && *end != ' ') end++;
        const PadWord* const pad = end > p ? padword_exact(p, static_cast<size_t>(end - p)) : nullptr;
        if (end > p && !pad) return pckeys_text(s, out, room, symbols);
        const char* const from = pad ? (symbols ? pad->symbol : pad->word) : p;
        const size_t len = pad ? strlen(from) : 1;
        if (n + len >= room) return s;
        memcpy(out + n, from, len);
        n += len, p = pad ? end : p + 1;
    }
    out[n] = 0;
    return n ? out : s;
}

}
