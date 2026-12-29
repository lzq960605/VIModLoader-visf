#include <windows.h>

#include "folders.h"
#include "host_api.h"
#include "pcimage.h"
#include "vfs.h"

namespace {

constexpr DWORD kNotFound = 2;
#ifndef VP_MODULE_PATH
#define VP_MODULE_PATH "mods\\mod.asi"
#endif
constexpr const char* kModulePath = VP_MODULE_PATH;
DWORD g_error;
int g_module;

struct Path {
    char text[vp::kVfsName];
    bool ok;
    explicit Path(LPCWSTR w) : ok(false) {
        const int n = w ? WideCharToMultiByte(CP_UTF8, 0, w, -1, text, sizeof text, nullptr, nullptr) : 0;
        ok = n > 0;
        if (!ok) text[0] = '\0';
    }
};

BOOL result(bool ok) {
    g_error = ok ? 0 : kNotFound;
    return ok;
}

}

extern "C" {

BOOL getPadState(void* out);
BOOL gameInView() { return TRUE; }
void* getGameBase() { return (void*)vp::pc_base(); }

DWORD GetLastError() { return g_error; }

HMODULE GetModuleHandleW(LPCWSTR name) {
    const Path p(name);
    return !strcasecmp(p.text, "ViceHook.dll") ? &g_module : nullptr;
}
BOOL GetModuleHandleExW(DWORD, LPCWSTR, HMODULE* out) { *out = nullptr; return FALSE; }
DWORD GetModuleFileNameW(HMODULE, LPWSTR out, DWORD cap) {
    return (DWORD)MultiByteToWideChar(CP_UTF8, 0, kModulePath, -1, out, (int)cap) - 1;
}
FARPROC GetProcAddress(HMODULE m, LPCSTR name) {
    if (m != &g_module) return nullptr;
    if (!strcmp(name, "getPadState")) return (FARPROC)&getPadState;
    if (!strcmp(name, "gameInView")) return (FARPROC)&gameInView;
    return nullptr;
}
HMODULE LoadLibraryW(LPCWSTR) { return nullptr; }
BOOL FreeLibrary(HMODULE) { return TRUE; }
void FreeLibraryAndExitThread(HMODULE, DWORD) { __builtin_trap(); }
BOOL DisableThreadLibraryCalls(HMODULE) { return TRUE; }

HANDLE GetCurrentProcess() { return (HANDLE)-1; }
DWORD GetCurrentProcessId() { return 1; }
DWORD GetCurrentThreadId() { return 1; }
BOOL GetProcessTimes(HANDLE, FILETIME* start, FILETIME* exit, FILETIME* kernel, FILETIME* user) {
    static DWORD session;
    if (!session) session = vp::host_ms() | 1;
    *start = {session, 0};
    *exit = *kernel = *user = {0, 0};
    return TRUE;
}
HANDLE CreateThread(void*, SIZE_T, DWORD (*)(void*), void*, DWORD, DWORD*) { return nullptr; }
BOOL CloseHandle(HANDLE) { return TRUE; }

BOOL ReadProcessMemory(HANDLE, LPCVOID from, void* to, SIZE_T n, SIZE_T* got) {
    const uint64_t at = vp::pc_translate((uint64_t)from, n);
    const bool ok = at && vp::host_readable(at, n);
    if (ok) memcpy(to, (const void*)at, n);
    if (got) *got = ok ? n : 0;
    return ok;
}
SIZE_T VirtualQuery(LPCVOID p, MEMORY_BASIC_INFORMATION* out, SIZE_T n) {
    memset(out, 0, n);
    if (!vp::host_readable((uint64_t)p, 1)) return 0;
    out->BaseAddress = (PVOID)((uintptr_t)p & ~(uintptr_t)0xfff);
    out->RegionSize = 0x1000;
    out->State = MEM_COMMIT;
    out->Protect = PAGE_READONLY;
    return n;
}

ULONGLONG GetTickCount64() { return vp::host_ms(); }
DWORD GetTickCount() { return vp::host_ms(); }
BOOL QueryPerformanceFrequency(LARGE_INTEGER* out) { out->QuadPart = 1000; return TRUE; }
BOOL QueryPerformanceCounter(LARGE_INTEGER* out) { out->QuadPart = vp::host_ms(); return TRUE; }

DWORD GetFileAttributesW(LPCWSTR path) {
    const Path p(path);
    const bool file = p.ok && (vp::vfs_find(p.text) || vp::host_has_asset(p.text));
    char folder[vp::kVfsName];
    const bool dir = p.ok && !file && vp::folder_path(p.text, folder) && vp::folder_exists(folder);
    g_error = file || dir ? 0 : kNotFound;
    return file ? FILE_ATTRIBUTE_NORMAL : dir ? FILE_ATTRIBUTE_DIRECTORY : INVALID_FILE_ATTRIBUTES;
}
BOOL CreateDirectoryW(LPCWSTR path, void*) {
    const Path p(path);
    char folder[vp::kVfsName];
    if (p.ok && vp::folder_path(p.text, folder)) vp::folder_add(folder);
    return TRUE;
}
BOOL DeleteFileW(LPCWSTR path) { const Path p(path); return result(p.ok && vp::vfs_remove(p.text)); }
BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD) {
    const Path a(from), b(to);
    return result(a.ok && b.ok && vp::vfs_rename(a.text, b.text));
}
BOOL MoveFileW(LPCWSTR from, LPCWSTR to) { return MoveFileExW(from, to, 0); }
BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL keep) {
    const Path a(from), b(to);
    const vp::VfsFile* f = a.ok && b.ok ? vp::vfs_find(a.text) : nullptr;
    if (!f || (keep && vp::vfs_find(b.text))) return result(false);
    return result(vp::vfs_write(b.text, f->data, f->size));
}

