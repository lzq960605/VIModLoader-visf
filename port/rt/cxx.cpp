#include <algorithm>
#include <memory>
#include <new>
#include <random>
#include <string>
#include <system_error>
#include <unordered_map>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

#include "host_api.h"

template class std::basic_string<char>;
template class std::basic_string<wchar_t>;
template std::string std::operator+ <char, std::char_traits<char>, std::allocator<char>>(const char*, const std::string&);

namespace std {
const nothrow_t nothrow{};

inline namespace __1 {
[[noreturn]] void __libcpp_verbose_abort(const char* format, ...) {
    char why[256];
    va_list args;
    va_start(args, format);
    vsnprintf(why, sizeof why, format, args);
    va_end(args);
    vp::host_log(why);
    __builtin_trap();
}

template <typename T>
static string print(const char* f, T v) {
    char b[32];
    const int n = snprintf(b, sizeof b, f, v);
    return string(b, static_cast<size_t>(n));
}
string to_string(int v) { return print("%d", v); }
string to_string(unsigned v) { return print("%u", v); }
string to_string(long v) { return print("%ld", v); }
string to_string(unsigned long v) { return print("%lu", v); }
string to_string(long long v) { return print("%lld", v); }
string to_string(unsigned long long v) { return print("%llu", v); }
wstring to_wstring(int v) {
    const string s = to_string(v);
    return wstring(s.begin(), s.end());
}
unsigned long stoul(const string& s, size_t* used, int base) {
    char* end;
    const unsigned long v = strtoull(s.c_str(), &end, base);
    if (used) *used = static_cast<size_t>(end - s.c_str());
    return v;
}

__shared_count::~__shared_count() {}
__shared_weak_count::~__shared_weak_count() {}
void __shared_weak_count::__release_weak() noexcept {
    if (__shared_weak_owners_-- == 0) __on_zero_shared_weak();
}
__shared_weak_count* __shared_weak_count::lock() noexcept {
    if (__shared_owners_ == -1) return nullptr;
    __shared_owners_++;
    return this;
}
const void* __shared_weak_count::__get_deleter(const type_info&) const noexcept { return nullptr; }

random_device::random_device(const string&) {}
random_device::~random_device() {}
unsigned random_device::operator()() {
    struct timeval now;
    gettimeofday(&now, nullptr);
    static unsigned long mix = 0x9e3779b97f4a7c15ul;
    mix = (mix ^ static_cast<unsigned long>(now.tv_sec * 1000000 + now.tv_usec)) * 0xbf58476d1ce4e5b9ul;
    return static_cast<unsigned>(mix >> 32);
}

error_category::~error_category() noexcept {}
error_condition error_category::default_error_condition(int v) const noexcept { return error_condition(v, *this); }
bool error_category::equivalent(int v, const error_condition& c) const noexcept { return default_error_condition(v) == c; }
bool error_category::equivalent(const error_code& e, int c) const noexcept { return *this == e.category() && e.value() == c; }
namespace {
struct Errors final : error_category {
    const char* name() const noexcept override { return "generic"; }
    string message(int v) const override { return "error " + to_string(v); }
};
}
const error_category& generic_category() noexcept { static Errors all; return all; }
const error_category& system_category() noexcept { return generic_category(); }
[[noreturn]] void __throw_system_error(int, const char* why) { __libcpp_verbose_abort("%s", why); }

size_t __next_prime(size_t n) {
    if (n <= 2) return n < 2 ? n : 2;
    for (n |= 1;; n += 2) {
        bool prime = true;
        for (size_t d = 3; d * d <= n && prime; d += 2) prime = n % d != 0;
        if (prime) return n;
    }
}

}
}

extern "C" void vp_sort_u32(unsigned int* first, unsigned int* last, void*) __asm__("_ZNSt3__16__sortIRNS_6__lessIjjEEPjEEvT0_S5_T_");
extern "C" void vp_sort_u32(unsigned int* first, unsigned int* last, void*) {
    std::make_heap(first, last);
    std::sort_heap(first, last);
}
extern "C" void vp_sort_u64(unsigned long* first, unsigned long* last, void*) __asm__("_ZNSt3__16__sortIRNS_6__lessImmEEPmEEvT0_S5_T_");
extern "C" void vp_sort_u64(unsigned long* first, unsigned long* last, void*) {
    std::make_heap(first, last);
    std::sort_heap(first, last);
}
