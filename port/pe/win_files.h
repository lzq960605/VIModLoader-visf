#pragma once
#include "vfs.h"
#include "vfs_disk.h"
#include "win.h"

namespace vp {
namespace pe {

constexpr uint32_t kAttrDir = 0x10, kAttrFile = 0x80, kNoAttributes = ~0u;
constexpr uint64_t kSomeTime = 134100000000000000ull;
inline uint64_t shown_time(uint64_t t) { return t ? t : kSomeTime; }

bool to_local(const wchar_t* w, char out[kVfsName]);
bool file_path(void* h, char out[kVfsName]);
uint32_t attributes_of(const char* path);

}
}
