#pragma once
#include <stdint.h>

#define VP_DISK_MAGIC 0x4b534456u
#define VP_DISK_VERSION 1u
#define VP_KEEP_FILE 0x100000u
#define VP_KEEP_ALL 0x1000000u
#define VP_KEEP_COUNT 192
#define VP_DLL_APART 0xc00000u
#define VP_DISK_NAME 96

struct VpDiskHead { uint32_t magic, version, count, names; };
enum { VP_DISK_DLL = 1, VP_DISK_HIDDEN = 2, VP_DISK_GAME = 4 };
struct VpDiskFile {
    uint64_t size, time;
    uint64_t placed;
    uint32_t placed_size, name;
    uint32_t flags, reserved;
};

enum { VP_READ_FREE, VP_READ_WANTED, VP_READ_DONE, VP_READ_FAILED };
#define VP_READS 4
#define VP_READ_MAX 0x20000u
struct VpRead {
    uint32_t state, file;
    uint64_t at, dst;
    uint32_t size, got;
};

#define VP_PAK_MAGIC 0x4c494656u
struct VpPakHead {
    uint32_t magic, version, count, names;
    uint64_t stamp;
    uint64_t total;
    uint64_t must;
};

#ifdef __cplusplus
static_assert(sizeof(VpDiskHead) == 16 && sizeof(VpDiskFile) == 40 && sizeof(VpRead) == 32 && sizeof(VpPakHead) == 40, "contrato con el cargador");
#else
_Static_assert(sizeof(struct VpDiskHead) == 16 && sizeof(struct VpDiskFile) == 40 && sizeof(struct VpRead) == 32 && sizeof(struct VpPakHead) == 40, "contrato con la capa");
#endif

static inline unsigned char vp_disk_letter(char c) {
    return (unsigned char)(c >= 'A' && c <= 'Z' ? c + 32 : c == '\\' ? '/' : c);
}
static inline int vp_disk_compare(const char* a, const char* b) {
    while (*a && vp_disk_letter(*a) == vp_disk_letter(*b)) a++, b++;
    return (int)vp_disk_letter(*a) - (int)vp_disk_letter(*b);
}
