#pragma once
#include <windows.h>

#include "abi.h"
#include "image.h"
#include "thread.h"

namespace vp {
namespace pe {

constexpr uint32_t kErrNone = 0, kErrFileNotFound = 2, kErrPathNotFound = 3, kErrAccess = 5, kErrBadHandle = 6, kErrNoMemory = 8,
                   kErrNoMoreFiles = 18, kErrExists = 80, kErrBadParameter = 87, kErrTooSmall = 122,
                   kErrNotFound = 127, kErrAlreadyExists = 183, kErrEnvNotFound = 203, kErrNotSupported = 50;
constexpr uint32_t kWaitOk = 0, kWaitTimeout = 258, kWaitFailed = 0xffffffffu;
constexpr uint64_t kBadHandle = ~0ull;

inline void set_error(uint32_t e) { thread_now()->last_error = e; }
inline int answer(bool ok, uint32_t error) { return set_error(ok ? kErrNone : error), ok; }

enum class Kind : uint32_t { Event = 0x5650'0001, Mutex, Timer, Thread, File, Find, Snapshot, Mapping };
struct Object {
    Kind kind;
    uint32_t refs;
    void (*close)(Object*);
};
bool handle_add(Object* o);
Object* handle_get(void* h);
void* handle_of(const Object* o);
bool handle_drop(void* h);
template <class T> T* handle_as(void* h, Kind kind) {
    Object* const o = handle_get(h);
    return o && o->kind == kind ? static_cast<T*>(o) : nullptr;
}
template <class T> T* make_object(Kind kind) {
    T* const o = static_cast<T*>(malloc(sizeof(T)));
    if (!o) return nullptr;
    memset(static_cast<void*>(o), 0, sizeof(T));
    o->kind = kind;
    o->refs = 1;
    if (handle_add(o)) return o;
    free(o);
    return nullptr;
}

struct Module {
    const char* name;
    const char* path;
    uint8_t* base;
    uint64_t size;
    const Image* image;
    const Table* table;
    bool windows;
    const uint8_t* file = nullptr;
    size_t file_size = 0;
};
constexpr int kModules = 32;
bool module_add(const Module& m);
const Module* module_find(const char* name);
const Module* module_at(const void* address);
int module_plugins();
const Module* module_plugin(int index);
void module_note_script(const void* address);
bool module_has_script(const void* address);
void* find_row(const Table& t, const char* name);
void* find_windows(const char* name);
bool is_windows(const void* address);

constexpr char kGameDir[] = "C:\\VicePort\\";
constexpr size_t kPathMax = 260;
bool local_path(const wchar_t* path, char* out, size_t cap);

const Table* kernel_table();
const Table* sync_table();
const Table* file_table();
void files_open_game();
const Table* path_table();
const Table* shell_table();
const Table* module_table();
const Table* stdio_table();
const Table* locale_table();
const Table* ini_table();
const Table* map_table();
const Table* hash_table();
const Table* absent_table();
const Table* env_table();
const Table* outside_table();
const Table* crt_table();
const Table* misc_table();
const Table* text_table();
const Table* except_table();
const Table* vicehook_table();

void* missing_stub(const char* dll, const char* name);
void* resolve_import(const char* dll, const char* name, uint32_t ordinal);
void note_absent(const char* module, const char* name);

void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));

}
}
