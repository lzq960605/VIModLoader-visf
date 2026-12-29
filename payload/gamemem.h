#pragma once
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <unistd.h>

#ifndef GAME_SYSCTL
#define GAME_SYSCTL sysctl
#endif
#define GAME_PAGE 0x4000ull
#define MEM_CHUNK 0x10000u
#define PROT_RW 3
#define PROT_X 4
#define PROT_RWX 7

static uint64_t g_own_authid;
static uint8_t g_own_caps[16];
static int g_own_known;

static void mem_begin(void) {
    const pid_t me = getpid();
    g_own_authid = kernel_get_ucred_authid(me);
    g_own_known = g_own_authid && !kernel_get_ucred_caps(me, g_own_caps);
}
static int mem_failed(void) {
    const pid_t me = getpid();
    if (g_own_known && kernel_get_ucred_authid(me) != g_own_authid) {
        kernel_set_ucred_authid(me, g_own_authid);
        kernel_set_ucred_caps(me, g_own_caps);
    }
    return -1;
}

static int mem_read(int pid, uint64_t addr, void* dst, size_t n) {
    for (uint8_t* p = dst; n;) {
        const size_t chunk = n > MEM_CHUNK ? MEM_CHUNK : n;
        memset(p, 0, chunk);
        if (mdbg_copyout(pid, (intptr_t)addr, p, chunk)) return mem_failed();
        p += chunk, addr += chunk, n -= chunk;
    }
    return 0;
}
extern intptr_t KERNEL_ADDRESS_DMAP_BASE;

#define PMAP_TOP 0x20
#define PTE_NO_RUN (1ull << 63)
#define PTE_RUN_ONLY (1ull << 58)
#define PTE_WRITE 2ull
#define PTE_USER 4ull
#define PTE_FRAME 0xffffffffff000ull
static int g_tables_of, g_proven;
static void mem_new_game(void) { g_tables_of = g_proven = 0; }
static uint64_t page_tables(int pid) {
    static uint64_t tables;
    if (g_tables_of == pid) return tables;
    const intptr_t proc = kernel_get_proc(pid);
    uint64_t space = 0;
    if (!proc || kernel_copyout(proc + (intptr_t)KERNEL_OFFSET_PROC_P_VMSPACE, &space, 8) || !space ||
        kernel_copyout((intptr_t)(space + (uint64_t)KERNEL_OFFSET_VMSPACE_VM_PMAP + PMAP_TOP), &tables, 8) || !tables) return 0;
    g_tables_of = pid;
    return tables;
}
static uint64_t g_page_marks;
static uint64_t page_entry(int pid, uint64_t at, int* level, intptr_t* where) {
    uint64_t e = 0;
    g_page_marks = 0;
    intptr_t table = (intptr_t)page_tables(pid);
    if (!table) return 0;
    for (*level = 3; *level >= 0; --*level) {
        *where = table + (intptr_t)(at >> (12 + 9 * *level) & 511) * 8;
        if (kernel_copyout(*where, &e, 8) || !(e & 1)) return 0;
        g_page_marks |= e & (PTE_NO_RUN | PTE_RUN_ONLY);
        if (*level == 0 || e & 0x80) return e;
        table = KERNEL_ADDRESS_DMAP_BASE + (intptr_t)(e & PTE_FRAME);
    }
    return 0;
}

static int only_runs(int pid, uint64_t at) {
    int level = 0;
    intptr_t where = 0;
    return page_entry(pid, at, &level, &where) && g_page_marks & PTE_RUN_ONLY;
}

static uint64_t frame_of(int pid, uint64_t at) {
    int level = 0;
    intptr_t where = 0;
    const uint64_t e = page_entry(pid, at, &level, &where), size = 1ull << (12 + 9 * (e ? level : 0));
    return e ? (e & PTE_FRAME & ~(size - 1)) + (at & (size - 1)) : 0;
}

