#include <stdlib.h>

#include "win_crt.h"

namespace vp {
namespace pe {
namespace {

constexpr int kEnd = -1, kNoEntry = 2, kInvalid = 22;
constexpr uint32_t kRead = 0x80000000u, kWrite = 0x40000000u;
constexpr uint32_t kRoom = 4096;

template <class F> F windows_fn(const char* name) { return reinterpret_cast<F>(find_windows(name)); }
uint32_t pull(void* h, void* out, uint32_t n) {
    static const auto fn = windows_fn<MsFn<int, void*, void*, uint32_t, uint32_t*, void*>>("ReadFile");
    uint32_t done = 0;
    return fn(h, out, n, &done, nullptr) ? done : 0;
}
bool push(void* h, const void* p, uint32_t n) {
    static const auto fn = windows_fn<MsFn<int, void*, const void*, uint32_t, uint32_t*, void*>>("WriteFile");
    uint32_t done = 0;
    return fn(h, p, n, &done, nullptr) && done == n;
}
bool move_to(void* h, int64_t by, int64_t* now, uint32_t from) {
    static const auto fn = windows_fn<MsFn<int, void*, int64_t, int64_t*, uint32_t>>("SetFilePointerEx");
    return fn(h, by, now, from) != 0;
}

struct Stream {
    void* h;
    bool reads, writes, text, appends, ended, failed, dirty;
    int back;
    uint32_t at, size;
    uint8_t room[kRoom];
};
Stream* g_console[3];
Stream* console(uint32_t i) {
    if (i > 2) return nullptr;
    if (!g_console[i] && (g_console[i] = static_cast<Stream*>(calloc(1, sizeof(Stream))))) g_console[i]->back = kEnd, g_console[i]->ended = i == 0;
    return g_console[i];
}

bool settle(Stream* f) {
    if (!f->dirty) return true;
    const uint32_t n = f->size;
    f->dirty = false, f->at = f->size = 0;
    if (f->appends) move_to(f->h, 0, nullptr, 2);
    return push(f->h, f->room, n) || (f->failed = true, false);
}
void forget_read(Stream* f) {
    if (f->dirty) return;
    if (f->size > f->at) move_to(f->h, static_cast<int64_t>(f->at) - f->size, nullptr, 1);
    f->at = f->size = 0;
}
int raw(Stream* f) {
    if (f->at == f->size) {
        f->at = 0, f->size = pull(f->h, f->room, kRoom);
        if (!f->size) return kEnd;
    }
    return f->room[f->at++];
}
int get(Stream* f) {
    if (!f || !f->h || !f->reads) return kEnd;
    if (f->back != kEnd) { const int c = f->back; return f->back = kEnd, c; }
    if (!settle(f)) return kEnd;
    int c = raw(f);
    if (f->text && c == '\r') {
        c = raw(f);
        if (c != '\n') { if (c != kEnd) f->at--; c = '\r'; }
    }
    if (c == kEnd) f->ended = true;
    return c;
}
bool put_raw(Stream* f, char c) {
    if (f->size == kRoom && !settle(f)) return false;
    f->dirty = true;
    return f->room[f->size++] = static_cast<uint8_t>(c), true;
}
bool put(Stream* f, const char* p, uint64_t n) {
    if (!f) return false;
    if (!f->h) return crt_say(p, n), true;
    if (!f->writes) return f->failed = true, false;
    f->back = kEnd, forget_read(f);
    for (uint64_t i = 0; i < n; i++)
        if ((f->text && p[i] == '\n' && !put_raw(f, '\r')) || !put_raw(f, p[i])) return false;
    return true;
}

template <class C> Stream* open(const wchar_t* path, const C* mode) {
    static const auto create = windows_fn<MsFn<void*, const wchar_t*, uint32_t, uint32_t, void*, uint32_t, uint32_t, void*>>("CreateFileW");
    if (!path || !mode) return *crt_errno() = kInvalid, nullptr;
    while (*mode == ' ') mode++;
    const char first = static_cast<char>(*mode);
    bool both = false, binary = false, only_new = false;
    for (const C* m = first ? mode + 1 : mode; *m && *m != ','; m++) both = both || *m == '+', binary = binary || *m == 'b', only_new = only_new || *m == 'x';
    if (first != 'r' && first != 'w' && first != 'a') return *crt_errno() = kInvalid, nullptr;
    Stream* const f = static_cast<Stream*>(calloc(1, sizeof(Stream)));
    if (!f) return nullptr;
    f->reads = first == 'r' || both, f->writes = first != 'r' || both, f->appends = first == 'a', f->text = !binary, f->back = kEnd;
    f->h = create(path, (f->reads ? kRead : 0) | (f->writes ? kWrite : 0), 3, nullptr, first == 'r' ? 3 : first == 'a' ? 4 : only_new ? 1 : 2, 0x80, nullptr);
    if (reinterpret_cast<uint64_t>(f->h) == kBadHandle) return free(f), *crt_errno() = kNoEntry, nullptr;
    if (f->appends) move_to(f->h, 0, nullptr, 2);
    return f;
}
bool widen(const char* s, wchar_t (&out)[kPathMax * 2]) { return s && MultiByteToWideChar(CP_UTF8, 0, s, -1, out, kPathMax * 2) > 0; }
Stream* f_open(const char* path, const char* mode) {
    wchar_t w[kPathMax * 2];
    return widen(path, w) ? open(w, mode) : (*crt_errno() = kInvalid, nullptr);
}
Stream* f_open_share(const char* path, const char* mode, int) { return f_open(path, mode); }
Stream* f_wopen(const wchar_t* path, const wchar_t* mode) { return open(path, mode); }
Stream* f_wopen_share(const wchar_t* path, const wchar_t* mode, int) { return open(path, mode); }
int f_open_s(Stream** out, const char* path, const char* mode) { return !out ? kInvalid : (*out = f_open(path, mode)) ? 0 : *crt_errno(); }
int f_wopen_s(Stream** out, const wchar_t* path, const wchar_t* mode) { return !out ? kInvalid : (*out = open(path, mode)) ? 0 : *crt_errno(); }
int f_flush(Stream* f) { return !f || !f->h || settle(f) ? 0 : kEnd; }
int f_close(Stream* f) {
    if (!f) return kEnd;
    if (!f->h) return 0;
    const bool good = settle(f);
    handle_drop(f->h), free(f);
    return good ? 0 : kEnd;
}

uint64_t f_read(void* out, uint64_t size, uint64_t n, Stream* f) {
    if (!f || !size || !n || n > ~0ull / size) return 0;
    uint8_t* const to = static_cast<uint8_t*>(out);
    const uint64_t want = size * n;
    uint64_t got = 0;
    while (got < want) {
        if (!f->text && f->h && f->reads && f->back == kEnd && !f->dirty && f->at == f->size && want - got >= kRoom) {
            const uint32_t part = pull(f->h, to + got, want - got > 0x40000000 ? 0x40000000 : static_cast<uint32_t>(want - got));
            if (!part) { f->ended = true; break; }
            got += part;
            continue;
        }
        const int c = get(f);
        if (c == kEnd) break;
        to[got++] = static_cast<uint8_t>(c);
    }
    return got / size;
}
uint64_t f_write(const void* p, uint64_t size, uint64_t n, Stream* f) { return size && n <= ~0ull / size && put(f, static_cast<const char*>(p), size * n) ? n : 0; }
int f_getc(Stream* f) { return get(f); }
int f_putc(int c, Stream* f) { const char one = static_cast<char>(c); return put(f, &one, 1) ? c & 0xff : kEnd; }
int f_ungetc(int c, Stream* f) { return c == kEnd || !f ? kEnd : (f->ended = false, f->back = c & 0xff); }
int f_puts(const char* s, Stream* f) { return put(f, s, strlen(s)) ? 0 : kEnd; }
int f_put_line(const char* s) { return crt_say(s, strlen(s)), 0; }
int f_put_char(int c) { return c; }
char* f_gets(char* out, int cap, Stream* f) {
    int n = 0;
    for (int c; n + 1 < cap && (c = get(f)) != kEnd;)
        if ((out[n++] = static_cast<char>(c)) == '\n') break;
    return n ? out[n] = 0, out : nullptr;
}
int64_t f_tell(Stream* f) {
    int64_t now;
    if (!f || !f->h || !settle(f) || !move_to(f->h, 0, &now, 1)) return -1;
    return now - (f->size - f->at) - (f->back != kEnd);
}
int f_seek(Stream* f, int64_t by, int from) {
    if (!f || !f->h || from < 0 || from > 2) return kEnd;
    if (from == 1 && f->back != kEnd) by--;
    f->back = kEnd, settle(f), forget_read(f), f->ended = false;
    return move_to(f->h, by, nullptr, static_cast<uint32_t>(from)) ? 0 : kEnd;
}
int f_seek_short(Stream* f, int by, int from) { return f_seek(f, by, from); }
int f_tell_short(Stream* f) { return static_cast<int>(f_tell(f)); }
void f_rewind(Stream* f) { if (f) f_seek(f, 0, 0), f->failed = false; }
int f_getpos(Stream* f, int64_t* at) { return at && (*at = f_tell(f)) >= 0 ? 0 : kEnd; }
int f_setpos(Stream* f, const int64_t* at) { return at ? f_seek(f, *at, 0) : kEnd; }
int f_ended(Stream* f) { return f && f->ended; }
int f_failed(Stream* f) { return f && f->failed; }
void f_clear(Stream* f) { if (f) f->ended = f->failed = false; }
int f_buffer(Stream*, char*, int, uint64_t) { return 0; }
void f_lock(Stream*) {}

int removes(const wchar_t* path) {
    static const auto fn = windows_fn<MsFn<int, const wchar_t*>>("DeleteFileW");
    return path && fn(path) ? 0 : (*crt_errno() = kNoEntry, kEnd);
}
int removes_plain(const char* path) { wchar_t w[kPathMax * 2]; return removes(widen(path, w) ? w : nullptr); }
int makes(const wchar_t* path) {
    static const auto fn = windows_fn<MsFn<int, const wchar_t*, void*>>("CreateDirectoryW");
    return path && fn(path, nullptr) ? 0 : (*crt_errno() = 17, kEnd);
}
int makes_plain(const char* path) { wchar_t w[kPathMax * 2]; return makes(widen(path, w) ? w : nullptr); }
int access(const wchar_t* path, int) {
    static const auto fn = windows_fn<MsFn<uint32_t, const wchar_t*>>("GetFileAttributesW");
    return path && fn(path) != ~0u ? 0 : (*crt_errno() = kNoEntry, kEnd);
}
int access_plain(const char* path, int how) { wchar_t w[kPathMax * 2]; return access(widen(path, w) ? w : nullptr, how); }

struct Text {
    char* p = nullptr;
    uint64_t n = 0;
    Text(const char* format, const uint64_t* args, bool wide) {
        n = crt_print(nullptr, 0, format, args, wide);
        p = static_cast<char*>(malloc(n + 1));
        if (p) crt_print(p, n + 1, format, args, wide);
    }
    ~Text() { free(p); }
    Text(const Text&) = delete;
    Text& operator=(const Text&) = delete;
};
int f_printf(uint64_t, Stream* f, const char* format, void*, const uint64_t* args) {
    if (!f || !format) return -1;
    const Text t(format, args, false);
    return t.p && put(f, t.p, t.n) ? static_cast<int>(t.n) : -1;
}
char* narrow(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    char* const p = n > 0 ? static_cast<char*>(malloc(static_cast<size_t>(n))) : nullptr;
    if (p) WideCharToMultiByte(CP_UTF8, 0, w, -1, p, n, nullptr, nullptr);
    return p;
}
int f_wprintf(uint64_t, Stream* f, const wchar_t* format, void*, const uint64_t* args) {
    char* const plain = f && format ? narrow(format) : nullptr;
    if (!plain) return -1;
    const Text t(plain, args, true);
    free(plain);
    return t.p && put(f, t.p, t.n) ? static_cast<int>(t.n) : -1;
}
int64_t wide_print(wchar_t* out, uint64_t cap, const wchar_t* format, const uint64_t* args) {
    char* const plain = format ? narrow(format) : nullptr;
    if (!plain) return -1;
    const Text t(plain, args, true);
    free(plain);
    if (!t.p) return -1;
    const int n = MultiByteToWideChar(CP_UTF8, 0, t.p, -1, nullptr, 0);
    if (n <= 0) return -1;
    if (!out || !cap) return n - 1;
    if (static_cast<uint64_t>(n) <= cap) return MultiByteToWideChar(CP_UTF8, 0, t.p, -1, out, n), n - 1;
    wchar_t* const all = static_cast<wchar_t*>(malloc(static_cast<size_t>(n) * sizeof(wchar_t)));
    if (!all) return -1;
    MultiByteToWideChar(CP_UTF8, 0, t.p, -1, all, n);
    memcpy(out, all, (cap - 1) * sizeof(wchar_t)), out[cap - 1] = 0;
    return free(all), n - 1;
}
int c_vswprintf(uint64_t options, wchar_t* out, uint64_t cap, const wchar_t* format, void*, const uint64_t* args) {
    constexpr uint64_t kStandard = 2;
    const int64_t n = wide_print(out, cap, format, args);
    return n < 0 || !out || !cap || static_cast<uint64_t>(n) < cap || options & kStandard ? static_cast<int>(n) : -1;
}
int c_vswprintf_s(uint64_t, wchar_t* out, uint64_t cap, const wchar_t* format, void*, const uint64_t* args) {
    if (!out || !cap) return *crt_errno() = kInvalid, -1;
    const int64_t n = wide_print(out, cap, format, args);
    return n >= 0 && static_cast<uint64_t>(n) < cap ? static_cast<int>(n) : (out[0] = 0, -1);
}
int c_vsnwprintf_s(uint64_t, wchar_t* out, uint64_t cap, uint64_t most, const wchar_t* format, void*, const uint64_t* args) {
    if (!out || !cap) return *crt_errno() = kInvalid, -1;
    const uint64_t room = most < cap ? most + 1 : cap;
    const int64_t n = wide_print(out, room, format, args);
    return n >= 0 && static_cast<uint64_t>(n) < room ? static_cast<int>(n) : -1;
}

const Row kRows[] = {
    VP_ROW_AS("__acrt_iob_func", console), VP_ROW_AS("fopen", f_open), VP_ROW_AS("fopen_s", f_open_s), VP_ROW_AS("_fsopen", f_open_share),
    VP_ROW_AS("_wfopen", f_wopen), VP_ROW_AS("_wfopen_s", f_wopen_s), VP_ROW_AS("_wfsopen", f_wopen_share), VP_ROW_AS("fclose", f_close), VP_ROW_AS("fflush", f_flush),
    VP_ROW_AS("fread", f_read), VP_ROW_AS("fwrite", f_write), VP_ROW_AS("fgetc", f_getc), VP_ROW_AS("getc", f_getc), VP_ROW_AS("fputc", f_putc), VP_ROW_AS("putc", f_putc),
    VP_ROW_AS("ungetc", f_ungetc), VP_ROW_AS("fputs", f_puts), VP_ROW_AS("puts", f_put_line), VP_ROW_AS("putchar", f_put_char), VP_ROW_AS("fgets", f_gets),
    VP_ROW_AS("fseek", f_seek_short), VP_ROW_AS("_fseeki64", f_seek), VP_ROW_AS("ftell", f_tell_short), VP_ROW_AS("_ftelli64", f_tell), VP_ROW_AS("rewind", f_rewind),
    VP_ROW_AS("fgetpos", f_getpos), VP_ROW_AS("fsetpos", f_setpos), VP_ROW_AS("feof", f_ended), VP_ROW_AS("ferror", f_failed), VP_ROW_AS("clearerr", f_clear), VP_ROW_AS("setvbuf", f_buffer),
    VP_ROW_AS("_lock_file", f_lock), VP_ROW_AS("_unlock_file", f_lock),
    VP_ROW_AS("remove", removes_plain), VP_ROW_AS("_unlink", removes_plain), VP_ROW_AS("_wremove", removes), VP_ROW_AS("_wunlink", removes), VP_ROW_AS("_mkdir", makes_plain), VP_ROW_AS("_wmkdir", makes),
    VP_ROW_AS("_access", access_plain), VP_ROW_AS("_waccess", access),
    VP_ROW_AS("__stdio_common_vfprintf", f_printf), VP_ROW_AS("__stdio_common_vfprintf_s", f_printf), VP_ROW_AS("__stdio_common_vfwprintf", f_wprintf),
    VP_ROW_AS("__stdio_common_vswprintf", c_vswprintf), VP_ROW_AS("__stdio_common_vswprintf_s", c_vswprintf_s), VP_ROW_AS("__stdio_common_vsnwprintf_s", c_vsnwprintf_s),
};
const Table kTable = table_of(kRows);

}

const Table* crt_file_table() { return &kTable; }

}
}
