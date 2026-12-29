#include <stdlib.h>

#include "gamestore.h"
#include "host_api.h"
#include "win_files.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kWrite = 0x40000000u, kWriteData = 2, kAppendData = 4;
constexpr uint32_t kCreateNew = 1, kCreateAlways = 2, kOpenExisting = 3, kOpenAlways = 4, kTruncate = 5;
constexpr uint32_t kStatusOk = 0, kStatusEnd = 0xc0000011u, kStatusBadHandle = 0xc0000008u, kStatusFailed = 0xc0000001u, kStatusDevice = 0xc0000185u;
constexpr uint32_t kErrDevice = 1117, kErrLocked = 33, kErrNotLocked = 158;
constexpr uint32_t kWindow = 64u << 10;

struct File : Object {
    char path[kVfsName];
    uint64_t at;
    bool folder, append, asset;
    bool rewrites;
    char* window;
    uint64_t window_at, window_size;
    bool locked, alone;
    uint64_t from, to;
    File* next;
};
File* g_open;

void settle(File* f) {
    if (!f->rewrites) return;
    f->rewrites = false;
    for (const File* o = g_open; o; o = o->next)
        if (o->rewrites && !strcmp(o->path, f->path)) return;
    vfs_hold(f->path, kHoldNone);
}
void rewriting(File* f, bool something_before) {
    f->rewrites = true;
    const VfsFile* const v = vfs_find(f->path);
    if (v && v->held != kHoldOver) vfs_hold(f->path, something_before ? kHoldOver : kHoldNew);
}
void close_file(Object* o) {
    File* const f = static_cast<File*>(o);
    for (File** p = &g_open; *p; p = &(*p)->next)
        if (*p == f) { *p = f->next; break; }
    settle(f);
    free(f->window);
}
struct Keep {
    File* f;
    explicit Keep(File* file) : f(file) { f->refs++; }
    ~Keep() { if (--f->refs == 0) close_file(f), free(f); }
};

void* CreateFileW(const wchar_t* name, uint32_t access, uint32_t, void*, uint32_t how, uint32_t, void*) {
    void* const bad = reinterpret_cast<void*>(kBadHandle);
    char path[kVfsName];
    if (!to_local(name, path)) return bad;
    const uint32_t what = attributes_of(path);
    const bool there = what != kNoAttributes, folder = there && (what & kAttrDir), empties = how == kCreateAlways || how == kTruncate;
    if (!there && (how == kOpenExisting || how == kTruncate)) return set_error(kErrFileNotFound), bad;
    if (there && how == kCreateNew) return set_error(kErrExists), bad;
    if (folder && how != kOpenExisting) return set_error(kErrAccess), bad;
    File* const f = make_object<File>(Kind::File);
    if (!f) return set_error(kErrAccess), bad;
    f->close = &close_file;
    f->next = g_open, g_open = f;
    strncpy(f->path, path, sizeof f->path - 1);
    VfsStat before{};
    const bool stored = vfs_stat(path, &before);
    if (!there || empties) {
        if (there) rewriting(f, before.size > 0);
        if (!vfs_write(path, "", 0)) return handle_drop(handle_of(f)), set_error(kErrAccess), bad;
        rewriting(f, there && before.size > 0);
    }
    f->folder = folder;
    f->asset = !folder && there && !empties && !stored;
    f->append = (access & kAppendData) && !(access & (kWriteData | kWrite));
    set_error(there && (how == kOpenAlways || how == kCreateAlways) ? kErrAlreadyExists : kErrNone);
    return handle_of(f);
}

bool stat_open(const char* path, VfsStat* s) {
    if (!vfs_stat(path, s)) return false;
    if (s->disk >= 0 && disk_at(s->disk)->flags & VP_DISK_GAME) s->size = gamestore_open(s->disk, s->size, &disk_read);
    return true;
}
int64_t read_whole(int file, uint64_t at, void* out, uint64_t n) { return gamestore_has(file) ? gamestore_read(file, at, out, n) : disk_read(file, at, out, n); }

bool contents(const File* f, VfsStat* s) {
    if (f->asset) logf("[pe] el mod lee por su cuenta una imagen del paquete: %s", f->path);
    return !f->folder && !f->asset && stat_open(f->path, s);
}

