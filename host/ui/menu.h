#pragma once
#include <stddef.h>
#include <stdint.h>

#include "screen.h"

namespace vp {
namespace ui {

constexpr size_t kMaxPages = 16;
constexpr size_t kMaxItems = 128;
constexpr size_t kLabelMax = 48;
constexpr size_t kMaxDepth = 4;

constexpr size_t kItemKindOff = 0x04;
constexpr size_t kItemLabelOff = 0x08;
constexpr size_t kItemCallbackOff = 0x30;

struct MenuLayout {
    float x, y, w;
    float title_h, row_h;
    uint8_t visible_rows;
    float text_scale;
    float outline_px;
    bool draw_text;
    Rgba bg, title_bg, row_sel, text, text_sel, border;
};
MenuLayout default_layout();
void menu_set_layout(const MenuLayout& l);
MenuLayout menu_layout();

using Invoker = void (*)(void* callback, int page, int item, void* user);
void menu_set_invoker(Invoker inv, void* user);

int page_add(const char* title);
int item_add(int page, const void* vh_item);

void menu_open();
void menu_close();
bool menu_is_open();
void menu_frame();

struct MenuState {
    bool open;
    int page;
    int cursor;
    int top;
    int rows;
    size_t depth;
};
MenuState menu_state();

struct MenuItemView {
    int kind;
    const char* label;
    void* callback;
};
bool menu_item(int page, int item, MenuItemView* out);
size_t menu_page_count();

struct MenuStats {
    uint64_t callbacks;
    uint64_t null_callbacks;
    uint64_t pages_rejected;
    uint64_t items_rejected;
};
MenuStats menu_stats();

void menu_reset();

}
}

extern "C" {
int vp_impl_menuPageAdd(uint64_t module, void* title);
int vp_impl_menuItemAdd(uint64_t page, void* item);
}
