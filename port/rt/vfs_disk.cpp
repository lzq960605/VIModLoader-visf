#include "vfs_disk.h"

#include <stdlib.h>
#include <string.h>

#include "host_api.h"

namespace vp {
namespace {

constexpr int kFramesMost = 300;
constexpr uint64_t kTicksMost = 5'000'000'000;
constexpr size_t kPage = 0x4000;

VpDiskFile* g_files;
const char* g_names;
int g_count;
VpRead g_reads[VP_READS];
char* g_rooms[VP_READS];
bool g_busy[VP_READS];
bool g_silent;
enum Trouble { kNoMemory, kNoLoader, kNoFile, kTroubles };
bool g_told[kTroubles];

bool give_way() { return host_wait(0); }
bool (*g_pause)() = &give_way;

uint32_t state_of(int slot) { return __atomic_load_n(&g_reads[slot].state, __ATOMIC_ACQUIRE); }

void tell(Trouble t) {
    static const char* const kWhy[kTroubles] = {"[disco] sin memoria para leer los ficheros del mod",
                                                "[disco] el cargador no contesta: el mod no podra leer sus ficheros del disco",
                                                "[disco] un fichero del mod no se puede leer: ya no esta, o ha cambiado"};
    if (!g_told[t]) host_log(kWhy[t]);
    g_told[t] = true;
}

struct Patience {
    int frames = 0;
    uint64_t from = __builtin_ia32_rdtsc();
    bool stuck = false;
    bool once() {
        if (!stuck && !g_pause()) stuck = true, from = __builtin_ia32_rdtsc();
        if (!stuck) return ++frames < kFramesMost;
        for (int i = 0; i < 1000; i++) __builtin_ia32_pause();
        return __builtin_ia32_rdtsc() - from < kTicksMost;
    }
};

int take_slot() {
    for (Patience patience;;) {
        for (int i = 0; g_silent && i < VP_READS; i++)
            if (!g_busy[i] && state_of(i) == VP_READ_WANTED) return -1;
        for (int i = 0; i < VP_READS; i++) {
            if (g_busy[i] || state_of(i) == VP_READ_WANTED) continue;
            if (!g_rooms[i]) {
                char* const block = static_cast<char*>(malloc(VP_READ_MAX + kPage));
                if (!block) return tell(kNoMemory), -1;
                g_rooms[i] = reinterpret_cast<char*>((reinterpret_cast<uint64_t>(block) + kPage - 1) & ~uint64_t{kPage - 1});
                memset(g_rooms[i], 0, VP_READ_MAX);
            }
            g_busy[i] = true;
            return i;
        }
        if (!patience.once()) return -1;
    }
}

void ask(int slot, int file, uint64_t at, uint32_t size) {
    VpRead& r = g_reads[slot];
    r.file = static_cast<uint32_t>(file), r.at = at, r.size = size, r.got = 0, r.dst = reinterpret_cast<uint64_t>(g_rooms[slot]);
    __atomic_store_n(&r.state, static_cast<uint32_t>(VP_READ_WANTED), __ATOMIC_RELEASE);
}
bool answered(int slot) {
    for (Patience patience; state_of(slot) == VP_READ_WANTED;) {
        if (patience.once()) continue;
        g_silent = true;
        g_busy[slot] = false;
        tell(kNoLoader);
        return false;
    }
    g_silent = false;
    return true;
}
bool spare_slot() {
    for (int i = 0; i < VP_READS; i++)
        if (!g_busy[i] && state_of(i) != VP_READ_WANTED) return true;
    return false;
}

}

bool disk_mount(void* index, size_t size) {
    g_files = nullptr, g_names = nullptr, g_count = 0;
    const VpDiskHead* const h = static_cast<const VpDiskHead*>(index);
    if (!index || size < sizeof *h || h->magic != VP_DISK_MAGIC || h->version != VP_DISK_VERSION || h->count > (size - sizeof *h) / sizeof(VpDiskFile))
        return false;
    VpDiskFile* const files = reinterpret_cast<VpDiskFile*>(static_cast<char*>(index) + sizeof *h);
    const char* const names = reinterpret_cast<const char*>(files + h->count);
    if (h->names > size - sizeof *h - h->count * sizeof *files || (h->count && (!h->names || names[h->names - 1]))) return false;
    for (uint32_t i = 0; i < h->count; i++)
        if (files[i].name >= h->names || strlen(names + files[i].name) >= VP_DISK_NAME || (i && vp_disk_compare(names + files[i - 1].name, names + files[i].name) >= 0)) return false;
    g_files = files, g_names = names, g_count = static_cast<int>(h->count);
    return true;
}

int disk_find(const char* path) {
    int low = 0, high = g_count;
    while (low < high) {
        const int middle = (low + high) / 2, order = vp_disk_compare(g_names + g_files[middle].name, path);
        if (order == 0) return middle;
        if (order < 0) low = middle + 1;
        else high = middle;
    }
    return -1;
}
VpDiskFile* disk_at(int file) { return file >= 0 && file < g_count ? &g_files[file] : nullptr; }
const char* disk_name(int file) { return g_names + g_files[file].name; }
int disk_count() { return g_count; }

void disk_under(const char* folder, int* first, int* end) {
    const size_t n = strlen(folder);
    const auto side = [&](int file) {
        const char* const name = disk_name(file);
        for (size_t i = 0; i < n; i++)
            if (vp_disk_letter(name[i]) != vp_disk_letter(folder[i])) return static_cast<int>(vp_disk_letter(name[i])) - vp_disk_letter(folder[i]);
        return n == 0 ? 0 : static_cast<int>(static_cast<unsigned char>(name[n])) - '/';
    };
    const auto border = [&](int least) {
        int low = 0, high = g_count;
        while (low < high) {
            const int middle = (low + high) / 2;
            if (side(middle) < least) low = middle + 1;
            else high = middle;
        }
        return low;
    };
    *first = border(0), *end = border(1);
}

VpRead* disk_reads() { return g_reads; }
void disk_set_pause(bool (*pause)()) { g_pause = pause; }

int64_t disk_read(int file, uint64_t at, void* out, size_t n) {
    const VpDiskFile* const f = disk_at(file);
    if (!f) return -1;
    if (at >= f->size) return 0;
    if (n > f->size - at) n = f->size - at;
    for (size_t done = 0; done < n;) {
        struct { int slot; uint32_t size; size_t to; } asked[VP_READS];
        int count = 0;
        for (size_t next = done; next < n && count < VP_READS && (count == 0 || spare_slot());) {
            const uint32_t want = n - next < VP_READ_MAX ? static_cast<uint32_t>(n - next) : VP_READ_MAX;
            const int slot = take_slot();
            if (slot < 0) break;
            ask(slot, file, at + next, want);
            asked[count++] = {slot, want, next};
            next += want;
        }
        bool good = count > 0, heard = true;
        for (int i = 0; i < count; i++) {
            if (!heard) { g_busy[asked[i].slot] = false; continue; }
            if (!answered(asked[i].slot)) { good = heard = false; continue; }
            VpRead& r = g_reads[asked[i].slot];
            const bool whole = state_of(asked[i].slot) == VP_READ_DONE && r.got == asked[i].size;
            if (whole) memcpy(static_cast<char*>(out) + asked[i].to, g_rooms[asked[i].slot], asked[i].size), done += asked[i].size;
            __atomic_store_n(&r.state, static_cast<uint32_t>(VP_READ_FREE), __ATOMIC_RELEASE);
            g_busy[asked[i].slot] = false;
            good = good && whole;
        }
        if (count > 0 && heard && !good) tell(kNoFile);
        if (!good) return -1;
    }
    return static_cast<int64_t>(n);
}

void disk_reset() {
    g_files = nullptr, g_names = nullptr, g_count = 0, g_silent = false, g_pause = &give_way;
    for (bool& told : g_told) told = false;
    for (int i = 0; i < VP_READS; i++) g_reads[i] = {}, g_busy[i] = false;
}

}
