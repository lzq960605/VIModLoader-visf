#pragma once
#include <stdint.h>

namespace vp {

struct DiskGame {
    uint64_t get_device;
    uint64_t read;
    uint64_t begun, done;
};
void disk_install(const DiskGame& game);
bool disk_guard(const char* path);

struct DiskFacts {
    uint32_t reads, whole;
    uint32_t broken, mended;
    uint32_t strange, cured;
    uint32_t late;
    uint32_t code, size, done;
    uint64_t at, to;
};
DiskFacts disk_facts();

struct DiskModel { uint32_t size, result, waits; uint64_t to, head; };
bool disk_next_model(DiskModel* out);

}
