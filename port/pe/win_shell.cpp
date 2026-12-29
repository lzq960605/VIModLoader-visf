#include <stdlib.h>

#include "folders.h"
#include "win_files.h"

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kZeroed = 0x40;
struct Block { uint64_t size, spare; };
void* GlobalAlloc(uint32_t flags, uint64_t n) {
    constexpr uint32_t kErrNoMemory = 8;
    Block* const b = n < ~0ull - sizeof(Block) ? static_cast<Block*>(malloc(n + sizeof(Block))) : nullptr;
    if (!b) return set_error(kErrNoMemory), nullptr;
    b->size = n;
    if (flags & kZeroed) memset(b + 1, 0, n);
    return b + 1;
}
void* GlobalFree(void* p) {
    if (p) free(static_cast<Block*>(p) - 1);
    return nullptr;
}
void* GlobalLock(void* p) { return set_error(p ? kErrNone : kErrBadHandle), p; }
int GlobalUnlock(void*) { return set_error(kErrNone), 0; }
uint64_t GlobalSize(void* p) { return p ? (static_cast<Block*>(p) - 1)->size : 0; }

void* CoTaskMemAlloc(uint64_t n) { return malloc(n ? n : 1); }
void CoTaskMemFree(void* p) { free(p); }

struct SystemTime { uint16_t year, month, week_day, day, hour, minute, second, ms; };
SystemTime split_time(uint64_t time) {
    constexpr uint64_t kMs = 10000, kDay = 86400000;
    const uint64_t ms = time / kMs, days = ms / kDay;
    const uint32_t left = static_cast<uint32_t>(ms % kDay);
    const uint64_t since = days + 584694, era = since / 146097;
    const uint32_t of_era = static_cast<uint32_t>(since % 146097), year = (of_era - of_era / 1460 + of_era / 36524 - of_era / 146096) / 365;
    const uint32_t of_year = of_era - (365 * year + year / 4 - year / 100), month = (5 * of_year + 2) / 153;
    const uint32_t real = month < 10 ? month + 3 : month - 9;
    return {static_cast<uint16_t>(year + era * 400 + (real <= 2)), static_cast<uint16_t>(real), static_cast<uint16_t>((days + 1) % 7),
            static_cast<uint16_t>(of_year - (153 * month + 2) / 5 + 1), static_cast<uint16_t>(left / 3600000), static_cast<uint16_t>(left / 60000 % 60),
            static_cast<uint16_t>(left / 1000 % 60), static_cast<uint16_t>(left % 1000)};
}
void GetLocalTime(SystemTime* out) { *out = split_time(vfs_now()); }

struct Guid { uint32_t a; uint16_t b, c; uint8_t d[8]; };
constexpr struct { uint32_t id; const char* folder; } kFolders[] = {
    {0xfdd39ad0, "documents"}, {0xf1b32785, "appdata\\local"}, {0x3eb685db, "appdata\\roaming"}, {0x4c5c32ff, "saved games"},
    {0x374de290, "downloads"}, {0x33e28130, "pictures"}, {0xb4bfcc3a, "desktop"}, {0x62ab5d82, "programdata"}, {0x5e6c858f, ""},
};
uint32_t SHGetKnownFolderPath(const Guid* id, uint32_t, void*, wchar_t** out) {
    constexpr uint32_t kNotFound = 0x80070002, kNoMemory = 0x8007000e;
    *out = nullptr;
    for (const auto& f : kFolders) {
        if (id->a != f.id) continue;
        char path[kPathMax] = "user\\", local[kVfsName];
        strcat(path, f.folder);
        if (folder_path(path, local)) folder_add(local);
        char full[kPathMax];
        strcpy(full, kGameDir), strcat(full, path);
        const size_t n = strlen(full) - (*f.folder ? 0 : 1);
        wchar_t* const w = static_cast<wchar_t*>(CoTaskMemAlloc((n + 1) * sizeof(wchar_t)));
        if (!w) return kNoMemory;
        for (size_t i = 0; i < n; i++) w[i] = static_cast<wchar_t>(full[i]);
        w[n] = 0;
        return *out = w, 0;
    }
    logf("[pe] el mod pide una carpeta del usuario que no se conoce: %08x-%04x-%04x", id->a, id->b, id->c);
    return kNotFound;
}

const Row kRows[] = {
    VP_ROW(GlobalAlloc), VP_ROW(GlobalFree), VP_ROW(GlobalLock), VP_ROW(GlobalUnlock), VP_ROW(GlobalSize),
    VP_ROW(CoTaskMemAlloc), VP_ROW(CoTaskMemFree), VP_ROW(GetLocalTime), VP_ROW(SHGetKnownFolderPath),
};
const Table kTable = table_of(kRows);

}

const Table* shell_table() { return &kTable; }

}
}
