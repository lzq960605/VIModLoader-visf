#include <stdlib.h>

#include "folders.h"
#include "win_files.h"

namespace vp {
namespace pe {
namespace {

int refused() { return answer(false, kErrAccess); }
int unsupported() { return answer(false, kErrNotSupported); }
int bad_handle() { return answer(false, kErrBadHandle); }
int no_more() { return answer(false, kErrNoMoreFiles); }
int fine() { return answer(true, 0); }
uint64_t bad_pointer() { return set_error(kErrNotSupported), kBadHandle; }
uint64_t nothing() { return 0; }
uint32_t one() { return 1; }
uint32_t no_data() { return set_error(kErrBadHandle), ~0u; }

int GetProcessTimes(void*, uint64_t* made, uint64_t* ended, uint64_t* kernel, uint64_t* user) {
    static const uint64_t start = vfs_now();
    *made = start, *ended = 0, *kernel = 0, *user = vfs_now() - start;
    return 1;
}
constexpr char kTemp[] = "C:\\VicePort\\temp\\";
uint32_t GetTempPathW(uint32_t cap, wchar_t* out) {
    if (cap < sizeof kTemp) return sizeof kTemp;
    for (size_t i = 0; i < sizeof kTemp; i++) out[i] = static_cast<wchar_t>(kTemp[i]);
    return sizeof kTemp - 1;
}
uint32_t GetFileAttributesA(const char* name) {
    static const auto wide = reinterpret_cast<MsFn<uint32_t, const wchar_t*>>(find_windows("GetFileAttributesW"));
    wchar_t w[kPathMax];
    return name && MultiByteToWideChar(CP_UTF8, 0, name, -1, w, kPathMax) > 0 ? wide(w) : (set_error(kErrPathNotFound), kNoAttributes);
}
int SetFileAttributesW(const wchar_t* name, uint32_t) {
    char path[kVfsName];
    return to_local(name, path) && answer(attributes_of(path) != kNoAttributes, kErrFileNotFound);
}
int RemoveDirectoryW(const wchar_t* name) {
    constexpr uint32_t kErrNotEmpty = 145;
    char path[kVfsName];
    if (!to_local(name, path)) return 0;
    if (attributes_of(path) == kNoAttributes) return answer(false, kErrFileNotFound);
    folder_remove(path);
    return answer(!folder_exists(path), kErrNotEmpty);
}
int ReplaceFileW(const wchar_t* old, const wchar_t* fresh, const wchar_t* backup, uint32_t, void*, void*) {
    char a[kVfsName], b[kVfsName], c[kVfsName];
    if (!to_local(old, a) || !to_local(fresh, b) || (backup && !to_local(backup, c))) return 0;
    if (attributes_of(a) == kNoAttributes || attributes_of(b) == kNoAttributes) return answer(false, kErrFileNotFound);
    if (backup && !vfs_rename(a, c)) return answer(false, kErrAccess);
    return answer(vfs_rename(b, a), kErrAccess);
}
uint32_t GetSystemDirectoryA(char* out, uint32_t cap) {
    constexpr char kDir[] = "C:\\Windows\\System32";
    if (cap < sizeof kDir) return sizeof kDir;
    return memcpy(out, kDir, sizeof kDir), sizeof kDir - 1;
}
uint32_t FormatMessageA(uint32_t, const void*, uint32_t code, uint32_t, char* out, uint32_t cap, void*) {
    const int n = out && cap ? snprintf(out, cap, "error %u", code) : 0;
    return n > 0 && static_cast<uint32_t>(n) < cap ? static_cast<uint32_t>(n) : 0;
}

const Row kRows[] = {
    VP_ROW(GetProcessTimes), VP_ROW(GetTempPathW), VP_ROW_AS("GetTempPath2W", GetTempPathW), VP_ROW(GetFileAttributesA), VP_ROW(SetFileAttributesW),
    VP_ROW(RemoveDirectoryW), VP_ROW(ReplaceFileW), VP_ROW(GetSystemDirectoryA), VP_ROW(FormatMessageA),
    VP_ROW_AS("AreFileApisANSI", one), VP_ROW_AS("GetProcessIdOfThread", one), VP_ROW_AS("LocalFree", nothing), VP_ROW_AS("SetStdHandle", fine),
    VP_ROW_AS("SetHandleInformation", fine), VP_ROW_AS("RtlAddFunctionTable", fine), VP_ROW_AS("RtlDeleteFunctionTable", fine),
    VP_ROW_AS("CreateProcessW", refused), VP_ROW_AS("OpenProcess", refused), VP_ROW_AS("OpenThread", refused), VP_ROW_AS("GetThreadContext", bad_handle),
    VP_ROW_AS("Thread32First", no_more), VP_ROW_AS("Thread32Next", no_more), VP_ROW_AS("K32EnumProcessModules", unsupported),
    VP_ROW_AS("QueryFullProcessImageNameA", bad_handle), VP_ROW_AS("DeleteFiber", nothing), VP_ROW_AS("SHFileOperationW", one),
    VP_ROW_AS("CreateNamedPipeW", bad_pointer), VP_ROW_AS("ConnectNamedPipe", bad_handle), VP_ROW_AS("DisconnectNamedPipe", bad_handle), VP_ROW_AS("CreatePipe", refused),
    VP_ROW_AS("DeviceIoControl", unsupported), VP_ROW_AS("GetOverlappedResult", bad_handle), VP_ROW_AS("CancelIoEx", bad_handle), VP_ROW_AS("ReadDirectoryChangesW", unsupported),
    VP_ROW_AS("ReadConsoleW", bad_handle), VP_ROW_AS("WriteConsoleW", bad_handle), VP_ROW_AS("CreateHardLinkW", unsupported), VP_ROW_AS("CreateSymbolicLinkW", unsupported),
    VP_ROW_AS("GetShortPathNameW", unsupported), VP_ROW_AS("K32GetMappedFileNameW", unsupported),
    VP_ROW_AS("GetWindow", nothing), VP_ROW_AS("GetClassNameA", bad_handle), VP_ROW_AS("GetClipboardSequenceNumber", nothing), VP_ROW_AS("GetOpenClipboardWindow", nothing),
    VP_ROW_AS("GetCursorInfo", refused), VP_ROW_AS("PrintWindow", unsupported), VP_ROW_AS("GetRawInputDeviceList", nothing), VP_ROW_AS("GetRawInputDeviceInfoW", bad_handle),
    VP_ROW_AS("GetRawInputData", no_data), VP_ROW_AS("GetClassLongPtrW", nothing), VP_ROW_AS("CreateRectRgn", nothing), VP_ROW_AS("CombineRgn", nothing), VP_ROW_AS("EqualRgn", nothing),
};
const Table kTable = table_of(kRows);

}

const Table* absent_table() { return &kTable; }

}
}
