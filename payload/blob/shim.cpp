#include <stddef.h>
#include <stdint.h>

extern "C" {

void* memcpy(void* d, const void* s, size_t n) {
    uint8_t* a = (uint8_t*)d; const uint8_t* b = (const uint8_t*)s;
    while (n--) *a++ = *b++;
    return d;
}
void* memmove(void* d, const void* s, size_t n) {
    unsigned char* const to = static_cast<unsigned char*>(d);
    const unsigned char* const from = static_cast<const unsigned char*>(s);
    if (to <= from) for (size_t i = 0; i < n; i++) to[i] = from[i];
    else while (n--) to[n] = from[n];
    return d;
}
void* memset(void* d, int c, size_t n) {
    uint8_t* a = (uint8_t*)d;
    while (n--) *a++ = (uint8_t)c;
    return d;
}
int memcmp(const void* a, const void* b, size_t n) {
    const uint8_t *x = (const uint8_t*)a, *y = (const uint8_t*)b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
int strcmp(const char* a, const char* b) {
    while (*a && *a == *b) a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
size_t strlen(const char* s) { size_t n = 0; while (s[n]) n++; return n; }

int snprintf(char* out, size_t n, const char* fmt, ...) {
    __builtin_va_list ap; __builtin_va_start(ap, fmt);
    size_t o = 0;
    for (const char* f = fmt; *f && o + 1 < n; f++) {
        if (*f != '%') { out[o++] = *f; continue; }
        f++;
        char tmp[24]; int t = 0;
        const bool wide = *f == 'l';
        while (*f == 'l') f++;
        if (*f == 'd') {
            long v = wide ? __builtin_va_arg(ap, long) : __builtin_va_arg(ap, int);
            if (v < 0) out[o++] = '-', v = -v;
            if (!v) tmp[t++] = '0';
            while (v) { tmp[t++] = (char)('0' + (v % 10)); v /= 10; }
            while (t--) if (o + 1 < n) out[o++] = tmp[t];
        } else if (*f == 'u') {
            unsigned long v = wide ? __builtin_va_arg(ap, unsigned long) : __builtin_va_arg(ap, unsigned);
            if (!v) tmp[t++] = '0';
            while (v) { tmp[t++] = (char)('0' + (v % 10)); v /= 10; }
            while (t--) out[o++] = tmp[t];
        } else if (*f == 's') {
            const char* s = __builtin_va_arg(ap, const char*);
            while (*s && o + 1 < n) out[o++] = *s++;
        } else if (*f == '%') out[o++] = '%';
    }
    out[o] = 0;
    __builtin_va_end(ap);
    return (int)o;
}

int __cxa_atexit(void (*)(void*), void*, void*) { return 0; }

static uint64_t g_guard;
int __cxa_guard_acquire(uint64_t* g) { if (*(char*)g) return 0; return 1; }
void __cxa_guard_release(uint64_t* g) { *(char*)g = 1; }
void __cxa_guard_abort(uint64_t*) {}
}

extern "C" char* strncpy(char* d, const char* s, size_t n) {
    size_t i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}
