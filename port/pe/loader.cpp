#include "loader.h"

#include <stdlib.h>

#include "except.h"
#include "folders.h"
#include "pc_code.h"
#include "pc_script.h"
#include "pcimage.h"
#include "vfs.h"
#include "vfs_disk.h"
#include "vise_core.h"
#include "win.h"

namespace vp {
namespace pe {
namespace {

constexpr int kDlls = 16;
constexpr uint32_t kProcessAttach = 1, kPage = 0x1000;
#ifndef VP_DLL_ROOM
#define VP_DLL_ROOM 0x180000
#endif
alignas(kPage) uint8_t g_own_room[VP_DLL_ROOM];
uint8_t* g_room = g_own_room;
size_t g_room_size = sizeof g_own_room, g_room_used;
Image g_images[kDlls];
char g_paths[kDlls][kVfsName + 8];
const char* const kWindows[] = {"kernel32.dll", "kernelbase.dll", "ntdll.dll", "user32.dll", "gdiplus.dll", "winmm.dll", "ucrtbase.dll", "xinput1_4.dll", "bcrypt.dll",
                                 "advapi32.dll", "shell32.dll", "gdi32.dll", "xaudio2_9.dll", "xaudio2_8.dll"};
constexpr int kWindowsCount = sizeof kWindows / sizeof kWindows[0];
uint8_t g_bases[1 + kWindowsCount];
int g_count;

bool ends_with(const char* s, const char* end) {
    const size_t n = strlen(s), m = strlen(end);
    return n >= m && !strcasecmp(s + n - m, end);
}
bool is_dll_of(const char* path, const char* folder) {
    const size_t len = strlen(folder);
    return !strncasecmp(path, folder, len) && !strchr(path + len, '/') && (ends_with(path, ".dll") || ends_with(path, ".asi"));
}

struct Candidate { const char* name; const VfsFile* file; const VpDiskFile* placed; };

Status put(const Candidate& c, Image* image) {
    if (c.placed) return image_adopt(reinterpret_cast<uint8_t*>(c.placed->placed), c.placed->placed_size, &resolve_import, image);
    const Status s = image_load(reinterpret_cast<const uint8_t*>(c.file->data), c.file->size, g_room + g_room_used, g_room_size - g_room_used, &resolve_import, image);
    if (s == Status::Ok) g_room_used += (image->size + kPage - 1) & ~(kPage - 1);
    return s;
}

bool load(const Candidate& c) {
    if (g_count == kDlls) return logf("[pe] no caben mas DLL: %s", c.name), false;
    Image& image = g_images[g_count];
    char* const path = g_paths[g_count];
    strcpy(path, c.name);
    for (char* p = path; *p; p++) *p = *p == '/' ? '\\' : static_cast<char>(vp_disk_letter(*p));
    const char* const name = strrchr(path, '\\') + 1;
    if (c.placed && !c.placed->placed) return logf("[pe] %s no carga: el cargador no encontro memoria para ella", name), false;
    const Status s = put(c, &image);
    if (s != Status::Ok) return logf("[pe] %s no carga: %s", name, status_name(s)), false;
    if (!threads_add_image(&image) || !module_add({name, path, image.base, image.size, &image, nullptr, false}))
        return logf("[pe] %s no carga: no caben mas modulos", name), false;
    g_count++;
    if (!thread_enter(thread_game())) return logf("[pe] %s no arranca: no se puede poner gs:", name), false;
    for (void* const* call = image.tls_callbacks; call && *call; call++)
        reinterpret_cast<MsFn<void, void*, uint32_t, void*>>(*call)(image.base, kProcessAttach, nullptr);
    const int ok = !image.entry || reinterpret_cast<MsFn<int, void*, uint32_t, void*>>(image.entry)(image.base, kProcessAttach, nullptr);
    logf("[pe] %s: %u KB, DllMain %s", name, image.size >> 10, ok ? "bien" : "dice que no");
    return ok != 0;
}

Candidate next_dll(const char* folder, const char* last) {
    Candidate next{};
    const auto look = [&](const Candidate& c) {
        if (!is_dll_of(c.name, folder) || (last && vp_disk_compare(c.name, last) <= 0)) return;
        if (!next.name || vp_disk_compare(c.name, next.name) < 0) next = c;
    };
    for (int i = 0; i < kVfsFiles; i++)
        if (const VfsFile& f = vfs_table()[i]; !f.removed) look({f.name, &f, nullptr});
    for (int i = 0; i < disk_count(); i++)
        if (disk_at(i)->flags & VP_DISK_DLL) look({disk_name(i), nullptr, disk_at(i)});
    return next;
}

}

int load_mods(uint8_t* room, size_t size) {
    if (room) g_room = room, g_room_size = size;
    disk_set_pause([] { return thread_yield(0); });
    const bool placed = pc_code_install();
    logf("[pe] funciones del juego de PC: %s", placed ? "puestas" : "sin sitio, los mods que las llamen apagaran esa parte");
    pc_show_header();
    static_assert(kTlsGame == kTlsSlots - 1, "el hueco del juego, detras de los de los modulos");
    if (placed && thread_game()) thread_game()->tls[kTlsGame] = pc_script_install(pc_base());
    module_add({"game.exe", "game.exe", reinterpret_cast<uint8_t*>(pc_base()), pc_size(), nullptr, nullptr, false});
    module_add({"ViceHook.dll", "ViceHook.dll", &g_bases[0], 1, nullptr, vicehook_table(), false});
    for (int i = 0; i < kWindowsCount; i++)
        module_add({kWindows[i], kWindows[i], &g_bases[1 + i], 1, nullptr, nullptr, true});
    files_open_game();
    int started = 0;
    for (Candidate c = next_dll("mods/", nullptr); c.name; c = next_dll("mods/", c.name)) started += load(c);
    for (int i = 0; i < g_count; i++) {
        Image& m = g_images[i];
        if (m.base) if (void* const init = image_export(m, "bbc_mod_init")) {
            logf("[pe] %s: calling bbc_mod_init after mods loaded (base=%p tls=0)", g_paths[i], pc_base());
            reinterpret_cast<void(*)(uintptr_t, uint32_t)>(init)(reinterpret_cast<uintptr_t>(pc_base()), 0);
            logf("[pe] %s: bbc_mod_init returned", g_paths[i]);
        }
    }
    return started;
}

static void load_plugin(const Candidate& c) {
    const int at = g_count;
    if (load(c)) vise_add(&g_images[at], strrchr(g_paths[at], '\\') + 1);
}
static void load_package(const char* folder) {
    char name[kVfsName];
    if (snprintf(name, sizeof name, "%svise.mod.json", folder) >= static_cast<int>(sizeof name)) return;
    size_t size = 0;
    char* const text = vfs_load(name, &size);
    if (!text) return;
    const auto find = [](const char* from, const char* end, char c) { return from ? static_cast<const char*>(memchr(from, c, static_cast<size_t>(end - from))) : nullptr; };
    constexpr char kKey[] = "\"plugins\"";
    const char *const end = text + size, *p = nullptr;
    for (const char* s = text; s + sizeof kKey <= end && !p; s++)
        if (!memcmp(s, kKey, sizeof kKey - 1)) p = s + sizeof kKey - 1;
    const char *from = find(p, end, '['), *const close = find(from, end, ']');
    while (close && (from = find(from, close, '"'))) {
        const char* const to = find(++from, close, '"');
        if (!to || snprintf(name, sizeof name, "%s%.*s", folder, static_cast<int>(to - from), from) >= static_cast<int>(sizeof name)) break;
        const char* const leaf = strrchr(name, '/') + 1;
        char where[kVfsName] = "";
        memcpy(where, name, static_cast<size_t>(leaf - name)), where[leaf - name] = '\0';
        Candidate c = next_dll(where, nullptr);
        while (c.name && strcasecmp(c.name, name)) c = next_dll(where, c.name);
        if (c.name) load_plugin(c);
        else logf("[pe] falta %s, del paquete", name);
        from = to + 1;
    }
    free(text);
}
void load_vise() {
    static uint8_t base;
    int found = 0;
    const auto start = [&] { if (!found++) module_add({"vise_core.dll", "vise_core.dll", &base, 1, nullptr, vise_core_table(), false}); };
    for (Candidate c = next_dll("plugins/", nullptr); c.name; c = next_dll("plugins/", c.name)) start(), load_plugin(c);
    int at = 0;
    for (FolderItem item; folder_item("packages", &at, &item);) {
        char folder[kVfsName];
        if (!item.folder || item.name[0] == '.' || snprintf(folder, sizeof folder, "packages/%s/", item.name) >= static_cast<int>(sizeof folder)) continue;
        start(), load_package(folder);
    }
    if (!found) return;
    folder_add("scripts");
    vise_start();
}

void load_page_plugins() {
    constexpr char kFolder[] = "plugins/";
    constexpr size_t kLen = sizeof kFolder - 1;
    constexpr int kMost = 4;
    static uint8_t bases[1 + kMost];
    static char paths[kMost][kVfsName + 8];
    module_add({"vise_core.dll", "vise_core.dll", &bases[0], 1, nullptr, nullptr, false});
    int n = 0;
    for (int i = 0; i < kVfsFiles && n < kMost; i++) {
        const VfsFile& f = vfs_table()[i];
        if (f.removed || strncmp(f.name, kFolder, kLen) || strchr(f.name + kLen, '/') || !(ends_with(f.name, ".asi") || ends_with(f.name, ".dll"))) continue;
        strcpy(paths[n], f.name);
        paths[n][kLen - 1] = '\\';
        module_add({paths[n] + kLen, paths[n], &bases[1 + n], 1, nullptr, nullptr, false, reinterpret_cast<const uint8_t*>(f.data), f.size});
        n++;
    }
    logf("[pe] las paginas del movil las ensena la capa; complementos de VISE atendidos: %d", n);
}

}
}
