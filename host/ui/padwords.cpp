#include "padwords.h"

#include <string.h>

#include "textscan.h"

namespace vp {
namespace {

constexpr PadWord kWords[] = {
    {"LB", "L1", "L1"}, {"RB", "R1", "R1"}, {"LT", "L2", "L2"}, {"RT", "R2", "R2"}, {"LS", "L3", "L3"}, {"RS", "R3", "R3"},
    {"A", "X", "\xE2\x9C\x95"}, {"B", "Circle", "\xE2\x97\x8B"}, {"X", "Square", "\xE2\x96\xA1"}, {"Y", "Triangle", "\xE2\x96\xB3"},
    {"View", "Touch", "Touch"}, {"Start", "Options", "Options"}};
constexpr int kLetters = 6, kSticks = 4, kPlainWords = 10;

constexpr const char* kPress[] = {"ress", "old", "ap", "ulsa", "resiona", "ant\xC3\xA9n", "remi", "ieni premuto", ("r\xC3\xBC" "cke"), "alte", "ppuyez sur", "aintenez", "ressione", "perte", "egure",
                                  "aci\xC5\x9Bnij", "rzytrzymaj"};

bool after_press(const char* s, size_t at) {
    if (!at || s[at - 1] != ' ') return false;
    for (const char* const p : kPress) {
        const size_t n = strlen(p);
        if (at < n + 2 || memcmp(s + at - 1 - n, p, n) != 0 || !letter(s[at - 2 - n])) continue;
        if (at == n + 2 || !in_word(s[at - 3 - n])) return true;
    }
    return false;
}
bool is_pair(const char* s) {
    return (s[0] == 'L' || s[0] == 'R') && (s[1] == 'B' || s[1] == 'T' || s[1] == 'S') && !in_word(s[2]);
}
bool joined(const char* s, size_t at, size_t n) {
    const size_t before = at - gap_before(s, at), after = at + n + gap_after(s + at + n);
    const bool plus_before = before && (s[before - 1] == '+' || s[before - 1] == '/'), plus_after = s[after] == '+' || s[after] == '/';
    if (plus_after && is_pair(s + after + 1 + gap_after(s + after + 1))) return true;
    if (!plus_before) return false;
    const size_t end = before - 1 - gap_before(s, before - 1);
    return end >= 2 && is_pair(s + end - 2) && (end == 2 || !in_word(s[end - 3]));
}

constexpr size_t kColumn = 3;
bool in_button_list(const char* s) {
    for (size_t at = 0; s[at]; at++)
        if (s[at] != ' ' && (gap_before(s, at) == at || gap_before(s, at) >= kColumn) && (is_pair(s + at) || (starts(s + at, "D-pad") && !in_word(s[at + 5])))) return true;
    return false;
}
bool heads_column(const char* s, size_t at, size_t n) {
    const size_t before = gap_before(s, at), after = gap_after(s + at + n);
    return (before == at || before >= kColumn) && after && letter(s[at + n + after]) && in_button_list(s);
}

bool after_pad_name(const char* s, size_t at) {
    static constexpr const char* kNames[] = {"Pad", "pad", "Mando", "mando", "Controller", "controller", "Manette", "manette", "Controle", "controle"};
    size_t end = at - gap_before(s, at);
    if (end == at || end < 1 || s[end - 1] != ':') return false;
    end -= 1 + gap_before(s, end - 1);
    for (const char* name : kNames) {
        const size_t n = strlen(name);
        if (end >= n && starts(s + end - n, name) && (end == n || !in_word(s[end - n - 1]) || starts(name, "pad"))) return true;
    }
    return false;
}
bool tells_what_it_does(const char* s, size_t at, size_t n) {
    static constexpr const char* kSigns[] = {"LB", "RB", "D-pad", "d-pad", ", View ", "right stick", "left stick"};
    const size_t before = gap_before(s, at);
    const bool opens = before == at || (before == 1 && (s[at - 2] == ',' || (s[at - 2] == '.' && s[at] != 'A')));
    if (!opens || s[at + n] != ' ' || s[at + n + 1] < 'a' || s[at + n + 1] > 'z') return false;
    for (size_t i = 0; s[i]; i++)
        for (const char* sign : kSigns)
            if (starts(s + i, sign)) return true;
    return false;
}

bool has_any(const char* s, const char* const* words, size_t count) {
    for (size_t at = 0; s[at]; at++)
        for (size_t i = 0; i < count; i++)
            if (starts(s + at, words[i])) return true;
    return false;
}
bool names_the_pad(const char* s) {
    static constexpr const char* kNames[] = {"ontroller", "ontrolador", "del control", "ontrole", "ontroler", "amepad", "anette", " mando", "Mando ",
                                             "\xD0\xB5\xD0\xB9\xD0\xBC\xD0\xBF\xD0\xB0\xD0\xB4", "\xEC\xBB\xA8\xED\x8A\xB8\xEB\xA1\xA4\xEB\x9F\xAC",
                                             "\xE3\x82\xB3\xE3\x83\xB3\xE3\x83\x88\xE3\x83\xAD\xE3\x83\xBC\xE3\x83\xA9\xE3\x83\xBC", "\xE6\x89\x8B\xE6\x9F\x84", "\xE6\x89\x8B\xE6\x8A\x8A"};
    return has_any(s, kNames, sizeof kNames / sizeof *kNames);
}
bool among_buttons(const char* s, size_t at) {
    static constexpr const char* kButtons[] = {"uttons", "otones", "outons", "ulsanti", ("ot\xC3\xB5" "es"), "rzycisk", "ndere Tasten"};
    static constexpr const char* kLater[] = {" View ", " Start "};
    return (at || has_any(s, kLater, 2)) && has_any(s, kButtons, sizeof kButtons / sizeof *kButtons);
}
constexpr int kRemembered = 500;
bool g_after_label;
char g_value[24], g_last[24];
int g_value_left;
bool is_value_of_pad(const char* s) { return g_value_left > 0 && !strcmp(s, g_value); }
bool only_buttons(const char* s) {
    size_t at = 0;
    for (;;) {
        size_t n = 0;
        for (const PadWord& w : kWords)
            if (starts(s + at, w.xbox) && !in_word(s[at + strlen(w.xbox)])) n = strlen(w.xbox);
        if (!n) return false;
        at += n, at += gap_after(s + at);
        if (!s[at]) return true;
        if (s[at] != '+') return false;
        at++, at += gap_after(s + at);
    }
}

bool letter_is_button(const char* s, size_t at, bool alone) {
    const size_t before = gap_before(s, at), after = gap_after(s + at + 1);
    const bool first = before == at, last = !s[at + 1 + after];
    if (first && last) return alone;
    if (after_press(s, at) || joined(s, at, 1) || after_pad_name(s, at) || tells_what_it_does(s, at, 1)) return true;
    if (last) return false;
    const char next = s[at + 1 + after];
    if (after >= 2) return (first || before >= 2) && letter(next);
    if (after == 1) return (before >= kColumn && letter(next)) || heads_column(s, at, 1);
    if (next != ':') return false;
    const size_t skip = gap_after(s + at + 2);
    return skip && (first || before >= 1) && letter(s[at + 2 + skip]);
}

}

const PadWord* padword_exact(const char* s, size_t n) {
    for (const PadWord& w : kWords)
        if (strlen(w.xbox) == n && !memcmp(s, w.xbox, n)) return &w;
    return nullptr;
}
void padword_label(const char* s) {
    if (only_buttons(s)) {
        const size_t whole = strlen(s) + 1;
        if (whole > sizeof g_last) return;
        memcpy(g_last, s, whole);
        if (g_after_label) memcpy(g_value, s, whole), g_value_left = kRemembered;
        return;
    }
    g_after_label = names_the_pad(s);
    if (g_value_left) g_value_left--;
    if (g_after_label && is_value_of_pad(g_last)) g_value_left = kRemembered;
    g_last[0] = 0;
}
bool padword_after_press(const char* s, size_t at) { return after_press(s, at); }

const PadWord* padword_at(const char* s, size_t at, bool alone) {
    if (at && (in_word(s[at - 1]) || s[at - 1] == '~')) return nullptr;
    for (int i = 0; i < static_cast<int>(sizeof kWords / sizeof kWords[0]); i++) {
        const size_t n = strlen(kWords[i].xbox);
        if (!starts(s + at, kWords[i].xbox) || in_word(s[at + n]) || s[at + n] == '~') continue;
        if (alone && is_value_of_pad(s)) return &kWords[i];
        if (i >= kPlainWords && (joined(s, at, n) || among_buttons(s, at))) return &kWords[i];
        if (i >= kPlainWords) return heads_column(s, at, n) || after_press(s, at) || tells_what_it_does(s, at, n) ? &kWords[i] : nullptr;
        if (i >= kLetters) return letter_is_button(s, at, alone) ? &kWords[i] : nullptr;
        const size_t gap = gap_before(s, at);
        if (gap && gap < at && digit(s[at - gap - 1])) return nullptr;
        const bool whole = gap == at && !s[at + n + gap_after(s + at + n)];
        return i < kSticks || whole || joined(s, at, n) || after_press(s, at) ? &kWords[i] : nullptr;
    }
    return nullptr;
}

}
