#include <stdlib.h>

#include "win_files.h"

namespace vp {
namespace pe {
namespace {

constexpr uint64_t kPage = 0x1000, kMost = 256ull << 20;

struct Shared {
    char name[kVfsName];
    uint8_t *raw, *at;
    uint64_t size;
    int users;
};
struct Mapping : Object {
    char path[kVfsName];
    uint64_t size;
    bool writes;
    Shared* shared;
};
struct View { uint8_t *raw, *at; uint64_t size, from; char path[kVfsName]; bool writes; Shared* shared; };
constexpr int kViews = 32, kShared = 16;
View g_views[kViews];
Shared g_shared[kShared];

bool take(uint64_t size, uint8_t** raw, uint8_t** at) {
    if (!size || size > kMost) return false;
    *raw = static_cast<uint8_t*>(malloc(size + kPage));
    if (!*raw) return false;
    *at = reinterpret_cast<uint8_t*>((reinterpret_cast<uint64_t>(*raw) + kPage - 1) & ~(kPage - 1));
    return memset(*at, 0, size + kPage - static_cast<uint64_t>(*at - *raw)), true;
}
void drop(Shared* s) { if (s && --s->users == 0) free(s->raw), *s = {}; }
void close_mapping(Object* o) { drop(static_cast<Mapping*>(o)->shared); }

Shared* find_shared(const char* name) {
    for (Shared& s : g_shared) if (s.users && *name && !strcmp(s.name, name)) return &s;
    return nullptr;
}
Shared* make_shared(const char* name, uint64_t size) {
    for (Shared& s : g_shared) {
        if (s.users) continue;
        if (!take(size, &s.raw, &s.at)) return nullptr;
        strcpy(s.name, name), s.size = size, s.users = 0;
        return &s;
    }
    return nullptr;
}

void* CreateFileMappingW(void* file, void*, uint32_t protection, uint32_t high, uint32_t low, const wchar_t* name) {
    constexpr uint32_t kReadWrite = 4, kExecuteReadWrite = 0x40;
    char text[kVfsName] = "";
    if (name && WideCharToMultiByte(CP_UTF8, 0, name, -1, text, sizeof text, nullptr, nullptr) <= 0) return set_error(kErrBadParameter), nullptr;
    uint64_t size = uint64_t{high} << 32 | low;
    char path[kVfsName] = "";
    Shared* shared = nullptr;
    bool was = false;
    const bool writes = (protection & 0xff) == kReadWrite || (protection & 0xff) == kExecuteReadWrite;
    if (reinterpret_cast<uint64_t>(file) == kBadHandle) {
        shared = find_shared(text), was = shared != nullptr;
        if (!shared && !(shared = make_shared(text, size))) return set_error(size ? kErrNoMemory : kErrBadParameter), nullptr;
        size = shared->size;
    } else {
        constexpr uint32_t kErrEmptyFile = 1006;
        VfsStat s;
        if (!file_path(file, path)) return nullptr;
        if (!vfs_stat(path, &s)) return set_error(kErrAccess), nullptr;
        if (!size) size = s.size;
        if (!size) return set_error(kErrEmptyFile), nullptr;
        if (size > s.size && !writes) return set_error(kErrNoMemory), nullptr;
        if (size > s.size && !vfs_resize(path, size)) return set_error(kErrAccess), nullptr;
    }
    Mapping* const m = make_object<Mapping>(Kind::Mapping);
    if (!m) {
        if (shared && !shared->users) free(shared->raw), *shared = {};
        return set_error(kErrNoMemory), nullptr;
    }
    strcpy(m->path, path), m->size = size, m->writes = writes, m->shared = shared, m->close = &close_mapping;
    if (shared) shared->users++;
    set_error(was ? kErrAlreadyExists : kErrNone);
    return handle_of(m);
}
void* OpenFileMappingW(uint32_t, int, const wchar_t* name) {
    char text[kVfsName] = "";
    if (name) WideCharToMultiByte(CP_UTF8, 0, name, -1, text, sizeof text, nullptr, nullptr);
    Shared* const s = find_shared(text);
    Mapping* const m = s ? make_object<Mapping>(Kind::Mapping) : nullptr;
    if (!m) return set_error(kErrFileNotFound), nullptr;
    m->size = s->size, m->writes = true, m->shared = s, m->close = &close_mapping, s->users++;
    return handle_of(m);
}
void* MapViewOfFile(void* h, uint32_t access, uint32_t high, uint32_t low, uint64_t size) {
    constexpr uint32_t kWrite = 2;
    const Mapping* const m = handle_as<Mapping>(h, Kind::Mapping);
    if (!m) return set_error(kErrBadHandle), nullptr;
    const uint64_t from = uint64_t{high} << 32 | low;
    if (from >= m->size || (size && size > m->size - from)) return set_error(kErrAccess), nullptr;
    if (!size) size = m->size - from;
    View* v = nullptr;
    for (View& one : g_views) if (!one.at) { v = &one; break; }
    if (!v) return set_error(kErrNoMemory), nullptr;
    if (m->shared) return *v = {nullptr, m->shared->at + from, size, from, "", false, m->shared}, m->shared->users++, v->at;
    View now{nullptr, nullptr, size, from, "", m->writes && (access & kWrite), nullptr};
    strcpy(now.path, m->path);
    if (!take(size, &now.raw, &now.at)) return set_error(kErrNoMemory), nullptr;
    size_t whole = 0;
    v->at = now.at;
    char* const data = vfs_load(now.path, &whole);
    if (!data) return free(now.raw), *v = {}, set_error(kErrAccess), nullptr;
    if (from < whole) memcpy(now.at, data + from, whole - from < size ? whole - from : size);
    free(data);
    return *v = now, v->at;
}
void* MapViewOfFileEx(void* h, uint32_t access, uint32_t high, uint32_t low, uint64_t size, void*) { return MapViewOfFile(h, access, high, low, size); }
View* view_at(const void* p) {
    for (View& v : g_views) if (v.at && static_cast<const uint8_t*>(p) - v.at >= 0 && static_cast<uint64_t>(static_cast<const uint8_t*>(p) - v.at) < v.size) return &v;
    return nullptr;
}
bool save(const View& v) { return !v.writes || (vfs_bring(v.path) && vfs_write_at(v.path, v.from, v.at, v.size)); }
int FlushViewOfFile(const void* p, uint64_t) {
    const View* const v = view_at(p);
    return v ? answer(save(*v), kErrAccess) : answer(false, kErrBadParameter);
}
int UnmapViewOfFile(const void* p) {
    View* const v = view_at(p);
    if (!v) return answer(false, kErrBadParameter);
    const bool ok = save(*v);
    free(v->raw), drop(v->shared);
    return *v = {}, answer(ok, kErrAccess);
}

void* watch_folder(const wchar_t* folder, int, uint32_t) {
    static const auto event = reinterpret_cast<MsFn<void*, void*, int, int, const wchar_t*>>(find_windows("CreateEventW"));
    char path[kVfsName];
    if (!to_local(folder, path) || !(attributes_of(path) & kAttrDir) || attributes_of(path) == kNoAttributes) return set_error(kErrFileNotFound), reinterpret_cast<void*>(kBadHandle);
    return event(nullptr, 1, 0, nullptr);
}
int watch_again(void* h) { return answer(handle_get(h) != nullptr, kErrBadHandle); }
int watch_end(void* h) { return answer(handle_drop(h), kErrBadHandle); }

const Row kRows[] = {
    VP_ROW(CreateFileMappingW), VP_ROW(OpenFileMappingW), VP_ROW(MapViewOfFile), VP_ROW(MapViewOfFileEx), VP_ROW(FlushViewOfFile), VP_ROW(UnmapViewOfFile),
    VP_ROW_AS("FindFirstChangeNotificationW", watch_folder), VP_ROW_AS("FindNextChangeNotification", watch_again), VP_ROW_AS("FindCloseChangeNotification", watch_end),
};
const Table kTable = table_of(kRows);

}

const Table* map_table() { return &kTable; }

}
}
