#include "pc_absent.h"

#include "../win32/pcimage.h"
#include "pc_code.h"

namespace vp {
namespace pe {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));
namespace {
constexpr int kReadWrite = 3, kNewHere = 0x5012;
MapFn g_map;
int g_count;
bool reserved(uint64_t rva) {
    const VpPcRequest* const r = pc_request();
    for (uint32_t i = 0; i < r->count; i++)
        if (rva - r->pieces[i].rva < r->pieces[i].size) return true;
    return false;
}
}

void pc_absent_install(MapFn map) { g_map = map, g_count = 0; }
bool pc_absent_read(uint64_t address) {
    if (!g_map || !pc_holds(address) || reserved(address - pc_base()) || g_count == kMostAbsent) return false;
    void* const page = reinterpret_cast<void*>(address & ~uint64_t{VP_PC_PAGE - 1});
    g_count++;
    if (g_map(page, VP_PC_PAGE, kReadWrite, kNewHere, -1, 0) != page) return false;
    logf("[pe] el mod lee +%#llx del juego de PC, que aqui no esta: ve ceros", static_cast<unsigned long long>(address - pc_base()));
    return true;
}

}
}
