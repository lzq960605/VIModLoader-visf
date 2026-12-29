#include <stdarg.h>
#include <stdlib.h>

#include "host_api.h"
#include "win.h"

extern "C" int gettimeofday(void* tv, void* zone);

namespace vp {
namespace pe {
namespace {

void* const kHeap = reinterpret_cast<void*>(0x10000ull);
constexpr uint32_t kZero = 8;

struct Block { uint64_t size, spare; };
void* HeapAlloc(void*, uint32_t flags, uint64_t n) {
    if (n > ~0ull - sizeof(Block)) return nullptr;
    Block* const b = static_cast<Block*>(malloc(n + sizeof(Block)));
    if (!b) return nullptr;
    b->size = n;
    if (flags & kZero) memset(b + 1, 0, n);
    return b + 1;
}
int HeapFree(void*, uint32_t, void* p) {
    if (p) free(static_cast<Block*>(p) - 1);
    return 1;
}
void* HeapReAlloc(void* heap, uint32_t flags, void* old, uint64_t n) {
    if (!old) return nullptr;
    void* const p = HeapAlloc(heap, flags, n);
    if (!p) return nullptr;
    const uint64_t had = (static_cast<Block*>(old) - 1)->size;
    memcpy(p, old, had < n ? had : n);
    HeapFree(heap, 0, old);
    return p;
}
uint64_t HeapSize(void*, uint32_t, const void* p) { return (static_cast<const Block*>(p) - 1)->size; }
void* GetProcessHeap() { return kHeap; }

uint64_t file_time() {
    constexpr uint64_t kFrom1601 = 11644473600ull;
    int64_t tv[2] = {};
    gettimeofday(tv, nullptr);
    const uint64_t us = static_cast<uint64_t>(tv[1] & 0xffffffff);
    return ((static_cast<uint64_t>(tv[0]) + kFrom1601) * 1000000 + us) * 10;
}
void GetSystemTimeAsFileTime(uint64_t* out) { *out = file_time(); }
constexpr int64_t kTicks = 10000000, kAwake = 3600 * kTicks;
int QueryPerformanceFrequency(int64_t* out) { return *out = kTicks, 1; }
int QueryPerformanceCounter(int64_t* out) {
    static const uint64_t first = clock_fine_us();
    return *out = static_cast<int64_t>(clock_fine_us() - first) * (kTicks / 1000000) + kAwake, 1;
}
int CompareFileTime(const uint64_t* a, const uint64_t* b) { return *a < *b ? -1 : *a > *b; }
struct TimeZone { int32_t bias; uint8_t rest[168]; };
uint32_t GetTimeZoneInformation(TimeZone* out) { return memset(out, 0, sizeof *out), 0; }
struct SystemInfo { uint32_t arch, page; uint64_t low, high, mask; uint32_t count, type, granularity; uint16_t level, revision; };
static_assert(sizeof(SystemInfo) == 48, "SYSTEM_INFO");
void GetSystemInfo(SystemInfo* out) { *out = {9, 0x1000, 0x10000, 0x7ffffffeffff, 1, 1, 8664, 0x10000, 0, 0}; }
uint64_t GetTickCount64() { return clock_ms(); }
uint32_t GetTickCount() { return clock_ms(); }

uint32_t GetLastError() { return thread_now()->last_error; }
void SetLastError(uint32_t e) { set_error(e); }
void* GetCurrentProcess() { return reinterpret_cast<void*>(~0ull); }
uint32_t GetCurrentProcessId() { return 1; }
int GetExitCodeProcess(void*, uint32_t* out) { return *out = 259, 1; }
int TerminateProcess(void*, uint32_t code) {
    logf("[pe] el mod quiere cerrar el juego (codigo %#x)", code);
    __builtin_trap();
}
void ExitProcess(uint32_t code) { TerminateProcess(nullptr, code); }
void* same_pointer(void* p) { return p; }
void GetStartupInfoW(uint32_t* out) {
    constexpr uint32_t kSize = 104;
    memset(out, 0, kSize);
    out[0] = kSize;
}
const char* GetCommandLineA() { return "game.exe"; }
const wchar_t* GetCommandLineW() { return L"game.exe"; }
int IsProcessorFeaturePresent(uint32_t) { return 0; }
int IsDebuggerPresent() { return 0; }
void* SetUnhandledExceptionFilter(void*) { return nullptr; }

void* GetStdHandle(uint32_t) { return nullptr; }
int GetConsoleMode(void*, uint32_t*) { return answer(false, kErrBadHandle); }
uint32_t GetConsoleOutputCP() { return CP_UTF8; }
void OutputDebugStringA(const char* s) { host_log(s); }
void OutputDebugStringW(const wchar_t* s) {
    char plain[512];
    if (s && WideCharToMultiByte(CP_UTF8, 0, s, -1, plain, sizeof plain, nullptr, nullptr) > 0) host_log(plain);
}

wchar_t g_no_environment[2];
wchar_t* GetEnvironmentStringsW() { return g_no_environment; }
int FreeEnvironmentStringsW(wchar_t*) { return 1; }

int lstrlenW(const wchar_t* s) {
    int n = 0;
    while (s && s[n]) n++;
    return n;
}
int CompareStringOrdinal(const wchar_t* a, int na, const wchar_t* b, int nb, int ignore_case) {
    constexpr int kLess = 1, kEqual = 2, kMore = 3;
    if (na < 0) na = lstrlenW(a);
    if (nb < 0) nb = lstrlenW(b);
    auto fold = [&](wchar_t c) { return ignore_case && c >= 'a' && c <= 'z' ? static_cast<wchar_t>(c - 32) : c; };
    for (int i = 0; i < na && i < nb; i++)
        if (fold(a[i]) != fold(b[i])) return fold(a[i]) < fold(b[i]) ? kLess : kMore;
    return na == nb ? kEqual : na < nb ? kLess : kMore;
}
uint32_t FormatMessageW(uint32_t, const void*, uint32_t code, uint32_t, wchar_t* out, uint32_t cap, void*) {
    char text[32];
    const int n = snprintf(text, sizeof text, "error %u", code);
    if (n <= 0 || static_cast<uint32_t>(n) >= cap) return 0;
    for (int i = 0; i <= n; i++) out[i] = static_cast<wchar_t>(text[i]);
    return static_cast<uint32_t>(n);
}

const Row kRows[] = {
    VP_ROW(HeapAlloc), VP_ROW(HeapFree), VP_ROW(HeapReAlloc), VP_ROW(HeapSize), VP_ROW(GetProcessHeap),
    VP_ROW(CompareFileTime), VP_ROW(GetTimeZoneInformation), VP_ROW(GetSystemInfo), VP_ROW_AS("GetNativeSystemInfo", GetSystemInfo), VP_ROW(GetSystemTimeAsFileTime), VP_ROW_AS("GetSystemTimePreciseAsFileTime", GetSystemTimeAsFileTime),
    VP_ROW(QueryPerformanceFrequency), VP_ROW(QueryPerformanceCounter), VP_ROW(GetTickCount64), VP_ROW(GetTickCount),
    VP_ROW(GetLastError), VP_ROW(SetLastError), VP_ROW(GetCurrentProcess), VP_ROW(GetCurrentProcessId),
    VP_ROW(GetExitCodeProcess), VP_ROW(TerminateProcess), VP_ROW(ExitProcess), VP_ROW_AS("EncodePointer", same_pointer),
    VP_ROW_AS("DecodePointer", same_pointer), VP_ROW(GetStartupInfoW), VP_ROW(GetCommandLineA), VP_ROW(GetCommandLineW),
    VP_ROW(IsProcessorFeaturePresent), VP_ROW(IsDebuggerPresent),
    VP_ROW(SetUnhandledExceptionFilter), VP_ROW(GetStdHandle), VP_ROW(GetConsoleMode), VP_ROW(GetConsoleOutputCP),
    VP_ROW(OutputDebugStringA), VP_ROW(OutputDebugStringW), VP_ROW(GetEnvironmentStringsW),
    VP_ROW(FreeEnvironmentStringsW), VP_ROW(lstrlenW), VP_ROW(CompareStringOrdinal), VP_ROW(FormatMessageW),
    VP_ROW(WideCharToMultiByte), VP_ROW(MultiByteToWideChar),
};
const Table kTable = table_of(kRows);

}

void logf(const char* format, ...) {
    char line[256];
    va_list ap;
    va_start(ap, format);
    vsnprintf(line, sizeof line, format, ap);
    va_end(ap);
    host_log(line);
}

const Table* kernel_table() { return &kTable; }

}
}
