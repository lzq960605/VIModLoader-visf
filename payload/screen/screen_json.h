#pragma once
#include "screen.h"
#include "screen_text.h"

static long long json_ms(double seconds) { return seconds >= 0 && seconds < 1e9 ? (long long)(seconds * 1000) : -1; }

#define PUT_FIELD(t, name, field) (put_word(t, ",\"" name "\":"), put_text(t, field, sizeof field))
static void put_state(struct Text* t, const struct ScreenState* s, const char (*recent)[sizeof s->item], unsigned recents,
                      int last, int open, int managed, unsigned run, unsigned long long changes) {
    char numbers[240];
    snprintf(numbers, sizeof numbers, "{\"phase\":%d,\"done\":%u,\"total\":%u,\"failed\":%u,\"left\":%lld,\"last\":%d,\"open\":%d,\"manage\":%d,\"run\":%u,\"rev\":%llu", s->phase, s->done,
             s->total, s->failed, json_ms(s->seconds_left), last, open, managed, run, changes);
    put_word(t, numbers);
    PUT_FIELD(t, "mod", s->mod);
    PUT_FIELD(t, "item", s->item);
    PUT_FIELD(t, "message", s->message);
    put_word(t, ",\"recent\":[");
    for (unsigned i = 0; i < recents; i++) {
        if (i) put_word(t, ",");
        put_text(t, recent[i], sizeof recent[i]);
    }
    put_word(t, "]}");
}
