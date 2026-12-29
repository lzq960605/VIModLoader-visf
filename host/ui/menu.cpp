#include "menu.h"

#include <stdio.h>
#include <string.h>

#include "pad.h"
#include "padgate.h"

namespace vp {
namespace ui {
namespace {

struct Page {
    char title[kLabelMax];
    int count;
};

struct Item {
    int page;
    int kind;
    char label[kLabelMax];
    void* callback;
};

struct View {
    int page;
    int cursor;
    int top;
};

Page g_pages[kMaxPages];
size_t g_page_count;
Item g_items[kMaxItems];
size_t g_item_count;
View g_stack[kMaxDepth];
size_t g_depth;
bool g_open;
MenuLayout g_layout = default_layout();
Invoker g_invoker;
void* g_invoker_user;
MenuStats g_stats;

void copy_label(char* dst, const char* src) {
    if (!src) src = "?";
    strncpy(dst, src, kLabelMax - 1);
    dst[kLabelMax - 1] = '\0';
}

void default_invoke(void* cb, int, int, void*) { reinterpret_cast<void (*)()>(cb)(); }

const Item* page_item(int page, int n) {
    int seen = 0;
    for (size_t i = 0; i < g_item_count; i++) {
        if (g_items[i].page != page) continue;
        if (seen++ == n) return &g_items[i];
    }
    return nullptr;
}

int rows_of(int page) {
    if (page == 0) return static_cast<int>(g_page_count);
    return g_pages[page - 1].count;
}

const char* row_label(int page, int row) {
    if (page == 0) return g_pages[row].title;
    const Item* it = page_item(page, row);
    return it ? it->label : "?";
}

View& cur() { return g_stack[g_depth - 1]; }

void keep_visible(View& v) {
    const int vis = g_layout.visible_rows;
    if (v.cursor < v.top) v.top = v.cursor;
    if (v.cursor >= v.top + vis) v.top = v.cursor - vis + 1;
    if (v.top < 0) v.top = 0;
}

void move(int delta) {
    View& v = cur();
    const int rows = rows_of(v.page);
    if (rows <= 0) return;
    v.cursor = (v.cursor + delta + rows) % rows;
    keep_visible(v);
}

void push_view(int page) {
    if (g_depth >= kMaxDepth) return;
    g_stack[g_depth++] = View{page, 0, 0};
}

void activate() {
    View& v = cur();
    if (rows_of(v.page) <= 0) return;
    if (v.page == 0) {
        push_view(v.cursor + 1);
        return;
    }
    const Item* it = page_item(v.page, v.cursor);
    if (!it || !it->callback) {
        g_stats.null_callbacks++;
        return;
    }
    g_stats.callbacks++;
    const Invoker inv = g_invoker ? g_invoker : default_invoke;
    inv(it->callback, v.page, v.cursor, g_invoker_user);
}

void back() {
    if (g_depth > 1) {
        g_depth--;
        return;
    }
    menu_close();
}

void navigate() {
    if (btn_toggle()) {
        if (!g_open && g_page_count == 0) return;
        if (g_open) menu_close();
        else menu_open();
        return;
    }
    if (!g_open || g_depth == 0) return;
    if (btn_back()) {
        back();
        return;
    }
    if (btn_up()) move(-1);
    if (btn_down()) move(+1);
    if (btn_ok()) activate();
}

const char* view_title(const View& v) {
    return v.page == 0 ? "Menu" : g_pages[v.page - 1].title;
}

void draw() {
    if (!g_open || g_depth == 0) return;
    const MenuLayout& L = g_layout;
    const View& v = cur();
    const int rows = rows_of(v.page);
    const int shown = rows - v.top < L.visible_rows ? rows - v.top : L.visible_rows;
    const float body_h = L.row_h * static_cast<float>(shown > 0 ? shown : 1);
    const float total_h = L.title_h + body_h;

    rect(L.x, L.y, L.w, L.title_h, L.title_bg, 0);
    rect(L.x, L.y + L.title_h, L.w, body_h, L.bg, 0);
    outline(L.x, L.y, L.w, total_h, L.outline_px, L.border, 3);
    if (L.draw_text) {
        char counter[16];
        snprintf(counter, sizeof counter, "%d/%d", rows ? v.cursor + 1 : 0, rows);
        text(view_title(v), L.x + 0.01f, L.y + 0.005f, L.text_scale, L.text, 2);
        text(counter, L.x + L.w - 0.04f, L.y + 0.005f, L.text_scale, L.text, 2);
    }
    for (int i = 0; i < shown; i++) {
        const int row = v.top + i;
        const float ry = L.y + L.title_h + L.row_h * static_cast<float>(i);
        const bool sel = row == v.cursor;
        if (sel) rect(L.x, ry, L.w, L.row_h, L.row_sel, 1);
        if (L.draw_text)
            text(row_label(v.page, row), L.x + 0.01f, ry + 0.0015f, L.text_scale,
                 sel ? L.text_sel : L.text, 2);
    }
}

}

MenuLayout default_layout() {
    MenuLayout l{};
    l.x = 0.05f;
    l.y = 0.10f;
    l.w = 0.25f;
    l.title_h = 0.045f;
    l.row_h = 0.035f;
    l.visible_rows = 8;
    l.text_scale = 0.35f;
    l.outline_px = 2.f;
    l.draw_text = true;
    l.bg = {10, 10, 20, 200};
    l.title_bg = {200, 40, 120, 230};
    l.row_sel = {255, 255, 255, 210};
    l.text = {240, 240, 240, 255};
    l.text_sel = {10, 10, 20, 255};
    l.border = {200, 40, 120, 255};
    return l;
}

void menu_set_layout(const MenuLayout& l) {
    g_layout = l;
    if (g_layout.visible_rows == 0) g_layout.visible_rows = 1;
    for (size_t i = 0; i < g_depth; i++) keep_visible(g_stack[i]);
}

MenuLayout menu_layout() { return g_layout; }

void menu_set_invoker(Invoker inv, void* user) {
    g_invoker = inv;
    g_invoker_user = user;
}

int page_add(const char* title) {
    if (g_page_count >= kMaxPages) {
        g_stats.pages_rejected++;
        return 0;
    }
    Page& p = g_pages[g_page_count++];
    copy_label(p.title, title);
    p.count = 0;
    return static_cast<int>(g_page_count);
}

int item_add(int page, const void* vh_item) {
    if (page < 1 || static_cast<size_t>(page) > g_page_count || !vh_item ||
        g_item_count >= kMaxItems) {
        g_stats.items_rejected++;
        return -1;
    }
    const unsigned char* raw = static_cast<const unsigned char*>(vh_item);
    int kind = 0;
    const char* label = nullptr;
    void* cb = nullptr;
    memcpy(&kind, raw + kItemKindOff, sizeof kind);
    memcpy(&label, raw + kItemLabelOff, sizeof label);
    memcpy(&cb, raw + kItemCallbackOff, sizeof cb);

    Item& it = g_items[g_item_count++];
    it.page = page;
    it.kind = kind;
    copy_label(it.label, label);
    it.callback = cb;
    return g_pages[page - 1].count++;
}

void menu_open() {
    if (g_page_count == 0) return;
    g_depth = 0;
    push_view(g_page_count == 1 ? 1 : 0);
    g_open = true;
}

void menu_close() {
    g_open = false;
    g_depth = 0;
}

bool menu_is_open() { return g_open; }

void menu_frame() {
    navigate();
    if (g_open) padgate_hide(kPadArrows | kPadCross | kPadCircle | kPadR3);
    draw();
}

MenuState menu_state() {
    MenuState s{};
    s.open = g_open;
    s.depth = g_depth;
    if (g_depth) {
        const View& v = cur();
        s.page = v.page;
        s.cursor = v.cursor;
        s.top = v.top;
        s.rows = rows_of(v.page);
    }
    return s;
}

bool menu_item(int page, int item, MenuItemView* out) {
    const Item* it = page_item(page, item);
    if (!it || !out) return false;
    *out = MenuItemView{it->kind, it->label, it->callback};
    return true;
}

size_t menu_page_count() { return g_page_count; }
MenuStats menu_stats() { return g_stats; }

void menu_reset() {
    g_page_count = 0;
    g_item_count = 0;
    g_depth = 0;
    g_open = false;
    g_layout = default_layout();
    g_invoker = nullptr;
    g_invoker_user = nullptr;
    memset(&g_stats, 0, sizeof g_stats);
}

}
}

extern "C" {

int vp_impl_menuPageAdd(uint64_t, void* title) {
    return vp::ui::page_add(static_cast<const char*>(title));
}

int vp_impl_menuItemAdd(uint64_t page, void* item) {
    return vp::ui::item_add(static_cast<int>(page), item) >= 0 ? 1 : 0;
}

}
