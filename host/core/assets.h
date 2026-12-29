#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr uint32_t kAssetMagic = 'V' | 'P' << 8 | 'A' << 16 | 'K' << 24;
constexpr uint32_t kAssetVersion = 1;
constexpr uint32_t kAssetImage = 1;
constexpr uint32_t kAssetCutout = 2;

constexpr uint32_t kAssetSoft = 3;
struct AssetHeader {
    uint32_t magic, version, count, reserved;
};
struct AssetEntry {
    uint64_t name;
    uint32_t offset, size;
    uint16_t w, h;
    uint32_t kind;
};
struct CutoutHead {
    uint16_t x, y, w, h;
    uint8_t opacity, reserved[7];
};
static_assert(sizeof(CutoutHead) == 16, "contrato con tools/assets.py");
static_assert(sizeof(AssetHeader) == 16 && sizeof(AssetEntry) == 24, "contrato con el cargador");

enum FetchState : uint32_t { kFetchFree = 0, kFetchWanted = 1, kFetchDone = 2, kFetchFailed = 3 };
struct Fetch {
    uint32_t state, entry;
    uint64_t dst;
};
constexpr int kFetches = 8;
static_assert(sizeof(Fetch) == 16, "contrato con el cargador");

bool assets_mount(const void* index, size_t size);
int asset_find(const char* path);
const AssetEntry* asset_at(int entry);
uint64_t asset_hash(const char* path);

Fetch* fetch_table();
int fetch_begin(int entry, void* dst);
FetchState fetch_take(int slot);
void assets_reset();

}
