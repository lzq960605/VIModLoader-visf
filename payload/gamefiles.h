#pragma once
#include "modfolder.h"

#define STORE_PAGE 0x1000u
#define STORE_CHUNK 0x10000u
#define STORE_MOST 0x200000u

struct Store { uint32_t textures; uint64_t tables, body, size; uint8_t* order; const char* wrong; };

static uint8_t store_kind(uint32_t shape) {
    const uint32_t format = (shape & 0x3ff) >> 3, tiles = shape >> 24 & 15;
    if (tiles) return BLOCKS_SAME;
    if ((format >= 70 && format <= 72) || (format >= 79 && format <= 81)) return BLOCKS_OF_8;
    return (format >= 73 && format <= 78) || (format >= 82 && format <= 84) || (format >= 94 && format <= 99) ? BLOCKS_OF_16 : BLOCKS_SAME;
}
static uint32_t store_word(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

static struct Store store_read(int fd, uint64_t size) {
    struct Store s = {.size = size & ~(uint64_t)(STORE_PAGE - 1)};
    uint8_t head[16];
    if (read_at(fd, head, sizeof head, 0)) return s.wrong = "no se lee", s;
    s.textures = store_word(head + 8), s.tables = 16 + (uint64_t)s.textures * 24 + store_word(head + 12);
    if (!s.textures || s.textures > STORE_MOST || s.tables >= s.size) return s.wrong = "su tabla no cabe", s;
    uint8_t* const rows = malloc((size_t)s.textures * 16);
    if (!rows || read_at(fd, rows, (size_t)s.textures * 16, 16)) return free(rows), s.wrong = "su tabla no se lee", s;
    uint64_t low = UINT64_MAX, high = 0;
    for (uint32_t i = 0; i < s.textures; i++) {
        const uint64_t at = (uint64_t)(store_word(rows + i * 16 + 8) & 0x1fffff) * STORE_PAGE;
        low = at < low ? at : low, high = at > high ? at : high;
    }
    s.body = low ? 0 : (s.tables + STORE_PAGE - 1) & ~(uint64_t)(STORE_PAGE - 1);
    if ((low && low < s.tables) || s.body + high >= s.size) return free(rows), s.wrong = "sus posiciones no cuadran", s;
    enum { STARTS = 0x80 };
    const uint32_t pages = (uint32_t)(s.size / STORE_PAGE);
    if (!(s.order = calloc(1, pages))) return free(rows), s.wrong = "sin memoria", s;
    for (uint32_t i = 0; i < s.textures; i++) s.order[s.body / STORE_PAGE + (store_word(rows + i * 16 + 8) & 0x1fffff)] = STARTS | store_kind(store_word(rows + i * 16 + 4));
    for (uint32_t p = 0, now = BLOCKS_SAME; p < pages; p++) s.order[p] = (uint8_t)(now = s.order[p] & STARTS ? s.order[p] & ~(uint32_t)STARTS : now);
    free(rows);
    return s;
}

static uint8_t* store_front(const struct Store* s, uint32_t* size) {
    const uint64_t room = s->size - s->body;
    const uint32_t entries = (uint32_t)((room + STORE_CHUNK - 1) / STORE_CHUNK) + 1;
    *size = (24 + entries * 8 + STORE_PAGE - 1) & ~(STORE_PAGE - 1);
    uint8_t* const front = calloc(1, *size);
    if (!front) return 0;
    const uint32_t head[] = {entries, (uint32_t)room, (uint32_t)(room >> 32), *size >> 8};
    memcpy(front, "RDS5", 4), memcpy(front + 4, head, sizeof head);
    for (uint32_t i = 0; i < entries; i++) {
        const uint64_t at = i + 1 < entries ? (uint64_t)i * STORE_CHUNK : room;
        const uint32_t row[2] = {(uint32_t)((*size + s->body + at) >> 8) | (uint32_t)(at / STORE_PAGE & 3) << 30, (uint32_t)(at / STORE_PAGE >> 2)};
        memcpy(front + 24 + i * 8, row, sizeof row);
    }
    return front;
}

static const char* const kGameFiles[] = {"data/ttdb/ui/ttdb_ui.ttpf"};

static void game_file(struct ModSet* s, const char* path, const char* name) {
    uint8_t head[24] = {0}, *front = 0;
    uint32_t front_size = 0;
    struct stat st = {0};
    struct Store store = {0};
    const char* how = "no se puede leer";
    const int fd = open(path, O_RDONLY);
    if (fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && !read_at(fd, head, sizeof head, 0)) {
        if (!memcmp(head, "RDS5", 4)) how = "como en PC";
        else if (memcmp(head, "ETPF", 4)) how = "no lo conozco";
        else if ((store = store_read(fd, (uint64_t)st.st_size)).wrong) how = store.wrong;
        else how = (front = store_front(&store, &front_size)) ? "traducido" : "sin memoria";
    }
    if (fd >= 0) close(fd);
    const int count = s->count;
    if (front || !strcmp(how, "como en PC")) mods_note(s, path, name, &st);
    struct DiskView view = {front, store.order, front_size, (uint32_t)(store.size / STORE_PAGE)};
    if (s->count > count) s->list[count].game = 1, s->list[count].view = view, s->list[count].size += front_size;
    else view_free(&view);
    printf("del juego: %s: %s, %llu bytes, %u texturas desde %llu,", name, how, (unsigned long long)st.st_size, store.textures, (unsigned long long)store.body);
    for (size_t k = 0; k < sizeof head; k++) printf("%s%02x", k % 4 ? "" : " ", head[k]);
    printf("\n");
}

static void game_files(struct ModSet* s, const char* root) {
    for (size_t i = 0; i < sizeof kGameFiles / sizeof *kGameFiles; i++) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", root, kGameFiles[i]);
        game_file(s, path, kGameFiles[i]);
    }
}
