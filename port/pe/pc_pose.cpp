#include "pc_pose.h"

#include <stdio.h>
#include <string.h>

#include "../../host/core/pose.h"
#include "../win32/pcimage.h"
#include "abi.h"
#include "host_api.h"
#include "pc_code.h"
#include "pc_world.h"
#include "thread.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {

constexpr uint32_t kLookedMs = 5000;
constexpr uint32_t kBudgetUs = 3000;
constexpr uint8_t kJump = 0xE9;
uint64_t g_image;
bool g_running;

bool changed() { return g_image && (pc_hooked(kPcEvalPose) || *reinterpret_cast<const uint8_t*>(g_image + kPcEvalPose) == kJump); }

uint64_t skeleton_of(uint64_t person) {
    WorldRef who;
    if (!pc_world_who(person, &who)) return 0;
    if (g_running) pose_sit(who, kLookedMs);
    return pose_skeleton(who);
}
void handle_of_object(uint64_t object, WorldRef* out, int) {
    if (out && !pc_world_who(object, out)) *out = {};
}
int bone_index(uint64_t person, uint32_t name) {
    WorldRef who;
    const uint32_t bone = pc_world_who(person, &who) ? pose_bone_of(who, static_cast<int32_t>(name)) : kNoBone;
    return bone == kNoBone ? -1 : static_cast<int>(bone);
}
template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
int parent_of(uint64_t skeleton, int bone) {
    constexpr uint64_t kFirstPart = 0x18, kPartParents = 0x40, kOwn = 0x1D0, kMoreParents = 0x198;
    if (!skeleton || bone < 0 || static_cast<uint32_t>(bone) >= skeleton_bones(skeleton)) return -1;
    const int own = at<int>(skeleton + kOwn);
    const uint64_t list = bone < own ? at<uint64_t>(at<uint64_t>(skeleton + kFirstPart) + kPartParents) : at<uint64_t>(skeleton + kMoreParents);
    return list ? at<int16_t>(list + static_cast<uint64_t>(bone < own ? bone : bone - own) * 2) : -1;
}
uint64_t nothing(uint64_t, float*, const void*, uint64_t) { return 0; }

struct PcPlace { uint16_t move, turn, size, link[3]; };
static_assert(sizeof(PcPlace) == 12, "como los lee el juego de PC");
using EvalPose = MsFn<uint64_t, uint64_t, float*, const PcPlace*, const float*>;
uint64_t g_until;
bool brush(const PoseSheet& s) {
    static PcPlace places[kMostPlaces];
    alignas(16) static const float kRest[12] = {0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0};
    for (uint32_t i = 0; i < s.bones; i++) places[i] = {s.places[i].move, s.places[i].turn, s.places[i].size, {0, 0, 0}};
    reinterpret_cast<EvalPose>(g_image + kPcEvalPose)(s.skeleton, s.values, places, kRest);
    return __builtin_ia32_rdtsc() < g_until;
}
double g_per_us = 1000;
struct Cost { uint64_t ticks, since; uint32_t from, turns, most; };
void measure(Cost* c, uint64_t ticks, uint32_t people) {
    constexpr uint32_t kTurns = 300;
    if (!c->turns++) c->ticks = 0, c->since = __builtin_ia32_rdtsc(), c->from = clock_ms();
    c->ticks += ticks;
    if (c->turns < kTurns) return;
    c->turns = 0;
    const double per_us = static_cast<double>(__builtin_ia32_rdtsc() - c->since) / (1000.0 * (clock_ms() - c->from + 1));
    if (per_us > 500 && per_us < 6000) g_per_us = per_us;
    const double part = static_cast<double>(c->ticks) / static_cast<double>(__builtin_ia32_rdtsc() - c->since), frame = static_cast<double>(clock_ms() - c->from) / kTurns;
    if (people > c->most) c->most = people, logf("[pe] retocar a %u personas: %d us de cada fotograma, que dura %d", people, static_cast<int>(part * frame * 1000), static_cast<int>(frame * 1000));
}
void tell_kept() {
    const PoseKept k = pose_kept();
    char trees[320] = "";
    int n = 0;
    for (uint32_t i = 0; i < k.trees && n >= 0 && n < static_cast<int>(sizeof trees); i++)
        n += snprintf(trees + n, sizeof trees - static_cast<size_t>(n), "%s fase %u: %u valores, %u avisos, tela %u/%u", i ? ";" : "", k.tree[i].phase, k.tree[i].values, k.tree[i].seen, k.tree[i].above, k.tree[i].cloths);
    logf("[pe] el cuerpo del primero lleva %u de los %u giros que le ha puesto el mod. Arboles: %u.%s", k.kept, k.given, k.trees, trees);
}
void run() {
    if (!thread_enter(thread_game())) return;
    logf("[pe] un mod retoca la postura de los personajes%s", pose_possible() ? "" : ", pero aqui no se puede");
    uint32_t told = 0, tells = 0, painted = 0, before = 0;
    constexpr uint32_t kTell[] = {60, 600, 6000};
    Cost cost = {};
    do {
        const uint64_t from = __builtin_ia32_rdtsc();
        g_until = from + static_cast<uint64_t>(kBudgetUs * g_per_us);
        const uint32_t now = pose_stats().painted;
        if (now != before && tells < sizeof kTell / sizeof *kTell && ++painted == kTell[tells]) tells++, tell_kept();
        before = now;
        if (changed()) pose_retouch(&brush);
        const PoseStats s = pose_stats();
        if (s.sat) measure(&cost, __builtin_ia32_rdtsc() - from, s.sat);
        if (s.painted && !told++) logf("[pe] primera postura de un mod puesta: %u seguidos, %u vistas", s.sat, s.shot);
    } while (thread_yield(0));
}

}

void pc_pose_install(uint64_t image) { g_image = image, g_running = false; }
uint64_t pc_pose_call(PcCall which) {
    switch (which) {
    case PcCall::BoneIndex: return reinterpret_cast<uint64_t>(&Ms<&bone_index>::call);
    case PcCall::EvalPose: return reinterpret_cast<uint64_t>(&Ms<&nothing>::call);
    case PcCall::ParentOf: return reinterpret_cast<uint64_t>(&Ms<&parent_of>::call);
    case PcCall::SkeletonOf: return reinterpret_cast<uint64_t>(&Ms<&skeleton_of>::call);
    case PcCall::HandleOf: return reinterpret_cast<uint64_t>(&Ms<&handle_of_object>::call);
    default: return 0;
    }
}
bool pc_pose_opens(uint64_t at, uint64_t size) {
    const uint64_t from = g_image + kPcEvalPose;
    return g_image && at >= from && size <= kPcEvalEntry && at + size <= from + kPcEvalEntry;
}
void pc_pose_frame() {
    static bool told;
    if (g_running || !changed() || (g_running = host_start_script(&run)) || told) return;
    told = true;
    logf("[pe] no cabe el turno del mod que retoca la postura");
}

}
}
