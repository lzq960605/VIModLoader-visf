#pragma once
#include <stddef.h>
#include <stdint.h>

#define VP_MS __attribute__((ms_abi))

namespace vp {
namespace pe {

template <auto F> struct Ms;
template <class R, class... A, R (*F)(A...)> struct Ms<F> {
    static VP_MS R call(A... a) { return F(a...); }
};

template <class R, class... A> using MsFn = R(VP_MS*)(A...);

struct Row {
    const char* name;
    void* fn;
};
#define VP_ROW(f) {#f, reinterpret_cast<void*>(&::vp::pe::Ms<&f>::call)}
#define VP_ROW_AS(name, f) {name, reinterpret_cast<void*>(&::vp::pe::Ms<&f>::call)}

struct Table {
    const Row* rows;
    size_t count;
};
template <size_t N> constexpr Table table_of(const Row (&rows)[N]) { return {rows, N}; }

}
}
