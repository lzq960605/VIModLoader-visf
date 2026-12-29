#include "gamestore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_api.h"

namespace vp {
namespace {

constexpr uint32_t kPage = 0x1000, kAlign = 0x100, kHead = 24, kIndexHead = 16, kRow = 16;
constexpr uint32_t kRawPages = 16, kPhotoPages = 32, kPhoto = kPhotoPages * kPage;
constexpr uint32_t kMostTextures = 1u << 20, kMostChunks = 1u << 20;
constexpr uint32_t kZlib = 0x20u << 24, kCodecs = 0x3cu << 24, kPageMask = 0x1fffff;

constexpr uint32_t kBlock = 65535, kBlocks = (kPhoto + kBlock - 1) / kBlock, kPacked = 2 + kBlocks * 5 + kPhoto + 4;
constexpr uint32_t kGrows = (kPacked + kAlign - 1) / kAlign * kAlign - kPhoto, kPad = kPhoto + kGrows - kPacked;

struct View {
    int file = -1;
    StoreRead read;
    uint8_t* head;
    uint64_t head_size, size;
    uint64_t body, from;
    uint64_t index, index_from;
    uint32_t* photos;
    uint32_t count;
} g_view;

uint32_t word(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
void put(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
uint64_t round_up(uint64_t v, uint64_t to) { return (v + to - 1) / to * to; }

bool pc_shape(uint8_t* row) {
    const uint32_t d0 = word(row), d1 = word(row + 4), sizes = (d0 >> 28) + (d1 & 7), format = d1 >> 3 & 0x7f, layers = d1 >> 10 & 0x7ff, kind = d1 >> 21 & 3, tiles = d1 >> 24 & 15;
    if (sizes > 1 || layers || kind != 1 || tiles) return false;
    put(row, d0 & 0xfffffff), put(row + 4, 1 | format << 3 | kind << 21), put(row + 8, word(row + 8) & kPageMask);
    return true;
}

int by_page(const void* a, const void* b) { return static_cast<int>(*static_cast<const uint32_t*>(a)) - static_cast<int>(*static_cast<const uint32_t*>(b)); }

void put_chunk(uint8_t* to, uint64_t at, uint64_t page, bool photo) {
    put(to, static_cast<uint32_t>(at / kAlign) | (photo ? kZlib : 0) | static_cast<uint32_t>(page & 3) << 30);
    put(to + 4, static_cast<uint32_t>(page >> 2) | (photo ? kPad << 20 : 0));
}

struct Tables { uint8_t *chunks = nullptr, *rows = nullptr; uint32_t *starts = nullptr; ~Tables() { free(chunks), free(rows), free(starts); } };

uint32_t bytes_of(const uint8_t* row) {
    const uint32_t d0 = word(row), d1 = word(row + 4), format = d1 >> 3 & 0x7f, wide = (d0 & 0x3fff) + 1, high = (d0 >> 14 & 0x3fff) + 1;
    const bool half = format == 71 || format == 72, whole = format == 77 || format == 78 || format == 98 || format == 99;
    if ((d0 >> 28) + (d1 & 7) > 1 || (d1 >> 10 & 0x7ff) || (!half && !whole)) return 0;
    return (wide + 3) / 4 * ((high + 3) / 4) * (half ? 8 : 16);
}
uint32_t find_photos(Tables& t, uint32_t textures, uint32_t pages) {
    t.starts = static_cast<uint32_t*>(malloc((textures + 1) * sizeof(uint32_t)));
    if (!t.starts) return 0;
    for (uint32_t i = 0; i < textures; i++) t.starts[i] = (word(t.rows + i * kRow + 8) & kPageMask) << 1 | (bytes_of(t.rows + i * kRow) == kPhoto);
    t.starts[textures] = pages << 1;
    qsort(t.starts, textures, sizeof(uint32_t), &by_page);
    uint32_t n = 0;
    for (uint32_t i = 0; i < textures; i++) {
        const uint32_t page = t.starts[i] >> 1, sized = t.starts[i] & 1, next = t.starts[i + 1] >> 1;
        if (next == page + kPhotoPages || (sized && next > page + kPhotoPages)) t.starts[n++] = page;
    }
    return n;
}
template <class Place> uint32_t photos_upto(uint64_t most, Place place) {
    uint32_t low = 0, high = g_view.count;
    while (low < high) {
        const uint32_t mid = (low + high) / 2;
        if (place(mid) <= most) low = mid + 1;
        else high = mid;
    }
    return low;
}
bool is_photo(uint32_t page) {
    const uint32_t n = photos_upto(page, [](uint32_t i) { return uint64_t{g_view.photos[i]}; });
    return n && g_view.photos[n - 1] == page;
}

bool build(int file, uint64_t size, StoreRead read) {
    uint8_t head[kHead], index[kIndexHead];
    if (read(file, 0, head, sizeof head) != sizeof head || memcmp(head, "RDS5", 4)) return false;
    const uint32_t chunks = word(head + 4), index_at = word(head + 16) * kAlign;
    const uint64_t room = word(head + 8) | static_cast<uint64_t>(word(head + 12) & 0xff) << 32;
    if (chunks < 2 || chunks > kMostChunks || room > size || read(file, index_at, index, sizeof index) != sizeof index || memcmp(index, "ETPF", 4)) return false;
    const uint32_t textures = word(index + 8);
    if (!textures || textures > kMostTextures) return false;
    Tables t;
    const size_t chunk_bytes = chunks * size_t{8}, row_bytes = textures * size_t{kRow};
    t.chunks = static_cast<uint8_t*>(malloc(chunk_bytes)), t.rows = static_cast<uint8_t*>(malloc(row_bytes));
    if (!t.chunks || !t.rows || read(file, kHead, t.chunks, chunk_bytes) != static_cast<int64_t>(chunk_bytes) ||
        read(file, index_at + kIndexHead, t.rows, row_bytes) != static_cast<int64_t>(row_bytes)) return false;
    const uint64_t from = uint64_t{word(t.chunks) & 0x3ffffff} * kAlign;
    for (uint32_t i = 0; i + 1 < chunks; i++) {
        const uint32_t a = word(t.chunks + i * 8), b = word(t.chunks + i * 8 + 4);
        const uint64_t page = a >> 30 | static_cast<uint64_t>(b & 0xfffff) << 2;
        if (a & kCodecs || uint64_t{a & 0x3ffffff} * kAlign != from + page * kPage) return false;
    }
    if (from < index_at || from + room > size) return false;

    const uint32_t pages = static_cast<uint32_t>(room / kPage);
    View v;
    v.count = find_photos(t, textures, pages);
    if (!v.count) return false;
    const uint32_t most = pages / kRawPages + 2 * v.count + 2;
    const uint64_t table = round_up(kHead + most * uint64_t{8}, kPage);
    v.file = file, v.read = read, v.index = table, v.index_from = index_at, v.from = from, v.body = table + (from - index_at);
    v.head_size = table + kIndexHead + row_bytes, v.size = size - index_at + table + uint64_t{v.count} * kGrows;
    v.head = static_cast<uint8_t*>(calloc(1, v.head_size));
    if (!v.head) return false;
    uint8_t* out = v.head + kHead;
    uint32_t next = 0, made = 0;
    for (uint32_t page = 0; page < pages;) {
        const bool photo = next < v.count && t.starts[next] == page;
        const uint32_t stop = next < v.count ? t.starts[next] : pages;
        put_chunk(out + made++ * 8, v.body + uint64_t{page} * kPage + uint64_t{next} * kGrows, page, photo);
        if (photo) page += kPhotoPages, next++;
        else page = page + kRawPages < stop ? page + kRawPages : stop;
    }
    put_chunk(out + made++ * 8, v.body + uint64_t{pages} * kPage + uint64_t{next} * kGrows, pages, false);
    memcpy(v.head, head, kHead), put(v.head + 4, made), put(v.head + 16, static_cast<uint32_t>(table / kAlign));
    uint32_t told = 0;
    v.photos = t.starts, t.starts = nullptr;
    g_view = v;
    for (uint32_t i = 0; i < textures; i++) {
        uint8_t* const row = t.rows + i * kRow;
        if (!is_photo(word(row + 8) & kPageMask)) continue;
        const uint32_t was[2] = {word(row), word(row + 4)};
        const bool same = pc_shape(row);
        if (told >= 4) continue;
        char line[120];
        snprintf(line, sizeof line, "[fotos] ficha %08x %08x -> %s%08x %08x", was[0], was[1], same ? "" : "sin cambiar ", word(row), word(row + 4));
        host_log(line), told++;
    }
    memcpy(v.head + table, index, kIndexHead), memcpy(v.head + table + kIndexHead, t.rows, row_bytes);
    return true;
}

uint64_t place_of(uint32_t photo) { return g_view.body + uint64_t{g_view.photos[photo]} * kPage + uint64_t{photo} * kGrows; }

uint32_t adler(const uint8_t* p, uint32_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        const uint32_t some = n < 5552 ? n : 5552;
        for (uint32_t i = 0; i < some; i++) a += p[i], b += a;
        a %= 65521, b %= 65521, p += some, n -= some;
    }
    return b << 16 | a;
}
uint8_t* pack(const View& v, uint32_t photo) {
    uint8_t* const out = static_cast<uint8_t*>(calloc(1, kPhoto + kGrows));
    uint8_t* const raw = out ? static_cast<uint8_t*>(malloc(kPhoto)) : nullptr;
    if (!raw || v.read(v.file, v.from + uint64_t{v.photos[photo]} * kPage, raw, kPhoto) != static_cast<int64_t>(kPhoto)) return free(raw), free(out), nullptr;
    uint8_t* p = out;
    *p++ = 0x78, *p++ = 0x01;
    for (uint32_t at = 0; at < kPhoto; at += kBlock) {
        const uint32_t n = kPhoto - at < kBlock ? kPhoto - at : kBlock;
        *p++ = at + n == kPhoto, *p++ = static_cast<uint8_t>(n), *p++ = static_cast<uint8_t>(n >> 8), *p++ = static_cast<uint8_t>(~n), *p++ = static_cast<uint8_t>(~n >> 8);
        memcpy(p, raw + at, n), p += n;
    }
    const uint32_t sum = adler(raw, kPhoto);
    for (int i = 3; i >= 0; i--) *p++ = static_cast<uint8_t>(sum >> 8 * i);
    free(raw);
    return out;
}

size_t piece(uint64_t at, uint8_t* out, size_t n) {
    const View& v = g_view;
    const auto upto = [&](uint64_t end) { return n < end - at ? n : static_cast<size_t>(end - at); };
    if (at < v.head_size) {
        const size_t some = upto(v.head_size);
        return memcpy(out, v.head + at, some), some;
    }
    const uint32_t low = photos_upto(at, &place_of);
    if (low && at < place_of(low - 1) + kPhoto + kGrows) {
        const uint64_t start = place_of(low - 1);
        uint8_t* const whole = pack(v, low - 1);
        if (!whole) return 0;
        const size_t some = upto(start + kPhoto + kGrows);
        return memcpy(out, whole + (at - start), some), free(whole), some;
    }
    const size_t some = upto(low < v.count ? place_of(low) : v.size);
    const uint64_t there = at - uint64_t{low} * kGrows - v.index + v.index_from;
    return v.read(v.file, there, out, some) == static_cast<int64_t>(some) ? some : 0;
}

int g_tried = -1;
bool g_building;

}

bool gamestore_has(int file) { return file >= 0 && g_view.file == file; }

uint64_t gamestore_open(int file, uint64_t size, StoreRead read) {
    if (gamestore_has(file)) return g_view.size;
    while (g_building && host_wait(0)) {}
    if (gamestore_has(file)) return g_view.size;
    if (g_tried == file) return size;
    g_tried = file, g_building = true;
    const bool built = build(file, size, read);
    g_building = false;
    if (!built) return size;
    char line[100];
    snprintf(line, sizeof line, "[fotos] almacen del juego con forma de PC: %u fotos en trozos zlib", g_view.count);
    host_log(line);
    return g_view.size;
}
int64_t gamestore_read(int file, uint64_t at, void* out, size_t n) {
    if (!gamestore_has(file)) return -1;
    if (at >= g_view.size) return 0;
    if (n > g_view.size - at) n = static_cast<size_t>(g_view.size - at);
    for (size_t done = 0; done < n;) {
        const size_t some = piece(at + done, static_cast<uint8_t*>(out) + done, n - done);
        if (!some) return -1;
        done += some;
    }
    return static_cast<int64_t>(n);
}
void gamestore_reset() { free(g_view.head), free(g_view.photos), g_view = View{}, g_tried = -1, g_building = false; }

}
