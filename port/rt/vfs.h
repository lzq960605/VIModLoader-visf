#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr int kVfsFiles = 256;
constexpr size_t kVfsName = 96;

struct VfsFile {
    char name[kVfsName];
    char* data;
    uint32_t size;
    uint32_t capacity;
    uint32_t version;
    uint32_t removed;
    uint32_t held;
    uint32_t changing;
    uint64_t time;
};
static_assert(sizeof(VfsFile) == 136, "forma que lee el cargador");
enum VfsHold : uint32_t { kHoldNone, kHoldNew, kHoldOver };

constexpr uint32_t kPackTimed = 0x80000000u;
void vfs_mount(const void* bundle, size_t size);
VfsFile* vfs_table();

void vfs_forget(const char* folder);

const VfsFile* vfs_find(const char* path);
struct VfsStat { uint64_t size, time; int disk; };
bool vfs_stat(const char* path, VfsStat* out);
const VfsFile* vfs_bring(const char* path);
char* vfs_load(const char* path, size_t* size);

bool vfs_write(const char* path, const void* data, size_t size);
bool vfs_write_at(const char* path, size_t at, const void* data, size_t size);
bool vfs_resize(const char* path, size_t size);
bool vfs_remove(const char* path);
bool vfs_rename(const char* from, const char* to);
void vfs_hold(const char* path, VfsHold how);
uint64_t vfs_now();

}
