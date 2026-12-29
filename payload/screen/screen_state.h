#pragma once
#include "screen_json.h"
#include <pthread.h>

enum {
    RECENTS = 6,
    STATE_JSON_MAX = JSON_WORST * (int)(sizeof(struct ScreenState) + RECENTS * 96) + 512,
};

static struct {
    pthread_mutex_t lock;
    struct ScreenState now;
    char recent[RECENTS][sizeof(((struct ScreenState*)0)->item)];
    unsigned recents;
    int last;
    int open;
    unsigned run;
    int64_t asked;
    uint64_t version, seen;
} g_state = { .lock = PTHREAD_MUTEX_INITIALIZER };

static void state_reset(void) {
    pthread_mutex_lock(&g_state.lock);
    memset(&g_state.now, 0, sizeof g_state.now);
    g_state.now.seconds_left = -1;
    g_state.recents = 0;
    g_state.last = 0;
    g_state.run++;
    g_state.open = 1;
    g_state.version++;
    pthread_mutex_unlock(&g_state.lock);
}

static void state_remember(const char* item) {
    if (!*item || (g_state.recents && !strcmp(g_state.recent[0], item))) return;
    memmove(g_state.recent[1], g_state.recent[0], sizeof g_state.recent - sizeof g_state.recent[0]);
    memcpy(g_state.recent[0], item, sizeof g_state.recent[0]);
    if (g_state.recents < RECENTS) g_state.recents++;
}

static void state_set(const struct ScreenState* s) {
    struct ScreenState copy = *s;
    copy.mod[sizeof copy.mod - 1] = copy.item[sizeof copy.item - 1] = copy.message[sizeof copy.message - 1] = 0;
    pthread_mutex_lock(&g_state.lock);
    g_state.now = copy;
    state_remember(copy.item);
    g_state.version++;
    pthread_mutex_unlock(&g_state.lock);
}

static void state_farewell(int last) {
    pthread_mutex_lock(&g_state.lock);
    g_state.last = last;
    g_state.version++;
    pthread_mutex_unlock(&g_state.lock);
}

static uint64_t state_write(struct Text* t, int managed, unsigned long long changes, int64_t now_is) {
    char recent[RECENTS][sizeof g_state.recent[0]];
    pthread_mutex_lock(&g_state.lock);
    const struct ScreenState now = g_state.now;
    const unsigned recents = g_state.recents;
    const int last = g_state.last;
    const unsigned run = g_state.run;
    const int open = g_state.open;
    g_state.asked = now_is;
    const uint64_t version = g_state.version;
    memcpy(recent, g_state.recent, sizeof recent);
    pthread_mutex_unlock(&g_state.lock);
    put_state(t, &now, (const char (*)[sizeof recent[0]])recent, recents, last, open, managed, run, changes);
    return version;
}

static void state_closed(void) {
    pthread_mutex_lock(&g_state.lock);
    g_state.open = 0;
    pthread_mutex_unlock(&g_state.lock);
}
static void state_seen(uint64_t version) {
    pthread_mutex_lock(&g_state.lock);
    if (version > g_state.seen) g_state.seen = version;
    pthread_mutex_unlock(&g_state.lock);
}
static int64_t state_asked(void) {
    pthread_mutex_lock(&g_state.lock);
    const int64_t asked = g_state.asked;
    pthread_mutex_unlock(&g_state.lock);
    return asked;
}
static int state_all_seen(void) {
    pthread_mutex_lock(&g_state.lock);
    const int all = g_state.seen >= g_state.version;
    pthread_mutex_unlock(&g_state.lock);
    return all;
}
