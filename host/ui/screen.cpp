#include "screen.h"

#include <string.h>

#include "native_call.h"
#include "outside.h"
#include "tick.h"

namespace vp {
namespace ui {
namespace {

struct List {
    Elem elems[kMaxElems];
    size_t count;
};

Outside<List> g_back;
Outside<List> g_front;
bool g_pending;
bool g_queued;
bool g_repaint;
uint16_t g_seq;
ScreenSize g_size = kDefaultSize;
Backend g_backend;
bool g_has_backend;
ScreenStats g_stats;

bool g_cut;
Box g_clip;

Elem* push_elem() {
    if (g_back->count >= kMaxElems) {
        g_stats.dropped++;
        return nullptr;
    }
    Elem* e = &g_back->elems[g_back->count++];
    memset(e, 0, sizeof *e);
    e->seq = g_seq++;
    e->cut = g_cut, e->clip = g_clip;
    return e;
}

int8_t clamp_layer(int layer) {
    if (layer < -128) return -128;
    if (layer > 127) return 127;
    return static_cast<int8_t>(layer);
}

void flush_cb(void*) {
    g_queued = false;
    screen_flush();
}

void sort_front(uint16_t* order, size_t n) {
    for (size_t i = 0; i < n; i++) order[i] = static_cast<uint16_t>(i);
    for (size_t i = 1; i < n; i++) {
        const uint16_t cur = order[i];
        const Elem& c = g_front->elems[cur];
        size_t j = i;
        while (j > 0) {
            const Elem& p = g_front->elems[order[j - 1]];
            if (p.layer < c.layer || (p.layer == c.layer && p.seq <= c.seq)) break;
            order[j] = order[j - 1];
            j--;
        }
        order[j] = cur;
    }
}

}

PxRect to_px(const Elem& e, ScreenSize s) {
    return {e.x * static_cast<float>(s.w), e.y * static_cast<float>(s.h),
            e.w * static_cast<float>(s.w), e.h * static_cast<float>(s.h)};
}

void screen_set_backend(const Backend* b) {
    g_has_backend = b && (b->elem || b->list);
    if (g_has_backend) g_backend = *b;
}

void screen_set_size(ScreenSize s) {
    if (s.w && s.h) g_size = s;
}

ScreenSize screen_size() { return g_size; }

void screen_begin() {
    g_back->count = 0;
    g_seq = 0;
}

bool rect(float x, float y, float w, float h, Rgba c, int layer, float turn) {
    if (w <= 0.f || h <= 0.f) return false;
    Elem* e = push_elem();
    if (!e) return false;
    e->kind = Kind::Rect;
    e->layer = clamp_layer(layer);
    e->x = x;
    e->y = y;
    e->w = w;
    e->h = h;
    e->turn = turn;
    e->colour = c;
    return true;
}

bool text(const char* s, float x, float y, float scale, Rgba c, int layer, uint8_t font,
          bool centre) {
    if (!s) return false;
    Elem* e = push_elem();
    if (!e) return false;
    e->kind = Kind::Text;
    e->layer = clamp_layer(layer);
    e->x = x;
    e->y = y;
    e->colour = c;
    e->scale = scale;
    e->font = font;
    e->centre = centre;
    strncpy(e->text, s, kTextMax - 1);
    e->text[kTextMax - 1] = '\0';
    return true;
}

bool image(int id, float x, float y, float w, float h, Rgba c, int layer) {
    if (id < 0 || !rect(x, y, w, h, c, layer)) return false;
    Elem& e = g_back->elems[g_back->count - 1];
    e.kind = Kind::Image;
    e.image = id;
    return true;
}

void screen_clip(const Box* clip) { g_cut = clip != nullptr, g_clip = clip ? *clip : Box{}; }

bool outline(float x, float y, float w, float h, float thick_px, Rgba c, int layer) {
    const float tx = thick_px / static_cast<float>(g_size.w);
    const float ty = thick_px / static_cast<float>(g_size.h);
    if (tx <= 0.f || ty <= 0.f || w <= 2 * tx || h <= 2 * ty) return false;
    bool ok = rect(x, y, w, ty, c, layer);
    ok = rect(x, y + h - ty, w, ty, c, layer) && ok;
    ok = rect(x, y + ty, tx, h - 2 * ty, c, layer) && ok;
    ok = rect(x + w - tx, y + ty, tx, h - 2 * ty, c, layer) && ok;
    return ok;
}

bool screen_submit() {
    g_stats.built++;
    if (g_pending) g_stats.overwritten++;
    memcpy(g_front->elems, g_back->elems, g_back->count * sizeof(Elem));
    g_front->count = g_back->count;
    g_pending = true;
    if (g_repaint || g_queued) return true;
    if (!vp::queue_push(flush_cb, nullptr)) {
        g_stats.queue_full++;
        return false;
    }
    g_queued = true;
    return true;
}

void screen_flush() {
    if (!g_pending) return;
    if (!vp::in_tick() || vp::in_call()) {
        g_stats.refused++;
        return;
    }
    g_pending = false;
    g_stats.last_count = g_front->count;
    if (!g_has_backend) {
        g_stats.no_backend++;
        return;
    }
    uint16_t order[kMaxElems];
    sort_front(order, g_front->count);
    if (g_backend.begin) g_backend.begin(g_size, vp::frame(), g_backend.user);
    if (g_backend.list) {
        static const Elem* all[kMaxElems];
        for (size_t i = 0; i < g_front->count; i++) all[i] = &g_front->elems[order[i]];
        g_backend.list(all, g_front->count, g_size, g_backend.user);
    } else {
        for (size_t i = 0; i < g_front->count; i++) g_backend.elem(g_front->elems[order[i]], g_size, g_backend.user);
    }
    if (g_backend.end) g_backend.end(g_backend.user);
    g_stats.flushed++;
}

void screen_set_repaint(bool on) { g_repaint = on; }

void screen_repaint() {
    if (g_front->count == 0) return;
    g_pending = true;
    screen_flush();
}

ScreenStats screen_stats() { return g_stats; }
size_t screen_building_count() { return g_back->count; }

void screen_reset() {
    g_back->count = 0;
    g_front->count = 0;
    g_pending = false;
    g_queued = false;
    g_repaint = false;
    g_seq = 0;
    g_size = kDefaultSize;
    g_has_backend = false;
    memset(&g_stats, 0, sizeof g_stats);
}

}
}
