#pragma once

#define NEED_IMPORTS 256

static const char kLuaInside[] = "attempt to compare";
static const struct ModMachine { const char *says, *name; } kMachines[] = {{".luau", "VISE (vise-luau.asi)"}, {"main.lua", "ViceLua.asi"}};
enum { NEED_LUAU, NEED_LUA, NEED_MACHINES };

static int need_machine(const char* name) {
    if (!strncasecmp(name, "mods/", 5)) name += 5;
    const char* const in = !strncasecmp(name, "scripts/", 8) ? name + 8 : 0;
    if (in && !strncasecmp(in, "lib/", 4)) return -1;
    if (name_ends(name, ".luau")) return in || !strncasecmp(name, "packages/", 9) ? NEED_LUAU : -1;
    const char* const leaf = in ? strchr(in, '/') : 0;
    return leaf && !strcasecmp(leaf, "/main.lua") ? NEED_LUA : -1;
}

static int need_given(const char* dll) {
    static const char* const kStarts[] = {"api-ms-", "ext-ms-", "d3d", "dxgi", "xinput", "xaudio", "x3daudio", "vcruntime", "msvcp", "msvcr", "concrt", "ucrtbase", "mfplat", "mfreadwrite", "winmm", "bcrypt", "crypt", "gdi", "ole"};
    static const char* const kNames[] = {"vicehook.dll", "vise_core.dll", "kernel32.dll", "kernelbase.dll", "ntdll.dll", "user32.dll", "advapi32.dll", "shell32.dll", "shlwapi.dll", "shcore.dll",
        "comctl32.dll", "comdlg32.dll", "combase.dll", "ws2_32.dll", "wsock32.dll", "wininet.dll", "winhttp.dll", "urlmon.dll", "iphlpapi.dll", "dnsapi.dll", "version.dll", "psapi.dll", "dbghelp.dll",
        "imagehlp.dll", "imm32.dll", "dwmapi.dll", "dwrite.dll", "d2d1.dll", "uxtheme.dll", "hid.dll", "setupapi.dll", "cfgmgr32.dll", "dinput8.dll", "dsound.dll", "opengl32.dll", "secur32.dll",
        "rpcrt4.dll", "userenv.dll", "powrprof.dll", "windowscodecs.dll", "propsys.dll", "avrt.dll", "msacm32.dll", "msimg32.dll", "wintrust.dll", "wtsapi32.dll", "mscoree.dll", "game.exe"};
    for (size_t i = 0; i < sizeof kStarts / sizeof kStarts[0]; i++) if (!strncasecmp(dll, kStarts[i], strlen(kStarts[i]))) return 1;
    for (size_t i = 0; i < sizeof kNames / sizeof kNames[0]; i++) if (!strcasecmp(dll, kNames[i])) return 1;
    return 0;
}

static size_t need_place(const uint8_t* d, size_t len, uint32_t rva) {
    uint32_t pe = 0, s[4];
    uint16_t count = 0, extra = 0;
    memcpy(&pe, d + 0x3c, 4), memcpy(&count, d + pe + 6, 2), memcpy(&extra, d + pe + 20, 2);
    for (size_t at = (size_t)pe + 24 + extra + 8; count-- && at + sizeof s <= len; at += 40) {
        memcpy(s, d + at, sizeof s);
        if (rva >= s[1] && rva - s[1] < s[2] && (uint64_t)s[3] + (rva - s[1]) < len) return (size_t)s[3] + (rva - s[1]);
    }
    return len;
}

typedef void (*NeedTold)(void* who, const char* path, const char* what);
static int needs_here(const struct ModSet* s, const char* dll) {
    for (int i = 0; i < s->count; i++) {
        const char* const slash = strrchr(s->list[i].name, '/');
        if (is_mod_file(s->list[i].name) && !strcasecmp(slash + 1, dll)) return 1;
    }
    return 0;
}
static void needs_of_dll(const struct ModSet* s, const char* path, void* who, NeedTold told) {
    enum { IMPORTS = 24 + 112 + 8, ROW = 20, NAME = 12 };
    size_t len = 0;
    uint32_t pe = 0, rva = 0;
    uint8_t* const d = read_whole(path, &len);
    if (d && dll_size(d, len) && (memcpy(&pe, d + 0x3c, 4), (size_t)pe + IMPORTS + 4 <= len)) {
        memcpy(&rva, d + pe + IMPORTS, 4);
        size_t at = rva ? need_place(d, len, rva) : len;
        for (int i = 0; i < NEED_IMPORTS && at + ROW <= len; i++, at += ROW) {
            uint32_t name = 0;
            memcpy(&name, d + at + NAME, 4);
            const size_t text = name ? need_place(d, len, name) : len;
            if (text == len || !memchr(d + text, 0, len - text)) break;
            const char* const dll = (const char*)d + text;
            if (*dll && !need_given(dll) && !needs_here(s, dll)) told(who, path, dll);
        }
    }
    free(d);
}

static void mods_needs(const struct ModSet* s, void* who, NeedTold told) {
    int have[NEED_MACHINES] = {0}, asked = 0;
    for (int i = 0; i < s->count; i++) asked |= need_machine(s->list[i].name) >= 0;
    for (int i = 0; i < s->count; i++) {
        const struct ModFile* const f = &s->list[i];
        if (!is_mod_file(f->name)) continue;
        needs_of_dll(s, f->path, who, told);
        if (!asked || !file_says(f->path, kLuaInside)) continue;
        for (int k = 0; k < NEED_MACHINES; k++) have[k] |= file_says(f->path, kMachines[k].says);
    }
    for (int i = 0; asked && i < s->count; i++) {
        const int k = need_machine(s->list[i].name);
        if (k >= 0 && !have[k]) told(who, s->list[i].path, kMachines[k].name);
    }
}

static void need_label(const char* path, char* out, size_t room) {
    const char *from = strrchr(path, '/'), *to = 0;
    for (const char* p = path; (p = strchr(p, '/')); p++) if (!strncasecmp(p, "/packages/", 10)) from = p + 9, to = strchr(p + 10, '/');
    if (!to && from && from > path && !strcasecmp(from, "/main.lua")) for (to = from--; from > path && *from != '/';) from--;
    from = from ? from + 1 : path;
    if (!to && name_ends(from, ".luau")) to = from + strlen(from) - 5;
    snprintf(out, room, "%.*s", (int)(to ? to - from : (long)strlen(from)), from);
}

#define NEED_LINES 4
struct NeedList { struct NeedLine { char what[64], users[128]; } line[NEED_LINES]; int count; };
static void needs_gather(void* who, const char* path, const char* what) {
    struct NeedList* const l = who;
    char user[64], seen[132], again[72];
    int i = 0;
    while (i < l->count && strncasecmp(l->line[i].what, what, sizeof l->line[i].what - 1)) i++;
    if (i == NEED_LINES) return;
    struct NeedLine* const at = &l->line[i];
    if (i == l->count) l->count++, snprintf(at->what, sizeof at->what, "%s", what), at->users[0] = 0;
    need_label(path, user, sizeof user);
    snprintf(seen, sizeof seen, ", %s,", at->users), snprintf(again, sizeof again, ", %s,", user);
    const size_t used = strlen(at->users);
    if (!strstr(seen, again) && used + strlen(user) + 3 <= sizeof at->users) snprintf(at->users + used, sizeof at->users - used, "%s%s", used ? ", " : "", user);
}
