#include <stdlib.h>

#include "host_api.h"
#include "win_crt.h"

namespace vp {
namespace pe {
namespace {

using Head = CrtHead;
void* take(uint64_t n, uint64_t align) {
    if (align < 16) align = 16;
    if (n > ~0ull - align - sizeof(Head)) return nullptr;
    uint8_t* const raw = static_cast<uint8_t*>(malloc(n + align + sizeof(Head)));
    if (!raw) return nullptr;
    const uint64_t at = (reinterpret_cast<uint64_t>(raw) + sizeof(Head) + align - 1) & ~(align - 1);
    reinterpret_cast<Head*>(at)[-1] = {n, raw};
    return reinterpret_cast<void*>(at);
}
void* c_malloc(uint64_t n) { return take(n, 16); }
void c_free(void* p) { if (p) free(static_cast<Head*>(p)[-1].raw); }
void* c_calloc(uint64_t n, uint64_t each) {
    if (each && n > ~0ull / each) return nullptr;
    void* const p = take(n * each, 16);
    return p ? memset(p, 0, n * each) : nullptr;
}
void* c_realloc(void* old, uint64_t n) {
    if (!old) return c_malloc(n);
    if (!n) return c_free(old), nullptr;
    void* const p = c_malloc(n);
    if (!p) return nullptr;
    const uint64_t had = static_cast<Head*>(old)[-1].size;
    memcpy(p, old, had < n ? had : n);
    c_free(old);
    return p;
}
void* c_aligned(uint64_t n, uint64_t align) { return align & (align - 1) ? nullptr : take(n, align); }

const void* c_memchr(const void* p, int c, uint64_t n) { return memchr(p, c, n); }
const char* c_strstr(const char* a, const char* b) { return strstr(a, b); }
const char* c_strchr(const char* a, int c) { return strchr(a, c); }
const char* c_strrchr(const char* a, int c) { return strrchr(a, c); }
uint64_t c_wcslen(const wchar_t* s) { uint64_t n = 0; while (s[n]) n++; return n; }
wchar_t low(wchar_t c) { return c >= 'A' && c <= 'Z' ? static_cast<wchar_t>(c + 32) : c; }
int c_wcsnicmp(const wchar_t* a, const wchar_t* b, uint64_t n) {
    for (; n; n--, a++, b++) {
        if (low(*a) != low(*b)) return static_cast<uint16_t>(low(*a)) - static_cast<uint16_t>(low(*b));
        if (!*a) return 0;
    }
    return 0;
}
int c_wcsicmp(const wchar_t* a, const wchar_t* b) { return c_wcsnicmp(a, b, ~0ull); }
bool space(char c) { return c == ' ' || (c >= 9 && c <= 13); }
int digit_of(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'z' ? (c | 32) - 'a' + 10 : 99; }
uint64_t read_integer(const char* s, const char* limit, uint32_t base, const char** end, bool* minus) {
    const char* p = s;
    *end = s, *minus = false;
    if (p < limit && (*p == '-' || *p == '+')) *minus = *p++ == '-';
    if ((base == 0 || base == 16) && limit - p > 2 && p[0] == '0' && (p[1] | 32) == 'x' && digit_of(p[2]) < 16) p += 2, base = 16;
    else if (base == 0) base = p < limit && *p == '0' ? 8 : 10;
    uint64_t v = 0;
    for (; p < limit && static_cast<uint32_t>(digit_of(*p)) < base; p++) v = v * base + static_cast<uint32_t>(digit_of(*p)), *end = p + 1;
    return v;
}
double read_real(const char* s, const char* limit, const char** end) {
    const char* p = s;
    *end = s;
    bool minus = false, any = false;
    if (p < limit && (*p == '-' || *p == '+')) minus = *p++ == '-';
    double v = 0;
    int scale = 0;
    for (; p < limit && *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0'), any = true;
    if (p < limit && *p == '.')
        for (p++; p < limit && *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0'), scale--, any = true;
    if (!any) return 0;
    *end = p;
    if (p < limit && (*p | 32) == 'e') {
        bool down;
        const char* after;
        const uint64_t e = read_integer(p + 1, limit, 10, &after, &down);
        if (after != p + 1) scale += (down ? -1 : 1) * static_cast<int>(e > 400 ? 400 : e), *end = after;
    }
    double ten = 1;
    for (int i = scale < 0 ? -scale : scale; i > 0; i--) ten *= 10;
    v = scale < 0 ? v / ten : v * ten;
    return minus ? -v : v;
}
int c_atoi(const char* s) {
    while (space(*s)) s++;
    const char* end;
    bool minus;
    const uint64_t v = read_integer(s, s + strlen(s), 10, &end, &minus);
    return static_cast<int>(minus ? 0 - v : v);
}
double c_atof(const char* s) {
    while (space(*s)) s++;
    const char* end;
    return read_real(s, s + strlen(s), &end);
}
uint32_t g_seed = 1;
void c_srand(uint32_t s) { g_seed = s; }
int c_rand() { return static_cast<int>((g_seed = g_seed * 214013 + 2531011) >> 16 & 0x7fff); }
float c_remainderf(float a, float b) {
    const double q = static_cast<double>(a) / static_cast<double>(b);
    double r = q;
    __asm__("roundsd $0, %0, %0" : "+x"(r));
    return static_cast<float>(static_cast<double>(a) - r * static_cast<double>(b));
}

struct Sink {
    char* out;
    uint64_t cap, n;
    bool wide = false;
    void put(char c) { if (n < cap && out) out[n] = c; n++; }
    void put(const char* s, uint64_t size) { for (uint64_t i = 0; i < size; i++) put(s[i]); }
    void pad(char c, int64_t count) { for (; count > 0; count--) put(c); }
};
void print(Sink* to, const char* f, const uint64_t* arg) {
    for (; *f; f++) {
        if (*f != '%') { to->put(*f); continue; }
        if (*++f == '%') { to->put('%'); continue; }
        char spec[48] = "%";
        size_t n = 1;
        bool left = false;
        for (; *f && strchr("-+ #0", *f); f++) left = left || *f == '-', n < 8 ? void(spec[n++] = *f) : void();
        int width = 0, precise = -1;
        if (*f == '*') width = static_cast<int>(*arg++), f++;
        else for (; *f >= '0' && *f <= '9'; f++) width = width * 10 + *f - '0';
        if (width < 0) left = true, width = -width;
        if (*f == '.') {
            precise = 0;
            if (*++f == '*') precise = static_cast<int>(*arg++), f++;
            else for (; *f >= '0' && *f <= '9'; f++) precise = precise * 10 + *f - '0';
        }
        int size = 4;
        bool wide = false, narrow = false;
        for (;; f++) {
            if (*f == 'l') { if (wide) size = 8; wide = true; }
            else if (*f == 'h') size = size == 2 ? 1 : 2, narrow = true;
            else if (*f == 'z' || *f == 'j' || *f == 't') size = 8;
            else if (*f == 'I') { if (f[1] == '6' && f[2] == '4') f += 2, size = 8; else if (f[1] == '3' && f[2] == '2') f += 2; else size = 8; }
            else if (*f == 'w') wide = true;
            else if (*f != 'L') break;
        }
        if (!*f) return;
        const uint64_t v = *arg++;
        char text[400];
        int wrote = 0;
        switch (*f) {
        case 'c': case 'C': {
            const wchar_t one = static_cast<wchar_t>(v);
            if (!narrow && (wide || (*f == 'C') != to->wide) && one >= 0x80) wrote = WideCharToMultiByte(CP_UTF8, 0, &one, 1, text, sizeof text, nullptr, nullptr);
            else text[0] = static_cast<char>(v), wrote = 1;
            break;
        }
        case 's': case 'S': {
            if (!narrow && (wide || (*f == 'S') != to->wide)) {
                const wchar_t* const w = v ? reinterpret_cast<const wchar_t*>(v) : L"(null)";
                char part[8];
                uint64_t total = 0, units = 0;
                const auto each = [&](bool real) {
                    for (units = 0; w[units] && (precise < 0 || total < static_cast<uint64_t>(precise)); ) {
                        const int two = (w[units] & 0xfc00) == 0xd800 && w[units + 1] ? 2 : 1;
                        const int k = WideCharToMultiByte(CP_UTF8, 0, w + units, two, part, sizeof part, nullptr, nullptr);
                        units += static_cast<uint64_t>(two), total += static_cast<uint64_t>(k > 0 ? k : 0);
                        if (real && k > 0) to->put(part, static_cast<uint64_t>(k));
                    }
                };
                each(false);
                const int64_t gap = width - static_cast<int64_t>(total);
                if (!left) to->pad(' ', gap);
                total = 0, each(true);
                if (left) to->pad(' ', gap);
                continue;
            }
            const char* const s = v ? reinterpret_cast<const char*>(v) : "(null)";
            uint64_t len = 0;
            while ((precise < 0 || len < static_cast<uint64_t>(precise)) && s[len]) len++;
            if (!left) to->pad(' ', width - static_cast<int64_t>(len));
            to->put(s, len);
            if (left) to->pad(' ', width - static_cast<int64_t>(len));
            continue;
        }
        case 'p': wrote = snprintf(text, sizeof text, "%016llX", static_cast<unsigned long long>(v)); break;
        case 'n': continue;
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
            const bool sign = *f == 'd' || *f == 'i';
            const int cut = 64 - size * 8;
            const uint64_t shown = sign ? static_cast<uint64_t>(static_cast<int64_t>(v << cut) >> cut) : v << cut >> cut;
            if (precise > 300) precise = 300;
            if (width > 300) to->pad(' ', width - 300), width = 300;
            memcpy(spec + n, "*.*ll", 5), spec[n + 5] = *f, spec[n + 6] = '\0';
            if (precise >= 0) wrote = snprintf(text, sizeof text, spec, left ? -width : width, precise, static_cast<unsigned long long>(shown));
            else spec[n + 1] = 'l', spec[n + 2] = 'l', spec[n + 3] = *f, spec[n + 4] = '\0', wrote = snprintf(text, sizeof text, spec, left ? -width : width, static_cast<unsigned long long>(shown));
            to->put(text, static_cast<uint64_t>(wrote));
            continue;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            double d;
            memcpy(&d, &v, sizeof d);
            if (precise < 0) precise = 6;
            if (precise > 60) precise = 60;
            if (width > 300) to->pad(' ', width - 300), width = 300;
            memcpy(spec + n, "*.*", 3), spec[n + 3] = *f, spec[n + 4] = '\0';
            wrote = snprintf(text, sizeof text, spec, left ? -width : width, precise, d);
            to->put(text, static_cast<uint64_t>(wrote < 0 ? 0 : wrote < static_cast<int>(sizeof text) ? wrote : static_cast<int>(sizeof text) - 1));
            continue;
        }
        default: continue;
        }
        if (!left) to->pad(' ', width - wrote);
        to->put(text, static_cast<uint64_t>(wrote));
        if (left) to->pad(' ', width - wrote);
    }
}
int c_vsprintf(uint64_t options, char* out, uint64_t cap, const char* format, void*, const uint64_t* args) {
    constexpr uint64_t kLegacyEnd = 1, kStandard = 2;
    if (!format) return -1;
    Sink to = {out, cap, 0};
    print(&to, format, args);
    if (!out || !cap) return static_cast<int>(to.n);
    if (to.n < cap) return out[to.n] = '\0', static_cast<int>(to.n);
    if (options & kStandard) return out[cap - 1] = '\0', static_cast<int>(to.n);
    if (options & kLegacyEnd || to.n > cap) out[cap - 1] = options & kLegacyEnd ? '\0' : out[cap - 1];
    return to.n == cap ? static_cast<int>(to.n) : -1;
}
int c_vsprintf_s(uint64_t, char* out, uint64_t cap, const char* format, void* locale, const uint64_t* args) {
    const int n = c_vsprintf(2, out, cap, format, locale, args);
    return n >= 0 && static_cast<uint64_t>(n) < cap ? n : (out && cap ? void(*out = '\0') : void(), -1);
}
int c_vsnprintf_s(uint64_t, char* out, uint64_t cap, uint64_t most, const char* format, void* locale, const uint64_t* args) {
    const uint64_t room = most < cap ? most + 1 : cap;
    const int n = c_vsprintf(2, out, room, format, locale, args);
    return n >= 0 && static_cast<uint64_t>(n) < room ? n : -1;
}

void say(const char* p, uint64_t n) {
    if (!n || n >= 240) return;
    char line[240];
    memcpy(line, p, n), line[n] = '\0';
    if (line[n - 1] == '\n') line[n - 1] = '\0';
    if (line[0]) logf("[pe] dice: %s", line);
}

int c_vsscanf(uint64_t, const char* s, uint64_t size, const char* f, void*, const uint64_t* arg) {
    if (!s || !f) return -1;
    const char* limit = s;
    while (size-- && *limit) limit++;
    const char* p = s;
    int got = 0;
    for (; *f; f++) {
        if (space(*f)) { while (p < limit && space(*p)) p++; continue; }
        if (*f != '%') { if (p == limit) return got ? got : -1; if (*p++ != *f) return got; continue; }
        if (*++f == '%') { while (p < limit && space(*p)) p++; if (p == limit || *p++ != '%') return got; continue; }
        const bool skip = *f == '*';
        f += skip;
        uint64_t most = 0;
        for (; *f >= '0' && *f <= '9'; f++) most = most * 10 + static_cast<uint64_t>(*f - '0');
        int bytes = 4;
        bool one = false;
        for (;; f++) {
            if (*f == 'l') { if (one) bytes = 8; one = true; }
            else if (*f == 'h') bytes = bytes == 2 ? 1 : 2;
            else if (*f == 'z' || *f == 'j' || *f == 't') bytes = 8;
            else if (*f == 'I' && f[1] == '6' && f[2] == '4') f += 2, bytes = 8;
            else break;
        }
        if (!*f) return got;
        void* const to = skip ? nullptr : reinterpret_cast<void*>(*arg++);
        if (*f == 'n') { if (to) { const uint64_t at = static_cast<uint64_t>(p - s); memcpy(to, &at, static_cast<size_t>(bytes)); } continue; }
        if (*f != 'c' && *f != '[') while (p < limit && space(*p)) p++;
        if (p == limit) return got ? got : -1;
        const char* const stop = most && most < static_cast<uint64_t>(limit - p) ? p + most : limit;
        const char* end = p;
        if (strchr("diuxXop", *f)) {
            bool minus;
            uint64_t v = read_integer(p, stop, *f == 'i' ? 0 : (*f | 32) == 'x' || *f == 'p' ? 16 : *f == 'o' ? 8 : 10, &end, &minus);
            if (end == p) return got;
            if (minus) v = 0 - v;
            if (to) memcpy(to, &v, static_cast<size_t>(*f == 'p' ? 8 : bytes));
        } else if (strchr("fFeEgGaA", *f)) {
            const double d = read_real(p, stop, &end);
            if (end == p) return got;
            const float small = static_cast<float>(d);
            if (to) one ? memcpy(to, &d, sizeof d) : memcpy(to, &small, sizeof small);
        } else {
            bool set[256] = {};
            if (*f == '[') {
                const bool out = *++f == '^';
                f += out;
                const char* const first = f;
                for (; *f && (*f != ']' || f == first); f++) {
                    if (*f == '-' && f > first && f[1] && f[1] != ']') { for (int c = static_cast<uint8_t>(f[-1]); c <= static_cast<uint8_t>(f[1]); c++) set[c] = true; f++; }
                    else set[static_cast<uint8_t>(*f)] = true;
                }
                if (!*f) return got;
                if (out) for (bool& b : set) b = !b;
            } else {
                for (int c = 0; c < 256; c++) set[c] = *f == 'c' || !space(static_cast<char>(c));
            }
            const char* const last = *f == 'c' ? p + (most ? most : 1) : stop;
            if (last > limit) return got;
            while (end < last && set[static_cast<uint8_t>(*end)]) end++;
            if (end == p) return got;
            char* const text = static_cast<char*>(to);
            if (to) memcpy(text, p, static_cast<size_t>(end - p));
            if (to && *f != 'c') text[end - p] = '\0';
        }
        p = end, got += !skip;
    }
    return got;
}

[[noreturn]] void c_abort() {
    logf("[pe] el mod se para el solo (abort)");
    __builtin_trap();
}
void c_exit(int) { c_abort(); }

const Row kRows[] = {
    VP_ROW_AS("malloc", c_malloc), VP_ROW_AS("free", c_free), VP_ROW_AS("calloc", c_calloc), VP_ROW_AS("realloc", c_realloc),
    VP_ROW_AS("_aligned_malloc", c_aligned), VP_ROW_AS("_aligned_free", c_free),
    VP_ROW_AS("memchr", c_memchr), VP_ROW_AS("strstr", c_strstr), VP_ROW_AS("strchr", c_strchr), VP_ROW_AS("strrchr", c_strrchr), VP_ROW_AS("wcslen", c_wcslen),
    VP_ROW_AS("_wcsnicmp", c_wcsnicmp), VP_ROW_AS("_wcsicmp", c_wcsicmp), VP_ROW_AS("atoi", c_atoi), VP_ROW_AS("atof", c_atof),
    VP_ROW_AS("rand", c_rand), VP_ROW_AS("srand", c_srand), VP_ROW_AS("remainderf", c_remainderf),
    VP_ROW_AS("__stdio_common_vsprintf", c_vsprintf), VP_ROW_AS("__stdio_common_vsprintf_s", c_vsprintf_s), VP_ROW_AS("__stdio_common_vsnprintf_s", c_vsnprintf_s),
    VP_ROW_AS("__stdio_common_vsscanf", c_vsscanf),
    VP_ROW_AS("abort", c_abort), VP_ROW_AS("_exit", c_exit), VP_ROW_AS("exit", c_exit),
};
const Table kTable = table_of(kRows);

}

const Table* stdio_table() { return &kTable; }
void* crt_malloc(uint64_t n) { return c_malloc(n); }
void crt_say(const char* text, uint64_t n) { say(text, n); }
uint64_t crt_print(char* out, uint64_t cap, const char* format, const uint64_t* args, bool wide) {
    Sink to = {out, cap, 0, wide};
    print(&to, format, args);
    if (out && cap) out[to.n < cap ? to.n : cap - 1] = '\0';
    return to.n;
}

}
}
