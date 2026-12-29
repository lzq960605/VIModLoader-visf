#include "soundout.h"

#include <stdint.h>
#include <stdio.h>

#include "host_slots.h"
#include "sound.h"

extern "C" void logLine(const char* text);

namespace vp {
namespace {

template <class F> F* at(uint64_t slot) { return *reinterpret_cast<F* const*>(slot); }
#define GAME(type, name) at<type>(VP_SLOT_##name)

constexpr int kSystem = 0xFF, kMain = 0, kStereo16 = 1, kBlock = 256;
constexpr int kMostErrors = 50, kThreadPriority = 500;
constexpr uint32_t kBlockUs = 1000000u * kBlock / kSoundRate;

enum class State { Closed, Open, Failed };
State g_state;
SoundWay g_way;
int g_port;
uint32_t g_blocks, g_loud, g_errors, g_last_error, g_told;
alignas(64) int16_t g_out[2][kBlock * 2];

void* run(void*) {
    int errors = 0;
    for (int turn = 0;; turn ^= 1) {
        if (sound_mix(g_out[turn], kBlock)) __atomic_add_fetch(&g_loud, 1, __ATOMIC_RELAXED);
        const int result = g_way == SoundWay::Play ? GAME(int(int, const void*), sceAudioOutOutput)(g_port, g_out[turn]) : 0;
        if (g_way != SoundWay::Play) GAME(int(uint32_t), sceKernelUsleep)(kBlockUs);
        __atomic_add_fetch(&g_blocks, 1, __ATOMIC_RELAXED);
        if (result >= 0) { errors = 0; continue; }
        __atomic_store_n(&g_last_error, static_cast<uint32_t>(result), __ATOMIC_RELAXED);
        __atomic_add_fetch(&g_errors, 1, __ATOMIC_RELEASE);
        if (++errors == kMostErrors) g_way = SoundWay::Note;
        GAME(int(uint32_t), sceKernelUsleep)(kBlockUs);
    }
}

bool fail(const char* what, int code) {
    char line[120];
    snprintf(line, sizeof line, "[sonido] %s: %08x. Los mods no sonaran", what, static_cast<unsigned>(code));
    return logLine(line), g_state = State::Failed, false;
}

}

bool soundout_start(SoundWay way) {
    if (g_state != State::Closed) return g_state == State::Open;
    if (way == SoundWay::Off) return logLine("[sonido] apagado en mods/viceport.ini"), g_state = State::Failed, false;
    const uint64_t slots[] = {VP_SLOT_sceAudioOutOpen, VP_SLOT_sceAudioOutOutput, VP_SLOT_scePthreadCreate, VP_SLOT_scePthreadSetprio, VP_SLOT_sceKernelUsleep};
    for (const uint64_t slot : slots)
        if (const uint64_t fn = *reinterpret_cast<const uint64_t*>(slot); fn <= 0xffff || fn >> 47) return fail("falta una funcion de la consola", 0);
    g_way = way;
    if (way == SoundWay::Play) {
        g_port = GAME(int(int, int, int, uint32_t, uint32_t, uint32_t), sceAudioOutOpen)(kSystem, kMain, 0, kBlock, kSoundRate, kStereo16);
        if (g_port < 0) return fail("la consola no da una salida", g_port);
    }
    void* thread = nullptr;
    const int made = GAME(int(void**, const void*, void* (*)(void*), void*, const char*), scePthreadCreate)(&thread, nullptr, &run, nullptr, "viceport sonido");
    if (made) return fail("no hay hilo", made);
    GAME(int(void*, int), scePthreadSetprio)(thread, kThreadPriority);
    g_state = State::Open;
    char line[120];
    snprintf(line, sizeof line, "[sonido] %s: salida %#x, %d Hz, trozos de %d", way == SoundWay::Play ? "abierto" : "solo se apunta, no suena", static_cast<unsigned>(g_port), kSoundRate, kBlock);
    return logLine(line), true;
}

void soundout_frame() {
    if (g_state != State::Open) return;
    const uint32_t errors = __atomic_load_n(&g_errors, __ATOMIC_ACQUIRE);
    char line[120];
    if (errors && !(g_told & 1)) {
        g_told |= 1;
        snprintf(line, sizeof line, "[sonido] la consola rechaza un trozo: %08x", static_cast<unsigned>(__atomic_load_n(&g_last_error, __ATOMIC_RELAXED)));
        logLine(line);
    }
    if (!(g_told & 2) && __atomic_load_n(&g_loud, __ATOMIC_RELAXED) >= 100) {
        g_told |= 2;
        snprintf(line, sizeof line, "[sonido] %u trozos, %u con sonido, %u rechazados", g_blocks, g_loud, errors);
        logLine(line);
    }
}

}
