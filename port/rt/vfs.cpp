#include "vfs.h"

#include <stdlib.h>
#include <string.h>

#include "vfs_disk.h"

extern "C" int gettimeofday(void* tv, void* zone);

namespace vp {
namespace {

VfsFile g_files[kVfsFiles];
char g_forget[kVfsName];
uint32_t g_writes;

bool normalize(const char* path, char out[kVfsName]) {
    size_t n = 0;
    for (; *path; path++) {
        if (n + 1 >= kVfsName) return false;
        char c = *path == '\\' ? '/' : *path;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        if (c == '/' && (n == 0 || out[n - 1] == '/')) continue;
        out[n++] = c;
    }
    out[n] = '\0';
    return n > 0;
}

void begin(VfsFile* f) { __atomic_store_n(&f->changing, 1u, __ATOMIC_SEQ_CST); }
void ready(VfsFile* f) { __atomic_store_n(&f->changing, 0u, __ATOMIC_SEQ_CST); }
void count_change(VfsFile* f) {
    if (g_forget[0] && !strncmp(f->name, g_forget, strlen(g_forget))) return;
    __atomic_store_n(&f->version, ++g_writes, __ATOMIC_RELEASE);
}
void touched(VfsFile* f) {
    f->time = vfs_now();
    count_change(f);
    ready(f);
}

void cover_disk(const char* name, bool cover) {
    VpDiskFile* const d = disk_at(disk_find(name));
    if (d) d->flags = cover ? d->flags | VP_DISK_HIDDEN : d->flags & ~uint32_t{VP_DISK_HIDDEN};
}

VfsFile* find(const char* name) {
    for (VfsFile& f : g_files)
        if (!strcmp(f.name, name)) return &f;
    return nullptr;
}

VfsFile* find_or_add(const char* name) {
    if (VfsFile* f = find(name)) return f;
    for (VfsFile& f : g_files) {
        if (f.name[0]) continue;
        strncpy(f.name, name, kVfsName - 1);
        cover_disk(name, true);
        return &f;
    }
    return nullptr;
}

void drop(VfsFile* f) {
    cover_disk(f->name, false);
    if (f->capacity) free(f->data);
    memset(f, 0, sizeof *f);
}
bool never_written(const VfsFile* f) { return !f->data && !f->removed; }

VfsFile* grow(VfsFile* f, size_t size, size_t room) {
    if (size <= f->capacity && f->capacity) return begin(f), f;
    char* const p = room > size && room >> 32 == 0 ? static_cast<char*>(malloc(room)) : nullptr;
    if (!p) return nullptr;
    if (f->size) memcpy(p, f->data, f->size);
    char* const old = f->capacity ? f->data : nullptr;
    begin(f);
    f->data = p;
    f->capacity = static_cast<uint32_t>(room);
    free(old);
    return f;
}

bool store(VfsFile* f, const void* data, size_t size) {
    const uint32_t before = f->size;
    begin(f);
    if (size > f->capacity) f->size = 0;
    if (!grow(f, size, size + size / 2 + 64)) {
        f->size = before, ready(f);
        if (never_written(f)) drop(f);
        return false;
    }
    memcpy(f->data, data, size);
    f->size = static_cast<uint32_t>(size);
    f->removed = 0;
    touched(f);
    return true;
}

}

void vfs_mount(const void* bundle, size_t size) {
    const char* p = static_cast<const char*>(bundle);
    const char* const end = p + size;
    while (static_cast<size_t>(end - p) >= 8) {
        uint32_t name_len, data_len;
        memcpy(&name_len, p, 4);
        memcpy(&data_len, p + 4, 4);
        p += 8;
        uint64_t time = 0;
        if (name_len & kPackTimed) {
            if (static_cast<size_t>(end - p) < sizeof time) return;
            memcpy(&time, p, sizeof time);
            name_len &= ~kPackTimed, p += sizeof time;
        }
        if (name_len == 0 || name_len >= kVfsName || static_cast<size_t>(end - p) < size_t{name_len} + data_len) return;
        char raw[kVfsName], name[kVfsName];
        memcpy(raw, p, name_len);
        raw[name_len] = '\0';
        VfsFile* f = normalize(raw, name) ? find_or_add(name) : nullptr;
        if (f) {
            f->data = const_cast<char*>(p) + name_len;
            f->size = data_len;
            f->capacity = 0;
            f->time = time;
        }
        p += name_len + data_len;
    }
}

VfsFile* vfs_table() { return g_files; }

void vfs_forget(const char* folder) {
    normalize(folder, g_forget);
    for (VfsFile& f : g_files)
        if (g_forget[0] && !strncmp(f.name, g_forget, strlen(g_forget))) __atomic_store_n(&f.version, 0u, __ATOMIC_RELEASE);
}

const VfsFile* vfs_find(const char* path) {
    char name[kVfsName];
    const VfsFile* f = normalize(path, name) ? find(name) : nullptr;
    return f && !f->removed ? f : nullptr;
}

bool vfs_write(const char* path, const void* data, size_t size) {
    char name[kVfsName];
    VfsFile* f = normalize(path, name) ? find_or_add(name) : nullptr;
    return f && store(f, data, size);
}

namespace {
constexpr size_t kBringMost = 8u << 20;

VfsFile* with_room(const char* path, size_t size) {
    char name[kVfsName];
    if (!normalize(path, name)) return nullptr;
    VfsFile* f = const_cast<VfsFile*>(vfs_bring(path));
    if (!f) {
        VfsStat there;
        f = vfs_stat(path, &there) ? nullptr : find_or_add(name);
    }
    if (!f) return nullptr;
    if (f->removed) f->size = 0, f->removed = 0;
    if (grow(f, size, (size > f->size ? size : f->size) * 3 / 2 + 64)) return f;
    if (never_written(f)) drop(f);
    return nullptr;
}
}

bool vfs_stat(const char* path, VfsStat* out) {
    char name[kVfsName];
    if (!normalize(path, name)) return false;
    if (const VfsFile* const f = find(name)) return *out = {f->size, f->time, -1}, !f->removed;
    const int file = disk_find(name);
    if (file < 0) return false;
    return *out = {disk_at(file)->size, disk_at(file)->time, file}, true;
}

char* vfs_load(const char* path, size_t* size) {
    VfsStat s;
    if (!vfs_stat(path, &s)) return nullptr;
    char* const p = static_cast<char*>(malloc(s.size + 1));
    if (!p) return nullptr;
    if (s.disk >= 0 && disk_read(s.disk, 0, p, s.size) != static_cast<int64_t>(s.size)) return free(p), nullptr;
    if (s.disk < 0) memcpy(p, vfs_find(path)->data, s.size);
    *size = s.size;
    return p;
}

const VfsFile* vfs_bring(const char* path) {
    VfsStat s;
    if (!vfs_stat(path, &s) || s.disk < 0) return vfs_find(path);
    size_t size = 0;
    char* const data = s.size <= kBringMost ? vfs_load(path, &size) : nullptr;
    if (!data) return nullptr;
    char name[kVfsName];
    normalize(path, name);
    VfsFile* f = find(name);
    if (f || !(f = find_or_add(name))) return free(data), f && !f->removed ? f : nullptr;
    begin(f);
    f->data = data, f->size = static_cast<uint32_t>(size), f->capacity = f->size + 1, f->time = s.time;
    ready(f);
    return f;
}

bool vfs_write_at(const char* path, size_t at, const void* data, size_t size) {
    VfsFile* const f = with_room(path, at + size);
    if (!f) return false;
    if (at > f->size) memset(f->data + f->size, 0, at - f->size);
    memcpy(f->data + at, data, size);
    if (at + size > f->size) f->size = static_cast<uint32_t>(at + size);
    touched(f);
    return true;
}

bool vfs_resize(const char* path, size_t size) {
    VfsFile* const f = with_room(path, size);
    if (!f) return false;
    if (size > f->size) memset(f->data + f->size, 0, size - f->size);
    f->size = static_cast<uint32_t>(size);
    touched(f);
    return true;
}

bool vfs_remove(const char* path) {
    char name[kVfsName];
    VfsStat s;
    VfsFile* f = normalize(path, name) && vfs_stat(name, &s) ? find_or_add(name) : nullptr;
    if (!f) return false;
    begin(f);
    f->removed = 1;
    f->size = 0;
    f->held = kHoldNone;
    touched(f);
    return true;
}

bool vfs_rename(const char* from, const char* to) {
    char name[kVfsName], other[kVfsName];
    if (!normalize(from, name) || !normalize(to, other)) return false;
    const VfsFile* f = vfs_bring(name);
    if (!f) return false;
    if (!strcmp(name, other)) return true;
    if (!vfs_write(other, f->data, f->size)) return false;
    vfs_hold(other, kHoldNone);
    if (disk_find(name) >= 0 || !find(name)->capacity) return vfs_remove(name);
    drop(find(name));
    return true;
}

void vfs_hold(const char* path, VfsHold how) {
    if (VfsFile* const f = const_cast<VfsFile*>(vfs_find(path))) __atomic_store_n(&f->held, static_cast<uint32_t>(how), __ATOMIC_RELEASE);
}

uint64_t vfs_now() {
    constexpr uint64_t kFrom1601 = 11644473600ull;
    int64_t tv[2] = {};
    gettimeofday(tv, nullptr);
    const uint64_t us = static_cast<uint64_t>(tv[1] & 0xffffffff);
    return ((static_cast<uint64_t>(tv[0]) + kFrom1601) * 1000000 + us) * 10;
}

}
