#pragma once
#include <stddef.h>
#include <stdint.h>

#define VP_HEAD_MAGIC 0x54534856u
#define VP_HEAD_ABI 23u
#define VP_LOG_SIZE 32768u
#define VP_INIT_DONE 5u
#define VP_INIT_DATA 3u
#define VP_INIT_WAIT 6u
#define VP_BLOCK_MAX (32u << 20)
#define VP_DLLS_MAX (64u << 20)

struct VpHead {
    uint32_t magic;
    uint32_t abi;
    uint64_t hook_stub;
    uint64_t tramp_slot;
    uint64_t mode;
    uint64_t mem_size;
    uint64_t asm_stub;
    uint64_t init_state;
    uint64_t dbg[4];
    uint64_t frame_stub;
    uint64_t frame_tramp_slot;
    uint64_t frame_hook;
    uint64_t frame_dbg[3];
    uint64_t thread_base;
    uint64_t log_text;
    uint64_t log_total;
    uint64_t files;
    uint64_t saves;
    uint64_t saves_size;
    uint64_t pad_read;
    uint64_t pad_real;
    uint64_t assets;
    uint64_t assets_size;
    uint64_t fetches;
    uint64_t sysarch;
    uint64_t sigaction;
    uint64_t probe;
    uint64_t watches;
    uint64_t data;
    uint64_t data_state;
    uint64_t near_file;
    uint64_t far_file;
    uint64_t far_size;
    uint64_t far_sites, far_site_count;
    uint64_t dll_room, dll_room_size;
    uint64_t disk;
    uint64_t disk_size;
    uint64_t reads;
    uint64_t disk_stamp;
    uint64_t disk_must;
    uint64_t logo_lookup, logo_add;
    uint64_t game;
    uint64_t go;
    uint64_t move_sites;
    uint64_t by_data;
    uint64_t pad_entry;
    uint64_t turn_stub, turn_real;
    uint64_t map;
    uint64_t menu_told;
};

enum { VP_DATA_NONE, VP_DATA_READY, VP_DATA_TAKEN };
static inline uint64_t vp_index_at(uint64_t saves_size) { return (saves_size + 15) & ~(uint64_t)15; }
static inline uint64_t vp_room_at(uint64_t mem_size) { return (mem_size + 0x3fffu) & ~(uint64_t)0x3fffu; }
#define VP_FAR 0x100000000ull
#define VP_DATA_ALIGN 64u
static inline uint64_t vp_far_at(uint64_t saves_size, uint64_t assets_size) {
    return (vp_index_at(saves_size) + assets_size + VP_DATA_ALIGN - 1) & ~(uint64_t)(VP_DATA_ALIGN - 1);
}
static inline uint64_t vp_disk_at(uint64_t saves_size, uint64_t assets_size, uint64_t far_size) {
    return (vp_far_at(saves_size, assets_size) + far_size + VP_DATA_ALIGN - 1) & ~(uint64_t)(VP_DATA_ALIGN - 1);
}

enum { VP_THING_NONE, VP_THING_CAR, VP_THING_OBJECT, VP_THING_PED };
#define VP_PROBE_THINGS 256
#define VP_PROBE_ARGS 12
struct VpProbeThing {
    uint64_t model, ref[2];
    uint64_t kind;
};
struct VpProbe {
    uint32_t asked, done;
    uint32_t each, argc;
    uint64_t native, model;
    uint64_t args[VP_PROBE_ARGS];
    uint64_t ret[2];
    uint64_t calls;
    uint64_t made;
    struct VpProbeThing things[VP_PROBE_THINGS];
};

#define VP_WATCHES 16
#define VP_WATCH_WANTED 1u
#define VP_WATCH_ON 2u
#define VP_WATCH_FAILED 3u
struct VpWatch {
    uint32_t state;
    uint32_t native;
    uint64_t fn;
    uint64_t stub;
    uint64_t original;
};
