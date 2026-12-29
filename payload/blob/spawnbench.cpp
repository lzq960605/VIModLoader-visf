#include "spawnbench.h"

#include <stdio.h>
#include <string.h>

#include "script_types.h"
#include "spawn.h"
#include "tick.h"

extern "C" {
void logLine(const char* s);
void vp_impl_nativeInit(uint64_t id);
void vp_impl_nativePush64(uint64_t v);
uint64_t* vp_impl_nativeCall(void);
}

namespace vp {
namespace {

constexpr uint64_t kPlayerPed = 0x6471F11FF69D8A77;

constexpr int kMost = 8;
constexpr int kRounds = 4;
constexpr int kRestFrames = 20;
constexpr int kGiveUpFrames = 300;
constexpr float kUnder = 30.f;

uint64_t g_models[kMost];
int g_count;
bool g_busy;

struct Job {
    ScriptHold hold;
    EntityRef made;
    int seen, done;
    bool open;
};

template <class... T> const uint64_t* call(uint64_t id, T... cells) {
    vp_impl_nativeInit(id);
    (vp_impl_nativePush64(static_cast<uint64_t>(cells)), ...);
    return vp_impl_nativeCall();
}

bool place(float* pos) {
    const uint64_t* r = call(kPlayerPed);
    if (!r) return false;
    const uint64_t me[2] = {r[0], r[1]};
    r = call(kGetEntityCoords, me[0], me[1], 1);
    if (!r) return false;
    memcpy(pos, r, 12);
    pos[2] -= kUnder;
    return true;
}

void open(Job* j, uint64_t model, const float* at, int i) {
    const float pos[3] = {at[0] + static_cast<float>(i), at[1], at[2]};
    *j = Job{};
    j->seen = j->done = -1;
    j->open = spawn_ped_begin(model, pos, 0.f, &j->hold);
}

void look(Job* j, int frame) {
    if (!j->open) return;
    const SpawnState now = spawn_poll(&j->hold, &j->made);
    if (j->seen < 0 && spawn_debug().object[5] != 0) j->seen = frame;
    if (now == SpawnState::Busy) return;
    j->open = false;
    if (now == SpawnState::Done) j->done = frame;
}

bool any_open(const Job* jobs) {
    for (int i = 0; i < g_count; i++)
        if (jobs[i].open) return true;
    return false;
}

void clear(Job* jobs) {
    for (int i = 0; i < g_count; i++) {
        if (jobs[i].done < 0) continue;
        EntityRef e = jobs[i].made;
        call(kMissionEntity, e.a, e.b, 1, 1);
        call(kDeleteEntity, reinterpret_cast<uint64_t>(&e));
    }
}

void round(Job* jobs, const float* pos, bool together) {
    const uint32_t started = tick_ms();
    int frames = 0;
    for (int first = 0; first < g_count; first += together ? g_count : 1) {
        const int end = together ? g_count : first + 1;
        for (int i = first; i < end; i++) open(&jobs[i], g_models[i], pos, i);
        for (int n = 0; n < kGiveUpFrames; n++, frames++) {
            for (int i = first; i < end; i++) look(&jobs[i], n);
            bool open_yet = false;
            for (int i = first; i < end; i++) open_yet |= jobs[i].open;
            if (!open_yet) break;
            vpWait(0);
        }
    }
    char line[200];
    int at = snprintf(line, sizeof line, "[medir] %d personas %s: %d frames, %u ms; nombrada/hecha", g_count,
                      together ? "a la vez" : "de una en una", frames, static_cast<unsigned>(tick_ms() - started));
    for (int i = 0; i < g_count && at < static_cast<int>(sizeof line) - 12; i++)
        at += snprintf(line + at, sizeof line - static_cast<size_t>(at), " %d/%d", jobs[i].seen, jobs[i].done);
    logLine(line);
}

void rest() {
    for (int i = 0; i < kRestFrames; i++) vpWait(0);
}

void bench() {
    static Job jobs[kMost];
    float pos[3];
    if (!place(pos)) logLine("[medir] no encuentro al jugador");
    else
        for (int r = 0; r < kRounds; r++) {
            round(jobs, pos, r % 2 == 0);
            clear(jobs);
            if (any_open(jobs)) { logLine("[medir] alguna no acaba: lo dejo"); break; }
            rest();
        }
    g_busy = false;
}

}

bool spawnbench_start(const uint64_t* models, int count) {
    if (g_busy || count <= 0) return false;
    g_count = count < kMost ? count : kMost;
    memcpy(g_models, models, sizeof(uint64_t) * static_cast<size_t>(g_count));
    g_busy = script_start(&bench);
    return g_busy;
}

}
