#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "host_api.h"

#define WEAK __attribute__((weak))

extern "C" {
static uint64_t bits_of(double v) { uint64_t b; memcpy(&b, &v, sizeof b); return b; }
static double double_of(uint64_t b) { double v; memcpy(&v, &b, sizeof v); return v; }
constexpr int kExpBits = 52, kExpBias = 1023, kExpMax = 0x7ff;
static int exponent(double v) { return static_cast<int>(bits_of(v) >> kExpBits & kExpMax); }
static double power2(int e) { return double_of(static_cast<uint64_t>(e + kExpBias) << kExpBits); }

WEAK int __isfinite(double v) { return exponent(v) != kExpMax; }
WEAK int __isinf(double v) { return v == __builtin_inf() || v == -__builtin_inf(); }
WEAK int __signbit(double v) { return static_cast<int>(bits_of(v) >> 63); }

WEAK double frexp(double v, int* e) {
    *e = 0;
    if (v == 0 || exponent(v) == kExpMax) return v;
    if (exponent(v) == 0) v *= power2(64), *e = -64;
    *e += exponent(v) - (kExpBias - 1);
    return double_of((bits_of(v) & ~(static_cast<uint64_t>(kExpMax) << kExpBits)) | static_cast<uint64_t>(kExpBias - 1) << kExpBits);
}
WEAK double scalbn(double v, int e) {
    for (; e > kExpBias; e -= kExpBias) {
        v *= power2(kExpBias);
        if (v == 0 || exponent(v) == kExpMax) return v;
    }
    for (; e < -1022; e += 1022) {
        v *= power2(-1022);
        if (v == 0) return v;
    }
    return v * power2(e);
}
WEAK double ldexp(double v, int e) { return scalbn(v, e); }
WEAK double modf(double v, double* whole) {
    *whole = exponent(v) == kExpMax || __builtin_fabs(v) >= 4503599627370496.0 ? v : static_cast<double>(static_cast<int64_t>(v));
    const double rest = exponent(v) == kExpMax && v == v ? 0.0 : v - *whole;
    return __builtin_copysign(rest, v);
}
WEAK double log10(double v) {
    const double r = log(v) / 2.302585092994045684;
    const double near = static_cast<double>(static_cast<int64_t>(r + (r < 0 ? -0.5 : 0.5)));
    return __builtin_fabs(r - near) < 1e-12 && pow(10.0, near) == v ? near : r;
}
WEAK double expm1(double v) { return __builtin_fabs(v) < 1e-4 ? v + v * v / 2 + v * v * v / 6 : exp(v) - 1; }
WEAK double log1p(double v) {
    const double u = 1 + v;
    return u == 1 ? v : u - 1 == v ? log(u) : log(u) * v / (u - 1);
}
WEAK double sinh(double v) { return __builtin_fabs(v) < 1e-4 ? v + v * v * v / 6 : (exp(v) - exp(-v)) / 2; }
WEAK double cosh(double v) { return (exp(v) + exp(-v)) / 2; }
WEAK double tanh(double v) {
    if (__builtin_fabs(v) < 1e-4) return v - v * v * v / 3;
    return v > 20 ? 1 : v < -20 ? -1 : (exp(v) - exp(-v)) / (exp(v) + exp(-v));
}
WEAK double asinh(double v) {
    const double a = __builtin_fabs(v);
    return __builtin_copysign(a > 1e8 ? log(a) + 0.693147180559945309 : log1p(a + a * a / (1 + sqrt(a * a + 1))), v);
}
WEAK double acosh(double v) { return v > 1e8 ? log(v) + 0.693147180559945309 : log(v + sqrt(v * v - 1)); }
WEAK double atanh(double v) { return __builtin_copysign(0.5 * log1p(2 * __builtin_fabs(v) / (1 - __builtin_fabs(v))), v); }
WEAK double cbrt(double v) {
    if (v == 0 || exponent(v) == kExpMax) return v;
    const double a = __builtin_fabs(v);
    double r = pow(a, 1.0 / 3);
    r -= (r * r * r - a) / (3 * r * r);
    return __builtin_copysign(r, v);
}

WEAK long lroundf(float v) { return static_cast<long>(v < 0 ? v - 0.5f : v + 0.5f); }

WEAK int clock_gettime(clockid_t, struct timespec* t) {
    struct timeval now;
    gettimeofday(&now, nullptr);
    t->tv_sec = now.tv_sec, t->tv_nsec = now.tv_usec * 1000;
    return 0;
}
WEAK time_t time(time_t* out) {
    struct timeval now;
    gettimeofday(&now, nullptr);
    if (out) *out = now.tv_sec;
    return now.tv_sec;
}
WEAK clock_t clock() { return static_cast<clock_t>(static_cast<uint64_t>(vp::host_ms()) * CLOCKS_PER_SEC / 1000); }
WEAK double difftime(time_t a, time_t b) { return static_cast<double>(a - b); }
WEAK struct tm* gmtime_r(const time_t* t, struct tm* out) {
    int64_t days = *t / 86400, rest = *t % 86400;
    if (rest < 0) rest += 86400, days--;
    memset(out, 0, sizeof *out);
    out->tm_hour = static_cast<int>(rest / 3600), out->tm_min = static_cast<int>(rest / 60 % 60), out->tm_sec = static_cast<int>(rest % 60);
    out->tm_wday = static_cast<int>(((days + 4) % 7 + 7) % 7);
    int year = 1970;
    const auto leap = [](int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; };
    for (; days >= 365 + leap(year); year++) days -= 365 + leap(year);
    for (; days < 0; days += 365 + leap(year)) year--;
    out->tm_year = year - 1900, out->tm_yday = static_cast<int>(days);
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int month = 0;
    for (; days >= kDays[month] + (month == 1 && leap(year)); month++) days -= kDays[month] + (month == 1 && leap(year));
    out->tm_mon = month, out->tm_mday = static_cast<int>(days) + 1;
    return out;
}
static struct tm g_tm;
WEAK struct tm* gmtime(const time_t* t) { return gmtime_r(t, &g_tm); }
WEAK struct tm* localtime_r(const time_t* t, struct tm* out) { return gmtime_r(t, out); }
WEAK struct tm* localtime(const time_t* t) { return gmtime_r(t, &g_tm); }
WEAK size_t strftime(char* out, size_t room, const char* f, const struct tm* t) {
    size_t n = 0;
    for (; *f && n + 1 < room; f++) {
        if (*f != '%' || !f[1]) { out[n++] = *f; continue; }
        const char c = *++f;
        const int v = c == 'Y' ? t->tm_year + 1900 : c == 'm' ? t->tm_mon + 1 : c == 'd' ? t->tm_mday : c == 'H' ? t->tm_hour
                      : c == 'M' ? t->tm_min : c == 'S' ? t->tm_sec : -1;
        if (v < 0) { out[n++] = c; continue; }
        const int wrote = snprintf(out + n, room - n, c == 'Y' ? "%04d" : "%02d", v);
        n += wrote > 0 ? static_cast<size_t>(wrote) : 0;
    }
    if (n >= room) return 0;
    out[n] = '\0';
    return n;
}

WEAK char* getenv(const char*) { return nullptr; }

WEAK int isalpha(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }
WEAK int isdigit(int c) { return c >= '0' && c <= '9'; }
WEAK int islower(int c) { return c >= 'a' && c <= 'z'; }
WEAK int isupper(int c) { return c >= 'A' && c <= 'Z'; }
WEAK int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
WEAK int iscntrl(int c) { return (c >= 0 && c < ' ') || c == 127; }
WEAK int isgraph(int c) { return c > ' ' && c < 127; }
WEAK int ispunct(int c) { return isgraph(c) && !isalnum(c); }
WEAK int isxdigit(int c) { return isdigit(c) || ((c | 32) >= 'a' && (c | 32) <= 'f'); }

WEAK size_t strcspn(const char* s, const char* stop) {
    size_t n = 0;
    while (s[n] && !strchr(stop, s[n])) n++;
    return n;
}
WEAK char* strpbrk(const char* s, const char* any) {
    s += strcspn(s, any);
    return *s ? const_cast<char*>(s) : nullptr;
}
WEAK char* strncat(char* d, const char* s, size_t n) {
    char* const end = d + strlen(d);
    size_t i = 0;
    for (; i < n && s[i]; i++) end[i] = s[i];
    end[i] = '\0';
    return d;
}


WEAK void __assert(const char*, const char*, int, const char*) { abort(); }
WEAK FILE* __stdoutp;
WEAK size_t fwrite(const void*, size_t, size_t n, FILE*) { return n; }
WEAK int fputc(int c, FILE*) { return c; }
WEAK int fprintf(FILE*, const char*, ...) { return 0; }
WEAK int printf(const char*, ...) { return 0; }
WEAK int putchar(int c) { return c; }

WEAK int pthread_once(pthread_once_t* once, void (*fn)()) {
    if (once->state == 0) once->state = 1, fn();
    return 0;
}
WEAK int pthread_mutex_lock(pthread_mutex_t*) { return 0; }
WEAK int pthread_mutex_unlock(pthread_mutex_t*) { return 0; }
WEAK void* calloc(size_t n, size_t size) {
    if (size && n > static_cast<size_t>(-1) / size) return nullptr;
    void* const p = malloc(n * size);
    return p ? memset(p, 0, n * size) : nullptr;
}
WEAK void* realloc(void*, size_t) { abort(); }
WEAK size_t malloc_usable_size(const void*) { abort(); }
}
