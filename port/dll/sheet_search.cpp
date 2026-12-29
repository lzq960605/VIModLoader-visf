#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hexword.h"
#include "host_api.h"
#include "original.h"
#include "sheets.h"
#include "vfs.h"

namespace vp {
namespace {

constexpr const char* kNotes = "viceport/fichas.txt";
constexpr uint32_t kStep = 64u << 10, kFront = 16;
constexpr uint32_t kMostRead = 8u << 20;
constexpr uint64_t kSlice = 3'000'000;
constexpr uint32_t kKinds = 0xFF;
constexpr int kMostWanted = 16, kSamples = 12, kEnough = 3;

struct Kind { uint32_t number, upper; bool known; };
uint64_t g_slice;
uint64_t* g_words;

bool breathe() {
    if (__builtin_ia32_rdtsc() - g_slice < kSlice) return true;
    const bool on = host_wait(0);
    g_slice = __builtin_ia32_rdtsc();
    return on;
}

bool scan(const Original& from, SheetScan* scans, int n, uint32_t most = kMostRead) {
    const uint32_t body = from.stored > kFront ? from.stored - kFront : 0, size = body < most ? body : most;
    for (uint32_t at = 0; at < size; at += kStep) {
        const uint32_t part = size - at < kStep ? size - at : kStep;
        if (original_read(from, kFront + at, g_words, part) != part) return false;
        for (int i = 0; i < n; i++) sheet_scan(&scans[i], g_words, part / 8, at / 8);
        if (!breathe()) return false;
    }
    return size != 0;
}

struct Fit { int good, read; };
Fit try_kind(uint32_t kind, const SheetEntry* known, int n) {
    constexpr uint32_t kGlance = 2u << 20;
    const uint32_t count = original_count(kind);
    Fit fit = {};
    for (int i = 0; i < n && (fit.good || fit.read < kEnough); i++) {
        Original from;
        SheetScan s{known[i].model};
        const uint32_t number = known[i].sheet & kSheetNumber;
        if (number >= count || !original_at(kind, number, &from) || !scan(from, &s, 1, kGlance)) continue;
        fit.read++, fit.good += s.described;
    }
    return fit;
}
bool fits(const Fit& f) { return f.good >= kEnough && f.good * 4 >= f.read * 3; }

Kind learn() {
    SheetEntry known[kSamples];
    const int n = sheet_samples(known, kSamples);
    const uint32_t upper = n ? known[0].sheet & ~kSheetNumber : 0, likely = upper / (kSheetNumber + 1);
    bool same = true;
    for (int i = 1; i < n; i++) same = same && (known[i].sheet & ~kSheetNumber) == upper;
    Kind best = {likely, upper, false};
    Fit fit = {};
    for (uint32_t k = 0; same && n >= kEnough && k <= kKinds && !fits(fit); k++) {
        const uint32_t kind = k ? k - 1 : likely;
        if (kind >= kKinds || (k && kind == likely)) continue;
        const Fit f = try_kind(kind, known, n);
        if (f.good > fit.good || !k) fit = f, best.number = kind;
        if (!breathe()) return {};
    }
    best.known = same && fits(fit);
    char line[200];
    snprintf(line, sizeof line, "[fichas] %u piezas apuntadas; clase %x, %d de %d la describen, encima %x%s%s", sheet_total(), best.number, fit.good, fit.read, upper, same ? "" : " (no siempre)",
             best.known ? "" : ": no me fio, no se toca nada");
    host_log(line);
    return best;
}

void found(uint64_t model, const Kind& kind, const Original& from, const char* how) {
    const OriginalName name = original_name(from);
    void* const room = malloc(sheet_room(model));
    const bool late = sheet_known(model), put = !late && sheet_put({model, kind.upper | from.number}, room);
    if (!put) free(room);
    char line[220];
    snprintf(line, sizeof line, "[fichas] pieza %llx: en la ficha %x (%x %llx, %u bytes), %s; %s", static_cast<unsigned long long>(model), from.number, name.hash32,
             static_cast<unsigned long long>(name.hash64), from.stored, how, put ? "apuntada" : late ? "el juego ya la conoce, no hace falta" : "no se pudo apuntar");
    host_log(line);
}

bool from_notes(uint64_t model, const Kind& kind, const char* notes) {
    for (const char* line = notes; line; line = strchr(line, '\n')) {
        if (*line == '\n') line++;
        const char* at = line;
        if (hex_word(&at) != model || hex_word(&at) != kind.number) continue;
        const uint32_t hash32 = static_cast<uint32_t>(hex_word(&at));
        const uint64_t hash64 = hex_word(&at);
        Original from;
        SheetScan s{model};
        if (!original_find(kind.number, hash32, hash64, &from) || !scan(from, &s, 1) || !s.described) continue;
        return found(model, kind, from, "ya se sabia"), true;
    }
    return false;
}

char* load_notes() {
    size_t size = 0;
    char* const raw = vfs_load(kNotes, &size);
    char* const text = raw ? static_cast<char*>(malloc(size + 1)) : nullptr;
    if (text) memcpy(text, raw, size), text[size] = 0;
    free(raw);
    return text;
}

void note(uint64_t model, const Kind& kind, const Original& from) {
    char* const was = load_notes();
    const size_t before = was ? strlen(was) : 0, room = before + 80;
    char* const now = static_cast<char*>(malloc(room));
    const OriginalName name = original_name(from);
    if (now) {
        if (before) memcpy(now, was, before);
        const int n = snprintf(now + before, room - before, "%llx %x %x %llx\n", static_cast<unsigned long long>(model), kind.number, name.hash32, static_cast<unsigned long long>(name.hash64));
        if (!vfs_write(kNotes, now, before + static_cast<size_t>(n))) host_log("[fichas] no se pudo guardar lo encontrado");
    }
    free(now), free(was);
}

void look(const uint64_t* models, int n, const Kind& kind) {
    SheetScan left[kMostWanted];
    int lefts = 0;
    char* const notes = load_notes();
    for (int i = 0; i < n; i++) if (!from_notes(models[i], kind, notes)) left[lefts++] = {models[i]};
    free(notes);
    const uint32_t count = original_count(kind.number), began = host_ms();
    uint32_t there = 0, unread = 0, used[kMostWanted] = {};
    for (uint32_t i = 0; i < count && lefts; i++) {
        Original from;
        if (!breathe()) return;
        if (!original_at(kind.number, i, &from) || from.stored <= kFront) continue;
        there++;
        for (int k = 0; k < lefts; k++) left[k] = {left[k].model};
        if (!scan(from, left, lefts)) unread++;
        for (int k = 0; k < lefts;) {
            if (!left[k].described) {
                used[k] += left[k].times != 0, k++;
                continue;
            }
            char how[48];
            snprintf(how, sizeof how, "tras %u en %u ms", there, host_ms() - began);
            found(left[k].model, kind, from, how), note(left[k].model, kind, from);
            left[k] = left[--lefts], used[k] = used[lefts];
        }
    }
    for (int k = 0; k < lefts; k++) {
        char line[200];
        snprintf(line, sizeof line, "[fichas] pieza %llx: en ninguna de las %u fichas (%u sin leer; %u la usan), %u ms", static_cast<unsigned long long>(left[k].model), there, unread, used[k],
                 host_ms() - began);
        host_log(line);
    }
}

}

void sheet_search() {
    constexpr uint32_t kIdleMs = 500;
    Kind kind = {};
    while (host_wait(kIdleMs)) {
        uint64_t models[kMostWanted];
        const int n = sheet_take(models, kMostWanted);
        if (!n) continue;
        char line[120];
        snprintf(line, sizeof line, "[fichas] el juego no conoce %d que pide un mod (%llx): a buscar en cual estan", n, static_cast<unsigned long long>(models[0]));
        host_log(line);
        g_slice = __builtin_ia32_rdtsc();
        if (!g_words) g_words = static_cast<uint64_t*>(malloc(kStep));
        if (!g_words) return;
        if (!kind.known && !(kind = learn()).known) return;
        look(models, n, kind);
    }
}

}
