#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <pthread.h>
#include <sys/time.h>

#include "host_api.h"

namespace {

struct Start {
    void* (*main)(void*);
    void* arg;
};
constexpr int kStarts = 12;
Start g_starts[kStarts];
int g_first, g_count;

void run_thread() {
    if (g_count == 0) return;
    const Start s = g_starts[g_first];
    g_first = (g_first + 1) % kStarts, g_count--;
    s.main(s.arg);
}

template <class T> uintptr_t& word(T& t) { return reinterpret_cast<uintptr_t&>(t); }

long long now_us() {
    struct timeval t;
    gettimeofday(&t, nullptr);
    return t.tv_sec * 1000000ll + t.tv_usec;
}

[[noreturn]] void stuck() {
    vp::host_log("[host] el mod espera a otro hilo donde no se puede esperar");
    __builtin_trap();
}

}

extern "C" {
int pthread_create(pthread_t* out, const pthread_attr_t*, void* (*main)(void*), void* arg) {
    static uintptr_t id;
    if (g_count == kStarts) return EAGAIN;
    g_starts[(g_first + g_count++) % kStarts] = Start{main, arg};
    if (!vp::host_start_script(&run_thread)) return g_count--, EAGAIN;
    *out = reinterpret_cast<pthread_t>(++id);
    return 0;
}
int pthread_setspecific(pthread_key_t, const void*) { return 0; }
void* pthread_getspecific(pthread_key_t) { return nullptr; }
int pthread_key_create(pthread_key_t*, void (*)(void*)) { return 0; }
}

namespace std {
inline namespace __1 {

void mutex::lock() {
    while (word(__m_))
        if (!vp::host_wait(0)) break;
    word(__m_) = 1;
}
bool mutex::try_lock() noexcept { return word(__m_) ? false : (word(__m_) = 1, true); }
void mutex::unlock() noexcept { word(__m_) = 0; }
mutex::~mutex() noexcept {}

condition_variable::~condition_variable() {}
void condition_variable::notify_one() noexcept { word(__cv_)++; }
void condition_variable::notify_all() noexcept { word(__cv_)++; }
void condition_variable::wait(unique_lock<mutex>& lock) noexcept {
    const uintptr_t seen = word(__cv_);
    lock.unlock();
    while (word(__cv_) == seen)
        if (!vp::host_wait(0)) stuck();
    lock.lock();
}
void condition_variable::__do_timed_wait(unique_lock<mutex>& lock, chrono::time_point<chrono::system_clock, chrono::nanoseconds> until) noexcept {
    const uintptr_t seen = word(__cv_);
    lock.unlock();
    while (word(__cv_) == seen && chrono::system_clock::now() < until)
        if (!vp::host_wait(0)) stuck();
    lock.lock();
}

thread::~thread() { if (joinable()) __libcpp_verbose_abort("std::thread destruido sin join ni detach"); }
void thread::detach() { __t_ = __libcpp_thread_t(); }
unsigned thread::hardware_concurrency() noexcept { return 1; }
namespace this_thread {
void sleep_for(const chrono::nanoseconds& ns) {
    if (ns > chrono::nanoseconds::zero()) vp::host_wait(static_cast<uint32_t>((ns.count() + 999999) / 1000000));
}
}

__thread_struct::__thread_struct() : __p_(nullptr) {}
__thread_struct::~__thread_struct() {}
__thread_specific_ptr<__thread_struct>& __thread_local_data() {
    static __thread_specific_ptr<__thread_struct> data;
    return data;
}

namespace chrono {
system_clock::time_point system_clock::now() noexcept { return time_point(duration(now_us())); }
steady_clock::time_point steady_clock::now() noexcept { return time_point(microseconds(now_us())); }
}

}
}
