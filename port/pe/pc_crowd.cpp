#include "pc_crowd.h"

#include <string.h>

#include "abi.h"
#include "pc_world.h"

namespace vp {
namespace pe {
void* vicehook_row(const char* name);
uint64_t* native_run(uint64_t id, const uint64_t* cells, int n);
namespace {

constexpr uint64_t kWhere = 0x6C660BB25792A0F9ull;
constexpr int kMost = 500;
struct Near { uint64_t node; float far, none; };
static_assert(sizeof(Near) == 16, "como en PC");
const uint8_t g_table[0x100] = {1};

int peds_near(const void* table, const float* centre, float radius, Near* out, int room, uint8_t) {
    static const auto search = reinterpret_cast<MsFn<int, int, const float*, float, WorldRef*, int>>(vicehook_row("worldGetNear"));
    static WorldRef who[kMost];
    if (table != g_table || !search || !centre || !out || room <= 0) return 0;
    const int most = room < kMost ? room : kMost, n = search(0, centre, radius, who, most);
    int kept = 0;
    for (int i = 0; i < n && i < most; i++) {
        const uint64_t person = pc_world_ped(&who[i].a);
        if (!person) continue;
        float at[3], far = 0;
        const uint64_t cells[3] = {who[i].a, who[i].b, 0};
        memcpy(at, native_run(kWhere, cells, 3), sizeof at);
        for (int k = 0; k < 3; k++) far += (at[k] - centre[k]) * (at[k] - centre[k]);
        out[kept++] = {person + kPcPersonNode, far, 0};
    }
    return kept;
}

}

uint64_t pc_crowd_table() { return reinterpret_cast<uint64_t>(g_table); }
uint64_t pc_crowd_call() { return reinterpret_cast<uint64_t>(&Ms<&peds_near>::call); }

}
}
