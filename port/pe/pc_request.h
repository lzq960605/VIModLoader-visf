#pragma once
#include <stdint.h>

#define VP_PC_MAGIC 0x31474d4943505056ull
#define VP_PC_PIECES 160
#define VP_PC_PAGE 0x4000u

struct VpPcPiece { uint32_t rva, size; };
struct VpPcRequest {
    uint64_t magic;
    uint64_t base;
    uint32_t span, count;
    struct VpPcPiece pieces[VP_PC_PIECES];
};
