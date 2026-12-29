#include "overlay.h"

#include <string.h>

#include "asked.h"
#include "font.h"
#include "images.h"
#include "mask.h"
#include "outside.h"
#include "overlay_hold.h"
#include "screen.h"
#include "tick.h"

namespace vp {
namespace ui {
namespace {

constexpr uint32_t kWhite = ~0u << 8;
constexpr uint16_t kNone = 0xffff;
constexpr uint8_t kIsPart = 1;
struct Part { float x, y, w, h; };

Outside<List> g_building;
Outside<List> g_shown;
Outside<List> g_painted;

struct Layer {
    bool used;
    uint16_t first, last;
};
struct Store { Item at[kLayerItems]; };
Outside<Store> g_store;
uint16_t g_free;
bool g_store_ready;
Layer g_layers[kLayerMax];
int g_recording;
int g_recorder;

Rgba colour(uint32_t v) {
    return {static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
}

float window_aspect() {
    const ScreenSize px = screen_size();
    return static_cast<float>(px.w) / static_cast<float>(px.h);
}

Layer* layer_at(int layer) { return layer > 0 && layer <= kLayerMax && g_layers[layer - 1].used ? &g_layers[layer - 1] : nullptr; }

void prepare_store() {
    if (g_store_ready) return;
    for (size_t i = 0; i < kLayerItems; i++) g_store->at[i].next = i + 1 < kLayerItems ? static_cast<uint16_t>(i + 1) : kNone;
    g_free = 0;
    g_store_ready = true;
}

void empty(Layer* l) {
    if (l->first != kNone) {
        g_store->at[l->last].next = g_free;
        g_free = l->first;
    }
    l->first = l->last = kNone;
}

Item* add_to_layer() {
    Layer* l = layer_at(g_recording);
    if (!l || g_free == kNone) return nullptr;
    const uint16_t at = g_free;
    g_free = g_store->at[at].next;
    g_store->at[at].next = kNone;
    if (l->first == kNone) l->first = at;
    else g_store->at[l->last].next = at;
    l->last = at;
    return &g_store->at[at];
}

Item* add(uint32_t rgba) {
    if ((rgba & 0xff) == 0) return nullptr;
    const int slot = script_slot();
    Item* it = nullptr;
    if (g_recording && slot == g_recorder) it = add_to_layer();
    else if (g_building->count < kOverlayMax) it = &g_building->items[g_building->count++];
    if (!it) return nullptr;
    it->owner = static_cast<int8_t>(slot);
    it->rgba = rgba;
    it->mask = mask_now();
    return it;
}

void keep_waiting(List& l) {
    size_t n = 0;
    for (size_t i = 0; i < l.count; i++) {
        if (!script_in_host(l.items[i].owner)) continue;
        if (n != i) l.items[n] = l.items[i];
        n++;
    }
    l.count = n;
}

bool place(const Item& it, float aspect, Elem* e) {
    memset(e, 0, sizeof *e);
    e->kind = it.kind;
    e->colour = colour(it.rgba);
    e->x = it.x, e->y = it.y, e->w = it.w, e->h = it.h;
    if (it.kind == Kind::Rect) e->turn = it.turn;
    if (it.kind == Kind::Text) {
        e->scale = font_scale_of(it.h);
        e->y -= font_rise(e->scale);
        const float width = it.align == 0 ? 0.f : font_width(it.text, e->scale, aspect);
        if (it.align == 1) e->x -= width * 0.5f;
        if (it.align == 2) e->x -= width;
        e->w = e->h = 0.f;
        memcpy(e->text, it.text, kTextMax);
    } else if (it.kind == Kind::Image) {
        uint16_t iw = 0, ih = 0;
        if (!image_size(it.image, &iw, &ih)) return false;
        e->image = it.image;
        Part part;
        if (it.align == kIsPart) {
            memcpy(&part, it.text, sizeof part);
            const float h = it.h > 0.f ? it.h : it.w * part.h / part.w * aspect;
            e->cut = true, e->clip = {it.x, it.y, it.x + it.w, it.y + h};
            const float sx = it.w / part.w, sy = h / part.h;
            e->x = it.x - part.x * sx, e->y = it.y - part.y * sy, e->w = static_cast<float>(iw) * sx, e->h = static_cast<float>(ih) * sy;
        } else if (it.h <= 0.f) {
            e->h = it.w * static_cast<float>(ih) / static_cast<float>(iw) * aspect;
        }
    }
    return true;
}

void to_screen(const Elem& e, void*) {
    if (e.kind == Kind::Image) image(e.image, e.x, e.y, e.w, e.h, e.colour);
    else if (e.kind == Kind::Text) text(e.text, e.x, e.y, e.scale, e.colour);
    else rect(e.x, e.y, e.w, e.h, e.colour, 0, e.turn);
}

void show(const Item& it) {
    Elem e;
    if (!place(it, window_aspect(), &e)) return;
    if (!it.mask) {
        if (e.cut) screen_clip(&e.clip);
        to_screen(e, nullptr);
        return screen_clip(nullptr);
    }
    Box item = e.cut ? e.clip : Box{e.x, e.y, e.x + e.w, e.y + e.h}, part[kMaskBoxes];
    if (e.kind == Kind::Text) item.x1 = e.x + font_width(e.text, e.scale, window_aspect()), item.y1 = e.y + e.scale * kLinePerScale;
    const int n = mask_cut(it.mask, item, part);
    if (e.kind == Kind::Text) {
        Box all = part[0];
        for (int i = 1; i < n; i++) all = {part[i].x0 < all.x0 ? part[i].x0 : all.x0, part[i].y0 < all.y0 ? part[i].y0 : all.y0, part[i].x1 > all.x1 ? part[i].x1 : all.x1, part[i].y1 > all.y1 ? part[i].y1 : all.y1};
        if (n) screen_clip(&all), to_screen(e, nullptr);
    }
    for (int i = 0; i < n && e.kind != Kind::Text; i++) {
        if (e.kind == Kind::Rect) e.x = part[i].x0, e.y = part[i].y0, e.w = part[i].x1 - e.x, e.h = part[i].y1 - e.y;
        else screen_clip(&part[i]);
        to_screen(e, nullptr);
    }
    screen_clip(nullptr);
}

}

float overlay_text_width(const char* s, float size) { return s ? font_width(s, font_scale_of(size), window_aspect()) : 0.f; }

bool overlay_turns() { return !mask_now() && !(g_recording && script_slot() == g_recorder); }

void overlay_rect(float x, float y, float w, float h, uint32_t rgba, float turn) {
    Item* it = add(rgba);
    if (!it) return;
    it->kind = Kind::Rect;
    it->x = x, it->y = y, it->w = w, it->h = h, it->turn = turn;
}

static void one_text(const char* s, size_t n, float x, float y, float size, uint32_t rgba, int align) {
    Item* it = add(rgba);
    if (!it) return;
    it->kind = Kind::Text;
    memcpy(it->text, s, n), memset(it->text + n, 0, kTextMax - n);
    it->align = static_cast<uint8_t>(align == 1 || align == 2 ? align : 0);
    it->x = x, it->y = y, it->w = 0.f, it->h = size;
}

void overlay_text(const char* s, float x, float y, float size, uint32_t rgba, int align) {
    if (!s) return;
    size_t left = strlen(s);
    if (left < kTextMax) return one_text(s, left, x, y, size, rgba, align);
    if (align == 1 || align == 2) x -= overlay_text_width(s, size) * (align == 1 ? 0.5f : 1.f);
    while (left && x < 1.f) {
        size_t n = left < kTextMax ? left : kTextMax - 1;
        while (n > 1 && n < left && (s[n] & 0xC0) == 0x80) n--;
        char piece[kTextMax];
        memcpy(piece, s, n), piece[n] = 0;
        const float w = overlay_text_width(piece, size);
        if (x + w > 0.f) one_text(piece, n, x, y, size, rgba, 0);
        x += w, s += n, left -= n;
    }
}

void overlay_image(int id, float x, float y, float w, float h, float opacity) {
    const float a = opacity < 0.f ? 0.f : opacity > 1.f ? 1.f : opacity;
    overlay_image_tint(id, x, y, w, h, kWhite | static_cast<uint32_t>(a * 255.f + 0.5f));
}

void overlay_image_tint(int id, float x, float y, float w, float h, uint32_t rgba) {
    uint16_t iw = 0, ih = 0;
    if (!image_size(id, &iw, &ih) || w <= 0.f) return;
    Item* it = add(rgba);
    if (!it) return;
    it->kind = Kind::Image;
    it->image = id;
    it->align = 0;
    it->x = x, it->y = y, it->w = w, it->h = h;
}

void overlay_image_part(int id, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float opacity) {
    uint16_t iw = 0, ih = 0;
    if (!image_size(id, &iw, &ih) || !(w > 0.f) || !(sw > 0.f) || !(sh > 0.f)) return;
    const float a = opacity < 0.f ? 0.f : opacity > 1.f ? 1.f : opacity;
    Item* it = add(kWhite | static_cast<uint32_t>(a * 255.f + 0.5f));
    if (!it) return;
    const Part part = {sx, sy, sw, sh};
    it->kind = Kind::Image;
    it->image = id;
    it->align = kIsPart;
    memcpy(it->text, &part, sizeof part);
    it->x = x, it->y = y, it->w = w, it->h = h;
}

void overlay_image_add(int id, float x, float y, float w, float h, uint32_t tint) {
    if (mask_now() || !(w > 0.f) || !(h > 0.f)) return;
    const uint32_t strength = tint & 255, once = strength > 128 ? 128 : strength;
    const auto draw = [&](uint32_t part) { overlay_image_tint(image_light(id), x, y, w, h, (tint & ~255u) | (part * 255 + 64) / 128); };
    if (once) draw(once);
    if (strength > once) draw(strength - once);
}

void overlay_frame() {
    asked_frame();
    mask_frame();
    keep_waiting(*g_shown);
    for (size_t i = 0; i < g_building->count && g_shown->count < kOverlayMax; i++)
        if (!script_in_host(g_building->items[i].owner)) g_shown->items[g_shown->count++] = g_building->items[i];
    keep_waiting(*g_building);
    memcpy(g_painted->items, g_shown->items, g_shown->count * sizeof(Item));
    g_painted->count = g_shown->count;
    hold_slow(*g_painted, tick_ms());
    size_t left = g_painted->count;
    for (int owner = -1; owner < kMaxScripts && left > 0; owner++)
        for (size_t i = 0; i < g_painted->count; i++)
            if (g_painted->items[i].owner == owner) show(g_painted->items[i]), left--;
}

int layer_begin(int layer) {
    if (g_recording) return -1;
    prepare_store();
    if (layer == 0) {
        for (int i = 0; i < kLayerMax && layer == 0; i++)
            if (!g_layers[i].used) layer = i + 1;
        if (layer == 0) return -1;
        g_layers[layer - 1] = {true, kNone, kNone};
    }
    Layer* l = layer_at(layer);
    if (!l) return -1;
    empty(l);
    g_recording = layer;
    g_recorder = script_slot();
    return layer;
}

void layer_end() { g_recording = 0; }

void layer_draw(int layer, float dx, float dy) {
    const Layer* l = layer_at(layer);
    if (!l || layer == g_recording) return;
    for (uint16_t i = l->first; i != kNone; i = g_store->at[i].next) {
        const Item from = g_store->at[i];
        Item* it = add(from.rgba);
        if (!it) return;
        const uint16_t next = it->next;
        const int8_t owner = it->owner;
        *it = from;
        it->next = next, it->owner = owner;
        it->mask = mask_moved(from.mask, dx, dy);
        it->x += dx, it->y += dy;
    }
}

void layer_free(int layer) {
    Layer* l = layer_at(layer);
    if (!l) return;
    empty(l);
    l->used = false;
    if (g_recording == layer) g_recording = 0;
}

bool layer_exists(int layer) { return layer_at(layer) != nullptr; }

void layer_each(int layer, float aspect, void (*emit)(const Elem& e, void* user), void* user) {
    const Layer* l = layer_at(layer);
    if (!l || layer == g_recording) return;
    Elem e;
    for (uint16_t i = l->first; i != kNone; i = g_store->at[i].next)
        if (place(g_store->at[i], aspect, &e)) emit(e, user);
}

void overlay_reset() {
    g_building->count = g_shown->count = 0;
    mask_reset();
    hold_reset();
    g_recording = 0;
    g_store_ready = false;
    memset(g_layers, 0, sizeof g_layers);
}

}
}
