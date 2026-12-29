#include "host_api.h"
#include "win.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kKeyNotFound = 2, kKeyDenied = 5;
uint32_t RegOpenKeyExA(void*, const char*, uint32_t, uint32_t, void** out) { return *out = nullptr, kKeyNotFound; }
uint32_t RegCreateKeyExA(void*, const char*, uint32_t, char*, uint32_t, uint32_t, void*, void** out, uint32_t*) { return *out = nullptr, kKeyDenied; }
uint32_t RegQueryValueExA(void*, const char*, uint32_t*, uint32_t*, uint8_t*, uint32_t*) { return kKeyNotFound; }
uint32_t RegSetValueExA(void*, const char*, uint32_t, uint32_t, const uint8_t*, uint32_t) { return kKeyDenied; }

int ProcessPrng(uint8_t* out, uint64_t n) {
    static uint64_t s;
    if (!s) s = reinterpret_cast<uint64_t>(out) ^ uint64_t{host_ms()} << 32 ^ __builtin_ia32_rdtsc();
    for (uint64_t i = 0; i < n; i++) {
        s += 0x9e3779b97f4a7c15ull;
        uint64_t z = s;
        z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ z >> 27) * 0x94d049bb133111ebull;
        out[i] = static_cast<uint8_t>(z >> 56);
    }
    return 1;
}

const Row kRows[] = {
    VP_ROW(ProcessPrng), VP_ROW(RegOpenKeyExA), VP_ROW(RegCreateKeyExA),
    VP_ROW(RegQueryValueExA), VP_ROW(RegSetValueExA),
};
const Table kTable = table_of(kRows);

}

const Table* misc_table() { return &kTable; }

}
}
