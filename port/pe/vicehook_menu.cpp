#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

enum { kAction, kToggle, kChoice, kSlider, kLink, kInfo };
struct ItemCells {
    uint32_t size;
    int kind;
    const char *label, *options;
    int value, min, max, step, link, pad;
    MsFn<void, int, int, int, void*> callback;
    void* ctx;
};
static_assert(offsetof(ItemCells, callback) == 0x30 && sizeof(ItemCells) == 64, "VhMenuItem");

constexpr int kPages = 1024, kItems = 2000;
constexpr size_t kTitle = 128, kLabel = 256, kOptions = 4096;
struct Page {
    int id, count, room;
    char* title;
    ItemCells* items;
};
Page* g_pages[kPages];
int g_count, g_next = 1, g_open_asked;
uint32_t g_version = 1;

Page* page_of(int id) {
    for (int i = 0; i < g_count; i++)
        if (g_pages[i]->id == id) return g_pages[i];
    return nullptr;
}
ItemCells* item_of(int page, int item) {
    Page* const p = page_of(page);
    return p && item >= 0 && item < p->count ? &p->items[item] : nullptr;
}
int allowed(const ItemCells& it, int v) {
    if (it.kind == kToggle) return v ? 1 : 0;
    if (it.kind == kSlider) return v < it.min ? it.min : v > it.max ? it.max : v;
    if (it.kind != kChoice) return 0;
    int most = 0;
    for (const char* p = it.options; p && *p; p++) most += *p == '\n';
    return v < 0 ? 0 : v > most ? most : v;
}
void put_value(ItemCells& it, int v) {
    if (it.value != v) it.value = v, g_version++;
}

int page_add(void*, const char* title) {
    if (!good_text(title, kTitle) || g_count == kPages) return 0;
    Page* const p = static_cast<Page*>(malloc(sizeof(Page)));
    if (!p) return 0;
    *p = {g_next++, 0, 0, keep_text(title), nullptr};
    g_pages[g_count++] = p;
    g_version++;
    return p->id;
}
bool grow(Page* p) {
    if (p->count < p->room) return true;
    const int room = p->room ? p->room * 2 : 16;
    ItemCells* const more = static_cast<ItemCells*>(malloc(static_cast<size_t>(room) * sizeof(ItemCells)));
    if (!more) return false;
    if (p->count) memcpy(more, p->items, static_cast<size_t>(p->count) * sizeof(ItemCells));
    free(p->items);
    p->items = more, p->room = room;
    return true;
}
int item_add(int page, const ItemCells* item) {
    if (!item || item->size < sizeof *item || !good_text(item->label, kLabel) || item->kind < kAction || item->kind > kInfo) return -1;
    if (item->kind == kChoice && !good_text(item->options, kOptions)) return -1;
    if (item->kind == kSlider && (item->min > item->max || item->step <= 0)) return -1;
    Page* const p = page_of(page);
    if (!p || p->count >= kItems || (item->kind == kLink && !page_of(item->link)) || !grow(p)) return -1;
    ItemCells& it = p->items[p->count];
    it = *item;
    it.size = sizeof it, it.label = keep_text(item->label), it.options = keep_text(item->options ? item->options : "");
    it.value = allowed(it, item->value);
    g_version++;
    return p->count++;
}
int item_set(int page, int item, int value) {
    ItemCells* const it = item_of(page, item);
    if (it) put_value(*it, allowed(*it, value));
    return it != nullptr;
}
int page_open(int page) { return page_of(page) ? g_open_asked = page, 1 : 0; }
uint32_t registry_version() { return g_version; }
int page_list(int* ids, int cap) {
    for (int i = 0; ids && i < cap && i < g_count; i++) ids[i] = g_pages[i]->id;
    return g_count;
}
int page_info(int page, char* title, int cap) {
    const Page* const p = page_of(page);
    return p ? give_text(p->title, title, cap), p->count : -1;
}
int item_info(int page, int item, ItemCells* out, char* label, int label_cap, char* options, int options_cap) {
    const ItemCells* const it = item_of(page, item);
    if (!it || !out || out->size < sizeof *out) return -1;
    *out = *it;
    out->label = out->options = nullptr, out->callback = nullptr, out->ctx = nullptr;
    give_text(it->label, label, label_cap), give_text(it->options, options, options_cap);
    return it->kind;
}
int item_use(int page, int item, int value) {
    ItemCells* const it = item_of(page, item);
    if (!it || it->kind == kInfo || it->kind == kLink) return 0;
    if (it->kind != kAction) put_value(*it, value = allowed(*it, value));
    const auto call = it->callback;
    if (call) call(page, item, value, it->ctx);
    return 1;
}
int take_open() {
    const int p = g_open_asked;
    g_open_asked = 0;
    return page_of(p) ? p : 0;
}

const Row kRows[] = {
    VP_ROW_AS("menuPageAdd", page_add), VP_ROW_AS("menuItemAdd", item_add), VP_ROW_AS("menuItemSet", item_set), VP_ROW_AS("menuPageOpen", page_open),
    VP_ROW_AS("menuRegistryVersion", registry_version), VP_ROW_AS("menuPageList", page_list), VP_ROW_AS("menuPageInfo", page_info),
    VP_ROW_AS("menuItemInfo", item_info), VP_ROW_AS("menuItemUse", item_use), VP_ROW_AS("menuTakeOpen", take_open),
};
}

const Family kMenuFamily = {table_of(kRows), nullptr, nullptr};

}
}
