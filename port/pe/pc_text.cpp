#include "pc_text.h"

#include <string.h>

#include "abi.h"
#include "host_api.h"
#include "win.h"
#include "../../host/core/turn_meter.h"

extern "C" {
void nativePush64(uint64_t v);
uint64_t* nativeCall();
}

namespace vp {
namespace pe {
namespace {

constexpr int kKinds = 16, kLent = 16, kInside = 8;
constexpr int kSlots = 16;
constexpr uint64_t kLowest = 0x10000, kHighest = 1ull << 47;

struct Kind { uint64_t theirs; uint64_t slots[kSlots]; };
struct Loan { uint64_t* giver; uint64_t theirs; };
Kind g_kinds[kKinds];
int g_kind_count, g_loan_count;
Loan g_loans[kLent];
TextStats g_stats;

bool unboxed(const char* s, char* out, size_t room) {
    const char* const open = strstr(s, "<b>");
    const char* const close = open ? strstr(open, "</b>") : nullptr;
    if (!close) return false;
    char key[24] = {};
    const char* at = nullptr;
    bool drawing = false, after_font = false;
    for (const char* p = open + 3; p < close;) {
        if (*p == '<') {
            after_font = strncmp(p, "<font", 5) == 0;
            while (p < close && *p != '>') p++;
            p++;
            continue;
        }
        const char* end = p;
        while (end < close && *end != '<') end++;
        bool only_drawing = true;
        for (const char* c = p; c < end;) {
            if (strncmp(c, "&nbsp;", 6) == 0) c += 6;
            else if (*c == 'I' || *c == '|') drawing = true, c++;
            else if (*c == ' ' || *c == '\n' || *c == '\r') c++;
            else { only_drawing = false; break; }
        }
        if (!only_drawing) {
            const size_t n = static_cast<size_t>(end - p);
            if (*key || !after_font || n >= sizeof key || strncmp(end, "</font>", 7) != 0) return false;
            memcpy(key, p, n), at = p;
        }
        p = end;
    }
    if (!drawing || !*key) return false;
    char named[32];
    const char* const to = host_key_name(key, named, sizeof named);
    if (!strcmp(to, key)) return false;
    const bool same_box = strlen(to) <= strlen(key) + 1;
    size_t n = 0;
    const auto put = [&](const char* from, size_t len) {
        if (n + len >= room) return false;
        memcpy(out + n, from, len), n += len;
        return true;
    };
    if (same_box) {
        const char* const rest = at + strlen(key);
        if (!put(s, static_cast<size_t>(at - s)) || !put(to, strlen(to)) || !put(rest, strlen(rest))) return false;
        return out[n] = 0, true;
    }
    bool fits = put(s, static_cast<size_t>(open - s)) && put("<b>", 3);
    for (const char* c = to; fits && *c; c++) fits = *c == '+' ? put(" + ", 3) : put(c, 1);
    if (!fits || !put(close, strlen(close))) return false;
    out[n] = 0;
    return true;
}

const char* shown(const char* s) {
    constexpr int kTexts = 8, kMost = 768;
    static char rooms[kTexts][kMost];
    static int next;
    static char plain[kMost];
    if (!s) return s;
    const bool boxed = unboxed(s, plain, sizeof plain);
    const char* const from = boxed ? plain : s;
    const char* to = host_button_names(from, rooms[next], kMost, false);
    if (to == plain) memcpy(rooms[next], plain, strlen(plain) + 1), to = rooms[next];
    if (to != s) next = (next + 1) % kTexts;
    return to;
}
const char* letters(void* giver) {
    const uint64_t* const table = *static_cast<uint64_t* const*>(giver);
    const uint64_t* const theirs = reinterpret_cast<const uint64_t*>(table[-1]);
    return shown(reinterpret_cast<MsFn<const char*, void*>>(theirs[kPcTextSlot])(giver));
}
uint64_t nothing() { return 0; }

const uint64_t* words(uint64_t p, uint64_t n) {
    return p >= kLowest && p < kHighest && p % 8 == 0 && host_readable(p, n * 8) ? reinterpret_cast<const uint64_t*>(p) : nullptr;
}
bool inside(const Module* m, uint64_t p) { return p - reinterpret_cast<uint64_t>(m->base) < m->size; }

bool is_pc_table(uint64_t table) {
    const uint64_t* const t = words(table, kPcTextSlot + 1);
    const Module* const m = t ? module_at(t) : nullptr;
    if (!m || !m->image) return false;
    for (uint32_t i = 0; i < kPcTextSlot; i++)
        if (t[i] && !inside(m, t[i])) return false;
    return inside(m, t[kPcTextSlot]);
}

const uint64_t* ps5_table(uint64_t theirs) {
    for (int i = 0; i < g_kind_count; i++)
        if (g_kinds[i].theirs == theirs) return g_kinds[i].slots;
    if (g_kind_count == kKinds) return nullptr;
    Kind& k = g_kinds[g_kind_count++];
    k.theirs = theirs;
    for (uint64_t& s : k.slots) s = reinterpret_cast<uint64_t>(&nothing);
    k.slots[kPs5TextSlot] = reinterpret_cast<uint64_t>(&letters);
    return k.slots;
}

void lend(uint64_t text) {
    const uint64_t* const t = words(text + kTextGiver, 1);
    const uint64_t* const giver = t ? words(*t, 1) : nullptr;
    if (!giver || !is_pc_table(*giver)) return;
    const uint64_t* const table = g_loan_count < kLent && host_writable(*t, 8) ? ps5_table(*giver) : nullptr;
    if (!table) { g_stats.refused++; return; }
    uint64_t* const to = const_cast<uint64_t*>(giver);
    g_loans[g_loan_count++] = {to, *to};
    *to = reinterpret_cast<uint64_t>(table);
    g_stats.lent++;
}

}

void text_push(uint64_t arg) {
    if (const Timed timed(kCostText); words(arg, 1)) {
        lend(arg);
        for (int i = 0; i < kInside; i++) {
            const uint64_t* const field = words(arg + static_cast<uint64_t>(i) * 8, 1);
            if (!field) break;
            if (words(*field, 1)) lend(*field);
        }
    }
    nativePush64(arg);
}

uint64_t* text_call() {
    uint64_t* const r = nativeCall();
    while (g_loan_count) g_loan_count--, *g_loans[g_loan_count].giver = g_loans[g_loan_count].theirs;
    return r;
}

TextStats text_stats() { return g_stats; }

}
}
