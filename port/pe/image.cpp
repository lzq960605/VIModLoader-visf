#include "image.h"

#include <string.h>

namespace vp {
namespace pe {
namespace {

constexpr uint16_t kMz = 0x5a4d, kAmd64 = 0x8664, kPe32Plus = 0x20b;
constexpr uint32_t kPeSignature = 0x4550;
constexpr size_t kCoffSize = 24, kSectionSize = 40, kDirectoryAt = 112, kImportSize = 20, kExportSize = 40, kTlsSize = 40;
enum Directory { kExports = 0, kImports = 1, kExceptions = 3, kRelocs = 5, kTls = 9 };
constexpr uint16_t kRelocNone = 0, kRelocDir64 = 10;
constexpr uint64_t kByOrdinal = 1ull << 63;

struct Section { char name[8]; uint32_t virtual_size, at, raw_size, raw_at; uint8_t rest[16]; };
struct Dir { uint32_t at, size; };
struct Headers {
    uint32_t image_size, header_size, entry, optional_at, section_at;
    uint16_t sections;
    uint64_t preferred;
    uint32_t directories;
};

template <class T> bool take(const uint8_t* from, size_t size, size_t at, T* out) {
    if (at > size || size - at < sizeof(T)) return false;
    memcpy(out, from + at, sizeof(T));
    return true;
}

Status read_headers(const uint8_t* file, size_t size, Headers* h) {
    uint16_t mz, machine, magic, optional_size;
    uint32_t pe, signature;
    if (!take(file, size, 0, &mz) || mz != kMz || !take(file, size, 0x3c, &pe)) return Status::NotPe;
    if (!take(file, size, pe, &signature) || signature != kPeSignature) return Status::NotPe;
    if (!take(file, size, size_t{pe} + 4, &machine) || machine != kAmd64) return Status::NotX64;
    const size_t opt = size_t{pe} + kCoffSize;
    if (!take(file, size, opt, &magic) || magic != kPe32Plus) return Status::NotX64;
    const bool ok = take(file, size, size_t{pe} + 6, &h->sections) && take(file, size, size_t{pe} + 20, &optional_size) &&
                    take(file, size, opt + 16, &h->entry) && take(file, size, opt + 24, &h->preferred) &&
                    take(file, size, opt + 56, &h->image_size) && take(file, size, opt + 60, &h->header_size) &&
                    take(file, size, opt + 108, &h->directories);
    if (!ok) return Status::NotPe;
    h->optional_at = static_cast<uint32_t>(opt);
    h->section_at = static_cast<uint32_t>(opt + optional_size);
    return h->header_size <= size && h->header_size <= h->image_size ? Status::Ok : Status::NotPe;
}

template <class T> T* inside(const Image& m, uint64_t at, uint64_t count = 1) {
    if (at >= m.size || count > (m.size - at) / sizeof(T)) return nullptr;
    return reinterpret_cast<T*>(m.base + at);
}
const char* text_at(const Image& m, uint64_t at) {
    return at < m.size && memchr(m.base + at, 0, m.size - at) ? reinterpret_cast<const char*>(m.base + at) : nullptr;
}

Dir directory(const uint8_t* file, size_t size, const Headers& h, Directory d) {
    Dir out{};
    if (d < static_cast<int>(h.directories)) take(file, size, h.optional_at + kDirectoryAt + 8 * size_t(d), &out);
    return out;
}

Status copy_sections(const uint8_t* file, size_t size, const Headers& h, const Image& m) {
    memset(m.base, 0, m.size);
    memcpy(m.base, file, h.header_size);
    for (int i = 0; i < h.sections; i++) {
        Section s;
        if (!take(file, size, h.section_at + kSectionSize * size_t(i), &s)) return Status::BadSection;
        const uint32_t n = s.virtual_size && s.virtual_size < s.raw_size ? s.virtual_size : s.raw_size;
        if (n == 0) continue;
        if (s.raw_at > size || size - s.raw_at < n || !inside<uint8_t>(m, s.at, n)) return Status::BadSection;
        memcpy(m.base + s.at, file + s.raw_at, n);
    }
    return Status::Ok;
}

Status relocate(const Image& m, Dir d, uint64_t preferred) {
    const uint64_t delta = reinterpret_cast<uint64_t>(m.base) - preferred;
    if (d.size && !inside<uint8_t>(m, d.at, d.size)) return Status::BadReloc;
    for (uint32_t at = 0; d.size - at >= 8;) {
        uint32_t page, bytes;
        memcpy(&page, m.base + d.at + at, 4);
        memcpy(&bytes, m.base + d.at + at + 4, 4);
        if (bytes < 8 || bytes > d.size - at) return Status::BadReloc;
        for (uint32_t i = 8; i + 2 <= bytes; i += 2) {
            uint16_t row;
            memcpy(&row, m.base + d.at + at + i, 2);
            const uint16_t kind = row >> 12;
            if (kind == kRelocNone) continue;
            uint8_t* const where = inside<uint8_t>(m, uint64_t{page} + (row & 0xfff), 8);
            if (kind != kRelocDir64 || !where) return Status::BadReloc;
            uint64_t v;
            memcpy(&v, where, 8);
            v += delta;
            memcpy(where, &v, 8);
        }
        at += bytes;
    }
    return Status::Ok;
}

Status bind_library(const Image& m, uint32_t names, uint32_t slots, const char* dll, Resolve resolve) {
    for (uint64_t i = 0;; i++) {
        const uint64_t* const row = inside<uint64_t>(m, names + 8 * i);
        uint64_t* const slot = inside<uint64_t>(m, slots + 8 * i);
        if (!row || !slot) return Status::BadImport;
        if (*row == 0) return Status::Ok;
        const bool numbered = *row & kByOrdinal;
        const char* const name = numbered ? nullptr : text_at(m, *row + 2);
        if (!numbered && !name) return Status::BadImport;
        void* const fn = resolve(dll, name, numbered ? static_cast<uint32_t>(*row & 0xffff) : 0);
        if (!fn) return Status::BadImport;
        *slot = reinterpret_cast<uint64_t>(fn);
    }
}

Status bind_imports(const Image& m, Dir d, Resolve resolve) {
    if (d.size == 0) return Status::Ok;
    for (uint64_t at = d.at;; at += kImportSize) {
        const uint32_t* const row = inside<uint32_t>(m, at, kImportSize / 4);
        if (!row) return Status::BadImport;
        const uint32_t names = row[0], dll_at = row[3], slots = row[4];
        if (dll_at == 0) return Status::Ok;
        const char* const dll = text_at(m, dll_at);
        if (!dll) return Status::BadImport;
        const Status s = bind_library(m, names ? names : slots, slots, dll, resolve);
        if (s != Status::Ok) return s;
    }
}

Status read_tls(Image* m, Dir d) {
    if (d.size == 0) return Status::Ok;
    const uint64_t* const t = inside<uint64_t>(*m, d.at, kTlsSize / 8);
    if (!t || t[1] < t[0] || !m->holds(t[2])) return Status::BadTls;
    m->tls_size = t[1] - t[0];
    if (m->tls_size && (!m->holds(t[0]) || !m->holds(t[1] - 1))) return Status::BadTls;
    m->tls_data = reinterpret_cast<const uint8_t*>(t[0]);
    m->tls_index = reinterpret_cast<uint32_t*>(t[2]);
    m->tls_callbacks = m->holds(t[3]) ? reinterpret_cast<void* const*>(t[3]) : nullptr;
    m->tls_zero = static_cast<uint32_t>(t[4]);
    return Status::Ok;
}

size_t place_in_file(const uint8_t* file, size_t size, const Headers& h, uint32_t at) {
    for (int i = 0; i < h.sections; i++) {
        Section s;
        if (!take(file, size, h.section_at + kSectionSize * size_t(i), &s)) break;
        if (at >= s.at && at - s.at < s.raw_size) return size_t{s.raw_at} + (at - s.at);
    }
    return size;
}

}

const char* status_name(Status s) {
    static const char* const kNames[] = {"bien", "no es una DLL", "no es de x86-64", "no cabe", "seccion mala",
                                         "relocacion mala", "import malo", "TLS malo"};
    return kNames[static_cast<int>(s)];
}

uint32_t image_room(const uint8_t* file, size_t size) {
    Headers h{};
    return read_headers(file, size, &h) == Status::Ok ? h.image_size : 0;
}

static Status finish_image(const uint8_t* file, size_t size, const Headers& h, Image m, Resolve resolve, Image* out) {
    Status s = relocate(m, directory(file, size, h, kRelocs), h.preferred);
    if (s == Status::Ok) s = bind_imports(m, directory(file, size, h, kImports), resolve);
    if (s == Status::Ok) s = read_tls(&m, directory(file, size, h, kTls));
    if (s != Status::Ok) return s;
    const Dir rows = directory(file, size, h, kExceptions), exports = directory(file, size, h, kExports);
    if (rows.size && inside<uint8_t>(m, rows.at, rows.size)) {
        m.functions = reinterpret_cast<const FunctionRow*>(m.base + rows.at);
        m.function_count = rows.size / sizeof(FunctionRow);
    }
    m.exports_at = exports.at, m.exports_size = exports.size;
    m.entry = h.entry ? inside<uint8_t>(m, h.entry) : nullptr;
    *out = m;
    return Status::Ok;
}

Status image_load(const uint8_t* file, size_t size, uint8_t* room, size_t room_size, Resolve resolve, Image* out) {
    Headers h{};
    Status s = read_headers(file, size, &h);
    if (s != Status::Ok) return s;
    if (h.image_size > room_size) return Status::NoRoom;
    Image m{};
    m.base = room;
    m.size = h.image_size;
    s = copy_sections(file, size, h, m);
    return s == Status::Ok ? finish_image(file, size, h, m, resolve, out) : s;
}

Status image_adopt(uint8_t* base, size_t size, Resolve resolve, Image* out) {
    Headers h{};
    const Status s = read_headers(base, size, &h);
    if (s != Status::Ok) return s;
    if (h.image_size != size) return Status::NoRoom;
    Image m{};
    m.base = base;
    m.size = h.image_size;
    return finish_image(base, size, h, m, resolve, out);
}

void* image_export(const Image& m, const char* name) {
    const uint32_t* const e = m.exports_size ? inside<uint32_t>(m, m.exports_at, kExportSize / 4) : nullptr;
    if (!e) return nullptr;
    const uint32_t functions = e[5], count = e[6];
    const uint32_t* const names = inside<uint32_t>(m, e[8], count);
    const uint16_t* const numbers = inside<uint16_t>(m, e[9], count);
    const uint32_t* const code = inside<uint32_t>(m, e[7], functions);
    if (!names || !numbers || !code) return nullptr;
    for (uint32_t i = 0; i < count; i++) {
        const char* const n = text_at(m, names[i]);
        if (n && !strcmp(n, name) && numbers[i] < functions) return inside<uint8_t>(m, code[numbers[i]]);
    }
    return nullptr;
}

bool file_exports(const uint8_t* file, size_t size, const char* name) {
    Headers h{};
    uint32_t e[kExportSize / 4], at;
    if (read_headers(file, size, &h) != Status::Ok) return false;
    const Dir d = directory(file, size, h, kExports);
    if (d.size == 0 || !take(file, size, place_in_file(file, size, h, d.at), &e)) return false;
    const size_t names = place_in_file(file, size, h, e[8]), n = strlen(name) + 1;
    for (uint32_t i = 0; i < e[6] && take(file, size, names + 4 * size_t{i}, &at); i++) {
        const size_t text = place_in_file(file, size, h, at);
        if (text < size && size - text >= n && !memcmp(file + text, name, n)) return true;
    }
    return false;
}

}
}
