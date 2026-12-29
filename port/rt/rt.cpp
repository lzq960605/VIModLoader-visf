#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include <new>

#include "host_api.h"

namespace {
[[noreturn]] void die(const char* why) {
    vp::host_log(why);
    __builtin_trap();
}
void* need(size_t n) {
    void* p = malloc(n ? n : 1);
    if (!p) die("[host] sin memoria");
    return p;
}
}

void* operator new(size_t n) { return need(n); }
void* operator new[](size_t n) { return need(n); }
void* operator new(size_t n, const std::nothrow_t&) noexcept { return malloc(n ? n : 1); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return malloc(n ? n : 1); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }

extern "C" {
void abort() { die("[host] abort"); }
int atoi(const char* s) { return (int)strtol(s, nullptr, 10); }
long atol(const char* s) { return strtol(s, nullptr, 10); }
long long atoll(const char* s) { return strtoll(s, nullptr, 10); }
double atof(const char* s) { return strtod(s, nullptr); }
unsigned long strtoul(const char* s, char** e, int b) { return strtoull(s, e, b); }

float sqrtf(float v) { __asm__("sqrtss %0, %0" : "+x"(v)); return v; }
double sqrt(double v) { __asm__("sqrtsd %0, %0" : "+x"(v)); return v; }
double hypot(double a, double b) { return sqrt(a * a + b * b); }
int isalnum(int c) { return (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z'); }
int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
float ldexpf(float v, int e) { return (float)(v * pow(2.0, e)); }
void sincosf(float v, float* s, float* c) { *s = sinf(v); *c = cosf(v); }
static uint32_t g_rand = 2463534242u;
void srand(unsigned s) { g_rand = s ? s : 1; }
int rand() {
    g_rand ^= g_rand << 13, g_rand ^= g_rand >> 17, g_rand ^= g_rand << 5;
    return (int)(g_rand & RAND_MAX);
}
float hypotf(float a, float b) { return sqrtf(a * a + b * b); }

wchar_t* wmemcpy(wchar_t* d, const wchar_t* s, size_t n) { memcpy(d, s, n * sizeof *d); return d; }
wchar_t* wmemmove(wchar_t* d, const wchar_t* s, size_t n) { memmove(d, s, n * sizeof *d); return d; }
wchar_t* wmemset(wchar_t* d, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) d[i] = c; return d; }
wchar_t* wmemchr(const wchar_t* s, wchar_t c, size_t n) {
    for (size_t i = 0; i < n; i++) if (s[i] == c) return const_cast<wchar_t*>(s + i);
    return nullptr;
}
int wmemcmp(const wchar_t* a, const wchar_t* b, size_t n) {
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}
size_t wcslen(const wchar_t* s) { size_t n = 0; while (s[n]) n++; return n; }
int wcscmp(const wchar_t* a, const wchar_t* b) {
    while (*a && *a == *b) a++, b++;
    return *a < *b ? -1 : *a > *b;
}

__attribute__((visibility("hidden"))) void* __dso_handle;
int __cxa_atexit(void (*)(void*), void*, void*) { return 0; }
int __cxa_guard_acquire(uint64_t* g) { return *(char*)g == 0; }
void __cxa_guard_release(uint64_t* g) { *(char*)g = 1; }
void __cxa_pure_virtual() { die("[host] funcion virtual pura"); }
}
