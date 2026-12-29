#include "pc_player.h"

#include <string.h>

#include "abi.h"
#include "pc_natives.h"

extern "C" {
void nativeInit(uint64_t id);
uint64_t* nativeCall();
}

namespace vp {
namespace pe {
namespace {

constexpr uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull;
constexpr uint32_t kCallSize = 5;
uint64_t g_image;

uint64_t* player(uint64_t* out) {
    nativeInit(kPlayerPedId);
    const uint64_t* const me = nativeCall();
    out[0] = me ? me[0] : 0, out[1] = me ? me[1] : 0;
    return out;
}

}

void pc_player_install(uint64_t image) { g_image = image; }
uint64_t pc_player_call(PcCall which) { return which == PcCall::PlayerRef ? reinterpret_cast<uint64_t>(&Ms<&player>::call) : 0; }

bool pc_player_changed() {
    if (!g_image) return false;
    int32_t now;
    memcpy(&now, reinterpret_cast<const void*>(g_image + kPcPlayerCall + 1), sizeof now);
    return now != static_cast<int32_t>(kPcPlayerInner - (kPcPlayerCall + kCallSize));
}
bool pc_player_opens(uint64_t at, uint64_t n) {
    const uint64_t from = g_image + kPcPlayerCall;
    return g_image && at >= from && n <= kCallSize && at + n <= from + kCallSize;
}
void pc_player_turn() {
    uint64_t who[2] = {};
    PcNativeContext c = {who, who, 0, 2};
    reinterpret_cast<MsFn<void, PcNativeContext*>>(g_image + kPcPlayerNative)(&c);
}

}
}
