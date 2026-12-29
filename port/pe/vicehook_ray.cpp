#include <math.h>

#include "../../host/core/world_lists.h"
#include "vicehook.h"

extern "C" int nativeExists(uint64_t id);

namespace vp {
namespace pe {
namespace {

constexpr uint64_t kProbe = 0x5CE1AA79C886F927ull, kProbeResult = 0xAEF704E212175383ull, kOnScreen = 0x3374F13934AF2850ull, kWhere = 0x6C660BB25792A0F9ull;
constexpr int kReady = 2;

bool finite(const Vec3* v) { return v && number(v->x) && number(v->y) && number(v->z); }

struct RayHit { Vec3 at, normal; WorldRef what; };
static_assert(sizeof(RayHit) == 48, "main.h");
int refuse(const char* why) {
    static int told;
    if (told < 10) told++, logf("[pe] raycast: %s", why);
    return -1;
}
int raycast(const Vec3* from, const Vec3* to, int flags, WorldRef ignore, int options, RayHit* hit) {
    if (hit) *hit = {};
    if (!finite(from) || !finite(to)) return refuse("un punto que no lo es");
    if (!tick_thread()) return refuse("fuera de un guion");
    if (!nativeExists(kProbe) || !nativeExists(kProbeResult)) return refuse("este juego no trae lo que hace falta");
    uint64_t cells[8] = {0, 0, 0, 0, static_cast<uint32_t>(flags), ignore.a, ignore.b, static_cast<uint32_t>(options)};
    memcpy(&cells[0], from, sizeof *from), memcpy(&cells[2], to, sizeof *to);
    const int id = static_cast<int>(native_run(kProbe, cells, 8)[0]);
    if (!id) return refuse("los rayos del juego estan todos en uso");
    alignas(16) int64_t touched = 0;
    alignas(16) RayHit got = {};
    if (static_cast<int>(ask(kProbeResult, id, &touched, &got.at, &got.normal, &got.what, 0)[0]) != kReady) return refuse("el juego no da el resultado");
    if (!(touched & 0xff)) return 0;
    if (hit) *hit = got;
    return 1;
}

int world_to_screen(const Vec3* at, float* x, float* y) {
    alignas(16) float to[2] = {-1.f, -1.f};
    bool seen = finite(at) && tick_thread() && nativeExists(kOnScreen);
    if (seen) {
        uint64_t cells[4] = {0, 0, cell(&to[0]), cell(&to[1])};
        memcpy(&cells[0], at, sizeof *at);
        seen = native_run(kOnScreen, cells, 4)[0] & 0xff;
    }
    seen = seen && to[0] >= 0.f && to[0] <= 1.f && to[1] >= 0.f && to[1] <= 1.f;
    if (x) *x = seen ? to[0] : -1.f;
    if (y) *y = seen ? to[1] : -1.f;
    return seen;
}

int get_near(int kind, const Vec3* at, float radius, WorldRef* out, int cap) {
    if (kind < 0 || kind > 2 || !finite(at) || !number(radius) || radius < 0.f || cap < 0 || (cap && !out) || !tick_thread()) return -1;
    const int n = list_all(static_cast<vp::Kind>(kind), nullptr, 0);
    if (n <= 0) return n;
    WorldRef* const all = static_cast<WorldRef*>(malloc(static_cast<size_t>(n) * sizeof(WorldRef)));
    float* const far = static_cast<float*>(malloc((static_cast<size_t>(cap < n ? cap : n) + 1) * sizeof(float)));
    if (!all || !far) return free(all), free(far), -1;
    const int got = list_all(static_cast<vp::Kind>(kind), all, n);
    int inside = 0, kept = 0;
    for (int i = 0; i < got && i < n; i++) {
        Vec3 p;
        if (!entity_there(all[i])) continue;
        memcpy(&p, ask(kWhere, all[i].a, all[i].b, 0), sizeof p);
        const float dx = p.x - at->x, dy = p.y - at->y, dz = p.z - at->z, d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!(d <= radius)) continue;
        inside++;
        int to = kept < cap ? kept++ : cap;
        while (to > 0 && far[to - 1] > d) {
            if (to < cap) far[to] = far[to - 1], out[to] = out[to - 1];
            to--;
        }
        if (to < cap) far[to] = d, out[to] = all[i];
    }
    return free(all), free(far), inside;
}

bool can(const char* name) {
    if (!strcmp(name, "raycast")) return nativeExists(kProbe) && nativeExists(kProbeResult);
    return strcmp(name, "worldToScreen") || nativeExists(kOnScreen);
}
const Row kRows[] = {VP_ROW_AS("raycast", raycast), VP_ROW_AS("worldToScreen", world_to_screen), VP_ROW_AS("worldGetNear", get_near)};
}

const Family kRayFamily = {table_of(kRows), &can, nullptr};

}
}
