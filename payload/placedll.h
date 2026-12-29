#pragma once
#include <stdint.h>
#include <string.h>

#define PE_HEAD_MAX 0x10000u
#define PE_PARTS 97
struct PePart { uint32_t at, size, room; uint64_t from; int runs; };
struct PeLayout { uint32_t image_size; int count; struct PePart parts[PE_PARTS]; };

static inline uint32_t pe_u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline uint16_t pe_u16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }

static int pe_layout(const uint8_t* head, uint32_t len, uint64_t file_size, struct PeLayout* out) {
    const uint32_t kRuns = 0x20000000u;
    if (len < 0x40 || memcmp(head, "MZ", 2)) return -1;
    const uint32_t pe = pe_u32(head + 0x3c);
    if (pe > len || len - pe < 24 + 112 || memcmp(head + pe, "PE\0\0", 4) || pe_u16(head + pe + 4) != 0x8664 || pe_u16(head + pe + 24) != 0x20b) return -1;
    const uint32_t sections = pe_u16(head + pe + 6), table = pe + 24 + pe_u16(head + pe + 20), headers = pe_u32(head + pe + 24 + 60);
    out->image_size = pe_u32(head + pe + 24 + 56);
    if (sections >= PE_PARTS || table > len || (len - table) / 40 < sections || headers > file_size || headers > out->image_size) return -1;
    out->parts[0].at = 0, out->parts[0].size = out->parts[0].room = headers, out->parts[0].from = 0, out->parts[0].runs = 0;
    out->count = 1;
    for (uint32_t i = 0; i < sections; i++) {
        const uint8_t* const s = head + table + 40 * i;
        const uint32_t virtual_size = pe_u32(s + 8), at = pe_u32(s + 12), raw = pe_u32(s + 16), from = pe_u32(s + 20);
        const uint32_t size = virtual_size && virtual_size < raw ? virtual_size : raw, room = virtual_size > size ? virtual_size : size;
        if (!room) continue;
        if (at > out->image_size || room > out->image_size - at || (size && ((uint64_t)from + size > file_size))) return -1;
        struct PePart* const p = &out->parts[out->count++];
        p->at = at, p->size = size, p->room = room, p->from = from, p->runs = (pe_u32(s + 36) & kRuns) != 0;
    }
    return 0;
}
