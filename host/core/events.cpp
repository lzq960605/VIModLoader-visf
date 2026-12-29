#include "events.h"

#include <string.h>

namespace vp {
namespace {

struct Subscriber {
    int id;
    char name[kEventName];
    EventHandler handler;
    void* ctx;
};
struct Event {
    char name[kEventName];
    char json[kEventText];
};

Subscriber g_subs[kEventSubscribers];
Event g_queue[kEventQueue];
int g_head, g_count, g_last_id;

bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == ':' || c == '.' || c == '-';
}

bool good_name(const char* s) {
    size_t n = 0;
    if (!s) return false;
    while (s[n] && name_char(s[n])) n++;
    return n > 0 && s[n] == '\0' && n < kEventName;
}

bool any(const char* s) { return s && s[0] == '*' && s[1] == '\0'; }

}

int event_subscribe(const char* name, EventHandler h, void* ctx) {
    if (!h || (!any(name) && !good_name(name))) return 0;
    for (Subscriber& s : g_subs) {
        if (s.id) continue;
        strncpy(s.name, name, kEventName - 1);
        s.name[kEventName - 1] = '\0';
        s.handler = h;
        s.ctx = ctx;
        return s.id = ++g_last_id;
    }
    return 0;
}

bool event_unsubscribe(int id) {
    for (Subscriber& s : g_subs) {
        if (id <= 0 || s.id != id) continue;
        s.id = 0;
        return true;
    }
    return false;
}

bool event_emit(const char* name, const char* json) {
    const char* text = json ? json : "null";
    if (!good_name(name) || strlen(text) >= kEventText || g_count == kEventQueue) return false;
    Event& e = g_queue[(g_head + g_count++) % kEventQueue];
    strncpy(e.name, name, kEventName);
    strncpy(e.json, text, kEventText);
    return true;
}

void events_frame() {
    for (int left = g_count; left > 0; left--) {
        const Event e = g_queue[g_head];
        g_head = (g_head + 1) % kEventQueue;
        g_count--;
        const int last = g_last_id;
        for (Subscriber& s : g_subs)
            if (s.id && s.id <= last && (any(s.name) || strcmp(s.name, e.name) == 0)) s.handler(e.name, e.json, s.ctx);
    }
}

void events_reset() {
    memset(g_subs, 0, sizeof g_subs);
    g_head = g_count = g_last_id = 0;
}

}
