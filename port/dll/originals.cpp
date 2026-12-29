#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "hexword.h"
#include "host_api.h"
#include "loose_list.h"
#include "original.h"
#include "vfs.h"

namespace vp {
namespace {

constexpr uint32_t kMost = 4u << 20;
constexpr uint32_t kStep = 64u << 10;
constexpr uint32_t kFront = 16, kFlags = 0x1F62, kMagic = 0x38 << 24 | 0x43 << 16 | 0x53 << 8 | 0x52;

int64_t copy(const Original& from, char* out, uint32_t size) {
    for (uint32_t at = 0; at < size;) {
        const uint32_t n = size - at < kStep ? size - at : kStep;
        const int64_t got = original_read(from, kFront + at, out + at, n);
        if (got != n) return got < 0 ? got : at + got;
        at += n;
        if (!host_wait(0)) return -1;
    }
    return size;
}

bool one(const char* line, bool first) {
    if (line[1] != ' ') return true;
    char name[64], path[96], said[300];
    const char* at = line + 2;
    const uint32_t kind = static_cast<uint32_t>(hex_word(&at)), hash32 = static_cast<uint32_t>(hex_word(&at));
    const uint64_t hash64 = hex_word(&at);
    const size_t letters = strcspn(at, "\n");
    if (!letters || letters >= sizeof name) return true;
    memcpy(name, at, letters), name[letters] = 0;
    Original from;
    const bool found = original_find(kind, hash32, hash64, &from) && from.stored > kFront;
    if (!found && !first) return false;
    const uint32_t body = found ? from.stored - kFront : 0, size = body > kMost - kFront ? kMost - kFront : body;
    char* const out = found ? static_cast<char*>(malloc(size + kFront)) : nullptr;
    const int64_t got = out ? copy(from, out + kFront, size) : -1;
    const uint32_t head[4] = {kMagic, kFlags, static_cast<uint32_t>(from.pages), static_cast<uint32_t>(from.pages >> 32)};
    if (out) memcpy(out, head, sizeof head);
    snprintf(path, sizeof path, "logs/originales/%s.pft", name);
    const bool saved = out && got == size && vfs_write(path, out, size + kFront);
    free(out);
    if (!saved && !first) return false;
    snprintf(said, sizeof said, "[sueltos] original %s: %s (asa %x, %x bytes en %llx de su paquete, fichero %llx, paginas %llx, leidos %lld)", name,
             !found ? "el juego no lo tiene a mano: se copiara cuando lo use" : saved ? "copiado" : "no se pudo leer", from.handle, from.stored, static_cast<unsigned long long>(from.start),
             static_cast<unsigned long long>(from.file), static_cast<unsigned long long>(from.pages), static_cast<long long>(got));
    host_log(said);
    return saved;
}

void all_of(const char* at) {
    constexpr uint32_t kWanted = 16, kTimes = 3, kLine = 64, kList = kMost - (64u << 10);
    constexpr uint32_t kSmall = 16u << 10, kLarge = 1u << 20;
    const uint32_t kind = static_cast<uint32_t>(hex_word(&at)), count = original_count(kind);
    uint32_t wanted[kWanted], names = 0, used = 0, there = 0, copied = 0;
    while (names < kWanted && *at && *at != '\n') {
        const char* const was = at;
        wanted[names++] = static_cast<uint32_t>(hex_word(&at));
        if (at == was) return;
    }
    char* const list = static_cast<char*>(malloc(kList));
    uint32_t* const piece = static_cast<uint32_t*>(malloc(kStep));
    char path[96], said[160];
    for (uint32_t n = 0; list && piece && n < count; n++) {
        Original from;
        if (n % 64 == 63 && !host_wait(0)) break;
        if (!original_at(kind, n, &from) || from.stored <= kFront) continue;
        const OriginalName name = original_name(from);
        there++;
        if (used + kLine < kList)
            used += static_cast<uint32_t>(snprintf(list + used, kLine, "%x %x %llx %x %llx\n", from.handle, name.hash32, static_cast<unsigned long long>(name.hash64), from.stored,
                                                   static_cast<unsigned long long>(from.pages)));
        if (!names || from.stored < kSmall || from.stored > kLarge) continue;
        const uint32_t size = from.stored - kFront < kStep ? from.stored - kFront : kStep;
        if (original_read(from, kFront, piece, size) != size) continue;
        uint32_t times[kWanted] = {}, best = 0;
        for (uint32_t i = 0; i < size / 4; i++)
            for (uint32_t w = 0; w < names; w++) times[w] += piece[i] == wanted[w];
        for (uint32_t w = 0; w < names; w++) if (times[w] > times[best]) best = w;
        if (!host_wait(0)) break;
        if (times[best] < kTimes) continue;
        const uint32_t body = from.stored - kFront;
        char* const whole = static_cast<char*>(malloc(body));
        snprintf(path, sizeof path, "logs/originales/%x-%x-%llx.bin", kind, wanted[best], static_cast<unsigned long long>(name.hash64));
        copied += whole && copy(from, whole, body) == body && vfs_write(path, whole, body);
        free(whole);
    }
    snprintf(path, sizeof path, "logs/originales/clase-%x.txt", kind);
    if (list && used) vfs_write(path, list, used);
    free(list), free(piece);
    snprintf(said, sizeof said, "[sueltos] clase %x: %u de %u sitios, %u copiados", kind, there, count, copied);
    host_log(said);
}

}

void originals(const char* list) {
    constexpr uint32_t kMostAsked = 64, kAgainMs = 1000;
    const char* missing[kMostAsked];
    uint32_t left = 0;
    for (const char* line = list; line; line = strchr(line, '\n')) {
        if (*line == '\n') line++;
        if (*line == VP_LOOSE_ASK && line[1] != '*' && !one(line, true) && left < kMostAsked) missing[left++] = line;
    }
    for (const char* line = list; line; line = strchr(line, '\n')) {
        if (*line == '\n') line++;
        if (*line == VP_LOOSE_ASK && line[1] == '*' && line[2] == ' ') all_of(line + 3);
    }
    while (left && host_wait(kAgainMs))
        for (uint32_t i = 0; i < left;) {
            if (one(missing[i], false)) missing[i] = missing[--left];
            else i++;
        }
}

bool original_asked(const char* list, const char* path) {
    const char* const slash = strrchr(path, '/');
    const char* const name = slash ? slash + 1 : path;
    const size_t letters = strcspn(name, ".");
    for (const char* line = list; line; line = strchr(line, '\n')) {
        if (*line == '\n') line++;
        if (*line != VP_LOOSE_ASK || line[1] != ' ') continue;
        const char* at = line + 2;
        for (int word = 0; word < 3; word++) hex_word(&at);
        if (strcspn(at, "\n") == letters && !strncasecmp(at, name, letters)) return true;
    }
    return false;
}

}