int64_t read_disk(File* f, int file, uint64_t at, void* out, uint64_t n) {
    if (n >= kWindow) return read_whole(file, at, out, n);
    if (at < f->window_at || at + n > f->window_at + f->window_size) {
        char* const room = static_cast<char*>(malloc(kWindow));
        const int64_t got = room ? read_whole(file, at, room, kWindow) : -1;
        if (got < static_cast<int64_t>(n)) return free(room), -1;
        free(f->window);
        f->window = room, f->window_at = at, f->window_size = static_cast<uint64_t>(got);
    }
    memcpy(out, f->window + (at - f->window_at), n);
    return static_cast<int64_t>(n);
}

uint32_t read_file(void* h, void* out, uint32_t n, const uint64_t* where, uint64_t* got) {
    File* const f = handle_as<File>(h, Kind::File);
    *got = 0;
    if (!f) return kStatusBadHandle;
    VfsStat s;
    if (!contents(f, &s)) return kStatusFailed;
    const uint64_t at = where ? *where : f->at, left = at < s.size ? s.size - at : 0, take = n < left ? n : left;
    if (left == 0 && n) return kStatusEnd;
    if (s.disk < 0) {
        memcpy(out, vfs_find(f->path)->data + at, take);
        f->at = at + take;
    } else {
        const Keep keep(f);
        if (read_disk(f, s.disk, at, out, take) != static_cast<int64_t>(take)) return kStatusDevice;
        f->at = at + take;
    }
    *got = take;
    return kStatusOk;
}
uint32_t write_file(void* h, const void* in, uint32_t n, const uint64_t* where, uint64_t* got) {
    File* const f = handle_as<File>(h, Kind::File);
    *got = 0;
    if (!f) return kStatusBadHandle;
    const Keep keep(f);
    VfsStat s;
    if (!contents(f, &s) || !vfs_bring(f->path)) return kStatusFailed;
    const uint64_t at = f->append ? s.size : where && *where < (1ull << 32) ? *where : f->at;
    if (at < s.size && n) rewriting(f, true);
    if (!vfs_write_at(f->path, at, in, n)) return kStatusFailed;
    f->at = at + n;
    *got = n;
    return kStatusOk;
}