FILE* _wfopen(LPCWSTR path, LPCWSTR mode) {
    const Path p(path), how(mode);
    return p.ok && how.ok ? fopen(p.text, how.text) : nullptr;
}

int WideCharToMultiByte(UINT, DWORD, LPCWSTR in, int n, char* out, int cap, LPCSTR, BOOL*) {
    int at = 0;
    auto put = [&](uint32_t b) { if (out && at < cap) out[at] = (char)b; at++; };
    for (int i = 0; n < 0 || i < n; i++) {
        uint32_t c = (uint16_t)in[i];
        if (c >= 0xd800 && c < 0xdc00 && (n < 0 || i + 1 < n)) c = 0x10000 + ((c - 0xd800) << 10) + ((uint16_t)in[++i] - 0xdc00);
        if (c < 0x80) put(c);
        else if (c < 0x800) put(0xc0 | c >> 6), put(0x80 | (c & 63));
        else if (c < 0x10000) put(0xe0 | c >> 12), put(0x80 | (c >> 6 & 63)), put(0x80 | (c & 63));
        else put(0xf0 | c >> 18), put(0x80 | (c >> 12 & 63)), put(0x80 | (c >> 6 & 63)), put(0x80 | (c & 63));
        if (n < 0 && c == 0) break;
    }
    return out && at > cap ? 0 : at;
}
int MultiByteToWideChar(UINT, DWORD, LPCSTR in, int n, LPWSTR out, int cap) {
    int at = 0;
    auto put = [&](uint32_t u) { if (out && at < cap) out[at] = (wchar_t)u; at++; };
    for (int i = 0; n < 0 || i < n;) {
        uint32_t c = (uint8_t)in[i++];
        int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (more) c &= 0x3f >> more;
        while (more-- > 0 && (n < 0 || i < n) && ((uint8_t)in[i] & 0xc0) == 0x80) c = c << 6 | ((uint8_t)in[i++] & 0x3f);
        if (c >= 0x10000) put(0xd800 + ((c - 0x10000) >> 10)), put(0xdc00 + ((c - 0x10000) & 0x3ff));
        else put(c);
        if (n < 0 && c == 0) break;
    }
    return out && at > cap ? 0 : at;
}

SHORT GetAsyncKeyState(int) { return 0; }
SHORT GetKeyState(int) { return 0; }
HWND GetForegroundWindow() { return &g_module; }
DWORD GetWindowThreadProcessId(HWND, DWORD* pid) { if (pid) *pid = 1; return 1; }
BOOL GetClientRect(HWND, RECT* out) { *out = {0, 0, 1920, 1080}; return TRUE; }
}
