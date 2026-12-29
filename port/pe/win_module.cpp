#include "host_api.h"
#include "pc_world.h"
#include "pc_menu.h"
#include "pc_pose.h"
#include "pc_tick.h"
#include "pc_weather.h"
#include "pcimage.h"
#include "vectored.h"
#include "vise_core.h"
#include "win.h"
#include "win_crt.h"
#include "win_gdi.h"
#include "win_sound.h"

#include <stdlib.h>

namespace vp {
namespace pe {
namespace {

Module g_modules[kModules];
int g_module_count;
bool g_scripted[kModules];

constexpr int kMissing = 256;
constexpr size_t kStubSize = 24;
struct Missing { const char *dll, *name; uint32_t calls; };
Missing g_missing[kMissing];
int g_missing_count;
alignas(16) uint8_t g_stubs[kMissing][kStubSize];

VP_MS uint64_t missing_called(uint32_t i) {
    constexpr uint64_t kNotImplemented = 0xc0000002u;
    Missing& m = g_missing[i];
    if (m.calls++ == 0) logf("[pe] FALTA %s!%s: el mod la ha llamado", m.dll, m.name);
    return !strncmp(m.name, "Nt", 2) ? kNotImplemented : 0;
}

void write_stub(uint8_t* at, uint32_t i) {
    const uint64_t to = reinterpret_cast<uint64_t>(&missing_called);
    const uint8_t code[11] = {0xb9, uint8_t(i), uint8_t(i >> 8), 0, 0, 0xff, 0x25, 0, 0, 0, 0};
    memcpy(at, code, sizeof code);
    memcpy(at + sizeof code, &to, sizeof to);
}

size_t stem(const char* name, const char** from) {
    for (const char* p = name; *p; p++)
        if (*p == '\\' || *p == '/') name = p + 1;
    *from = name;
    const char* const dot = strrchr(name, '.');
    return dot ? static_cast<size_t>(dot - name) : strlen(name);
}

struct Utf8 {
    char text[kPathMax * 2];
    explicit Utf8(const wchar_t* w) {
        if (!w || WideCharToMultiByte(CP_UTF8, 0, w, -1, text, sizeof text, nullptr, nullptr) <= 0) text[0] = '\0';
    }
};

void note_no_module(const char* name) {
    constexpr int kKept = 64;
    static uint32_t seen[kKept];
    static int count;
    uint32_t hash = 2166136261u;
    for (const char* p = name; *p; p++) hash = (hash ^ (static_cast<uint8_t>(*p) | 0x20)) * 16777619u;
    for (int i = 0; i < count; i++)
        if (seen[i] == hash) return;
    if (count == kKept) return;
    seen[count++] = hash;
    logf("[pe] el mod busca el modulo %s, que no esta", name);
}
bool hidden(const Module& m, const void* caller) {
    if (m.table != vise_core_table() || !m.table) return false;
    const Module* const who = module_at(caller);
    return who && who->image && !strncasecmp(who->path, "mods\\", 5) && !image_export(*who->image, "vise_plugin_init");
}
const Module* found(const char* name, const void* caller) {
    const Module* const m = module_find(name);
    if (!m || !hidden(*m, caller)) return m;
    static bool told;
    if (!told) told = true, logf("[pe] %s pregunta por VISE: se le dice que no esta, porque aqui no lleva los menus", module_at(caller)->name);
    return nullptr;
}
void* handle_for(const char* name, const void* caller) {
    const Module* const m = name ? found(name, caller) : &g_modules[0];
    set_error(m ? kErrNone : 126);
    if (!m) note_no_module(name);
    return m ? m->base : nullptr;
}
#define CALLER __builtin_return_address(0)
VP_MS void* GetModuleHandleA(const char* name) { return handle_for(name, CALLER); }
VP_MS void* GetModuleHandleW(const wchar_t* name) { return handle_for(name ? Utf8(name).text : nullptr, CALLER); }

bool holds(const Table& t, const void* fn) {
    for (size_t i = 0; i < t.count; i++)
        if (t.rows[i].fn == fn) return true;
    return false;
}
const Module* owner_of(const void* address) {
    if (const Module* const m = module_at(address)) return m;
    for (int i = 0; i < g_module_count; i++)
        if (g_modules[i].table && holds(*g_modules[i].table, address)) return &g_modules[i];
    return is_windows(address) ? module_find("kernel32.dll") : nullptr;
}
int handle_ex(uint32_t flags, const char* name, void** out, const void* caller) {
    constexpr uint32_t kFromAddress = 4;
    const Module* const m = flags & kFromAddress ? owner_of(name) : name ? found(name, caller) : &g_modules[0];
    *out = m ? m->base : nullptr;
    return answer(m != nullptr, 126);
}
VP_MS int GetModuleHandleExA(uint32_t flags, const char* name, void** out) { return handle_ex(flags, name, out, CALLER); }
VP_MS int GetModuleHandleExW(uint32_t flags, const wchar_t* name, void** out) {
    constexpr uint32_t kFromAddress = 4;
    return flags & kFromAddress || !name ? handle_ex(flags, reinterpret_cast<const char*>(name), out, CALLER) : handle_ex(flags, Utf8(name).text, out, CALLER);
}
VP_MS void* LoadLibraryA(const char* name) { return handle_for(name ? name : "", CALLER); }
VP_MS void* LoadLibraryW(const wchar_t* name) { return handle_for(Utf8(name).text, CALLER); }
VP_MS void* LoadLibraryExW(const wchar_t* name, void*, uint32_t) { return handle_for(Utf8(name).text, CALLER); }
VP_MS void* LoadLibraryExA(const char* name, void*, uint32_t) { return handle_for(name ? name : "", CALLER); }
#undef CALLER
int FreeLibrary(void*) { return 1; }
int DisableThreadLibraryCalls(void*) { return 1; }

void* GetProcAddress(void* handle, const char* name) {
    const Module* const m = module_at(handle);
    if (!m || reinterpret_cast<uint64_t>(name) < 0x10000) return set_error(kErrNotFound), nullptr;
    void* const fn = m->image ? image_export(*m->image, name) : m->table ? find_row(*m->table, name) : m->windows ? find_windows(name)
                   : m->file && file_exports(m->file, m->file_size, name) ? missing_stub(m->name, name) : nullptr;
    if (!fn) note_absent(m->name, name);
    set_error(fn ? kErrNone : kErrNotFound);
    return fn;
}

void full_path(const Module& m, char* out) {
    strcpy(out, m.windows ? "C:\\Windows\\System32\\" : kGameDir);
    strcat(out, m.path);
}
uint32_t GetModuleFileNameW(void* handle, wchar_t* out, uint32_t cap) {
    const Module* const m = handle ? module_at(handle) : &g_modules[0];
    if (!m || cap == 0) return set_error(kErrBadHandle), 0;
    char path[kPathMax];
    full_path(*m, path);
    uint32_t n = 0;
    for (; path[n] && n + 1 < cap; n++) out[n] = static_cast<wchar_t>(path[n]);
    out[n] = 0;
    set_error(path[n] ? kErrTooSmall : kErrNone);
    return path[n] ? cap : n;
}
uint32_t GetModuleFileNameA(void* handle, char* out, uint32_t cap) {
    static wchar_t wide[kPathMax];
    const uint32_t room = cap < kPathMax ? cap : static_cast<uint32_t>(kPathMax), n = GetModuleFileNameW(handle, wide, room);
    for (uint32_t i = 0; i < room && n; i++) {
        out[i] = static_cast<char>(wide[i]);
        if (!wide[i]) break;
    }
    return n;
}

struct Snapshot : Object { int next; };
struct ModuleEntry {
    uint32_t size, id, process, usage, process_usage;
    uint8_t* base;
    uint32_t base_size;
    void* handle;
    wchar_t name[256], path[kPathMax];
};
static_assert(sizeof(ModuleEntry) == 1080, "MODULEENTRY32W");
void* CreateToolhelp32Snapshot(uint32_t what, uint32_t) {
    constexpr uint32_t kModulesToo = 0x18;
    Snapshot* const s = what & kModulesToo ? make_object<Snapshot>(Kind::Snapshot) : nullptr;
    if (!s) logf("[pe] lista de procesos o hilos sin hacer (%#x)", what);
    return s ? handle_of(s) : reinterpret_cast<void*>(kBadHandle);
}
int next_module(void* h, ModuleEntry* out, const void* caller) {
    Snapshot* const s = handle_as<Snapshot>(h, Kind::Snapshot);
    while (s && s->next < g_module_count && hidden(g_modules[s->next], caller)) s->next++;
    if (!s || s->next >= g_module_count) return answer(false, kErrNoMoreFiles);
    const Module& m = g_modules[s->next++];
    char path[kPathMax];
    full_path(m, path);
    memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    out->process = 1;
    out->base = m.base;
    out->handle = m.base;
    out->base_size = static_cast<uint32_t>(m.size);
    for (size_t i = 0; m.name[i]; i++) out->name[i] = static_cast<wchar_t>(m.name[i]);
    for (size_t i = 0; path[i]; i++) out->path[i] = static_cast<wchar_t>(path[i]);
    return 1;
}
VP_MS int Module32NextW(void* h, ModuleEntry* out) { return next_module(h, out, __builtin_return_address(0)); }
VP_MS int Module32FirstW(void* h, ModuleEntry* out) {
    Snapshot* const s = handle_as<Snapshot>(h, Kind::Snapshot);
    if (s) s->next = 0;
    return next_module(h, out, __builtin_return_address(0));
}

bool in_pc_image(uint64_t p) { return pc_holds(p); }

void note_pc_address(const char* what, uint64_t p, uint64_t n) {
    constexpr int kKept = 64;
    static uint64_t seen[kKept];
    static int count;
    for (int i = 0; i < count; i++)
        if (seen[i] == p) return;
    if (count == kKept) return;
    seen[count++] = p;
    logf("[pe] %s de memoria del juego de PC sin traducir: +%#llx (%llu bytes)", what,
         static_cast<unsigned long long>(p - pc_base()), static_cast<unsigned long long>(n));
}

int ReadProcessMemory(void*, const void* from, void* to, uint64_t n, uint64_t* got) {
    constexpr uint32_t kPartialCopy = 299;
    const uint64_t p = reinterpret_cast<uint64_t>(from), at = pc_translate(p, n);
    const bool ok = at && host_readable(at, n);
    if (ok) memcpy(to, reinterpret_cast<const void*>(at), n), pc_world_read(at, to, n);
    else if (in_pc_image(p)) note_pc_address("lectura", p, n);
    if (got) *got = ok ? n : 0;
    return answer(ok, kPartialCopy);
}
int WriteProcessMemory(void*, void* to, const void* from, uint64_t n, uint64_t* got) {
    const uint64_t p = reinterpret_cast<uint64_t>(to);
    const bool opens = pc_tick_opens(p, n), ok = opens || (!in_pc_image(p) && host_writable(p, n));
    if (opens) pc_tick_watch();
    if (ok) memcpy(to, from, n);
    else if (in_pc_image(p)) note_pc_address("escritura", p, n);
    if (got) *got = ok ? n : 0;
    return answer(ok, kErrAccess);
}
struct Extent { uint64_t begin, end; bool readable, writable; };
Extent extent_of(uint64_t at) {
    constexpr uint64_t kPage = 0x1000;
    if (in_pc_image(at)) {
        if (!pc_page_exists(at)) return {at, pc_next_page(at), false, false};
        const bool data = at - pc_base() >= kPcHeaderSize && !pc_page_runs(at);
        return {at, at + kPage, host_readable(at, 1), data && host_writable(at, 1)};
    }
    const HostRegion r = host_region(at);
    Extent e = {r.exists ? r.begin : at, r.end, r.readable, r.writable};
    const auto stop = [&](uint64_t border) { if (border > at && border < e.end) e.end = border; };
    stop(pc_base());
    for (int i = 0; i < g_module_count; i++) {
        const uint64_t base = reinterpret_cast<uint64_t>(g_modules[i].base);
        stop(base), stop((base + g_modules[i].size + kPage - 1) & ~(kPage - 1));
    }
    return e;
}
uint64_t VirtualQuery(const void* p, MEMORY_BASIC_INFORMATION* out, uint64_t n) {
    constexpr uint32_t kFree = 0x10000;
    constexpr uint64_t kPage = 0x1000, kLimit = 0x7fffffff0000;
    thread_breathe();
    const uint64_t at = reinterpret_cast<uint64_t>(p) & ~(kPage - 1);
    if (at >= kLimit || n < sizeof *out) return answer(false, kErrBadParameter);
    const Extent e = extent_of(at);
    const uint64_t end = (e.end < kLimit ? e.end : kLimit) & ~(kPage - 1);
    pc_world_look(at, end);
    memset(out, 0, sizeof *out);
    out->BaseAddress = reinterpret_cast<void*>(at);
    out->RegionSize = end > at ? end - at : kPage;
    out->State = kFree;
    out->Protect = PAGE_NOACCESS;
    if (e.readable) {
        const Module* const m = module_at(p);
        out->State = MEM_COMMIT;
        out->Protect = pc_page_runs(at) ? PAGE_EXECUTE_READ : e.writable ? PAGE_READWRITE : PAGE_READONLY;
        out->AllocationBase = m ? m->base : reinterpret_cast<void*>(e.begin);
        out->AllocationProtect = out->Protect;
        out->Type = m ? 0x1000000 : 0x20000;
    }
    return sizeof *out;
}
uint32_t NtQueryVirtualMemory(void*, const void* p, int what, MEMORY_BASIC_INFORMATION* out, uint64_t n, uint64_t* wrote) {
    constexpr uint32_t kBadClass = 0xc0000003u, kBadParameter = 0xc000000du;
    if (what != 0) return kBadClass;
    const auto query = static_cast<uint64_t (*)(const void*, MEMORY_BASIC_INFORMATION*, uint64_t)>(&VirtualQuery);
    const uint64_t got = query(p, out, n);
    if (wrote) *wrote = got;
    return got ? 0 : kBadParameter;
}
struct WorkingPage { uint64_t address, flags; };
int K32QueryWorkingSetEx(void*, WorkingPage* pages, uint32_t bytes) {
    thread_breathe();
    for (uint32_t i = 0; i < bytes / sizeof *pages; i++)
        pages[i].flags = !in_pc_image(pages[i].address) && host_readable(pages[i].address, 1);
    return 1;
}

constexpr uint64_t kPage = 0x1000;
constexpr uint32_t kAnyExecute = 0xf0;
struct Pages { uint8_t* at; void* block; uint64_t size; };
Pages g_pages[64];
Pages* pages_at(const void* p) {
    const uint64_t at = reinterpret_cast<uint64_t>(p);
    for (Pages& g : g_pages)
        if (g.at && at - reinterpret_cast<uint64_t>(g.at) < g.size) return &g;
    return nullptr;
}
bool no_execute(uint32_t protection) {
    static bool told;
    if (!(protection & kAnyExecute)) return false;
    if (!told) told = true, logf("[pe] el mod quiere memoria ejecutable: aqui no hay");
    return true;
}
void* VirtualAlloc(void* where, uint64_t n, uint32_t, uint32_t protection) {
    constexpr uint64_t kMost = 32ull << 20;
    if (where && pc_spare_holds(reinterpret_cast<uint64_t>(where), n)) return where;
    if (protection & kAnyExecute) {
        void* const spare = pc_spare_take(reinterpret_cast<uint64_t>(where), n);
        if (spare) return memset(spare, 0, n);
        static bool told;
        if (!told) told = true, logf("[pe] sin paginas ejecutables para %llu bytes en %p", static_cast<unsigned long long>(n), where);
    }
    if (no_execute(protection)) return set_error(kErrAccess), nullptr;
    if (where) return pages_at(where) ? where : (set_error(kErrBadParameter), nullptr);
    if (n == 0 || n > kMost) return set_error(kErrBadParameter), nullptr;
    n = (n + kPage - 1) & ~(kPage - 1);
    for (Pages& g : g_pages) {
        if (g.at) continue;
        void* const block = malloc(n + kPage);
        if (!block) break;
        g = {reinterpret_cast<uint8_t*>((reinterpret_cast<uint64_t>(block) + kPage - 1) & ~(kPage - 1)), block, n};
        return memset(g.at, 0, n);
    }
    return set_error(kErrAccess), nullptr;
}
int VirtualFree(void* p, uint64_t, uint32_t how) {
    constexpr uint32_t kRelease = 0x8000;
    if (pc_spare_holds(reinterpret_cast<uint64_t>(p), 1)) return how != kRelease || pc_spare_give(p) || answer(false, kErrBadParameter);
    Pages* const g = pages_at(p);
    if (!g || (how == kRelease && g->at != p)) return answer(false, kErrBadParameter);
    if (how == kRelease) free(g->block), *g = {};
    return 1;
}
int VirtualProtect(void* p, uint64_t n, uint32_t protection, uint32_t* old) {
    const uint64_t at = reinterpret_cast<uint64_t>(p);
    if (pc_tick_opens(at, n) || pc_spare_holds(at, n)) {
        if (!pc_spare_holds(at, n)) pc_tick_watch();
        if (old) *old = PAGE_EXECUTE_READ;
        return 1;
    }
    if (pc_weather_opens(at, n) || pc_menu_opens(at, n) || pc_pose_opens(at, n)) return old ? (*old = PAGE_EXECUTE_READ, 1) : 1;
    if (in_pc_image(at)) return note_pc_address("permisos", at, n), answer(false, kErrAccess);
    if (!host_writable(at, n) || (no_execute(protection) && !module_at(p))) return answer(false, kErrAccess);
    if (old) *old = PAGE_READWRITE;
    return 1;
}
int FlushInstructionCache(void*, const void*, uint64_t) { return 1; }

void* RtlPcToFileHeader(void* pc, void** base) {
    const Module* const m = module_at(pc);
    return *base = m ? m->base : nullptr;
}

const Row kRows[] = {
    VP_ROW(VirtualAlloc), VP_ROW(VirtualFree), VP_ROW(VirtualProtect), VP_ROW(FlushInstructionCache), VP_ROW(RtlPcToFileHeader),
#define ROW_MS(f) {#f, reinterpret_cast<void*>(&f)}
    ROW_MS(GetModuleHandleA), ROW_MS(GetModuleHandleW), ROW_MS(GetModuleHandleExA), ROW_MS(GetModuleHandleExW),
    ROW_MS(LoadLibraryA), ROW_MS(LoadLibraryW), ROW_MS(LoadLibraryExW), ROW_MS(LoadLibraryExA), VP_ROW(FreeLibrary), VP_ROW(DisableThreadLibraryCalls),
    VP_ROW(GetProcAddress), VP_ROW(GetModuleFileNameW), VP_ROW(GetModuleFileNameA), VP_ROW(CreateToolhelp32Snapshot), ROW_MS(Module32FirstW),
    ROW_MS(Module32NextW), VP_ROW(ReadProcessMemory), VP_ROW(WriteProcessMemory), VP_ROW(VirtualQuery), VP_ROW(NtQueryVirtualMemory),
    VP_ROW(K32QueryWorkingSetEx), VP_ROW_AS("QueryWorkingSetEx", K32QueryWorkingSetEx),
};
const Table kTable = table_of(kRows);

}

bool module_add(const Module& m) {
    if (g_module_count == kModules) return false;
    g_modules[g_module_count++] = m;
    return true;
}
const Module* module_find(const char* name) {
    const char *want, *have;
    const size_t n = stem(name, &want);
    for (int i = 0; i < g_module_count; i++)
        if (stem(g_modules[i].name, &have) == n && !strncasecmp(want, have, n)) return &g_modules[i];
    return nullptr;
}
const Module* module_at(const void* address) {
    const uint64_t p = reinterpret_cast<uint64_t>(address);
    for (int i = 0; i < g_module_count; i++)
        if (p - reinterpret_cast<uint64_t>(g_modules[i].base) < g_modules[i].size) return &g_modules[i];
    return nullptr;
}
void module_note_script(const void* address) {
    if (const Module* const m = module_at(address)) g_scripted[m - g_modules] = true;
}
bool module_has_script(const void* address) {
    const Module* const m = module_at(address);
    return !m || !m->image || g_scripted[m - g_modules];
}
const Module* module_plugin(int index) {
    for (int i = 0; index >= 0 && i < g_module_count; i++)
        if (g_modules[i].image && index-- == 0) return &g_modules[i];
    return nullptr;
}
int module_plugins() {
    int n = 0;
    while (module_plugin(n)) n++;
    return n;
}
void* find_row(const Table& t, const char* name) {
    for (size_t i = 0; i < t.count; i++)
        if (!strcmp(t.rows[i].name, name)) return t.rows[i].fn;
    return nullptr;
}

template <typename Fn>
void* each_windows(Fn fn) {
    static const Table* const kTables[] = {sync_table(), file_table(), module_table(), kernel_table(),
                                           except_table(), vectored_table(), crt_table(), misc_table(), text_table(),
                                           window_table(), input_table(), gdi_table(), gdiplus_table(), gdiplus_text_table(),
                                           path_table(), shell_table(), stdio_table(), crt_text_table(), crt_file_table(), crt_time_table(), locale_table(), ini_table(), map_table(), hash_table(), sound_table(), xaudio_table(), env_table(), outside_table(), absent_table()};
    for (const Table* t : kTables)
        if (void* const found = fn(*t)) return found;
    return nullptr;
}
void* find_windows(const char* name) {
    return each_windows([name](const Table& t) { return find_row(t, name); });
}
bool is_windows(const void* address) {
    return each_windows([address](const Table& t) -> void* {
        for (size_t i = 0; i < t.count; i++)
            if (t.rows[i].fn == address) return t.rows[i].fn;
        return nullptr;
    }) != nullptr;
}

void* missing_stub(const char* dll, const char* name) {
    for (int i = 0; i < g_missing_count; i++)
        if (!strcmp(g_missing[i].name, name)) return g_stubs[i];
    if (g_missing_count == kMissing) return nullptr;
    const int i = g_missing_count++;
    g_missing[i] = {dll, name, 0};
    write_stub(g_stubs[i], static_cast<uint32_t>(i));
    return g_stubs[i];
}

void note_absent(const char* module, const char* name) {
    constexpr int kTold = 128;
    static uint32_t told[kTold];
    static int count;
    uint32_t h = 2166136261u;
    for (const char* s = name; *s; s++) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
    for (int i = 0; i < count; i++)
        if (told[i] == h) return;
    if (count < kTold) told[count++] = h;
    logf("[pe] %s no tiene %s", module, name);
}

void* resolve_import(const char* dll, const char* name, uint32_t ordinal) {
    if (!name) {
        logf("[pe] import por numero: %s #%u", dll, ordinal);
        return missing_stub(dll, "(por numero)");
    }
    if (void* const fn = find_windows(name)) return fn;
    if (void* const fn = find_row(*vicehook_table(), name)) return fn;
    return missing_stub(dll, name);
}

const Table* module_table() { return &kTable; }

}
}
