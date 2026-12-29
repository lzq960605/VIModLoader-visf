#include "notify.h"

#include <string.h>

#include "font.h"
#include "screen.h"
#include "tick.h"

namespace vp {
namespace ui {
namespace {

constexpr int kToastLines = 4;

char g_queue[kNotifyQueue][kNotifyTextMax];
size_t g_head;
size_t g_count;
char g_current[kNotifyTextMax];
bool g_showing;
uint32_t g_since;
bool g_text_enabled = true;
NotifyStats g_stats;

uint32_t left() {
    const uint32_t passed = g_showing ? tick_ms() - g_since : kToastMs;
    return passed < kToastMs ? kToastMs - passed : 0;
}

bool pop(char* out) {
    if (g_count == 0) return false;
    memcpy(out, g_queue[g_head], kNotifyTextMax);
    g_head = (g_head + 1) % kNotifyQueue;
    g_count--;
    return true;
}

bool same_text(const char* stored, const char* t) {
    char cut[kNotifyTextMax];
    strncpy(cut, t, kNotifyTextMax - 1);
    cut[kNotifyTextMax - 1] = '\0';
    return strcmp(stored, cut) == 0;
}

bool merge_repeat(const char* t) {
    if (g_count > 0) return same_text(g_queue[(g_head + g_count - 1) % kNotifyQueue], t);
    if (left() == 0 || !same_text(g_current, t)) return false;
    g_since = tick_ms();
    return true;
}

int wrap(const char* t, float width, float scale, float aspect, char lines[kToastLines][kTextMax]) {
    int n = 0;
    while (*t && n < kToastLines) {
        size_t fits = 0;
        for (size_t end = 1; end < kTextMax; end++) {
            if (t[end] != ' ' && t[end] != '\0') continue;
            char* line = lines[n];
            memcpy(line, t, end);
            line[end] = '\0';
            if (fits && font_width(line, scale, aspect) > width) break;
            fits = end;
            if (t[end] == '\0') break;
        }
        if (fits == 0) fits = strlen(t) < kTextMax - 1 ? strlen(t) : kTextMax - 1;
        memcpy(lines[n], t, fits);
        lines[n++][fits] = '\0';
        t += fits;
        while (*t == ' ') t++;
    }
    return n;
}

void draw_toast() {
    const Rgba bg = {10, 10, 20, 220};
    const Rgba accent = {200, 40, 120, 255};
    const Rgba fg = {240, 240, 240, 255};
    const float x = 0.02f, w = 0.30f, line_h = 0.030f, scale = 0.33f, bottom = 0.85f;
    const ScreenSize px = screen_size();
    char lines[kToastLines][kTextMax];
    const int n = wrap(g_current, w - 0.02f, scale, static_cast<float>(px.w) / static_cast<float>(px.h), lines);
    const float h = 0.020f + line_h * static_cast<float>(n), y = bottom - h;
    rect(x, y, w, h, bg, 10);
    rect(x, y, 0.004f, h, accent, 11);
    for (int i = 0; g_text_enabled && i < n; i++)
        text(lines[i], x + 0.01f, y + 0.010f + line_h * static_cast<float>(i), scale, fg, 12);
}

}

bool notify(const char* t) {
    if (t && merge_repeat(t)) return true;
    if (!t || g_count >= kNotifyQueue) {
        g_stats.dropped++;
        return false;
    }
    char* slot = g_queue[(g_head + g_count) % kNotifyQueue];
    strncpy(slot, t, kNotifyTextMax - 1);
    slot[kNotifyTextMax - 1] = '\0';
    g_count++;
    return true;
}

void notify_frame() {
    if (left() == 0) {
        g_showing = false;
        char next[kNotifyTextMax];
        if (pop(next)) {
            memcpy(g_current, next, kNotifyTextMax);
            g_showing = true;
            g_since = tick_ms();
            g_stats.shown_toast++;
        }
    }
    if (g_showing) draw_toast();
}

void notify_set_text_enabled(bool on) { g_text_enabled = on; }

NotifyState notify_state() {
    NotifyState s{};
    s.ms_left = left();
    s.showing = s.ms_left > 0;
    s.text = s.showing ? g_current : nullptr;
    s.queued = g_count;
    return s;
}

NotifyStats notify_stats() { return g_stats; }

void notify_reset() {
    g_head = 0;
    g_count = 0;
    g_showing = false;
    g_current[0] = '\0';
    g_text_enabled = true;
    memset(&g_stats, 0, sizeof g_stats);
}

}
}

extern "C" void vp_impl_showNotification(void* utf8) {
    vp::ui::notify(static_cast<const char*>(utf8));
}
