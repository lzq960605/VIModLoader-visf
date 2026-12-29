#pragma once
#include <stdint.h>
#include <string.h>

#define PROLOGUE_LEN 6
#define JMP_LEN 5
#define TRAMP_LEN (PROLOGUE_LEN + JMP_LEN)
#define PAGE 0x1000ull

static const uint8_t kPrologue[PROLOGUE_LEN] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57};
static const uint8_t kEntries[3][PROLOGUE_LEN] = {{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57},
                                                  {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56},
                                                  {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50}};
static inline int known_entry(const uint8_t* code) {
    for (int i = 0; i < 3; i++)
        if (memcmp(code, kEntries[i], PROLOGUE_LEN) == 0) return 1;
    return 0;
}

#define HOOK_PED 0
#define HOOK_DRAW 1
#define HOOK_WATCH 2
#define HOOK_LOGO (HOOK_WATCH + 16)
#define HOOKS (HOOK_LOGO + 2)
#define HOOK_STEP 32
#define HOOK_JUMP 16
#define NEAR_SIZE 0x4000u
static inline uint64_t tramp_va(uint64_t near_page, int n) { return near_page + (uint64_t)n * HOOK_STEP; }
static inline uint64_t jump_va(uint64_t near_page, int n) { return tramp_va(near_page, n) + HOOK_JUMP; }

static inline uint64_t alloc_size(uint64_t mem_size) { return (mem_size + PAGE - 1) & ~(PAGE - 1); }

static inline int make_jmp(uint8_t out[JMP_LEN], uint64_t at, uint64_t to) {
    const int64_t d = (int64_t)(to - (at + JMP_LEN));
    if (d != (int32_t)d) return -1;
    const int32_t rel = (int32_t)d;
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
    return 0;
}

static inline void make_jump_slot(uint8_t out[HOOK_STEP], uint64_t dest) {
    static const uint8_t jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    memset(out, 0xcc, HOOK_STEP);
    memcpy(out + HOOK_JUMP, jump, sizeof jump);
    memcpy(out + HOOK_JUMP + sizeof jump, &dest, 8);
}

static inline int make_tramp(uint8_t out[TRAMP_LEN], uint64_t tramp, uint64_t fn, const uint8_t prologue[PROLOGUE_LEN]) {
    memcpy(out, prologue, PROLOGUE_LEN);
    return make_jmp(out + PROLOGUE_LEN, tramp + PROLOGUE_LEN, fn + PROLOGUE_LEN);
}

static inline int make_hook(uint8_t out[HOOK_STEP], uint64_t near_page, int n, uint64_t fn, const uint8_t prologue[PROLOGUE_LEN], uint64_t dest) {
    const uint8_t jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    uint8_t probe[JMP_LEN];
    memset(out, 0xcc, HOOK_STEP);
    memcpy(out + HOOK_JUMP, jump, sizeof jump);
    memcpy(out + HOOK_JUMP + sizeof jump, &dest, 8);
    return make_tramp(out, tramp_va(near_page, n), fn, prologue) || make_jmp(probe, fn, jump_va(near_page, n)) ? -1 : 0;
}

static inline int make_long_jump(uint8_t out[HOOK_STEP], uint64_t near_page, int n, uint64_t from, uint64_t dest) {
    static const uint8_t none[PROLOGUE_LEN] = {0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc};
    const int far = make_hook(out, near_page, n, from, none, dest);
    memset(out, 0xcc, HOOK_JUMP);
    return far;
}

#define GATE_CODE 0x400u
#define GATE_INDEX 0x800u
#define GATE_PAIRS 0x900u
#define GATE_LEN 64
#define GATE_MAX 32
struct GatePair { uint32_t from, to; };
static inline void make_gate(uint8_t out[GATE_LEN], uint64_t original) {
    static const uint8_t code[] = {0x89, 0xd0,
                                   0xc1, 0xe8, 4,
                                   0x0f, 0xb6, 0xc0,
                                   0x48, 0x8d, 0x0d, 0, 0, 0, 0,
                                   0x0f, 0xb6, 0x34, 0x01,
                                   0x85, 0xf6,
                                   0x74, 20,
                                   0x48, 0x8d, 0x0d, 0, 0, 0, 0,
                                   0x39, 0x14, 0xf1,
                                   0x74, 4,
                                   0xff, 0xc0,
                                   0xeb, 0xde,
                                   0x8b, 0x54, 0xf1, 4,
                                   0xff, 0x25, 0, 0, 0, 0};
    const int32_t index = (int32_t)GATE_INDEX - (int32_t)(GATE_CODE + 15), pairs = (int32_t)GATE_PAIRS - 8 - (int32_t)(GATE_CODE + 30);
    memset(out, 0xcc, GATE_LEN);
    memcpy(out, code, sizeof code);
    memcpy(out + 11, &index, 4), memcpy(out + 26, &pairs, 4), memcpy(out + sizeof code, &original, 8);
}
static inline int gate_place(const uint8_t index[256], uint32_t from) {
    int at = from >> 4 & 255;
    while (index[at]) at = (at + 1) & 255;
    return at;
}

static inline int pad_next_ok(uint64_t v, uint64_t near_limit, uint64_t code, uint64_t slot) {
    if (v >> 47) return 0;
    return v >= near_limit || (v > code && v < slot);
}