struct IoStatus { uint64_t status, information; };
uint32_t NtReadFile(void* h, void*, void*, void*, IoStatus* io, void* out, uint32_t n, const uint64_t* where, void*) {
    return io->status = read_file(h, out, n, where, &io->information), static_cast<uint32_t>(io->status);
}
uint32_t NtWriteFile(void* h, void*, void*, void*, IoStatus* io, const void* in, uint32_t n, const uint64_t* where, void*) {
    return io->status = write_file(h, in, n, where, &io->information), static_cast<uint32_t>(io->status);
}
struct Overlapped { uint64_t internal[2]; uint64_t offset; void* event; };
uint32_t RtlNtStatusToDosError(uint32_t s) {
    constexpr uint32_t kErrEnd = 38;
    return s == kStatusOk ? kErrNone : s == kStatusEnd ? kErrEnd : s == kStatusBadHandle ? kErrBadHandle : s == kStatusDevice ? kErrDevice : kErrAccess;
}
int ReadFile(void* h, void* out, uint32_t n, uint32_t* done, Overlapped* o) {
    uint64_t got;
    const uint32_t s = read_file(h, out, n, o ? &o->offset : nullptr, &got);
    if (done) *done = static_cast<uint32_t>(got);
    return answer(s == kStatusOk || (s == kStatusEnd && !o), RtlNtStatusToDosError(s));
}
int WriteFile(void* h, const void* in, uint32_t n, uint32_t* done, Overlapped* o) {
    uint64_t got;
    const uint32_t s = write_file(h, in, n, o ? &o->offset : nullptr, &got);
    if (done) *done = static_cast<uint32_t>(got);
    return answer(s == kStatusOk, s == kStatusBadHandle ? kErrBadHandle : kErrAccess);
}
uint64_t size_of(const File* f) {
    VfsStat s;
    return !f->folder && stat_open(f->path, &s) ? s.size : f->asset ? 1 : 0;
}
uint64_t time_of(const File* f) {
    VfsStat s;
    return shown_time(!f->folder && vfs_stat(f->path, &s) ? s.time : 0);
}
int SetFilePointerEx(void* h, int64_t move, int64_t* now, uint32_t from) {
    File* const f = handle_as<File>(h, Kind::File);
    if (!f) return answer(false, kErrBadHandle);
    const int64_t at = move + static_cast<int64_t>(from == 0 ? 0 : from == 1 ? f->at : size_of(f));
    if (at < 0) return answer(false, kErrBadParameter);
    f->at = static_cast<uint64_t>(at);
    if (now) *now = at;
    return 1;
}
int GetFileSizeEx(void* h, int64_t* out) {
    const File* const f = handle_as<File>(h, Kind::File);
    if (f) *out = static_cast<int64_t>(size_of(f));
    return answer(f != nullptr, kErrBadHandle);
}
int FlushFileBuffers(void* h) {
    if (File* const f = handle_as<File>(h, Kind::File)) settle(f);
    return 1;
}
struct Overlapped2 { uint64_t internal[2]; uint32_t low, high; void* event; };
bool clashes(const File* f, const File* o, bool alone, uint64_t from, uint64_t to) {
    return o != f && o->locked && (alone || o->alone) && from < o->to && o->from < to && !strcmp(o->path, f->path);
}
struct LockWait { const File* f; bool alone; uint64_t from, to; };
bool lock_free(void* user) {
    const LockWait& w = *static_cast<LockWait*>(user);
    for (const File* o = g_open; o; o = o->next)
        if (clashes(w.f, o, w.alone, w.from, w.to)) return false;
    return true;
}
int LockFileEx(void* h, uint32_t flags, uint32_t, uint32_t low, uint32_t high, Overlapped2* o) {
    constexpr uint32_t kAtOnce = 1, kAlone = 2;
    File* const f = handle_as<File>(h, Kind::File);
    if (!f || !o) return answer(false, f ? kErrBadParameter : kErrBadHandle);
    const uint64_t from = uint64_t{o->high} << 32 | o->low, size = uint64_t{high} << 32 | low;
    LockWait w = {f, (flags & kAlone) != 0, from, from + size < from ? ~0ull : from + size};
    const Keep keep(f);
    if (!lock_free(&w) && ((flags & kAtOnce) || !thread_wait(&lock_free, &w, kForever))) return answer(false, kErrLocked);
    f->locked = true, f->alone = w.alone, f->from = w.from, f->to = w.to;
    return answer(true, 0);
}
int UnlockFileEx(void* h, uint32_t, uint32_t, uint32_t, void*) {
    File* const f = handle_as<File>(h, Kind::File);
    if (!f) return answer(false, kErrBadHandle);
    const bool had = f->locked;
    f->locked = false;
    return answer(had, kErrNotLocked);
}
int SetFileTime(void*, const void*, const void*, const void*) { return 1; }
uint32_t GetFinalPathNameByHandleW(void* h, wchar_t* out, uint32_t cap, uint32_t flags) {
    constexpr uint32_t kOtherForms = 1 | 2 | 4;
    static const char kLong[] = "\\\\?\\";
    const File* const f = handle_as<File>(h, Kind::File);
    if (!f) return set_error(kErrBadHandle), 0;
    if (flags & kOtherForms) return set_error(kErrPathNotFound), 0;
    const char* const parts[] = {kLong, kGameDir, f->path};
    uint32_t n = 0, need = 1;
    for (const char* p : parts) need += static_cast<uint32_t>(strlen(p));
    if (!out || cap < need) return set_error(kErrTooSmall), need;
    for (const char* p : parts)
        for (; *p; p++) out[n++] = *p == '/' ? L'\\' : static_cast<wchar_t>(static_cast<unsigned char>(*p));
    out[n] = 0;
    return set_error(kErrNone), n;
}
uint32_t GetFileType(void* h) { return handle_as<File>(h, Kind::File) ? 1 : 0; }

