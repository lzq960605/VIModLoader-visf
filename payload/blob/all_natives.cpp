#include "all_natives.h"

#include "host_all_natives.h"
#include "paint.h"

namespace vp {

int any_native_row(uint64_t id) {
    int lo = 0, hi = vp_all_native_count;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (vp_all_natives[mid].id < id) lo = mid + 1;
        else hi = mid;
    }
    return lo < vp_all_native_count && vp_all_natives[lo].id == id ? lo : -1;
}

int any_native_count() { return vp_all_native_count; }
uint64_t any_native_va(uint64_t id) {
    const int row = any_native_row(id);
    return row < 0 ? 0 : vp_all_natives[row].va;
}

bool resolve_any_native(uint64_t id, NativeTarget* out) {
    const uint64_t ours = paint_native(id), va = ours ? ours : any_native_va(id);
    if (va == 0) return false;
    *out = {va, 0, ""};
    return true;
}

}
