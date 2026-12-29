#pragma once
#include <stdint.h>
#include <string.h>

#define BLOCK_GROUP 256u
enum { BLOCKS_SAME, BLOCKS_OF_16, BLOCKS_OF_8 };

static uint32_t block_from(uint32_t pc, int kind) {
    const uint32_t b0 = pc & 1, b1 = pc >> 1 & 1, b2 = pc >> 2 & 1, b3 = pc >> 3 & 1, b4 = pc >> 4 & 1;
    if (kind == BLOCKS_OF_16) return b1 | b3 << 1 | b0 << 2 | b2 << 3;
    return b0 | b1 << 1 | b4 << 2 | b2 << 3 | b3 << 4;
}
static void blocks_to_pc(uint8_t group[BLOCK_GROUP], int kind) {
    uint8_t was[BLOCK_GROUP];
    const uint32_t size = kind == BLOCKS_OF_16 ? 16 : 8;
    if (kind == BLOCKS_SAME) return;
    memcpy(was, group, sizeof was);
    for (uint32_t i = 0; i < BLOCK_GROUP / size; i++) memcpy(group + i * size, was + block_from(i, kind) * size, size);
}
