#include "vectored.h"

#include "win.h"

namespace vp {
namespace pe {
namespace {

using Handler = MsFn<int32_t, void*>;
constexpr int kMost = 16;
constexpr int32_t kContinue = -1;
struct Slot { Handler fn; };
Slot g_slots[kMost];
Slot* g_order[kMost];
int g_count;
bool g_asking;

void* AddVectoredExceptionHandler(uint32_t first, void* fn) {
    Slot* free_slot = nullptr;
    for (Slot& s : g_slots)
        if (!s.fn && !free_slot) free_slot = &s;
    if (!fn || !free_slot) return nullptr;
    free_slot->fn = reinterpret_cast<Handler>(fn);
    const int at = first ? 0 : g_count;
    for (int i = g_count; i > at; i--) g_order[i] = g_order[i - 1];
    g_order[at] = free_slot;
    g_count++;
    return free_slot;
}
uint32_t RemoveVectoredExceptionHandler(void* handle) {
    int at = 0;
    while (at < g_count && g_order[at] != handle) at++;
    if (at == g_count) return 0;
    g_order[at]->fn = nullptr;
    g_count--;
    for (; at < g_count; at++) g_order[at] = g_order[at + 1];
    return 1;
}
void* AddVectoredContinueHandler(uint32_t, void* fn) { return fn; }
uint32_t RemoveVectoredContinueHandler(void* handle) { return handle != nullptr; }

const Row kRows[] = {
    VP_ROW(AddVectoredExceptionHandler), VP_ROW(RemoveVectoredExceptionHandler),
    VP_ROW(AddVectoredContinueHandler), VP_ROW(RemoveVectoredContinueHandler),
};
const Table kTable = table_of(kRows);

}

const Table* vectored_table() { return &kTable; }

bool vectored_ask(void* record, Context* c) {
    if (g_asking) return false;
    g_asking = true;
    struct { void* record; Context* context; } both{record, c};
    bool fixed = false;
    Slot* order[kMost];
    const int count = g_count;
    for (int i = 0; i < count; i++) order[i] = g_order[i];
    for (int i = 0; i < count && !fixed; i++)
        if (order[i]->fn) fixed = order[i]->fn(&both) == kContinue;
    g_asking = false;
    return fixed;
}

}
}
