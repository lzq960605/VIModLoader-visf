#include "original.h"

#include <string.h>

namespace vp {
namespace {

OriginalGame g_game;

constexpr uint32_t kReader = 0x78, kSize = 0x2D8, kPages = 0x310, kOpen = 0x320, kRead = 0x68, kFind = 0x18, kHash32 = 0x2A8, kHash64 = 0x2B0;
constexpr uint32_t kFirst = 0x8, kKeyAt = 0x15;
constexpr uint32_t kLists = 0x10, kSecond = 1000;
constexpr uint32_t kKinds = 0xFF;
constexpr uint32_t kReadMost = 64u << 10;
constexpr uint32_t kNoLocal = (1u << 22) - 1, kNumber = (1u << 28) - 1, kNoEntry = 0xFFFF;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }
uint64_t held(uint64_t where) { const uint64_t p = where ? at<uint64_t>(where) : 0; return pointer(p) ? p : 0; }
template <class R, class... A> R call(uint64_t object, uint32_t slot, A... a) {
    return reinterpret_cast<R (*)(uint64_t, A...)>(at<uint64_t>(at<uint64_t>(object) + slot))(object, a...);
}
struct Key { uint32_t kind, unused; uint64_t hash; };

uint64_t reader(uint32_t pack) {
    const uint64_t registry = held(g_game.packs);
    if (!registry || pack >= at<uint16_t>(registry)) return 0;
    const bool second = pack >= kSecond;
    const uint64_t list = held(registry + kLists + (second ? 0x10u : 0u)), one = list ? held(list + uint64_t{second ? pack - kSecond : pack} * 8) : 0;
    const uint64_t found = one ? call<uint64_t>(one, kReader) : 0;
    return pointer(found) ? found : 0;
}

uint64_t module_of(uint32_t kind) { return g_game.modules && kind < kKinds ? held(g_game.modules + uint64_t{kind} * 8) : 0; }

bool open_at(uint32_t index, Original* out) {
    const uint64_t handles = held(g_game.handles);
    if (!handles) return false;
    out->handle = at<uint32_t>(handles + uint64_t{index} * 4);
    if (!(out->handle >> 16) && g_game.before) out->handle = g_game.before(index);
    const uint32_t pack = out->handle >> 16;
    if (!pack || (out->handle & kNoEntry) == kNoEntry || !(out->pack = reader(pack))) return false;
    out->table = at<uint64_t>(out->pack);
    out->stored = call<uint32_t>(out->pack, kSize, out->handle);
    out->pages = call<uint64_t>(out->pack, kPages, out->handle);
    out->file = call<uint64_t>(out->pack, kOpen, out->handle, &out->start);
    return true;
}

}

void original_install(const OriginalGame& game) { g_game = game; }

bool original_find(uint32_t kind, uint32_t hash32, uint64_t hash64, Original* out) {
    *out = {};
    const uint64_t module = module_of(kind);
    if (!module) return false;
    const uint32_t wide = at<uint8_t>(at<uint64_t>(module) - kKeyAt) & 1u;
    const Key key = {3 + wide, 0, wide ? hash64 : hash32};
    const uint32_t local = call<uint32_t>(module, kFind, &key) & kNoLocal;
    if (local == kNoLocal) return false;
    out->number = local;
    return open_at((local + at<uint32_t>(module + kFirst)) & kNumber, out);
}

uint32_t original_count(uint32_t kind) {
    const uint64_t module = module_of(kind);
    if (!module) return 0;
    const uint32_t first = at<uint32_t>(module + kFirst);
    uint32_t next = kNumber;
    for (uint32_t k = 0; k < kKinds; k++) {
        const uint64_t other = module_of(k);
        const uint32_t begins = other ? at<uint32_t>(other + kFirst) : 0;
        if (begins > first && begins < next) next = begins;
    }
    return next == kNumber ? 0 : next - first;
}

bool original_at(uint32_t kind, uint32_t n, Original* out) {
    *out = {};
    out->number = n;
    const uint64_t module = module_of(kind);
    return module && open_at(at<uint32_t>(module + kFirst) + n, out);
}

OriginalName original_name(const Original& from) {
    if (!from.pack) return {};
    return {call<uint32_t>(from.pack, kHash32, from.handle), call<uint64_t>(from.pack, kHash64, from.handle)};
}

int64_t original_read(const Original& from, uint64_t skip, void* out, uint32_t size) {
    if (!from.pack || size > kReadMost) return -1;
    if (reader(from.handle >> 16) != from.pack || at<uint64_t>(from.pack) != from.table) return -1;
    return call<int64_t>(from.pack, kRead, from.file, from.start + skip, out, size);
}

}
