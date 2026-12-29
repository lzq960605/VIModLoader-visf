#include <math.h>
#include <stdlib.h>

#include "vfs.h"
#include "win_crt.h"

namespace vp {
namespace pe {
namespace {

constexpr int kInvalid = 22;

struct Date { int second, minute, hour, day, month, year, week_day, year_day, summer; };
constexpr int64_t kDay = 86400;
constexpr uint64_t kTo1970 = 116444736000000000ull;
int64_t now64(int64_t* out) {
    const int64_t t = static_cast<int64_t>((vfs_now() - kTo1970) / 10000000);
    if (out) *out = t;
    return t;
}
int now32(int* out) { const int t = static_cast<int>(now64(nullptr)); if (out) *out = t; return t; }
int64_t days_to(int64_t year, int month) {
    const int64_t y = year - (month < 2), era = (y >= 0 ? y : y - 399) / 400, of_era = y - era * 400;
    const int m = month < 2 ? month + 10 : month - 2;
    return era * 146097 + of_era * 365 + of_era / 4 - of_era / 100 + (153 * m + 2) / 5 - 719468;
}
bool leap(int64_t y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
void split(int64_t t, Date* out) {
    const int64_t days = t >= 0 ? t / kDay : -((-t + kDay - 1) / kDay);
    const int left = static_cast<int>(t - days * kDay);
    int64_t year = 1970 + days * 400 / 146097;
    while (days_to(year + 1, 0) <= days) year++;
    while (days_to(year, 0) > days) year--;
    int month = 11;
    while (days_to(year, month) > days) month--;
    *out = {left % 60, left / 60 % 60, left / 3600, static_cast<int>(days - days_to(year, month)) + 1, month, static_cast<int>(year - 1900),
            static_cast<int>(((days + 4) % 7 + 7) % 7), static_cast<int>(days - days_to(year, 0)), 0};
}
int split_s(Date* out, const int64_t* t) { return out && t && *t >= 0 ? split(*t, out), 0 : kInvalid; }
Date g_date;
Date* split_plain(const int64_t* t) { return split_s(&g_date, t) ? nullptr : &g_date; }
int64_t join(Date* d) {
    if (!d) return -1;
    const int64_t months = static_cast<int64_t>(d->year) * 12 + d->month, year = months >= 0 ? months / 12 : -((11 - months) / 12);
    const int64_t t = (days_to(year + 1900, static_cast<int>(months - year * 12)) + d->day - 1) * kDay + static_cast<int64_t>(d->hour) * 3600 + static_cast<int64_t>(d->minute) * 60 + d->second;
    return split(t, d), t;
}
int clock_ms() {
    static const uint64_t first = vfs_now();
    return static_cast<int>((vfs_now() - first) / 10000);
}
double apart(int64_t a, int64_t b) { return static_cast<double>(a - b); }

template <class C> uint64_t date_text(C* out, uint64_t cap, const C* f, const Date* d) {
    static const char* const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char* const kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    if (!out || !cap || !f || !d) return *crt_errno() = kInvalid, 0;
    uint64_t n = 0;
    const auto put = [&](const char* s, size_t most = 99) { for (; *s && most; s++, most--) { if (n < cap) out[n] = static_cast<C>(*s); n++; } };
    const auto number = [&](const char* how, int v) { char t[16]; snprintf(t, sizeof t, how, v); put(t); };
    const auto clock = [&](int h, int m, int s) { char t[40]; snprintf(t, sizeof t, "%02d:%02d:%02d", h, m, s); put(t); };
    const int week = d->week_day % 7, month = d->month % 12, year = d->year + 1900, twelve = d->hour % 12 ? d->hour % 12 : 12;
    if (week < 0 || month < 0) return *crt_errno() = kInvalid, 0;
    for (; *f; f++) {
        if (*f != '%') { if (n < cap) out[n] = *f; n++; continue; }
        if (*++f == '#') f++;
        if (!*f) break;
        switch (static_cast<char>(*f)) {
        case 'a': put(kDays[week], 3); break;
        case 'A': put(kDays[week]); break;
        case 'b': case 'h': put(kMonths[month], 3); break;
        case 'B': put(kMonths[month]); break;
        case 'c': put(kDays[week], 3), put(" "), put(kMonths[month], 3), number(" %2d ", d->day), clock(d->hour, d->minute, d->second), number(" %d", year); break;
        case 'd': number("%02d", d->day); break;
        case 'e': number("%2d", d->day); break;
        case 'D': case 'x': number("%02d/", month + 1), number("%02d/", d->day), number("%02d", year % 100); break;
        case 'F': number("%d-", year), number("%02d-", month + 1), number("%02d", d->day); break;
        case 'H': number("%02d", d->hour); break;
        case 'I': number("%02d", twelve); break;
        case 'j': number("%03d", d->year_day + 1); break;
        case 'm': number("%02d", month + 1); break;
        case 'M': number("%02d", d->minute); break;
        case 'n': put("\n"); break;
        case 'p': put(d->hour < 12 ? "AM" : "PM"); break;
        case 'r': clock(twelve, d->minute, d->second), put(d->hour < 12 ? " AM" : " PM"); break;
        case 'R': number("%02d:", d->hour), number("%02d", d->minute); break;
        case 'S': number("%02d", d->second); break;
        case 't': put("\t"); break;
        case 'T': case 'X': clock(d->hour, d->minute, d->second); break;
        case 'u': number("%d", week ? week : 7); break;
        case 'w': number("%d", week); break;
        case 'U': number("%02d", (d->year_day + 7 - week) / 7); break;
        case 'W': number("%02d", (d->year_day + 7 - (week + 6) % 7) / 7); break;
        case 'y': number("%02d", year % 100); break;
        case 'Y': number("%d", year); break;
        case 'z': put("+0000"); break;
        case 'Z': put("UTC"); break;
        case '%': put("%"); break;
        default: return *crt_errno() = kInvalid, out[0] = 0, uint64_t{0};
        }
    }
    if (n >= cap) return *crt_errno() = 34, out[0] = 0, 0;
    return out[n] = 0, n;
}

[[noreturn]] void stops() {
    logf("[pe] el mod se para el solo (terminate)");
    __builtin_trap();
}
void bad_argument() { *crt_errno() = kInvalid; }
int set_errno(int e) { return *crt_errno() = e, 0; }
int get_errno(int* out) { return out ? *out = *crt_errno(), 0 : kInvalid; }
void* no_handler(void*) { return nullptr; }
int no_memory_handler(uint64_t) { return 0; }
void* thread(void* security, uint32_t stack, MsFn<uint32_t, void*> start, void* arg, uint32_t flags, uint32_t* id) {
    static const auto fn = reinterpret_cast<MsFn<void*, void*, uint64_t, MsFn<uint32_t, void*>, void*, uint32_t, uint32_t*>>(find_windows("CreateThread"));
    uint32_t mine;
    return fn(security, stack, start, arg, flags, id ? id : &mine);
}
void thread_end(uint32_t code) { reinterpret_cast<MsFn<void, uint32_t>>(find_windows("ExitThread"))(code); }

struct What { const char* text; bool owns; };
void what_copy(const What* from, What* to) {
    if (!from->owns || !from->text) { *to = {from->text, false}; return; }
    const size_t n = strlen(from->text) + 1;
    char* const p = static_cast<char*>(crt_malloc(n));
    if (p) memcpy(p, from->text, n);
    *to = {p, p != nullptr};
}
void what_drop(What* w) {
    if (w->owns) reinterpret_cast<MsFn<void, void*>>(find_windows("free"))(const_cast<char*>(w->text));
    *w = {nullptr, false};
}
struct TypeName { void* cache; char name[1]; };
int type_compare(const TypeName* a, const TypeName* b) { return a == b ? 0 : strcmp(a->name + 1, b->name + 1); }

double sqrt_d(double v) { __asm__("sqrtsd %0, %0" : "+x"(v)); return v; }
float sqrt_f(float v) { __asm__("sqrtss %0, %0" : "+x"(v)); return v; }
double near_d(double v) { __asm__("roundsd $4, %0, %0" : "+x"(v)); return v; }
float near_f(float v) { __asm__("roundss $4, %0, %0" : "+x"(v)); return v; }
double cut_d(double v) { __asm__("roundsd $3, %0, %0" : "+x"(v)); return v; }
double abs_d(double v) { return __builtin_fabs(v); }
float abs_f(float v) { return __builtin_fabsf(v); }
double asin_d(double v) { return ::asin(v); }
double acos_d(double v) { return ::acos(v); }
double atan_d(double v) { return ::atan(v); }
double log2_d(double v) { return ::log2(v); }
double log10_d(double v) { return ::log(v) / 2.302585092994045684; }
float log10_f(float v) { return static_cast<float>(log10_d(static_cast<double>(v))); }
double exp2_d(double v) { return ::exp(v * 0.693147180559945309); }
double sinh_d(double v) { const double e = ::exp(v); return abs_d(v) < 1e-5 ? v : (e - 1 / e) / 2; }
double cosh_d(double v) { const double e = ::exp(v); return (e + 1 / e) / 2; }
double tanh_d(double v) { return v > 20 ? 1 : v < -20 ? -1 : sinh_d(v) / cosh_d(v); }
float sinh_f(float v) { return static_cast<float>(sinh_d(static_cast<double>(v))); }
float cosh_f(float v) { return static_cast<float>(cosh_d(static_cast<double>(v))); }
float tanh_f(float v) { return static_cast<float>(tanh_d(static_cast<double>(v))); }
double cbrt_d(double v) {
    if (v == 0 || v != v || abs_d(v) > 1e300) return v;
    double r = ::exp(::log(abs_d(v)) / 3);
    r -= (r * r * r - abs_d(v)) / (3 * r * r);
    return v < 0 ? -r : r;
}
float cbrt_f(float v) { return static_cast<float>(cbrt_d(static_cast<double>(v))); }
double modf_d(double v, double* whole) { *whole = cut_d(v); return __builtin_copysign(abs_d(v) == __builtin_inf() ? 0 : v - *whole, v); }
float modf_f(float v, float* whole) { double w; const double part = modf_d(static_cast<double>(v), &w); return *whole = static_cast<float>(w), static_cast<float>(part); }
int64_t round_away(double v) { return static_cast<int64_t>(cut_d(v + __builtin_copysign(0.49999999999999994, v))); }
int lround_d(double v) { return static_cast<int>(round_away(v)); }
int lround_f(float v) { return static_cast<int>(round_away(static_cast<double>(v))); }
int64_t llround_f(float v) { return round_away(static_cast<double>(v)); }
int lrint_d(double v) { return static_cast<int>(near_d(v)); }
int lrint_f(float v) { return static_cast<int>(near_f(v)); }
double sign_d(double a, double b) { return __builtin_copysign(a, b); }
float sign_f(float a, float b) { return __builtin_copysignf(a, b); }
double most_d(double a, double b) { return a != a || b > a ? b : a; }
float most_f(float a, float b) { return a != a || b > a ? b : a; }
double least_d(double a, double b) { return a != a || b < a ? b : a; }
float least_f(float a, float b) { return a != a || b < a ? b : a; }
double scale_d(double v, int by) {
    const auto two = [](int e) { const uint64_t bits = static_cast<uint64_t>(e + 1023) << 52; double d; return memcpy(&d, &bits, sizeof d), d; };
    if (by > 3000) by = 3000;
    if (by < -3000) by = -3000;
    for (; by > 1000; by -= 1000) v *= two(1000);
    for (; by < -1000; by += 1000) v *= two(-1000);
    return v * two(by);
}
float scale_f(float v, int by) { return static_cast<float>(scale_d(static_cast<double>(v), by)); }
double frexp_d(double v, int* by) {
    *by = 0;
    if (v == 0 || v != v || abs_d(v) == __builtin_inf()) return v;
    if (abs_d(v) < 1e-300) v = scale_d(v, 100), *by = -100;
    uint64_t bits;
    memcpy(&bits, &v, sizeof bits);
    *by += static_cast<int>(bits >> 52 & 0x7ff) - 1022;
    bits = (bits & ~(0x7ffull << 52)) | 1022ull << 52;
    return memcpy(&v, &bits, sizeof v), v;
}
float frexp_f(float v, int* by) { return static_cast<float>(frexp_d(static_cast<double>(v), by)); }
int16_t class_d(double v) { return v != v ? 2 : abs_d(v) == __builtin_inf() ? 1 : v == 0 ? 0 : abs_d(v) < 2.2250738585072014e-308 ? -2 : -1; }
int16_t class_f(float v) { return v != v ? 2 : abs_f(v) == __builtin_inff() ? 1 : v == 0 ? 0 : abs_f(v) < 1.17549435e-38f ? -2 : -1; }
int sign_bit_d(double v) { return __builtin_signbit(v) != 0; }
int sign_bit_f(float v) { return __builtin_signbit(v) != 0; }
int nan_d(double v) { return v != v; }
int finite_d(double v) { return abs_d(v) < __builtin_inf(); }

const Row kRows[] = {
    VP_ROW_AS("_time64", now64), VP_ROW_AS("_time32", now32), VP_ROW_AS("_localtime64_s", split_s), VP_ROW_AS("_gmtime64_s", split_s), VP_ROW_AS("_localtime64", split_plain), VP_ROW_AS("_gmtime64", split_plain),
    VP_ROW_AS("_mktime64", join), VP_ROW_AS("_mkgmtime64", join), VP_ROW_AS("clock", clock_ms), VP_ROW_AS("_difftime64", apart), VP_ROW_AS("strftime", date_text<char>), VP_ROW_AS("wcsftime", date_text<wchar_t>),
    VP_ROW_AS("_errno", crt_errno), VP_ROW_AS("_set_errno", set_errno), VP_ROW_AS("_get_errno", get_errno),
    VP_ROW_AS("_invalid_parameter_noinfo", bad_argument), VP_ROW_AS("_invalid_parameter_noinfo_noreturn", stops), VP_ROW_AS("terminate", stops), VP_ROW_AS("__std_terminate", stops), VP_ROW_AS("_purecall", stops),
    VP_ROW_AS("_set_invalid_parameter_handler", no_handler), VP_ROW_AS("_set_purecall_handler", no_handler), VP_ROW_AS("_set_new_handler", no_handler), VP_ROW_AS("_callnewh", no_memory_handler),
    VP_ROW_AS("_beginthreadex", thread), VP_ROW_AS("_endthreadex", thread_end),
    VP_ROW_AS("__std_exception_copy", what_copy), VP_ROW_AS("__std_exception_destroy", what_drop), VP_ROW_AS("__std_type_info_compare", type_compare),
    VP_ROW_AS("sqrt", sqrt_d), VP_ROW_AS("sqrtf", sqrt_f), VP_ROW_AS("rint", near_d), VP_ROW_AS("rintf", near_f), VP_ROW_AS("nearbyint", near_d), VP_ROW_AS("nearbyintf", near_f), VP_ROW_AS("fabs", abs_d), VP_ROW_AS("fabsf", abs_f),
    VP_ROW_AS("asin", asin_d), VP_ROW_AS("acos", acos_d), VP_ROW_AS("atan", atan_d), VP_ROW_AS("log2", log2_d), VP_ROW_AS("log10", log10_d), VP_ROW_AS("log10f", log10_f), VP_ROW_AS("exp2", exp2_d),
    VP_ROW_AS("sinh", sinh_d), VP_ROW_AS("cosh", cosh_d), VP_ROW_AS("tanh", tanh_d), VP_ROW_AS("sinhf", sinh_f), VP_ROW_AS("coshf", cosh_f), VP_ROW_AS("tanhf", tanh_f), VP_ROW_AS("cbrt", cbrt_d), VP_ROW_AS("cbrtf", cbrt_f),
    VP_ROW_AS("modf", modf_d), VP_ROW_AS("modff", modf_f), VP_ROW_AS("lround", lround_d), VP_ROW_AS("lroundf", lround_f), VP_ROW_AS("llround", round_away), VP_ROW_AS("llroundf", llround_f), VP_ROW_AS("lrint", lrint_d), VP_ROW_AS("lrintf", lrint_f),
    VP_ROW_AS("copysign", sign_d), VP_ROW_AS("copysignf", sign_f), VP_ROW_AS("_copysign", sign_d), VP_ROW_AS("_copysignf", sign_f), VP_ROW_AS("fmax", most_d), VP_ROW_AS("fmaxf", most_f), VP_ROW_AS("fmin", least_d), VP_ROW_AS("fminf", least_f),
    VP_ROW_AS("ldexp", scale_d), VP_ROW_AS("ldexpf", scale_f), VP_ROW_AS("scalbn", scale_d), VP_ROW_AS("scalbnf", scale_f), VP_ROW_AS("frexp", frexp_d), VP_ROW_AS("frexpf", frexp_f),
    VP_ROW_AS("_dclass", class_d), VP_ROW_AS("_fdclass", class_f), VP_ROW_AS("_dsign", sign_bit_d), VP_ROW_AS("_fdsign", sign_bit_f), VP_ROW_AS("_isnan", nan_d), VP_ROW_AS("_finite", finite_d),
};
const Table kTable = table_of(kRows);

}

const Table* crt_time_table() { return &kTable; }

}
}
