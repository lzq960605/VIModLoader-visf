#include <stdlib.h>

#include "folders.h"
#include "host_api.h"
#include "win_files.h"

namespace vp {
namespace pe {
namespace {

struct Find : Object {
    char folder[kVfsName], pattern[kVfsName];
    int next;
};

void lower(char* s) {
    for (; *s; s++) *s = static_cast<char>(vp_disk_letter(*s));
}

uint32_t GetFileAttributesW(const wchar_t* name) {
    char path[kVfsName];
    if (!to_local(name, path)) return kNoAttributes;
    const uint32_t a = attributes_of(path);
    return set_error(a == kNoAttributes ? kErrFileNotFound : kErrNone), a;
}
void put_times(uint64_t time, uint32_t (&out)[6]) {
    for (int i = 0; i < 6; i++) out[i] = static_cast<uint32_t>(time >> i % 2 * 32);
}
struct FileData { uint32_t attributes; uint32_t times[6]; uint32_t size_high, size_low; };
static_assert(sizeof(FileData) == 36, "WIN32_FILE_ATTRIBUTE_DATA");
int GetFileAttributesExW(const wchar_t* name, int, FileData* out) {
    const uint32_t a = GetFileAttributesW(name);
    if (a == kNoAttributes) return 0;
    char path[kVfsName];
    VfsStat s{};
    if (to_local(name, path)) vfs_stat(path, &s);
    *out = {a, {}, static_cast<uint32_t>(s.size >> 32), static_cast<uint32_t>(s.size)};
    put_times(shown_time(s.time), out->times);
    return 1;
}
int CreateDirectoryW(const wchar_t* name, void*) {
    char path[kVfsName];
    if (!to_local(name, path)) return 0;
    if (attributes_of(path) != kNoAttributes) return answer(false, kErrAlreadyExists);
    folder_add(path);
    return 1;
}
int DeleteFileW(const wchar_t* name) {
    char path[kVfsName];
    return to_local(name, path) && answer(vfs_remove(path), kErrFileNotFound);
}
int MoveFileExW(const wchar_t* from, const wchar_t* to, uint32_t) {
    char a[kVfsName], b[kVfsName];
    return to_local(from, a) && to_local(to, b) && answer(vfs_rename(a, b), kErrFileNotFound);
}

int MoveFileW(const wchar_t* from, const wchar_t* to) { return MoveFileExW(from, to, 0); }
int CopyFileW(const wchar_t* from, const wchar_t* to, int only_new) {
    char a[kVfsName], b[kVfsName];
    VfsStat s;
    if (!to_local(from, a) || !to_local(to, b)) return 0;
    if (!vfs_stat(a, &s)) return answer(false, kErrFileNotFound);
    if (only_new && vfs_stat(b, &s)) return answer(false, kErrExists);
    size_t size = 0;
    char* const data = vfs_load(a, &size);
    const bool ok = data && vfs_write(b, data, size);
    free(data);
    return answer(ok, kErrAccess);
}

struct FindData {
    uint32_t attributes, times[6], size_high, size_low, reserved[2];
    wchar_t name[kPathMax], short_name[14];
};
static_assert(sizeof(FindData) == 592, "WIN32_FIND_DATAW");
int FindNextFileW(void* h, FindData* out) {
    Find* const f = handle_as<Find>(h, Kind::Find);
    if (!f) return answer(false, kErrBadHandle);
    FolderItem item;
    do {
        if (!folder_item(f->folder, &f->next, &item)) return answer(false, kErrNoMoreFiles);
    } while (!name_matches(f->pattern, item.name));
    memset(out, 0, sizeof *out);
    out->attributes = item.folder ? kAttrDir : kAttrFile;
    out->size_high = static_cast<uint32_t>(item.size >> 32), out->size_low = static_cast<uint32_t>(item.size);
    put_times(shown_time(item.time), out->times);
    MultiByteToWideChar(CP_UTF8, 0, item.name, -1, out->name, kPathMax);
    return 1;
}
int FindClose(void* h) { return answer(handle_drop(h), kErrBadHandle); }
void* FindFirstFileExW(const wchar_t* pattern, int, FindData* out, int, void*, uint32_t) {
    void* const bad = reinterpret_cast<void*>(kBadHandle);
    char path[kVfsName];
    if (!to_local(pattern, path)) return bad;
    char* const slash = strrchr(path, '/');
    char what[kVfsName];
    strcpy(what, slash ? slash + 1 : path);
    if (slash) *slash = '\0';
    else path[0] = '\0';
    if (!folder_exists(path)) return set_error(kErrPathNotFound), bad;
    Find* const f = make_object<Find>(Kind::Find);
    if (!f) return set_error(kErrAccess), bad;
    strcpy(f->folder, path), strcpy(f->pattern, what);
    void* const h = handle_of(f);
    if (FindNextFileW(h, out)) return h;
    handle_drop(h);
    return set_error(kErrFileNotFound), bad;
}
void* FindFirstFileW(const wchar_t* pattern, FindData* out) { return FindFirstFileExW(pattern, 0, out, 0, nullptr, 0); }

uint32_t put_wide(const char* text, wchar_t* out, uint32_t cap) {
    const uint32_t n = static_cast<uint32_t>(strlen(text));
    if (n + 1 > cap) return n + 1;
    for (uint32_t i = 0; i <= n; i++) out[i] = static_cast<wchar_t>(static_cast<uint8_t>(text[i]));
    return n;
}
uint32_t GetCurrentDirectoryW(uint32_t cap, wchar_t* out) {
    char dir[sizeof kGameDir];
    memcpy(dir, kGameDir, sizeof dir);
    dir[sizeof dir - 2] = '\0';
    return put_wide(dir, out, cap);
}
uint32_t GetFullPathNameW(const wchar_t* name, uint32_t cap, wchar_t* out, wchar_t** file) {
    char path[kPathMax], full[kPathMax + sizeof kGameDir];
    if (!local_path(name, path, sizeof path)) return set_error(kErrPathNotFound), 0;
    memcpy(full, kGameDir, sizeof kGameDir);
    strcat(full, path);
    const uint32_t n = put_wide(full, out, cap);
    if (file && n < cap) {
        *file = out;
        for (wchar_t* p = out; *p; p++)
            if (*p == L'\\') *file = p + 1;
    }
    return n;
}
uint32_t GetSystemDirectoryW(wchar_t* out, uint32_t cap) { return put_wide("C:\\Windows\\System32", out, cap); }
uint32_t GetWindowsDirectoryW(wchar_t* out, uint32_t cap) { return put_wide("C:\\Windows", out, cap); }

const Row kRows[] = {
    VP_ROW(GetFileAttributesW), VP_ROW(GetFileAttributesExW), VP_ROW(CreateDirectoryW), VP_ROW(DeleteFileW), VP_ROW(MoveFileExW),
    VP_ROW(MoveFileW), VP_ROW(CopyFileW), VP_ROW(FindFirstFileExW), VP_ROW(FindFirstFileW), VP_ROW(FindNextFileW), VP_ROW(FindClose),
    VP_ROW(GetCurrentDirectoryW), VP_ROW(GetFullPathNameW), VP_ROW(GetSystemDirectoryW), VP_ROW(GetWindowsDirectoryW),
};
const Table kTable = table_of(kRows);

bool tidy(char* path) {
    char* out = path;
    for (char* p = path; *p;) {
        char* end = strchr(p, '\\');
        const size_t n = end ? static_cast<size_t>(end - p) : strlen(p);
        if (n == 2 && p[0] == '.' && p[1] == '.') {
            if (out == path) return false;
            for (--out; out > path && out[-1] != '\\';) --out;
        } else if (n && !(n == 1 && p[0] == '.')) {
            memmove(out, p, n);
            out += n;
            *out++ = '\\';
        }
        if (!end) break;
        p = end + 1;
    }
    *out = '\0';
    if (out > path) out[-1] = '\0';
    return true;
}

}

bool local_path(const wchar_t* w, char* out, size_t cap) {
    char full[2 * kPathMax];
    if (!w || WideCharToMultiByte(CP_UTF8, 0, w, -1, full, sizeof full, nullptr, nullptr) <= 0) return false;
    for (char* p = full; *p; p++)
        if (*p == '/') *p = '\\';
    char* p = full;
    if (!strncmp(p, "\\\\?\\", 4) || !strncmp(p, "\\??\\", 4) || !strncmp(p, "\\\\.\\", 4)) p += 4;
    constexpr size_t kRoot = sizeof kGameDir - 1;
    if (!strncasecmp(p, kGameDir, kRoot)) p += kRoot;
    else if (!strncasecmp(p, kGameDir, kRoot - 1) && !p[kRoot - 1]) p += kRoot - 1;
    else if (strchr(p, ':') || p[0] == '\\') return false;
    if (!tidy(p)) return false;
    constexpr size_t kMods = 5, kBeside = 12;
    if (!strncasecmp(p, "mods\\scripts", kBeside) && (!p[kBeside] || p[kBeside] == '\\') && !folder_exists("mods/scripts")) p += kMods;
    if (strlen(p) >= cap) return false;
    strcpy(out, p);
    return true;
}

uint32_t attributes_of(const char* path) {
    VfsStat s;
    if (vfs_stat(path, &s) || host_has_asset(path)) return kAttrFile;
    return folder_exists(path) ? kAttrDir : kNoAttributes;
}

bool to_local(const wchar_t* w, char out[kVfsName]) {
    if (!local_path(w, out, kVfsName)) return set_error(kErrPathNotFound), false;
    lower(out);
    return true;
}

const Table* path_table() { return &kTable; }

}
}
