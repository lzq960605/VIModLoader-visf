#pragma once
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define TILE_ID "VIML00001"
#define TILE_WEB 65536
#define TILE_LOOK 3
#ifndef TILE_APPS
#define TILE_APPS "/user/app/"
#define TILE_MARK "/data/viceport/icono.txt"
#endif

#define TILE_PARAM TILE_APPS TILE_ID "/sce_sys/param.json"
#define TILE_ICON TILE_APPS TILE_ID "/sce_sys/icon0.png"
enum TileIs { TILE_PUT, TILE_THERE, TILE_GAVE_UP, TILE_NO_FILES, TILE_REFUSED };
typedef int (*TileRegister)(const char* id, const char* apps, int* code);

static int tile_write(const char* path, const void* data, size_t size) {
    FILE* const f = fopen(path, "wb");
    if (!f) return -1;
    const int bad = fwrite(data, 1, size, f) != size;
    return fclose(f) || bad ? -1 : 0;
}
static int tile_folder(const char* path) { return mkdir(path, 0755) && errno != EEXIST ? -1 : 0; }

static int tile_files(unsigned port, const uint8_t* icon, size_t icon_size) {
    char text[512];
    const int n = snprintf(text, sizeof text,
        "{\n  \"titleId\": \"" TILE_ID "\",\n  \"applicationCategoryType\": %d,\n  \"deeplinkUri\": \"http://127.0.0.1:%u/\",\n"
        "  \"localizedParameters\": {\n    \"defaultLanguage\": \"en-US\",\n    \"en-US\": { \"titleName\": \"VIModLoader\" }\n  }\n}\n", TILE_WEB, port);
    if (tile_folder(TILE_APPS TILE_ID) || tile_folder(TILE_APPS TILE_ID "/sce_sys")) return -1;
    return tile_write(TILE_PARAM, text, (size_t)n) || tile_write(TILE_ICON, icon, icon_size) ? -1 : 0;
}

static enum TileIs tile_due(char want[64], unsigned port) {
    char got[64] = "";
    snprintf(want, 64, TILE_ID " %u %d\n", port, TILE_LOOK);
    FILE* const mark = fopen(TILE_MARK, "rb");
    if (mark) got[fread(got, 1, sizeof got - 1, mark)] = 0, fclose(mark);
    if (!strcmp(got, want)) return access(TILE_PARAM, F_OK) || access(TILE_ICON, F_OK) ? TILE_PUT : TILE_THERE;
    return got[0] == '?' && !strcmp(got + 1, want) ? TILE_GAVE_UP : TILE_PUT;
}
static enum TileIs tile_put(unsigned port, const uint8_t* icon, size_t icon_size, TileRegister ask, int* code) {
    char want[64];
    const enum TileIs due = tile_due(want, port);
    const size_t size = strlen(want);
    if (due != TILE_PUT) return due;
    if (tile_files(port, icon, icon_size)) return TILE_NO_FILES;
    char trying[65];
    snprintf(trying, sizeof trying, "?%s", want);
    if (tile_write(TILE_MARK, trying, size + 1)) return TILE_NO_FILES;
    sync();
    if (ask(TILE_ID, TILE_APPS, code)) {
        remove(TILE_MARK);
        return TILE_REFUSED;
    }
    return tile_write(TILE_MARK, want, size) ? TILE_NO_FILES : TILE_PUT;
}

static struct { int (*begin)(void); int (*install)(const char*, const char*, void*); int (*all)(void*); int code; } g_tile_calls;
static int tile_register(const char* id, const char* apps, int* code) {
    if ((*code = g_tile_calls.code)) return *code;
    *code = g_tile_calls.begin();
    if (!*code) *code = g_tile_calls.install ? g_tile_calls.install(id, apps, 0) : g_tile_calls.all(0);
    return *code;
}

#ifdef __PROSPERO__
#include <ps5/kernel.h>
static uintptr_t tile_find(void* lib, const char* name) {
    const uintptr_t at = (uintptr_t)dlsym(lib, name);
    uint32_t handle = 0;
    if (at || kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &handle)) return at;
    return (uintptr_t)kernel_dynlib_dlsym(-1, handle, name);
}
static void tile_calls(void) {
    if (!dlopen("libSceIpmi.sprx", RTLD_LAZY)) { g_tile_calls.code = 1; return; }
    void* const lib = dlopen("libSceAppInstUtil.sprx", RTLD_LAZY);
    if (!lib) { g_tile_calls.code = 2; return; }
    g_tile_calls.begin = (int (*)(void))tile_find(lib, "sceAppInstUtilInitialize");
    g_tile_calls.install = (int (*)(const char*, const char*, void*))tile_find(lib, "sceAppInstUtilAppInstallTitleDir");
    if (!g_tile_calls.install) g_tile_calls.all = (int (*)(void*))tile_find(lib, "sceAppInstUtilAppInstallAll");
    const int no_install = !g_tile_calls.install && !g_tile_calls.all;
    if (!g_tile_calls.begin || no_install) g_tile_calls.code = 0x30 | !g_tile_calls.begin | no_install << 1;
}
#endif
