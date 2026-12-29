#pragma once
#include <stddef.h>
extern "C" void* malloc(unsigned long);
extern "C" void free(void*);

#include "host_api.h"
#include "outside.h"
#include "vfs.h"
#include "vfs_disk.h"

extern "C" {
__attribute__((visibility("hidden"))) extern const unsigned char* const vp_bundle_at[2];
}

#define VP_HAS_PORT 1
static constexpr unsigned long kHeapNeeded = 10ul << 20;
static bool vp_port_mount(const void* saves, unsigned long saves_size) {
    void* probe = malloc(kHeapNeeded);
    if (!probe || vp::g_outside_failed) return false;
    free(probe);
    vp::vfs_mount(vp_bundle_at[0], static_cast<size_t>(vp_bundle_at[1] - vp_bundle_at[0]));
    if (saves) vp::vfs_mount(saves, saves_size);
    vp::tick_set_stack_source([](size_t n) { return malloc(n); });
    return true;
}
