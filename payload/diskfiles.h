#pragma once
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../port/rt/diskindex.h"
#include "blockorder.h"
#include "gamemem.h"
#include "placedll.h"
#include "say.h"

#ifndef DISK_PATH
#define DISK_PATH "/data/viceport/files.pak"
#endif
#define DISK_FILES_MAX 65536u
#define DISK_INDEX_MAX (8u << 20)

#define VIEW_PAGE 4096u
struct DiskView { uint8_t *front, *order; uint32_t front_size, pages; };
static void view_free(struct DiskView* v) { free(v->front), free(v->order), *v = (struct DiskView){0}; }
struct DiskSource { char* path; uint64_t offset; struct DiskView view; };
static struct {
    uint8_t* index;
    uint32_t size, count;
    struct DiskSource* from;
    int pak, opened;
    uint32_t opened_file;
    struct stat pak_was;
} g_disk = {.pak = -1, .opened = -1};

static struct VpDiskFile* disk_rows(void) { return (struct VpDiskFile*)(g_disk.index + sizeof(struct VpDiskHead)); }
static const char* disk_text(uint32_t file) { return (const char*)(disk_rows() + g_disk.count) + disk_rows()[file].name; }

static void disk_let_go(void) {
    if (g_disk.opened >= 0) close(g_disk.opened);
    g_disk.opened = -1;
}
static void disk_clear(void) {
    for (uint32_t i = 0; g_disk.from && i < g_disk.count; i++) free(g_disk.from[i].path), view_free(&g_disk.from[i].view);
    free(g_disk.index), free(g_disk.from);
    if (g_disk.pak >= 0) close(g_disk.pak);
    disk_let_go();
    memset(&g_disk, 0, sizeof g_disk);
    g_disk.pak = g_disk.opened = -1;
}

