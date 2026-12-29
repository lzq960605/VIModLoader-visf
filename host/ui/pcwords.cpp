#include "pcwords.h"

#include <stdint.h>
#include <string.h>

#include "keyask.h"
#include "padwords.h"
#include "pckeys.h"
#include "textscan.h"

namespace vp {
namespace {

constexpr size_t kColumn = 3;
#define DOT "\xC2\xB7"

enum class Kind : uint8_t {
    Always,
    Key,
    Held,
    Wheel,
    Gone,
};
struct Word { const char* pc; Kind kind; uint32_t vk; const char *word, *symbol; };
#define CROSS "\xE2\x9C\x95"
#define CIRCLE "\xE2\x97\x8B"
constexpr Word kWords[] = {
    {"Esc", Kind::Always, 0x1B, "Circle", CIRCLE}, {"RMB", Kind::Always, 0, "R2", "R2"}, {"LMB", Kind::Always, 0, "Touch", "Touch"},
    {"PgUp", Kind::Always, 0x21, "L1", "L1"}, {"PgDn", Kind::Always, 0x22, "R1", "R1"},
    {"Enter", Kind::Key, 0x0D, "X", CROSS}, {"Intro", Kind::Key, 0x0D, "X", CROSS}, {"Entr\xC3\xA9" "e", Kind::Key, 0x0D, "X", CROSS}, {"Eingabe", Kind::Key, 0x0D, "X", CROSS}, {"Invio", Kind::Key, 0x0D, "X", CROSS},
    {"Arrows", Kind::Key, 0x26, "D-pad", "D-pad"}, {"Flechas", Kind::Key, 0x26, "D-pad", "D-pad"}, {"Fl\xC3\xA8" "ches", Kind::Key, 0x26, "D-pad", "D-pad"}, {"Pfeile", Kind::Key, 0x26, "D-pad", "D-pad"},
    {"Pfeiltasten", Kind::Key, 0x26, "D-pad", "D-pad"}, {"Frecce", Kind::Key, 0x26, "D-pad", "D-pad"}, {"Setas", Kind::Key, 0x26, "D-pad", "D-pad"}, {"Strza\xC5\x82ki", Kind::Key, 0x26, "D-pad", "D-pad"},
    {"Shift", Kind::Held, 0, "L2", "L2"}, {"Maj", Kind::Held, 0, "L2", "L2"}, {"May\xC3\xBA" "s", Kind::Held, 0, "L2", "L2"}, {"Umschalt", Kind::Held, 0, "L2", "L2"}, {"Maiusc", Kind::Held, 0, "L2", "L2"},
    {"Wheel", Kind::Wheel, 0, "2 fingers", "2 fingers"}, {"Rueda", Kind::Wheel, 0, "2 dedos", "2 dedos"}, {"Molette", Kind::Wheel, 0, "2 doigts", "2 doigts"}, {"Rad", Kind::Wheel, 0, "2 Finger", "2 Finger"},
    {"Mausrad", Kind::Wheel, 0, "2 Finger", "2 Finger"}, {"Rotella", Kind::Wheel, 0, "2 dita", "2 dita"}, {"Roda", Kind::Wheel, 0, "2 dedos", "2 dedos"}, {"K\xC3\xB3\xC5\x82ko", Kind::Wheel, 0, "2 palce", "2 palce"},
    {"Ctrl", Kind::Gone, 0, nullptr, nullptr}, {"Strg", Kind::Gone, 0, nullptr, nullptr}, {"Alt", Kind::Gone, 0, nullptr, nullptr}, {"Tab", Kind::Gone, 0x09, nullptr, nullptr}};

bool dot_at(const char* s, size_t at) { return starts(s + at, DOT); }
bool dot_before(const char* s, size_t at) { return at >= 2 && dot_at(s, at - 2); }
bool is_list(const char* s) {
    for (; *s; s++)
        if (gap_after(s) >= kColumn) return true;
    return false;
}
bool heads(const char* s, size_t at) {
    const size_t gap = gap_before(s, at);
    return is_list(s) && (gap == at || gap >= kColumn);
}
bool loose(const char* s, size_t at, size_t n) { return !(at && in_word(s[at - 1])) && !in_word(s[at + n]); }

size_t arrows_at(const char* s, size_t at) {
    const auto arrow = [s](size_t i) { return starts(s + i, "\xE2\x86") && static_cast<uint8_t>(s[i + 2]) >= 0x90 && static_cast<uint8_t>(s[i + 2]) <= 0x93; };
    size_t end = 0;
    int count = 0;
    for (size_t i = at; arrow(i); count++) {
        end = i + 3, i = end;
        while (s[i] == ' ' || s[i] == '/') i++;
    }
    return count >= 2 ? end - at : 0;
}

bool has_keys(const char* s) {
    for (size_t at = 0; s[at]; at++) {
        if (arrows_at(s, at)) return true;
        for (const Word& w : kWords) {
            const size_t n = strlen(w.pc);
            if (w.kind != Kind::Key && w.kind != Kind::Wheel && starts(s + at, w.pc) && loose(s, at, n)) return true;
        }
    }
    return false;
}

bool is_key(const char* s, size_t at, const Word& w) {
    const size_t end = at + strlen(w.pc), after = gap_after(s + end);
    const char next = s[end + after];
    switch (w.kind) {
    case Kind::Always: return true;
    case Kind::Key: return padword_after_press(s, at) || (heads(s, at) && (after >= kColumn || (after && dot_before(s, at - gap_before(s, at)))));
    case Kind::Held: return next == ':' || (next == '+' && !dot_at(s, at)) || (heads(s, at) && after && letter(next));
    case Kind::Wheel: return heads(s, at) && has_keys(s);
    case Kind::Gone: return heads(s, at) && (after >= kColumn || next == '+');
    }
    return false;
}

size_t column_length(const char* s, size_t at) {
    constexpr size_t kApart = 5;
    size_t i = at;
    for (; s[i]; i++) {
        if (s[i] != ' ') continue;
        const size_t gap = gap_after(s + i);
        if (gap >= kColumn && dot_at(s, i + gap)) return i + gap + 2 + gap_after(s + i + gap + 2) - at;
        if (gap >= kApart) return i + gap - at;
        i += gap - 1;
    }
    return i - at;
}

}

PcWord pcword_at(const char* s, size_t at, bool symbols) {
    const char c = s[at];
    if (c == '\xE2') {
        const size_t n = arrows_at(s, at);
        const int slot = n ? keyask_slot(0x26) : -1;
        return n ? PcWord{slot < 0 ? "D-pad" : "Touch+D-pad", n} : PcWord{nullptr, 0};
    }
    if (c < 'A' || c > 'Z') return {nullptr, 0};
    for (const Word& w : kWords) {
        const size_t n = strlen(w.pc);
        if (c != w.pc[0] || !starts(s + at, w.pc) || !loose(s, at, n) || !is_key(s, at, w)) continue;
        const int slot = keyask_slot(w.vk);
        if (slot >= 0) return {w.vk == 0x26 ? "Touch+D-pad" : pckey(slot).shown, n};
        if (w.kind != Kind::Gone) return {symbols ? w.symbol : w.word, n};
        const size_t length = column_length(s, at);
        return at == 0 && !s[length] ? PcWord{nullptr, 0} : PcWord{"", length};
    }
    return {nullptr, 0};
}

const char* pcword_exact(const char* s, bool symbols) {
    constexpr uint32_t kTab = 0x09;
    for (const Word& w : kWords) {
        if (strcmp(s, w.pc)) continue;
        const int slot = keyask_slot(w.vk);
        if (slot >= 0) return w.vk == 0x26 ? "Touch+D-pad" : pckey(slot).shown;
        if (w.vk == kTab) return "R1";
        return symbols ? w.symbol : w.word;
    }
    return nullptr;
}

namespace {
uint32_t g_undo_seen;
}
const char* pcword_shortcut(const char* s) {
    constexpr const char* kHeld[] = {"Ctrl", "Strg", "Control"};
    for (const char* held : kHeld) {
        if (!starts(s, held)) continue;
        const char* p = s + strlen(held);
        const char* const from = p;
        while (*p == ' ' || *p == '+') p++;
        if (p == from || !*p || p[1]) continue;
        if (*p == 'Z') return g_undo_seen |= kPcUndo, "L2+L1";
        if (*p == 'Y') return g_undo_seen |= kPcRedo, "L2+R1";
    }
    return nullptr;
}
uint32_t pcword_shortcuts() { return g_undo_seen; }

}
