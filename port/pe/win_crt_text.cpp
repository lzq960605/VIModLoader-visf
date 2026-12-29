#include <stdlib.h>

#include "win_crt.h"

namespace vp {
namespace pe {
namespace {

constexpr int kInvalid = 22, kRange = 34;
int fail(int e) { return *crt_errno() = e; }

template <class C> uint32_t code(C c) { return sizeof(C) == 1 ? static_cast<uint8_t>(c) : static_cast<uint16_t>(c); }
bool in(uint32_t c, uint32_t a, uint32_t b) { return c >= a && c <= b; }
int upper(int c) { return in(static_cast<uint32_t>(c), 'A', 'Z'); }
int lower(int c) { return in(static_cast<uint32_t>(c), 'a', 'z'); }
int digit(int c) { return in(static_cast<uint32_t>(c), '0', '9'); }
int alpha(int c) { return upper(c) || lower(c); }
int alnum(int c) { return alpha(c) || digit(c); }
int xdigit(int c) { return digit(c) || in(static_cast<uint32_t>(c) | 32, 'a', 'f'); }
int space(int c) { return c == ' ' || in(static_cast<uint32_t>(c), 9, 13); }
int cntrl(int c) { return in(static_cast<uint32_t>(c), 0, 31) || c == 127; }
int print(int c) { return in(static_cast<uint32_t>(c), 32, 126); }
int graph(int c) { return in(static_cast<uint32_t>(c), 33, 126); }
int punct(int c) { return graph(c) && !alnum(c); }
int to_lower(int c) { return upper(c) ? c + 32 : c; }
int to_upper(int c) { return lower(c) ? c - 32 : c; }
bool pairs(uint32_t c) { return in(c, 0x100, 0x137) || in(c, 0x14A, 0x177); }
uint16_t wide_lower(uint16_t c) {
    if (c < 0x80) return static_cast<uint16_t>(to_lower(c));
    if ((in(c, 0xC0, 0xDE) && c != 0xD7) || (in(c, 0x391, 0x3A9) && c != 0x3A2) || in(c, 0x410, 0x42F)) return static_cast<uint16_t>(c + 32);
    return in(c, 0x400, 0x40F) ? static_cast<uint16_t>(c + 80) : pairs(c) ? static_cast<uint16_t>(c | 1) : c;
}
uint16_t wide_upper(uint16_t c) {
    if (c < 0x80) return static_cast<uint16_t>(to_upper(c));
    if ((in(c, 0xE0, 0xFE) && c != 0xF7) || (in(c, 0x3B1, 0x3C9) && c != 0x3C2) || in(c, 0x430, 0x44F)) return static_cast<uint16_t>(c - 32);
    return in(c, 0x450, 0x45F) ? static_cast<uint16_t>(c - 80) : pairs(c) ? static_cast<uint16_t>(c & ~1) : c;
}
int wide_alpha(uint16_t c) { return c < 0x80 ? alpha(c) : wide_lower(c) != c || wide_upper(c) != c || in(c, 0x3040, 0x30FF) || in(c, 0x3400, 0x9FFF) || in(c, 0xAC00, 0xD7A3) || c == 0xDF; }
int wide_space(uint16_t c) { return space(c) || c == 0xA0 || in(c, 0x2000, 0x200A) || c == 0x3000; }
int wide_alnum(uint16_t c) { return digit(c) || wide_alpha(c); }
int wide_print(uint16_t c) { return c < 0x80 ? print(c) : c >= 0xA0; }
int wide_punct(uint16_t c) { return punct(c); }
int wide_digit(uint16_t c) { return digit(c); }
int wide_xdigit(uint16_t c) { return xdigit(c); }
int wide_is_upper(uint16_t c) { return wide_lower(c) != c; }
int wide_is_lower(uint16_t c) { return wide_upper(c) != c; }
template <class C> uint32_t folded(C c) { return sizeof(C) == 1 ? static_cast<uint32_t>(to_lower(static_cast<int>(code(c)))) : wide_lower(static_cast<uint16_t>(c)); }

template <class C> uint64_t length(const C* s) { uint64_t n = 0; while (s[n]) n++; return n; }
template <class C> uint64_t length_most(const C* s, uint64_t most) { uint64_t n = 0; while (n < most && s[n]) n++; return n; }
template <class C> int compare_most(const C* a, const C* b, uint64_t n) {
    for (; n; n--, a++, b++)
        if (*a != *b || !*a) return code(*a) < code(*b) ? -1 : code(*a) > code(*b);
    return 0;
}
template <class C> int compare(const C* a, const C* b) { return compare_most(a, b, ~0ull); }
template <class C> int alike_most(const C* a, const C* b, uint64_t n) {
    for (; n; n--, a++, b++)
        if (folded(*a) != folded(*b) || !*a) return static_cast<int>(folded(*a)) - static_cast<int>(folded(*b));
    return 0;
}
template <class C> int alike(const C* a, const C* b) { return alike_most(a, b, ~0ull); }
template <class C> C* copy(C* to, const C* from) { return static_cast<C*>(memcpy(to, from, (length(from) + 1) * sizeof(C))); }
template <class C> C* copy_most(C* to, const C* from, uint64_t n) {
    const uint64_t have = length_most(from, n);
    memcpy(to, from, have * sizeof(C)), memset(to + have, 0, (n - have) * sizeof(C));
    return to;
}
template <class C> C* append(C* to, const C* from) { return copy(to + length(to), from), to; }
template <class C> C* append_most(C* to, const C* from, uint64_t n) {
    C* const at = to + length(to);
    const uint64_t have = length_most(from, n);
    memcpy(at, from, have * sizeof(C)), at[have] = 0;
    return to;
}
template <class C, class I> const C* find(const C* s, I want) {
    for (;; s++) {
        if (*s == static_cast<C>(want)) return s;
        if (!*s) return nullptr;
    }
}
template <class C, class I> const C* find_last(const C* s, I want) {
    const C* last = nullptr;
    for (;; s++) {
        if (*s == static_cast<C>(want)) last = s;
        if (!*s) return last;
    }
}
template <class C> const C* find_text(const C* s, const C* want) {
    const uint64_t n = length(want);
    for (;; s++) {
        if (!compare_most(s, want, n)) return s;
        if (!*s) return nullptr;
    }
}
template <class C> bool one_of(C c, const C* set) { for (; *set; set++) if (*set == c) return true; return false; }
template <class C> uint64_t span(const C* s, const C* set) { uint64_t n = 0; while (s[n] && one_of(s[n], set)) n++; return n; }
template <class C> uint64_t span_not(const C* s, const C* set) { uint64_t n = 0; while (s[n] && !one_of(s[n], set)) n++; return n; }
template <class C> const C* find_any(const C* s, const C* set) { s += span_not(s, set); return *s ? s : nullptr; }
template <class C> C* piece(C* s, const C* set, C** rest) {
    if (!s) s = *rest;
    if (!s) return nullptr;
    s += span(s, set);
    if (!*s) return *rest = s, nullptr;
    C* const end = s + span_not(s, set);
    *rest = *end ? end + 1 : end;
    return *end = 0, s;
}
char* g_rest;
char* piece_plain(char* s, const char* set) { return piece(s, set, &g_rest); }
template <class C> C* twin(const C* s) {
    if (!s) return nullptr;
    void* const p = crt_malloc((length(s) + 1) * sizeof(C));
    return p ? copy(static_cast<C*>(p), s) : nullptr;
}
template <class C> C* all_lower(C* s) { for (C* p = s; *p; p++) *p = static_cast<C>(folded(*p)); return s; }
template <class C> C* all_upper(C* s) { for (C* p = s; *p; p++) *p = static_cast<C>(sizeof(C) == 1 ? static_cast<uint32_t>(to_upper(static_cast<int>(code(*p)))) : wide_upper(static_cast<uint16_t>(*p))); return s; }

constexpr uint64_t kTruncate = ~0ull;
template <class C> int copy_most_s(C* to, uint64_t cap, const C* from, uint64_t n) {
    if (!to || !cap) return fail(kInvalid);
    if (!from) return *to = 0, fail(kInvalid);
    const uint64_t have = length_most(from, n == kTruncate ? cap : n);
    if (have >= cap && n != kTruncate) return *to = 0, fail(kRange);
    const uint64_t take = have < cap ? have : cap - 1;
    memmove(to, from, take * sizeof(C)), to[take] = 0;
    return have < cap ? 0 : 80;
}
template <class C> int copy_s(C* to, uint64_t cap, const C* from) { return copy_most_s(to, cap, from, kTruncate - 1); }
template <class C> int append_most_s(C* to, uint64_t cap, const C* from, uint64_t n) {
    if (!to || !cap) return fail(kInvalid);
    const uint64_t have = length_most(to, cap);
    if (have == cap) return *to = 0, fail(kInvalid);
    const int e = copy_most_s(to + have, cap - have, from, n);
    if (e && e != 80) *to = 0;
    return e;
}
template <class C> int append_s(C* to, uint64_t cap, const C* from) { return append_most_s(to, cap, from, kTruncate - 1); }
int copy_bytes(void* to, uint64_t cap, const void* from, uint64_t n) {
    if (!n) return 0;
    if (!to) return fail(kInvalid);
    if (!from || n > cap) return memset(to, 0, cap), fail(from ? kRange : kInvalid);
    return memmove(to, from, n), 0;
}

template <class C> uint64_t integer(const C* s, const C** end, int base, uint64_t most, uint64_t least, bool sign) {
    const C* p = s;
    if (end) *end = s;
    while (sizeof(C) == 1 ? space(static_cast<int>(code(*p))) : wide_space(static_cast<uint16_t>(*p))) p++;
    const bool minus = *p == '-';
    if (*p == '-' || *p == '+') p++;
    const auto value = [](C c) { const uint32_t u = code(c); return digit(static_cast<int>(u)) ? u - '0' : in(u | 32, 'a', 'z') ? (u | 32) - 'a' + 10 : 99u; };
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] | 32) == 'x' && value(p[2]) < 16) p += 2, base = 16;
    else if (base == 0) base = *p == '0' ? 8 : 10;
    const uint64_t top = sign && minus ? least : most;
    uint64_t v = 0;
    bool any = false, over = false;
    for (; value(*p) < static_cast<uint32_t>(base); p++, any = true) {
        const uint64_t d = value(*p);
        over = over || v > (top - d) / static_cast<uint32_t>(base);
        if (!over) v = v * static_cast<uint32_t>(base) + d;
    }
    if (!any) return 0;
    if (end) *end = p;
    if (over) return fail(kRange), sign && minus ? 0 - least : most;
    return minus ? 0 - v : v;
}
constexpr uint64_t kMax32 = 0x7fffffffu, kMax64 = ~0ull >> 1;
template <class C> int to_long(const C* s, const C** end, int base) { return static_cast<int>(integer(s, end, base, kMax32, kMax32 + 1, true)); }
template <class C> uint32_t to_ulong(const C* s, const C** end, int base) { return static_cast<uint32_t>(integer(s, end, base, 0xffffffffu, 0, false)); }
template <class C> int64_t to_long64(const C* s, const C** end, int base) { return static_cast<int64_t>(integer(s, end, base, kMax64, kMax64 + 1, true)); }
template <class C> uint64_t to_ulong64(const C* s, const C** end, int base) { return integer(s, end, base, ~0ull, 0, false); }
template <class C> int as_int(const C* s) { return to_long<C>(s, nullptr, 10); }
template <class C> int64_t as_int64(const C* s) { return to_long64<C>(s, nullptr, 10); }
double real(const char* s, char** end) { return strtod(s, end); }
float real_small(const char* s, char** end) { return static_cast<float>(strtod(s, end)); }
double real_wide(const wchar_t* s, const wchar_t** end) {
    char plain[80];
    const wchar_t* p = s;
    while (wide_space(static_cast<uint16_t>(*p))) p++;
    size_t n = 0;
    for (; n + 1 < sizeof plain && p[n] && p[n] < 0x80; n++) plain[n] = static_cast<char>(p[n]);
    plain[n] = 0;
    char* stop;
    const double v = strtod(plain, &stop);
    if (end) *end = stop == plain ? s : p + (stop - plain);
    return v;
}
float real_wide_small(const wchar_t* s, const wchar_t** end) { return static_cast<float>(real_wide(s, end)); }
double as_real_wide(const wchar_t* s) { return real_wide(s, nullptr); }

