#pragma once
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "gamemem.h"
#include "say.h"

#define SAVES_MAX (4u << 20)

static uint8_t* slurp(const char* path, size_t* len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    off_t sz = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    uint8_t* p = malloc((size_t)sz);
    if (!p) { close(fd); return 0; }
    size_t got = 0;
    while (got < (size_t)sz) {
        ssize_t r = read(fd, p + got, (size_t)sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got != (size_t)sz) { free(p); return 0; }
    *len = got;
    return p;
}

struct VfsFile {
    char name[96];
    uint64_t data;
    uint32_t size, capacity, version, removed, held, changing;
    uint64_t time;
};
_Static_assert(sizeof(struct VfsFile) == 136, "vfs.h");
#define VFS_FILES 256
#define PACK_TIMED 0x80000000u
enum { HOLD_NONE, HOLD_NEW, HOLD_OVER };

static uint32_t g_saved_version[VFS_FILES];
static char g_saved_name[VFS_FILES][96];
static struct { uint32_t version; int looks; } g_held[VFS_FILES];

static void saves_forget(void) {
    memset(g_saved_version, 0, sizeof g_saved_version), memset(g_saved_name, 0, sizeof g_saved_name), memset(g_held, 0, sizeof g_held);
}

static uint64_t windows_time(const struct stat* st) { return ((uint64_t)st->st_mtime + 11644473600ull) * 10000000ull; }

static void swap_char(char* s, char from, char to) {
    for (; *s; s++) if (*s == from) *s = to;
}

static size_t pack_saves(uint8_t* out, size_t room) {
    DIR* d = opendir(SAVES_DIR);
    if (!d) return 0;
    size_t at = 0;
    for (struct dirent* e; (e = readdir(d));) {
        char path[512], name[96];
        struct stat st;
        if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof name) continue;
        const size_t letters = strlen(e->d_name);
        if (letters > 4 && !strcmp(e->d_name + letters - 4, ".new")) continue;
        if (!strncmp(e->d_name, "logs+", 5)) continue;
        snprintf(path, sizeof path, SAVES_DIR "/%s", e->d_name);
        size_t len = 0;
        uint8_t* body = slurp(path, &len);
        if (!body) continue;
        strcpy(name, e->d_name);
        swap_char(name, '+', '/');
        const uint32_t head[2] = {(uint32_t)strlen(name) | PACK_TIMED, (uint32_t)len};
        const uint64_t time = stat(path, &st) ? 0 : windows_time(&st);
        const size_t before = sizeof head + sizeof time + strlen(name);
        if (at + before + len <= room) {
            memcpy(out + at, head, sizeof head);
            memcpy(out + at + sizeof head, &time, sizeof time);
            memcpy(out + at + sizeof head + sizeof time, name, strlen(name));
            memcpy(out + at + before, body, len);
            at += before + len;
            printf("guardado: %s (%zu bytes)\n", name, len);
        } else {
            printf("fallo: %s no cabe (%zu bytes): el mod empieza sin el\n", name, len);
        }
        free(body);
    }
    closedir(d);
    return at;
}

static int replace_file(const char* path, const uint8_t* body, size_t n) {
    char tmp[520];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    const int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    const int ok = fd >= 0 && write(fd, body, n) == (ssize_t)n && !fsync(fd);
    if (fd >= 0) close(fd);
    if (ok && !rename(tmp, path)) return 0;
    const int why = errno;
    if (fd >= 0) unlink(tmp);
    errno = why;
    return -1;
}

static int saved_path(const char* game_name, char path[512]) {
    char name[96];
    snprintf(name, sizeof name, "%s", game_name);
    if (!name[0] || strstr(name, "..") || strstr(name, ".tmp")) return 0;
    swap_char(name, '/', '+');
    return snprintf(path, 512, SAVES_DIR "/%s", name) < 512;
}

static int store_file(int pid, uint64_t entry, const struct VfsFile* f) {
    char path[512];
    int stored = 0;
    if (!saved_path(f->name, path)) return 1;
    if (f->removed) { unlink(path); return 1; }
    if (f->size > SAVES_MAX) { printf("fallo: %s es demasiado grande para guardarlo (%u bytes)\n", f->name, f->size); return 1; }
    uint8_t* body = malloc(f->size + 1);
    if (!body) return 0;
    struct VfsFile again;
    if ((f->size == 0 || !mem_read(pid, f->data, body, f->size)) && !mem_read(pid, entry, &again, sizeof again) &&
        again.version == f->version && !again.changing) {
        stored = !replace_file(path, body, f->size);
        if (stored) printf("guardado en disco: %s (%u bytes)\n", f->name, f->size);
        else printf("fallo: no pude guardar %s: %s\n", f->name, strerror(errno));
    }
    free(body);
    return stored;
}

#define HELD_LOOKS 5
static int still_held(int i, const struct VfsFile* f) {
    if (f->held == HOLD_NONE) { g_held[i].looks = 0; return 0; }
    if (f->held == HOLD_NEW || f->version != g_held[i].version) g_held[i].looks++;
    g_held[i].version = f->version;
    return g_held[i].looks <= HELD_LOOKS;
}

static int in_table(const struct VfsFile* t, const char* name) {
    for (int i = 0; i < VFS_FILES; i++) if (!strncmp(t[i].name, name, sizeof t[i].name)) return 1;
    return 0;
}

static void sync_files_at(int pid, uint64_t table) {
    static struct VfsFile t[VFS_FILES];
    for (uint32_t off = 0; off < sizeof t; off += 0x800) {
        const uint32_t n = sizeof t - off < 0x800 ? sizeof t - off : 0x800;
        if (mem_read(pid, table + off, (uint8_t*)t + off, n)) return;
    }
    for (int i = 0; i < VFS_FILES; i++) t[i].name[sizeof t[i].name - 1] = 0;
    for (int i = 0; i < VFS_FILES; i++) {
        char old[512];
        if (g_saved_name[i][0] && strcmp(g_saved_name[i], t[i].name)) {
            if (!in_table(t, g_saved_name[i]) && saved_path(g_saved_name[i], old)) unlink(old);
            g_saved_name[i][0] = 0;
        }
        if (!t[i].name[0] || !t[i].version) continue;
        if (t[i].version == g_saved_version[i] && !strcmp(t[i].name, g_saved_name[i])) continue;
        if (t[i].changing || still_held(i, &t[i])) continue;
        if (!store_file(pid, table + (uint64_t)i * sizeof t[0], &t[i])) continue;
        g_saved_version[i] = t[i].version;
        memcpy(g_saved_name[i], t[i].name, sizeof t[i].name);
    }
}