#define OURS_MAX 16
static int g_only_data, g_ours_count;
static struct { uint64_t begin, end; } g_ours[OURS_MAX];
static int is_ours(uint64_t page) {
    for (int i = 0; i < g_ours_count; i++)
        if (page >= g_ours[i].begin && page < g_ours[i].end) return 1;
    return 0;
}
static int page_forbidden(int pid, uint64_t page) {
    int level = 0;
    intptr_t where = 0;
    const uint64_t e = page_entry(pid, page, &level, &where);
    if (!g_only_data && !(g_page_marks & PTE_RUN_ONLY)) return 0;
    const int runs = !(g_page_marks & PTE_NO_RUN), written = (e & PTE_WRITE) != 0;
    if (e && e & PTE_USER && !(g_page_marks & PTE_RUN_ONLY) && (!runs || written || is_ours(page))) return 0;
    printf("pagina 0x%llx: %s, no la toco (0x%016llx, nivel %d)\n", (unsigned long long)page, !e ? "no esta" : e & PTE_USER ? "es codigo" : "es del sistema", (unsigned long long)e, level);
    return 1;
}

int kernel_proc_getpaddr(pid_t pid, intptr_t addr, uint64_t* physical, uint64_t* left);
#define CHECK_CHUNK 0x1000u

#define SAME_TRIES 100
static const char* same_chunk(int pid, uint64_t at, uint64_t physical, uint8_t* seen, uint8_t* real) {
    for (int i = 0; i < SAME_TRIES; i++) {
        if (mem_read(pid, at, seen, CHECK_CHUNK)) return "no se lee desde el juego";
        if (kernel_copyout(KERNEL_ADDRESS_DMAP_BASE + (intptr_t)physical, real, CHECK_CHUNK)) return "no se lee la fisica";
        if (!memcmp(seen, real, CHECK_CHUNK)) return 0;
    }
    return "no coincide";
}

static uint64_t physical_page(int pid, uint64_t page) {
    static uint8_t seen[CHECK_CHUNK], real[CHECK_CHUNK];
    uint64_t first = 0;
    int blank = 1;
    for (uint64_t at = 0; at < GAME_PAGE; at += CHECK_CHUNK)
        if (page_forbidden(pid, page + at)) return 0;
    for (uint64_t at = 0; at < GAME_PAGE; at += CHECK_CHUNK) {
        const uint64_t physical = frame_of(pid, page + at);
        uint64_t theirs = 0, left = 0;
        const char* wrong = 0;
        if (!physical) wrong = "no esta en el mapa";
        else if (at ? physical != first + at : physical % GAME_PAGE) wrong = "no va seguida";
        else if (g_proven != pid && (kernel_proc_getpaddr(pid, (intptr_t)(page + at), &theirs, &left) || theirs != physical)) wrong = "el SDK dice otra";
        else wrong = same_chunk(pid, page + at, physical, seen, real);
        if (wrong) {
            printf("pagina 0x%llx: %s (fisica 0x%llx)\n", (unsigned long long)(page + at), wrong, (unsigned long long)physical);
            return 0;
        }
        if (!at) first = physical;
        for (size_t i = 0; blank && i < sizeof seen; i++) blank = !seen[i];
    }
    if (!blank) g_proven = pid;
    else if (g_proven != pid) { printf("pagina 0x%llx: vacia, no se puede comprobar\n", (unsigned long long)page); return 0; }
    return first;
}

#define NO_EXECUTE 0x80u
static int page_set_execute(int pid, uint64_t at, uint64_t size, int allowed) {
    const uint64_t first = at;
    for (const uint64_t end = at + size; at < end;) {
        int level = 0;
        intptr_t where = 0;
        const uint64_t e = page_entry(pid, at, &level, &where), whole = 1ull << (12 + 9 * (e ? level : 0));
        if (!e || g_proven != pid) {
            printf("0x%llx: su entrada no cuadra, no la toco\n", (unsigned long long)at);
            return -1;
        }
        const uint8_t before = (uint8_t)(e >> 56), after = allowed ? before & (uint8_t)~NO_EXECUTE : before | NO_EXECUTE;
        if (after != before && kernel_copyin(&after, where + 7, 1)) return -1;
        at += whole - (at & (whole - 1));
    }
    if (allowed && g_ours_count < OURS_MAX) g_ours[g_ours_count].begin = first, g_ours[g_ours_count++].end = first + size;
    return 0;
}
static int mem_write(int pid, uint64_t addr, const void* src, size_t n) {
    for (const uint8_t* p = src; n;) {
        const uint64_t page = addr & ~(GAME_PAGE - 1), inside = addr - page, physical = physical_page(pid, page);
        const size_t chunk = n > GAME_PAGE - inside ? GAME_PAGE - inside : n;
        for (size_t at = 0; physical && at < chunk; at += CHECK_CHUNK)
            if (kernel_copyin(p + at, KERNEL_ADDRESS_DMAP_BASE + (intptr_t)(physical + inside + at), chunk - at > CHECK_CHUNK ? CHECK_CHUNK : chunk - at)) return -1;
        if (!physical) return -1;
        p += chunk, addr += chunk, n -= chunk;
    }
    return 0;
}