template <class C> char const* message(C) { return "error"; }
int absolute(int v) { return v < 0 ? static_cast<int>(0u - static_cast<uint32_t>(v)) : v; }
int64_t absolute64(int64_t v) { return v < 0 ? static_cast<int64_t>(0ull - static_cast<uint64_t>(v)) : v; }

using Compare = MsFn<int, const void*, const void*>;
void swap(uint8_t* a, uint8_t* b, uint64_t size) {
    if (a != b) for (uint64_t i = 0; i < size; i++) { const uint8_t t = a[i]; a[i] = b[i], b[i] = t; }
}
void sink(uint8_t* all, uint64_t at, uint64_t n, uint64_t size, Compare than) {
    for (uint64_t child; (child = at * 2 + 1) < n; at = child) {
        if (child + 1 < n && than(all + child * size, all + (child + 1) * size) < 0) child++;
        if (than(all + at * size, all + child * size) >= 0) return;
        swap(all + at * size, all + child * size, size);
    }
}
void sort(void* p, uint64_t n, uint64_t size, Compare than) {
    uint8_t* const all = static_cast<uint8_t*>(p);
    if (!all || !size || !than || n < 2) return;
    for (uint64_t i = n / 2; i-- > 0;) sink(all, i, n, size, than);
    for (uint64_t last = n - 1; last > 0; last--) swap(all, all + last * size, size), sink(all, 0, last, size, than);
}
const void* search(const void* key, const void* p, uint64_t n, uint64_t size, Compare than) {
    const uint8_t* from = static_cast<const uint8_t*>(p);
    while (n) {
        const uint8_t* const mid = from + n / 2 * size;
        const int c = than(key, mid);
        if (!c) return mid;
        if (c > 0) from = mid + size, n -= n / 2 + 1;
        else n /= 2;
    }
    return nullptr;
}

