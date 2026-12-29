#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diskread.h"
#include "hexword.h"
#include "host_api.h"
#include "loose.h"
#include "loose_list.h"
#include "vfs.h"

namespace vp {
void originals(const char* list);
bool original_asked(const char* list, const char* path);
namespace {

constexpr uint32_t kAgainMs = 500;
constexpr int kTold = 200;
constexpr uint64_t kEarlyTicks = 12u << 20;

struct Pending { LooseFile file; LooseFacts facts; int last, early; };
struct Work { Pending* list; int all, left, kept, done, next, told, lost, added; uint32_t since; bool looked, ready, over; } g_work;
enum Turn { kFree, kEarly, kScripts };
int g_turn;
bool g_guarded;

void tell(const char* path, Loose r, const LooseFacts& f) {
    char line[400];
    const char* const name = strrchr(path, '/');
    snprintf(line, sizeof line, "[sueltos] %s: %s (n %x, asa %x, antes %x, version %x de %x, %llu bytes, usos %d%s)", name ? name + 1 : path, loose_text(r), f.index, f.handle,
             f.before, f.version, f.wanted, static_cast<unsigned long long>(f.size), f.uses, f.dropped ? ", soltado antes" : "");
    host_log(line);
}

int split(char* text, Pending* out, int room) {
    const size_t size = strlen(text);
    char* const asked = static_cast<char*>(malloc(size + 1));
    if (asked) memcpy(asked, text, size + 1);
    int n = 0;
    for (char *line = text, *next; *line && n < room; line = next) {
        next = line + strcspn(line, "\n");
        if (*next) *next++ = 0;
        uint64_t v[5];
        const char* at = line;
        for (uint64_t& one : v) one = hex_word(&at);
        if (*at == '/' && !(asked && original_asked(asked, at))) out[n++] = {{at, static_cast<uint32_t>(v[0]), v[2] << 32 | v[1], v[3], v[4]}, {}, -1, -1};
    }
    free(asked);
    return n;
}

char* list_text() {
    size_t size = 0;
    char* const text = vfs_load(VP_LOOSE_LIST, &size);
    char* const whole = text ? static_cast<char*>(malloc(size + 1)) : nullptr;
    if (whole) memcpy(whole, text, size), whole[size] = 0;
    free(text);
    return whole;
}

bool has_work() {
    if (g_work.looked) return g_work.list;
    g_work.looked = true, g_work.since = host_ms();
    char* const text = list_text();
    g_work.list = text ? static_cast<Pending*>(calloc(VP_LOOSE_MOST, sizeof(Pending))) : nullptr;
    if (!g_work.list) return free(text), false;
    g_work.all = g_work.left = split(text, g_work.list, VP_LOOSE_MOST);
    return true;
}

Loose put(const Pending& one, LooseFacts* f, bool may_drop) {
    const Loose r = loose_put(one.file, f, may_drop);
    if (!g_guarded && r != Loose::Off) g_guarded = disk_guard(one.file.path);
    return r;
}

void swap(int a, int b) {
    const Pending was = g_work.list[a];
    g_work.list[a] = g_work.list[b], g_work.list[b] = was;
}
void keep(int i) { swap(i, --g_work.left), g_work.kept++, g_work.done++; }
void give_up(int i) { swap(i, --g_work.left), swap(g_work.left, g_work.left + g_work.kept); }

void look_again() {
    for (int i = g_work.left; i < g_work.left + g_work.kept;) {
        if (loose_holds(g_work.list[i].facts)) { i++; continue; }
        swap(i, g_work.left);
        g_work.list[g_work.left].last = -1;
        g_work.left++, g_work.kept--, g_work.done--, g_work.lost++;
        if (i < g_work.left) i = g_work.left;
    }
}

void tell_early() {
    int busy = 0;
    for (int i = 0; i < g_work.left; i++) busy += g_work.list[i].early == static_cast<int>(Loose::Busy);
    char line[160];
    snprintf(line, sizeof line, "[sueltos] antes de los guiones, en %u ms: %d de %d; %d en uso, %d sin sitio, %d vueltos a poner", host_ms() - g_work.since, g_work.done, g_work.all,
             busy, g_work.left - busy, g_work.lost);
    host_log(line);
}

void tell_count() {
    char line[120];
    int n = snprintf(line, sizeof line, "[sueltos] %d de %d puestos", g_work.done, g_work.all);
    if (g_work.added) n += snprintf(line + n, sizeof line - n, ", %d nuevos para el juego", g_work.added);
    if (g_work.left) snprintf(line + n, sizeof line - n, ", faltan %d", g_work.left);
    host_log(line);
}

}

uint32_t loose_before(uint32_t index) {
    for (int i = g_work.left; i < g_work.left + g_work.kept; i++)
        if (g_work.list[i].facts.index == index) return g_work.list[i].facts.before;
    return 0;
}

void loose_early() {
    int free_now = kFree;
    if (!__atomic_compare_exchange_n(&g_turn, &free_now, kEarly, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    if (has_work()) {
        look_again();
        const uint64_t began = __builtin_ia32_rdtsc();
        const bool first = !g_work.ready;
        for (int n = g_work.left; n > 0 && (first || __builtin_ia32_rdtsc() - began < kEarlyTicks); n--) {
            if (g_work.next >= g_work.left) g_work.next = 0;
            Pending& one = g_work.list[g_work.next];
            const Loose r = put(one, &one.facts, false);
            one.early = static_cast<int>(r);
            if (r == Loose::Off) break;
            if (!g_work.ready) g_work.ready = true, g_work.since = host_ms();
            if (r == Loose::Done) keep(g_work.next);
            else g_work.next++;
        }
    }
    __atomic_store_n(&g_turn, kFree, __ATOMIC_RELEASE);
}

void loose_files() {
    for (int was = kFree; !__atomic_compare_exchange_n(&g_turn, &was, kScripts, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) && was != kScripts; was = kFree)
        if (!host_wait(0)) return;
    if (g_work.over) free(g_work.list), g_work = {};
    const bool early = g_work.looked;
    if (!has_work()) return void(g_work = {});
    if (early) look_again(), tell_early();
    int said = -1;
    for (; g_work.left; look_again()) {
        for (int i = 0; i < g_work.left;) {
            Pending& one = g_work.list[i];
            const Loose r = put(one, &one.facts, true);
            const bool news = static_cast<int>(r) != one.last && (r != Loose::Done || one.last != -1);
            if (news && g_work.told < kTold) tell(one.file.path, r, one.facts), g_work.told++;
            one.last = static_cast<int>(r), g_work.added += r == Loose::Done && one.facts.added;
            if (r == Loose::Busy) i++;
            else if (r == Loose::Done) keep(i);
            else give_up(i);
            if (!host_wait(0)) return;
        }
        if (g_work.left && g_work.left != said) tell_count(), said = g_work.left;
        if (g_work.left && !host_wait(kAgainMs)) return;
    }
    tell_count();
    g_work.over = true;
}

void loose_asked() {
    if (char* const text = list_text()) originals(text), free(text);
}

void loose_watch() {
    constexpr uint32_t kEveryMs = 200;
    constexpr int kMost = 60, kMostModels = 400;
    DiskFacts said = {};
    int models = 0;
    for (int told = 0; told < kMost && host_wait(kEveryMs);) {
        if (!g_guarded) continue;
        for (DiskModel m; models < kMostModels && disk_next_model(&m); models++) {
            char line[140];
            snprintf(line, sizeof line, "[sueltos] leido: %u bytes en %llx, cabecera %llx, espera %u%s", m.size, static_cast<unsigned long long>(m.to), static_cast<unsigned long long>(m.head), m.waits,
                     m.result == m.size ? "" : ", INCOMPLETO");
            host_log(line);
        }
        const DiskFacts f = disk_facts();
        const bool first = f.whole && !said.whole, news = f.broken != said.broken || f.mended != said.mended || f.strange != said.strange || f.cured != said.cured || f.late != said.late;
        if (!first && !news) continue;
        char line[240];
        int n = snprintf(line, sizeof line, "[sueltos] lecturas del disco: %u, %u de modelos; fallidas %u, arregladas %u", f.reads, f.whole, f.broken, f.mended);
        if (f.late) n += snprintf(line + n, sizeof line - n, "; sin su memoria %u", f.late);
        if (f.strange) n += snprintf(line + n, sizeof line - n, "; con basura %u, curadas %u", f.strange, f.cured);
        if (f.broken) snprintf(line + n, sizeof line - n, "; la ultima, codigo %x en %llx, %u de %u bytes, a %llx", f.code, static_cast<unsigned long long>(f.at), f.done, f.size,
                               static_cast<unsigned long long>(f.to));
        host_log(line), told++, said = f;
    }
}

}