struct __attribute__((packed)) FileInformation {
    uint32_t attributes;
    uint64_t created, accessed, written;
    uint32_t volume, size_high, size_low, links, index_high, index_low;
};
int GetFileInformationByHandle(void* h, FileInformation* out) {
    const File* const f = handle_as<File>(h, Kind::File);
    if (!f) return answer(false, kErrBadHandle);
    const uint64_t n = size_of(f), time = time_of(f);
    *out = {f->folder ? kAttrDir : kAttrFile, time, time, time, 1, static_cast<uint32_t>(n >> 32),
            static_cast<uint32_t>(n), 1, 0, 1};
    return 1;
}
int GetFileInformationByHandleEx(void* h, int what, void* out, uint32_t cap) {
    constexpr int kBasic = 0, kStandard = 1, kTag = 9;
    const File* const f = handle_as<File>(h, Kind::File);
    if (!f) return answer(false, kErrBadHandle);
    const uint32_t attributes = f->folder ? kAttrDir : kAttrFile;
    if (what == kBasic && cap >= 40) {
        const uint64_t time = time_of(f), row[5] = {time, time, time, time, attributes};
        memcpy(out, row, sizeof row);
    } else if (what == kStandard && cap >= 24) {
        const uint64_t row[3] = {size_of(f), size_of(f), 1ull | (f->folder ? 1ull << 40 : 0)};
        memcpy(out, row, sizeof row);
    } else if (what == kTag && cap >= 8) {
        const uint32_t row[2] = {attributes, 0};
        memcpy(out, row, sizeof row);
    } else {
        return answer(false, kErrNotSupported);
    }
    return 1;
}

int resize(File* f, uint64_t size) {
    const Keep keep(f);
    if (size < size_of(f)) rewriting(f, true);
    return answer(vfs_resize(f->path, size), kErrAccess);
}
int rename_to(const File* f, const uint8_t* info) {
    uint32_t bytes;
    memcpy(&bytes, info + 16, 4);
    wchar_t name[kPathMax] = {};
    if (bytes >= sizeof name) return answer(false, kErrBadParameter);
    memcpy(name, info + 20, bytes);
    char to[kVfsName];
    return to_local(name, to) && answer(vfs_rename(f->path, to), kErrFileNotFound);
}
int SetFileInformationByHandle(void* h, int what, const void* info, uint32_t) {
    constexpr int kBasic = 0, kRename = 3, kDelete = 4, kAllocation = 5, kEnd = 6, kDeleteEx = 21, kRenameEx = 22;
    File* const f = handle_as<File>(h, Kind::File);
    if (!f) return answer(false, kErrBadHandle);
    if (what == kBasic) return 1;
    if (what == kRename || what == kRenameEx) return rename_to(f, static_cast<const uint8_t*>(info));
    if (what == kDelete || what == kDeleteEx) return answer(vfs_remove(f->path), kErrFileNotFound);
    if (what != kAllocation && what != kEnd) return answer(false, kErrNotSupported);
    uint64_t size;
    memcpy(&size, info, sizeof size);
    if (what == kAllocation && size >= size_of(f)) return 1;
    return resize(f, size);
}

int SetEndOfFile(void* h) {
    File* const f = handle_as<File>(h, Kind::File);
    return f ? resize(f, f->at) : answer(false, kErrBadHandle);
}

const Row kRows[] = {
    VP_ROW(CreateFileW), VP_ROW(NtReadFile), VP_ROW(NtWriteFile), VP_ROW(ReadFile), VP_ROW(WriteFile), VP_ROW(RtlNtStatusToDosError),
    VP_ROW(SetFilePointerEx), VP_ROW(GetFileSizeEx), VP_ROW(FlushFileBuffers), VP_ROW(LockFileEx), VP_ROW(UnlockFileEx), VP_ROW(SetFileTime),
    VP_ROW(GetFileType), VP_ROW(GetFileInformationByHandle), VP_ROW(GetFileInformationByHandleEx), VP_ROW(SetFileInformationByHandle),
    VP_ROW(SetEndOfFile), VP_ROW(GetFinalPathNameByHandleW),
};
const Table kTable = table_of(kRows);

}

const Table* file_table() { return &kTable; }

bool file_path(void* h, char out[kVfsName]) {
    const File* const f = handle_as<File>(h, Kind::File);
    if (!f || f->folder) return answer(false, kErrBadHandle);
    strcpy(out, f->path);
    return true;
}

void files_open_game() {
    for (int i = 0; i < disk_count(); i++) {
        if (!(disk_at(i)->flags & VP_DISK_GAME)) continue;
        File* const f = make_object<File>(Kind::File);
        if (!f) return;
        f->close = &close_file;
        f->next = g_open, g_open = f;
        strncpy(f->path, disk_name(i), sizeof f->path - 1);
    }
}

}
}
