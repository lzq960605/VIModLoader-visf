#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr int kPoolOwners = 8;

struct PoolStats {
    size_t limit, used, peak;
    uint32_t pieces, refused;
};

bool pool_install(void* memory, size_t size);
int pool_owner(const char* name, size_t limit);
void* pool_alloc(int owner, size_t n);
void* pool_realloc(int owner, void* p, size_t n);
bool pool_free(void* p);
void pool_release(int owner);
bool pool_stats(int owner, PoolStats* out);
size_t pool_largest_free();
uint32_t pool_bad_frees();
bool pool_check();

}
