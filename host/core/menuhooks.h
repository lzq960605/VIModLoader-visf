#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

struct MenuTold {
    uint64_t begin;
    uint64_t scope, event;
    uint32_t kept;
    uint64_t late;
    uint32_t late_kept, late_entry;
};
struct MenuQueue {
    uint64_t manager;
    uint64_t take, release;
};
struct MenuGame {
    uint64_t layout, event;
    uint64_t disk_of;
    void* (*memory)(size_t);
    bool by_data;
    MenuTold told;
    MenuQueue queue;
};
using LayoutFn = uint64_t (*)(void* reader, const void* data, uint32_t size, const char* name, uint64_t extra);
struct UiEvent { uint32_t what, number, who; };
using EventFn = uint64_t (*)(void* manager, uint32_t channel, const UiEvent* event);

void menuhooks_install(const MenuGame& game);
bool menuhooks_known();
bool menuhooks_ask(LayoutFn layout, EventFn event);
LayoutFn menuhooks_layout();
EventFn menuhooks_event();
void menuhooks_unseen();
void menuhooks_look();
void menuhooks_begin(uint64_t runner, uint32_t first);

}
