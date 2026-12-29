#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_api.h"
#include "vfs.h"

namespace {

struct File {
    char path[vp::kVfsName];
    const char* data;
    char* own;
    size_t size, room, at;
    bool writing, append, failed, end, changed;
};
File* of(FILE* f) { return reinterpret_cast<File*>(f); }

bool grow(File* f, size_t size) {
    if (size <= f->room) return true;
    const size_t room = size * 2 + 256;
    char* const p = static_cast<char*>(malloc(room));
    if (!p) return false;
    if (f->size) memcpy(p, f->data, f->size);
    free(f->own);
    f->own = p, f->data = p, f->room = room;
    return true;
}

constexpr size_t kPngHead = 33;
bool png_head(const char* path, char* out) {
    uint32_t size[2];
    if (!vp::host_asset_size(path, &size[0], &size[1])) return false;
    memcpy(out, "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16);
    for (int i = 0; i < 8; i++) out[16 + i] = static_cast<char>(size[i / 4] >> (24 - i % 4 * 8));
    memcpy(out + 24, "\x08\x06\0\0\0\0\0\0\0", 9);
    return true;
}

}

extern "C" {
FILE* fopen(const char* path, const char* mode) {
    const bool plus = strchr(mode, '+'), fresh = *mode == 'w', append = *mode == 'a';
    vp::VfsStat s;
    const bool stays = *mode == 'r' && !plus && vp::vfs_stat(path, &s) && s.disk >= 0;
    const vp::VfsFile* const there = stays || fresh ? vp::vfs_find(path) : vp::vfs_bring(path);
    size_t loaded = 0;
    char* const copy = stays ? vp::vfs_load(path, &loaded) : nullptr;
    char head[kPngHead];
    const bool picture = !there && !copy && *mode == 'r' && !plus && png_head(path, head);
    if ((!there && !copy && *mode == 'r' && !picture) || strlen(path) >= vp::kVfsName) return errno = ENOENT, nullptr;
    File* const f = static_cast<File*>(malloc(sizeof(File)));
    if (!f) return free(copy), nullptr;
    memset(f, 0, sizeof *f);
    strcpy(f->path, path);
    if (copy) f->own = copy, f->data = copy, f->size = loaded, f->room = loaded + 1;
    f->writing = fresh || append || plus;
    f->append = append;
    f->changed = fresh || (append && !there);
    if (there && !fresh) f->data = there->data, f->size = there->size;
    if (picture) {
        if (!grow(f, kPngHead)) return free(f), nullptr;
        memcpy(f->own, head, kPngHead), f->size = kPngHead;
    }
    if (f->writing && !grow(f, f->size + 1)) return free(f), nullptr;
    return reinterpret_cast<FILE*>(f);
}

size_t fread(void* out, size_t size, size_t n, FILE* h) {
    File* const f = of(h);
    if (!f || size == 0 || n == 0) return 0;
    const size_t left = f->at < f->size ? f->size - f->at : 0;
    const bool all = n <= left / size;
    const size_t take = all ? n : left / size;
    if (take) memcpy(out, f->data + f->at, take * size);
    f->at += all ? take * size : left;
    f->end = f->end || !all;
    return take;
}

size_t fwrite(const void* in, size_t size, size_t n, FILE* h) {
    File* const f = of(h);
    if (!f) return n;
    const size_t bytes = size * n;
    if (f->append) f->at = f->size;
    if (!f->writing || f->failed || !grow(f, f->at + bytes)) return f->failed = true, 0;
    if (f->at > f->size) memset(f->own + f->size, 0, f->at - f->size);
    memcpy(f->own + f->at, in, bytes);
    f->at += bytes;
    if (f->at > f->size) f->size = f->at;
    f->changed = true;
    return n;
}

int fflush(FILE* h) {
    File* const f = of(h);
    if (!f || !f->changed) return f && f->failed ? EOF : 0;
    if (f->failed || !vp::vfs_write(f->path, f->data, f->size)) return f->failed = true, EOF;
    f->changed = false;
    return 0;
}
int fclose(FILE* h) {
    if (!h) return EOF;
    const int result = fflush(h);
    free(of(h)->own);
    free(h);
    return result;
}

int fseeko(FILE* h, off_t to, int from) {
    File* const f = of(h);
    const off_t at = to + static_cast<off_t>(from == SEEK_END ? f->size : from == SEEK_CUR ? f->at : 0);
    if (at < 0) return errno = EINVAL, -1;
    f->at = static_cast<size_t>(at), f->end = false;
    return 0;
}
int fseek(FILE* h, long to, int from) { return fseeko(h, to, from); }
off_t ftello(FILE* h) { return static_cast<off_t>(of(h)->at); }
long ftell(FILE* h) { return static_cast<long>(of(h)->at); }
void rewind(FILE* h) { fseeko(h, 0, SEEK_SET), of(h)->failed = false; }
int feof(FILE* h) { return of(h)->end; }
int ferror(FILE* h) { return of(h)->failed; }

int fgetc(FILE* h) {
    unsigned char c;
    return fread(&c, 1, 1, h) == 1 ? c : EOF;
}
char* fgets(char* out, int room, FILE* h) {
    int n = 0;
    for (int c; n + 1 < room && (c = fgetc(h)) != EOF;) {
        out[n++] = static_cast<char>(c);
        if (c == '\n') break;
    }
    if (n == 0) return nullptr;
    out[n] = '\0';
    return out;
}
int fputc(int c, FILE* h) {
    const unsigned char b = static_cast<unsigned char>(c);
    return fwrite(&b, 1, 1, h) == 1 ? b : EOF;
}
int fputs(const char* s, FILE* h) {
    const size_t n = strlen(s);
    return fwrite(s, 1, n, h) == n ? 0 : EOF;
}
int vfprintf(FILE* h, const char* format, va_list args) {
    if (!h) return 0;
    char small[512];
    va_list again;
    va_copy(again, args);
    const int n = vsnprintf(small, sizeof small, format, args);
    char* big = nullptr;
    if (n >= static_cast<int>(sizeof small) && (big = static_cast<char*>(malloc(static_cast<size_t>(n) + 1))))
        vsnprintf(big, static_cast<size_t>(n) + 1, format, again);
    va_end(again);
    if (n < 0 || (n >= static_cast<int>(sizeof small) && !big)) return -1;
    const size_t wrote = fwrite(big ? big : small, 1, static_cast<size_t>(n), h);
    free(big);
    return wrote == static_cast<size_t>(n) ? n : -1;
}
int fprintf(FILE* h, const char* format, ...) {
    va_list args;
    va_start(args, format);
    const int n = vfprintf(h, format, args);
    va_end(args);
    return n;
}
int remove(const char* path) { return vp::vfs_remove(path) ? 0 : -1; }
}