const Row kRows[] = {
    VP_ROW_AS("strcpy", copy<char>), VP_ROW_AS("strncpy", copy_most<char>), VP_ROW_AS("strcat", append<char>), VP_ROW_AS("strncat", append_most<char>), VP_ROW_AS("strnlen", length_most<char>),
    VP_ROW_AS("strspn", span<char>), VP_ROW_AS("strcspn", span_not<char>), VP_ROW_AS("strpbrk", find_any<char>), VP_ROW_AS("strtok", piece_plain), VP_ROW_AS("strtok_s", piece<char>),
    VP_ROW_AS("_stricmp", alike<char>), VP_ROW_AS("_strnicmp", alike_most<char>), VP_ROW_AS("strcoll", compare<char>), VP_ROW_AS("_strdup", twin<char>), VP_ROW_AS("strdup", twin<char>),
    VP_ROW_AS("_strlwr", all_lower<char>), VP_ROW_AS("_strupr", all_upper<char>), VP_ROW_AS("strcpy_s", copy_s<char>), VP_ROW_AS("strncpy_s", copy_most_s<char>),
    VP_ROW_AS("strcat_s", append_s<char>), VP_ROW_AS("strncat_s", append_most_s<char>), VP_ROW_AS("memcpy_s", copy_bytes), VP_ROW_AS("memmove_s", copy_bytes), VP_ROW_AS("strerror", message<int>),
    VP_ROW_AS("wcscpy", copy<wchar_t>), VP_ROW_AS("wcsncpy", copy_most<wchar_t>), VP_ROW_AS("wcscat", append<wchar_t>), VP_ROW_AS("wcsncat", append_most<wchar_t>), VP_ROW_AS("wcsnlen", length_most<wchar_t>),
    VP_ROW_AS("wcscmp", compare<wchar_t>), VP_ROW_AS("wcsncmp", compare_most<wchar_t>), VP_ROW_AS("wcscoll", compare<wchar_t>), VP_ROW_AS("wcschr", (find<wchar_t, wchar_t>)), VP_ROW_AS("wcsrchr", (find_last<wchar_t, wchar_t>)),
    VP_ROW_AS("wcsstr", find_text<wchar_t>), VP_ROW_AS("wcsspn", span<wchar_t>), VP_ROW_AS("wcscspn", span_not<wchar_t>), VP_ROW_AS("wcspbrk", find_any<wchar_t>), VP_ROW_AS("wcstok", piece<wchar_t>), VP_ROW_AS("wcstok_s", piece<wchar_t>),
    VP_ROW_AS("_wcsdup", twin<wchar_t>), VP_ROW_AS("_wcslwr", all_lower<wchar_t>), VP_ROW_AS("_wcsupr", all_upper<wchar_t>), VP_ROW_AS("wcscpy_s", copy_s<wchar_t>), VP_ROW_AS("wcsncpy_s", copy_most_s<wchar_t>),
    VP_ROW_AS("wcscat_s", append_s<wchar_t>), VP_ROW_AS("wcsncat_s", append_most_s<wchar_t>),
    VP_ROW_AS("strtol", to_long<char>), VP_ROW_AS("strtoul", to_ulong<char>), VP_ROW_AS("strtoll", to_long64<char>), VP_ROW_AS("strtoull", to_ulong64<char>), VP_ROW_AS("_strtoi64", to_long64<char>), VP_ROW_AS("_strtoui64", to_ulong64<char>),
    VP_ROW_AS("wcstol", to_long<wchar_t>), VP_ROW_AS("wcstoul", to_ulong<wchar_t>), VP_ROW_AS("wcstoll", to_long64<wchar_t>), VP_ROW_AS("wcstoull", to_ulong64<wchar_t>), VP_ROW_AS("_wcstoi64", to_long64<wchar_t>), VP_ROW_AS("_wcstoui64", to_ulong64<wchar_t>),
    VP_ROW_AS("strtod", real), VP_ROW_AS("strtof", real_small), VP_ROW_AS("wcstod", real_wide), VP_ROW_AS("wcstof", real_wide_small), VP_ROW_AS("_wtof", as_real_wide),
    VP_ROW_AS("atol", as_int<char>), VP_ROW_AS("atoll", as_int64<char>), VP_ROW_AS("_atoi64", as_int64<char>), VP_ROW_AS("_wtoi", as_int<wchar_t>), VP_ROW_AS("_wtol", as_int<wchar_t>), VP_ROW_AS("_wtoi64", as_int64<wchar_t>),
    VP_ROW_AS("isupper", upper), VP_ROW_AS("islower", lower), VP_ROW_AS("isdigit", digit), VP_ROW_AS("isalpha", alpha), VP_ROW_AS("isalnum", alnum), VP_ROW_AS("isxdigit", xdigit), VP_ROW_AS("isspace", space),
    VP_ROW_AS("iscntrl", cntrl), VP_ROW_AS("isprint", print), VP_ROW_AS("isgraph", graph), VP_ROW_AS("ispunct", punct), VP_ROW_AS("tolower", to_lower), VP_ROW_AS("toupper", to_upper),
    VP_ROW_AS("towlower", wide_lower), VP_ROW_AS("towupper", wide_upper), VP_ROW_AS("iswalpha", wide_alpha), VP_ROW_AS("iswspace", wide_space), VP_ROW_AS("iswalnum", wide_alnum), VP_ROW_AS("iswprint", wide_print),
    VP_ROW_AS("iswpunct", wide_punct), VP_ROW_AS("iswdigit", wide_digit), VP_ROW_AS("iswxdigit", wide_xdigit), VP_ROW_AS("iswupper", wide_is_upper), VP_ROW_AS("iswlower", wide_is_lower),
    VP_ROW_AS("abs", absolute), VP_ROW_AS("labs", absolute), VP_ROW_AS("llabs", absolute64), VP_ROW_AS("_abs64", absolute64), VP_ROW_AS("qsort", sort), VP_ROW_AS("bsearch", search),
};
const Table kTable = table_of(kRows);
int g_errno;

}

int* crt_errno() { return &g_errno; }
const Table* crt_text_table() { return &kTable; }

}
}
