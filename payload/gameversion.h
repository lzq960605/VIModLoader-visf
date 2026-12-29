#pragma once
#include <stdint.h>
#include <string.h>
#include "gamemem.h"
#include "hookcode.h"

#define GAME_MARKS 6
#define GAME_MARK_SIZE 32
#define GAME_ADD_CALLS 8
#define GAME_DATA_SLACKS 4
struct Range { uint64_t begin, end; };
struct GameVersion {
    const char* name;
    uint64_t number;
    struct { uint64_t at; uint8_t code[GAME_MARK_SIZE]; } marks[GAME_MARKS];
    uint64_t ped, draw_reset;
    uint8_t draw_prologue[PROLOGUE_LEN];
    uint64_t logo_fn, logo_add, logo_look_call, logo_add_calls[GAME_ADD_CALLS];
    uint64_t image_end;
    struct Range code_slack, data_slack[GAME_DATA_SLACKS];
    uint64_t slot_pad, slot_malloc, slot_free, slot_memset, slot_sleep;
    struct { uint64_t at; uint8_t code[GAME_MARK_SIZE]; } data_marks[GAME_MARKS];
    uint64_t door_slot, door_code;
    uint64_t turn_slot, turn_code;
    uint64_t logo_size_slot, logo_size_fn;
    uint64_t told_slot, told_fn;
};
#include "fichas.h"
#define GAMES (sizeof kGames / sizeof *kGames)

static int game_is(int pid, const struct GameVersion* g) {
    uint8_t now[GAME_MARK_SIZE];
    for (size_t i = 0; i < GAME_MARKS; i++)
        if (mem_read(pid, g->marks[i].at, now, sizeof now) || memcmp(now, g->marks[i].code, sizeof now)) return 0;
    return 1;
}
static const struct GameVersion* game_version(int pid) {
    const struct GameVersion* found = 0;
    for (size_t i = 0; i < GAMES; i++) {
        if (!game_is(pid, &kGames[i])) continue;
        if (found) return 0;
        found = &kGames[i];
    }
    return found;
}
static const struct GameVersion* g_game;

#define GAME_HOME 0x400000ull
#define GAME_LIMIT 0x80000000ull
static uint64_t g_shift;
static struct GameVersion g_moved;

static int data_marks_seen(int pid, const struct GameVersion* g, uint64_t shift) {
    uint8_t now[GAME_MARK_SIZE];
    int n = 0;
    for (size_t i = 0; i < GAME_MARKS; i++) n += !mem_read(pid, g->data_marks[i].at + shift, now, sizeof now) && !memcmp(now, g->data_marks[i].code, sizeof now);
    return n;
}
static int data_is(int pid, const struct GameVersion* g, uint64_t shift) { return data_marks_seen(pid, g, shift) == GAME_MARKS; }
static int code_locked(int pid, const struct GameVersion* g, uint64_t shift) {
    return only_runs(pid, GAME_HOME + shift) || only_runs(pid, g->ped + shift) || only_runs(pid, g->marks[0].at + shift);
}
static int code_hidden(int pid, const struct GameVersion* g, uint64_t shift) {
    uint8_t now[GAME_MARK_SIZE];
    for (size_t i = 0; i < GAME_MARKS; i++) {
        if (mem_read(pid, g->marks[i].at + shift, now, sizeof now)) return 0;
        for (size_t k = 0; k < sizeof now; k++) if (now[k]) return 0;
    }
    return 1;
}
static void move_card(struct GameVersion* g, uint64_t shift) {
    uint64_t* const all[] = {&g->ped, &g->draw_reset, &g->logo_fn, &g->logo_add, &g->logo_look_call, &g->image_end, &g->code_slack.begin, &g->code_slack.end,
                             &g->slot_pad, &g->slot_malloc, &g->slot_free, &g->slot_memset, &g->slot_sleep, &g->door_slot, &g->door_code, &g->turn_slot, &g->turn_code, &g->logo_size_slot, &g->logo_size_fn, &g->told_slot, &g->told_fn};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) *all[i] += shift;
    for (size_t i = 0; i < GAME_ADD_CALLS; i++) g->logo_add_calls[i] += g->logo_add_calls[i] ? shift : 0;
    for (size_t i = 0; i < GAME_MARKS; i++) g->marks[i].at += shift, g->data_marks[i].at += shift;
    for (size_t i = 0; i < GAME_DATA_SLACKS; i++)
        if (g->data_slack[i].end) g->data_slack[i].begin += shift, g->data_slack[i].end += shift;
}
static uint64_t loaded_end(const struct GameVersion* g) {
    uint64_t end = g->code_slack.end;
    for (size_t i = 0; i < GAME_DATA_SLACKS; i++) if (g->data_slack[i].end > end) end = g->data_slack[i].end;
    return end;
}
static const struct GameVersion* game_by_data(int pid, uint64_t base, int forced) {
    const struct GameVersion* found = 0;
    const uint64_t shift = base - GAME_HOME;
    if (base < GAME_HOME || base >= GAME_LIMIT || base % GAME_PAGE) return 0;
    for (size_t i = 0; i < GAMES; i++) {
        if (loaded_end(&kGames[i]) + shift > GAME_LIMIT || !data_is(pid, &kGames[i], shift) || (!forced && !code_locked(pid, &kGames[i], shift) && !code_hidden(pid, &kGames[i], shift))) continue;
        if (found) return 0;
        found = &kGames[i];
    }
    if (!found) return 0;
    g_moved = *found;
    move_card(&g_moved, g_shift = shift);
    return &g_moved;
}