struct Region { uint64_t begin, end; int protection; };

static struct Region* mem_map(int pid, size_t* count) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, pid};
    const size_t head = offsetof(struct kinfo_vmentry, kve_path);
    size_t n = 0, got = 0;
    *count = 0;
    if (GAME_SYSCTL(mib, 4, 0, &n, 0, 0) || !n) return 0;
    n += n / 4 + 8192;
    uint8_t* const raw = malloc(n);
    struct Region* const out = raw ? malloc((n / head + 1) * sizeof *out) : 0;
    if (!out || GAME_SYSCTL(mib, 4, raw, &n, 0, 0)) { free(raw), free(out); return 0; }
    for (size_t at = 0; at + head <= n;) {
        struct kinfo_vmentry e;
        memcpy(&e, raw + at, head);
        if (e.kve_structsize < (int)head) break;
        out[got++] = (struct Region){e.kve_start, e.kve_end, e.kve_protection};
        at += (size_t)e.kve_structsize;
    }
    free(raw);
    *count = got;
    return out;
}

static int map_protection(const struct Region* m, size_t count, uint64_t begin, uint64_t end) {
    int common = PROT_RWX;
    for (size_t i = 0; i < count && begin < end; i++) {
        if (m[i].end <= begin) continue;
        if (m[i].begin > begin) return -1;
        common &= m[i].protection;
        begin = m[i].end;
    }
    return begin < end ? -1 : common;
}

static uint64_t map_hole(const struct Region* m, size_t count, uint64_t from, uint64_t limit, uint64_t size) {
    uint64_t at = (from + GAME_PAGE - 1) & ~(GAME_PAGE - 1);
    for (size_t i = 0; i < count; i++) {
        if (m[i].end <= at) continue;
        if (m[i].begin >= at && m[i].begin - at >= size) break;
        at = (m[i].end + GAME_PAGE - 1) & ~(GAME_PAGE - 1);
    }
    return at < limit && limit - at >= size ? at : 0;
}

static int map_add_execute(int pid, const struct Region* m, size_t count, uint64_t at, uint64_t size) {
    for (size_t i = 0; i < count; i++) {
        if (m[i].end <= at || m[i].begin >= at + size) continue;
        const intptr_t inside = (intptr_t)(m[i].begin > at ? m[i].begin : at);
        const int before = kernel_get_vmem_protection(pid, inside, 1);
        if (before < 0) return -1;
        if (before & PROT_X) continue;
        if (kernel_set_vmem_protection(pid, inside, 1, before | PROT_X)) return -1;
        printf("permisos en 0x%llx: 0x%x -> 0x%x\n", (unsigned long long)inside, (unsigned)before, (unsigned)(before | PROT_X));
    }
    return 0;
}

static int mem_make_executable(int pid, uint64_t at, uint64_t size) {
    for (int attempt = 0; attempt < 20; attempt++) {
        size_t n = 0;
        struct Region* m = mem_map(pid, &n);
        const int put = m ? map_add_execute(pid, m, n, at, size) : -1;
        free(m);
        m = put ? 0 : mem_map(pid, &n);
        const int now = m ? map_protection(m, n, at, at + size) : -1;
        free(m);
        if (now == PROT_RWX) return 0;
        usleep(5000);
    }
    return -1;
}
