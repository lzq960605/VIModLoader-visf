#include "assets.h"

namespace vp {
namespace {

const AssetEntry* g_entries;
int g_count;
Fetch g_fetch[kFetches];

constexpr uint64_t kFnvBasis = 14695981039346656037ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

}

uint64_t asset_hash(const char* path) {
    uint64_t h = kFnvBasis;
    char before = '/';
    for (; *path; path++) {
        char c = *path == '\\' ? '/' : *path;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c == '/' && before == '/') continue;
        before = c;
        h = (h ^ static_cast<uint8_t>(c)) * kFnvPrime;
    }
    return h;
}

bool assets_mount(const void* index, size_t size) {
    g_entries = nullptr;
    g_count = 0;
    const AssetHeader* head = static_cast<const AssetHeader*>(index);
    if (!index || size < sizeof *head || head->magic != kAssetMagic || head->version != kAssetVersion ||
        head->count > (size - sizeof *head) / sizeof(AssetEntry))
        return false;
    g_entries = reinterpret_cast<const AssetEntry*>(head + 1);
    g_count = static_cast<int>(head->count);
    return true;
}

int asset_find(const char* path) {
    const uint64_t want = path ? asset_hash(path) : 0;
    int lo = 0, hi = g_count;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (g_entries[mid].name < want) lo = mid + 1;
        else hi = mid;
    }
    return lo < g_count && g_entries[lo].name == want ? lo : -1;
}

const AssetEntry* asset_at(int entry) { return entry >= 0 && entry < g_count ? &g_entries[entry] : nullptr; }

Fetch* fetch_table() { return g_fetch; }

int fetch_begin(int entry, void* dst) {
    if (!asset_at(entry)) return -1;
    for (int i = 0; i < kFetches; i++) {
        Fetch& f = g_fetch[i];
        if (__atomic_load_n(&f.state, __ATOMIC_ACQUIRE) != kFetchFree) continue;
        volatile uint8_t* const to = static_cast<volatile uint8_t*>(dst);
        const uint32_t size = dst ? g_entries[entry].size : 0;
        for (uint32_t at = 0; at < size; at += 4096) to[at] = to[size - 1] = 0;
        f.entry = static_cast<uint32_t>(entry);
        f.dst = reinterpret_cast<uint64_t>(dst);
        __atomic_store_n(&f.state, static_cast<uint32_t>(kFetchWanted), __ATOMIC_RELEASE);
        return i;
    }
    return -1;
}

FetchState fetch_take(int slot) {
    const FetchState s = static_cast<FetchState>(__atomic_load_n(&g_fetch[slot].state, __ATOMIC_ACQUIRE));
    if (s == kFetchDone || s == kFetchFailed) __atomic_store_n(&g_fetch[slot].state, static_cast<uint32_t>(kFetchFree), __ATOMIC_RELEASE);
    return s;
}

void assets_reset() {
    g_entries = nullptr;
    g_count = 0;
    for (Fetch& f : g_fetch) f = Fetch{};
}

}