static int read_at(int fd, void* dst, size_t n, off_t at) {
    size_t got = 0;
    while (got < n) {
        const ssize_t r = pread(fd, (uint8_t*)dst + got, n - got, at + (off_t)got);
        if (r <= 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int disk_room(uint32_t count, uint32_t names) {
    disk_clear();
    if (count > DISK_FILES_MAX || names > DISK_INDEX_MAX) return -1;
    const size_t size = sizeof(struct VpDiskHead) + count * sizeof(struct VpDiskFile) + names;
    g_disk.index = calloc(1, size), g_disk.from = calloc(count ? count : 1, sizeof *g_disk.from);
    if (!g_disk.index || !g_disk.from) return disk_clear(), -1;
    const struct VpDiskHead h = {VP_DISK_MAGIC, VP_DISK_VERSION, count, names};
    memcpy(g_disk.index, &h, sizeof h);
    g_disk.size = (uint32_t)size, g_disk.count = count;
    return 0;
}

static int disk_open_pak(const char* path, uint64_t stamp) {
    struct VpPakHead h;
    struct stat st;
    const int fd = open(path, O_RDONLY);
    const char* wrong = 0;
    disk_clear();
    if (fd < 0) wrong = "no esta";
    else if (fstat(fd, &st) || read_at(fd, &h, sizeof h, 0) || h.magic != VP_PAK_MAGIC || h.version != VP_DISK_VERSION) wrong = "no es un paquete de esta version";
    else if (h.total != (uint64_t)st.st_size) wrong = "esta a medio copiar";
    else if (h.stamp != stamp) wrong = "es de otro host.bin";
    else if (disk_room(h.count, h.names)) wrong = "no cabe su indice";
    const size_t rows = wrong ? 0 : h.count * sizeof(struct VpDiskFile);
    uint64_t* const offsets = wrong ? 0 : malloc(h.count * sizeof *offsets + 1);
    if (!wrong && (!offsets || read_at(fd, disk_rows(), rows, sizeof h) || read_at(fd, offsets, h.count * sizeof *offsets, (off_t)(sizeof h + rows)) ||
                   read_at(fd, (uint8_t*)disk_rows() + rows, h.names, (off_t)(sizeof h + rows + h.count * sizeof *offsets)))) wrong = "no se lee";
    for (uint32_t i = 0; !wrong && i < h.count; i++) {
        g_disk.from[i].offset = offsets[i];
        if (offsets[i] > h.total || disk_rows()[i].size > h.total - offsets[i]) wrong = "tiene el indice mal";
    }
    free(offsets);
    if (wrong) {
        printf("files.pak: %s (%s)\n", wrong, path);
        disk_clear();
        if (fd >= 0) close(fd);
        return -1;
    }
    g_disk.pak = fd, g_disk.pak_was = st;
    printf("files.pak: %u ficheros en el disco, indice de %u KB\n", g_disk.count, g_disk.size >> 10);
    return 0;
}

static int view_kind(const struct DiskView* v, uint64_t at) { return at / VIEW_PAGE < v->pages ? v->order[at / VIEW_PAGE] : BLOCKS_SAME; }
static int view_read(int fd, const struct DiskView* v, uint8_t* out, uint32_t n, uint64_t at) {
    if (read_at(fd, out, n, (off_t)at)) return -1;
    if (!v->order) return 0;
    for (uint32_t done = 0; done < n;) {
        const uint32_t inside = (uint32_t)((at + done) % BLOCK_GROUP), left = BLOCK_GROUP - inside, part = left < n - done ? left : n - done;
        const int kind = view_kind(v, at + done);
        if (kind != BLOCKS_SAME && part == BLOCK_GROUP) blocks_to_pc(out + done, kind);
        else if (kind != BLOCKS_SAME) {
            uint8_t group[BLOCK_GROUP];
            if (read_at(fd, group, sizeof group, (off_t)(at + done - inside))) return -1;
            blocks_to_pc(group, kind), memcpy(out + done, group + inside, part);
        }
        done += part;
    }
    return 0;
}

static int disk_read(uint32_t file, uint64_t at, uint32_t n, void* out) {
    struct stat st;
    if (file >= g_disk.count || at > disk_rows()[file].size || n > disk_rows()[file].size - at) return -1;
    const struct DiskSource* const s = &g_disk.from[file];
    if (!s->path) {
        const int same = !fstat(g_disk.pak, &st) && st.st_size == g_disk.pak_was.st_size && st.st_mtime == g_disk.pak_was.st_mtime;
        return same ? read_at(g_disk.pak, out, n, (off_t)(s->offset + at)) : -1;
    }
    if (g_disk.opened < 0 || g_disk.opened_file != file) {
        disk_let_go();
        g_disk.opened = open(s->path, O_RDONLY), g_disk.opened_file = file;
    }
    if (g_disk.opened < 0 || fstat(g_disk.opened, &st) || (uint64_t)st.st_size + s->view.front_size != disk_rows()[file].size) return -1;
    const struct DiskView* const v = &s->view;
    const uint32_t before = at >= v->front_size ? 0 : n < v->front_size - at ? n : (uint32_t)(v->front_size - at);
    if (before) memcpy(out, v->front + at, before);
    return before == n ? 0 : view_read(g_disk.opened, v, (uint8_t*)out + before, n - before, at + before - v->front_size);
}

static int disk_get(uint32_t file, uint64_t at, uint32_t n, void* out) {
    const int st = disk_read(file, at, n, out);
    if (file < g_disk.count && disk_rows()[file].flags & VP_DISK_GAME) disk_let_go();
    return st;
}

static uint32_t serve_read(int pid, const struct VpRead* r) {
    static uint8_t body[VP_READ_MAX];
    if (r->size > sizeof body || disk_get(r->file, r->at, r->size, body)) return VP_READ_FAILED;
    return mem_write(pid, r->dst, body, r->size) ? VP_READ_FAILED : VP_READ_DONE;
}

static int serve_reads(int pid, uint64_t table) {
    struct VpRead r[VP_READS];
    int served = 0;
    if (!table) return 0;
    if (mem_read(pid, table, r, sizeof r)) return -1;
    for (int i = 0; i < VP_READS; i++) {
        if (r[i].state != VP_READ_WANTED) continue;
        const uint32_t state = serve_read(pid, &r[i]), got = state == VP_READ_DONE ? r[i].size : 0;
        const uint64_t row = table + (uint64_t)i * sizeof r[0];
        if (state == VP_READ_FAILED) printf("disco: no puedo dar %s\n", r[i].file < g_disk.count ? disk_text(r[i].file) : "un fichero que no existe");
        if (mem_write(pid, row + offsetof(struct VpRead, got), &got, sizeof got) || mem_write(pid, row, &state, sizeof state)) return -1;
        served++;
    }
    return served;
}

static uint64_t dll_pages(uint64_t n) { return (n + GAME_PAGE - 1) & ~(GAME_PAGE - 1); }

static int disk_layout(uint32_t file, struct PeLayout* out) {
    static uint8_t head[PE_HEAD_MAX];
    const uint64_t size = disk_rows()[file].size;
    const uint32_t n = size < sizeof head ? (uint32_t)size : (uint32_t)sizeof head;
    return disk_get(file, 0, n, head) || pe_layout(head, n, size, out) ? -1 : 0;
}

static uint64_t disk_dll_size(void) {
    static struct PeLayout l;
    uint64_t total = 0;
    for (uint32_t i = 0; i < g_disk.count; i++)
        if ((disk_rows()[i].flags & VP_DISK_DLL) && !disk_layout(i, &l)) total += dll_pages(l.image_size);
    return total;
}

static int place_part(int pid, uint32_t file, uint64_t base, const struct PePart* p) {
    static uint8_t body[MEM_CHUNK];
    for (uint32_t done = 0; done < p->size;) {
        const uint32_t n = p->size - done < sizeof body ? p->size - done : (uint32_t)sizeof body;
        if (disk_get(file, p->from + done, n, body) || mem_write(pid, base + p->at + done, body, n)) return -1;
        done += n;
    }
    return 0;
}

static int allow_code(int pid, uint64_t at, uint64_t size);
static int disk_place(int pid, uint64_t at) {
    static struct PeLayout l;
    int failed = 0;
    for (uint32_t i = 0; i < g_disk.count; i++) {
        struct VpDiskFile* const f = &disk_rows()[i];
        if (!(f->flags & VP_DISK_DLL)) continue;
        f->placed = 0;
        const int known = at && !disk_layout(i, &l);
        int ok = known;
        uint64_t runs = 0;
        for (int k = 0; ok && k < l.count; k++) {
            const struct PePart* const p = &l.parts[k];
            const uint64_t first = (at + p->at) & ~(GAME_PAGE - 1);
            ok = !place_part(pid, i, at, p) && (!p->runs || !allow_code(pid, first, at + p->at + p->room - first));
            if (p->runs) runs += p->room;
        }
        if (ok) {
            f->placed = at, f->placed_size = l.image_size;
            printf("DLL aparte: %s, %u KB en 0x%llx, de ellos %llu KB de codigo\n", disk_text(i), l.image_size >> 10, (unsigned long long)at, (unsigned long long)(runs >> 10));
        } else {
            printf("fallo: no pude poner %s en memoria\n", disk_text(i));
            failed++;
        }
        if (known) at += dll_pages(l.image_size);
    }
    return failed;
}
