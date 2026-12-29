#pragma once
#include <stddef.h>
#include "borrow.h"
#include "gamemem.h"
#include "gameversion.h"
#include "head.h"
#include "hookcode.h"

_Static_assert(HOOKS * HOOK_STEP <= GATE_CODE && GATE_CODE + GATE_LEN <= GATE_INDEX && GATE_INDEX + 256 <= GATE_PAIRS &&
               GATE_PAIRS + GATE_MAX * sizeof(struct GatePair) <= NEAR_SIZE, "la pagina de cerca");
#define GATE_REACH (1ull << 32)

static uint8_t g_gate_index[256];
static int g_gate_count;
static int g_slots_taken;

static int slot_holds(int pid, uint64_t slot, uint64_t want) {
    uint64_t now = 0;
    return !mem_read(pid, slot, &now, sizeof now) && now == want;
}
static int slot_put(int pid, uint64_t slot, uint64_t to) { return mem_write(pid, slot, &to, sizeof to) || !slot_holds(pid, slot, to) ? -1 : 0; }

#define LAYER_CODE_MAX (4ull << 20)
static int layer_behind(int pid, uint64_t at, uint64_t begin) {
    const uint64_t from = at - begin > LAYER_CODE_MAX ? at - LAYER_CODE_MAX : begin;
    uint32_t mark = 0;
    for (uint64_t page = at & ~(GAME_PAGE - 1);; page -= GAME_PAGE) {
        if (mem_read(pid, page, &mark, sizeof mark) || mark == VP_HEAD_MAGIC) return 1;
        if (page < from + GAME_PAGE) return 0;
    }
}
static int other_tool(int pid, uint64_t at) {
    if (!at || at >> 47 || (at >= GAME_HOME + g_shift && at < loaded_end(g_game))) return 0;
    size_t n = 0;
    struct Region* const m = mem_map(pid, &n);
    uint64_t begin = 0;
    for (size_t i = 0; m && i < n && !begin; i++)
        if (at >= m[i].begin && at < m[i].end && m[i].protection & PROT_X) begin = m[i].begin;
    free(m);
    return begin && !layer_behind(pid, at, begin);
}
static uint64_t turn_next(int pid) {
    uint64_t now = 0;
    if (mem_read(pid, g_game->turn_slot, &now, sizeof now)) return 0;
    return now == g_game->turn_code || other_tool(pid, now) ? now : 0;
}

static int data_ready(int pid) { return slot_holds(pid, g_game->door_slot, g_game->door_code) && turn_next(pid); }

static int put(int pid, uint64_t at, const void* from, size_t n) {
    uint8_t back[256];
    return n > sizeof back || mem_write(pid, at, from, n) || mem_read(pid, at, back, n) || memcmp(back, from, n) ? -1 : 0;
}

static int gate_build(int pid, uint64_t near_page) {
    uint8_t code[GATE_LEN];
    memset(g_gate_index, 0, sizeof g_gate_index);
    g_gate_count = 0;
    if (near_page <= g_game->ped || near_page + NEAR_SIZE - (GAME_HOME + g_shift) > GATE_REACH) { printf("puerta: la pagina de cerca no esta a tiro\n"); return -1; }
    make_gate(code, g_game->door_code);
    return put(pid, near_page + GATE_CODE, code, sizeof code) || put(pid, near_page + GATE_INDEX, g_gate_index, sizeof g_gate_index);
}
static int gate_add(int pid, uint64_t near_page, int n, uint64_t fn, uint64_t dest) {
    const uint64_t home = GAME_HOME + g_shift;
    uint8_t jump[HOOK_STEP];
    if (g_gate_count >= GATE_MAX || fn <= home || fn >= g_game->code_slack.begin) return -1;
    const struct GatePair pair = {(uint32_t)(fn - home), (uint32_t)(jump_va(near_page, n) - home)};
    const int place = gate_place(g_gate_index, pair.from);
    const uint8_t number = (uint8_t)(g_gate_count + 1);
    make_jump_slot(jump, dest);
    if (put(pid, tramp_va(near_page, n), jump, sizeof jump) || put(pid, near_page + GATE_PAIRS + (uint64_t)g_gate_count * sizeof pair, &pair, sizeof pair) ||
        put(pid, near_page + GATE_INDEX + (uint64_t)place, &number, 1)) return -1;
    g_gate_index[place] = number, g_gate_count++;
    return 0;
}
static int gate_open(int pid, uint64_t near_page) { return slot_put(pid, g_game->door_slot, near_page + GATE_CODE); }
static int gate_there(int pid) {
    uint64_t now = 0;
    return mem_read(pid, g_game->door_slot, &now, sizeof now) || now != g_game->door_code;
}

static int beat_on(int pid, uint64_t base, const struct VpHead* h, uint64_t real) {
    return !real || !h->pad_entry || mem_write(pid, base + offsetof(struct VpHead, pad_real), &real, sizeof real) || slot_put(pid, g_game->slot_pad, base + h->pad_entry) ? -1 : 0;
}
static void beat_off(int pid, uint64_t base, const struct VpHead* h, uint64_t real) {
    if (real && slot_holds(pid, g_game->slot_pad, base + h->pad_entry) && slot_put(pid, g_game->slot_pad, real)) printf("no pude devolver la casilla del mando\n");
}
static int turn_on(int pid, uint64_t base, const struct VpHead* h) {
    enum { TRIES = 5 };
    for (int i = 0; h->turn_stub && i < TRIES; i++) {
        const uint64_t real = turn_next(pid);
        if (!real || mem_write(pid, base + offsetof(struct VpHead, turn_real), &real, sizeof real)) return -1;
        if (!slot_holds(pid, g_game->turn_slot, real)) continue;
        if (real != g_game->turn_code) printf("los guiones ya pasan por otro programa (0x%llx): voy delante y le paso la llamada\n", (unsigned long long)real);
        return slot_put(pid, g_game->turn_slot, base + h->turn_stub);
    }
    return -1;
}

static int logo_on(int pid, uint64_t base) {
    uint64_t to = 0;
    return !slot_holds(pid, g_game->logo_size_slot, g_game->logo_size_fn) || mem_read(pid, base + offsetof(struct VpHead, logo_add), &to, sizeof to) || !to ||
           slot_put(pid, g_game->logo_size_slot, to) ? -1 : 0;
}

static int menu_on(int pid, uint64_t base) {
    uint64_t to = 0;
    return !slot_holds(pid, g_game->told_slot, g_game->told_fn) || mem_read(pid, base + offsetof(struct VpHead, menu_told), &to, sizeof to) || !to ||
           slot_put(pid, g_game->told_slot, to) ? -1 : 0;
}

static int move_layer(uint8_t* layer, size_t len, const uint8_t* sites, uint64_t count) {
    if (!g_shift) return 0;
    if (!count) { printf("fallo: esta capa no se puede mover de sitio\n"); return -1; }
    for (uint64_t i = 0; i < count; i++) {
        uint32_t at, value;
        memcpy(&at, sites + i * 4, 4);
        if (at > len || len - at < 4) { printf("fallo: la lista de direcciones de la capa esta mal\n"); return -1; }
        memcpy(&value, layer + at, 4);
        if (value < GAME_HOME || value + g_shift >= GAME_LIMIT) { printf("fallo: en 0x%x de la capa no hay una direccion del juego\n", at); return -1; }
        value += (uint32_t)g_shift;
        memcpy(layer + at, &value, 4);
    }
    printf("capa movida 0x%llx: %llu direcciones\n", (unsigned long long)g_shift, (unsigned long long)count);
    return 0;
}
