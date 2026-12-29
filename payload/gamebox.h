#pragma once
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

#ifndef BOX_ROOT
#define BOX_ROOT "/mnt/sandbox"
#endif

struct BoxApp { char bytes[128]; };
int sceKernelGetAppInfo(int pid, struct BoxApp*);

enum { BOX_LETTERS = 4, BOX_TITLE = 9 };
static int box_title(int pid, char out[BOX_TITLE + 1]) {
    struct BoxApp app;
    memset(&app, 0, sizeof app);
    const int rc = sceKernelGetAppInfo(pid, &app);
    for (size_t at = 0; !rc && at + BOX_TITLE <= sizeof app.bytes; at++) {
        int n = 0;
        while (n < BOX_TITLE && app.bytes[at + n] >= (n < BOX_LETTERS ? 'A' : '0') && app.bytes[at + n] <= (n < BOX_LETTERS ? 'Z' : '9')) n++;
        if (n < BOX_TITLE) continue;
        memcpy(out, app.bytes + at, BOX_TITLE), out[BOX_TITLE] = 0;
        return 1;
    }
    out[0] = 0;
    return 0;
}

static int box_each(int pid, const char* inside, char* path, size_t room, int (*good)(const char* path)) {
    char title[BOX_TITLE + 2];
    path[0] = 0;
    if (!box_title(pid, title)) return -1;
    strcat(title, "_");
    DIR* const d = opendir(BOX_ROOT);
    int boxes = 0, found = 0;
    for (const struct dirent* e; !found && d && (e = readdir(d));) {
        if (strncmp(e->d_name, title, strlen(title))) continue;
        boxes++;
        snprintf(path, room, "%s/%s%s", BOX_ROOT, e->d_name, inside);
        found = good(path);
    }
    if (d) closedir(d);
    if (!found) path[0] = 0;
    return boxes;
}
static int box_folder(const char* path) { struct stat st; return !stat(path, &st) && S_ISDIR(st.st_mode); }

#define BOX_GAME "/app0"
static int box_here(int pid, char* path, size_t room) {
    if (box_each(pid, BOX_GAME, path, room, box_folder) > 0 && path[0]) path[strlen(path) - (sizeof BOX_GAME - 1)] = 0;
    else box_each(pid, "", path, room, box_folder);
    return path[0] != 0;
}
static int box_sees(int pid, const char* folder) {
    char root[1024], path[1300];
    if (!box_here(pid, root, sizeof root)) return 1;
    snprintf(path, sizeof path, "%s%s", root, folder);
    return box_folder(path);
}
static int box_game(int pid, char* path, size_t room) {
    static const char* const kMounts[] = {"app0-patch0-union", "app0-patch0", "app0"};
    char title[BOX_TITLE + 1];
    if (box_each(pid, BOX_GAME, path, room, box_folder) > 0 && path[0]) return 1;
    if (!box_title(pid, title)) return 0;
    for (size_t i = 0; i < sizeof kMounts / sizeof *kMounts; i++) {
        snprintf(path, room, "%s/pfsmnt/%s-%s", BOX_ROOT, title, kMounts[i]);
        if (box_folder(path)) return 1;
    }
    path[0] = 0;
    return 0;
}

#define BOX_DATA "/data"
#define BOX_FS "nullfs"
#define BOX_GAMES "PPSA"
int nmount(struct iovec*, unsigned, int);
int unmount(const char*, int);
enum { BOX_UNKNOWN, BOX_HAD, BOX_GIVEN, BOX_FAILED };

static int box_mounted(const char* path, struct statfs* s) { return !statfs(path, s) && !strcmp(s->f_mntonname, path); }
static int box_ours(const char* path) {
    struct statfs s;
    if (!box_mounted(path, &s) || strcmp(s.f_fstypename, BOX_FS) || !(s.f_flags & MNT_RDONLY)) return 0;
    const size_t n = strlen(s.f_mntfromname), tail = sizeof BOX_DATA - 1;
    return n >= tail && !strcmp(s.f_mntfromname + n - tail, BOX_DATA);
}
static struct iovec box_word(const char* text) { return (struct iovec){(void*)(uintptr_t)text, strlen(text) + 1}; }
static int box_give(int pid) {
    char root[1024], path[1100];
    if (!box_here(pid, root, sizeof root)) return BOX_UNKNOWN;
    snprintf(path, sizeof path, "%s" BOX_DATA, root);
    if (box_folder(path)) return box_ours(path) ? BOX_GIVEN : BOX_HAD;
    if (mkdir(path, 0777)) return BOX_FAILED;
    struct iovec words[] = {box_word("fstype"), box_word(BOX_FS), box_word("from"), box_word(BOX_DATA), box_word("fspath"), box_word(path)};
    if (!nmount(words, sizeof words / sizeof *words, MNT_RDONLY)) return BOX_GIVEN;
    const int why = errno;
    rmdir(path), errno = why;
    return BOX_FAILED;
}
static int box_take(void) {
    DIR* const d = opendir(BOX_ROOT);
    int left = 0;
    for (const struct dirent* e; d && (e = readdir(d));) {
        char path[1100];
        if (strncmp(e->d_name, BOX_GAMES, sizeof BOX_GAMES - 1)) continue;
        snprintf(path, sizeof path, "%s/%s" BOX_DATA, BOX_ROOT, e->d_name);
        if (!box_ours(path)) continue;
        if (unmount(path, 0)) left++;
        else rmdir(path);
    }
    if (d) closedir(d);
    return left;
}

static void box_names(const char* folder) {
    DIR* const d = opendir(folder);
    printf("en %s:%s", folder, d ? "" : " no se puede mirar");
    for (const struct dirent* e; d && (e = readdir(d));) if (e->d_name[0] != '.') printf(" %s", e->d_name);
    printf("\n");
    if (d) closedir(d);
}
static int box_told(const char* path) { box_names(path); return 0; }
static void box_tell(int pid) {
    char path[1024], title[BOX_TITLE + 1];
    printf("titulo del juego: %s\n", box_title(pid, title) ? title : "no se sabe");
    snprintf(path, sizeof path, "%s/pfsmnt", BOX_ROOT);
    box_names(BOX_ROOT), box_names(path), box_each(pid, "", path, sizeof path, box_told);
}
