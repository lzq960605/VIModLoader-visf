#include "screen_http.h"

enum {
    FAREWELL_MS = 4000, FAREWELL_STEP_MS = 20,
    WATCHED_MS = 4000,
};

extern const char screen_page_begin[], screen_page_end[], screen_font_begin[], screen_font_end[];

#ifdef __PROSPERO__
int sceUserServiceInitialize(void*);
int sceSystemServiceLaunchWebBrowser(const char* uri, void*);
static int screen_launch(const char* url) {
    sceUserServiceInitialize(0);
    return sceSystemServiceLaunchWebBrowser(url, 0) < 0 ? -1 : 0;
}
#else
int screen_launch(const char* url);
#endif

static pthread_mutex_t g_gate = PTHREAD_MUTEX_INITIALIZER;
static struct Server* g_server;
static struct ScreenApp g_app;
static int g_open;

static struct Server* start(const struct ScreenApp* app) {
    return server_start(screen_page_begin, (size_t)(screen_page_end - screen_page_begin), screen_font_begin,
                        (size_t)(screen_font_end - screen_font_begin), app);
}
static int show(const struct Server* s) {
    char url[40];
    snprintf(url, sizeof url, "%s/", s->origin);
    return screen_launch(url);
}
static int watched(void) {
    const int64_t asked = state_asked();
    return asked && now_ms() - asked < WATCHED_MS;
}

static int open_now(void) {
    if (g_open) return 0;
    if (g_server && watched()) { state_reset(); g_open = 1; return 0; }
    if (g_server) {
        if (show(g_server)) return -1;
        state_reset();
        g_open = 1;
        return 0;
    }
    struct Server* const s = start(0);
    if (!s) return -1;
    state_reset();
    if (show(s)) { server_stop(s); return -1; }
    g_server = s;
    g_open = 1;
    return 0;
}

int screen_open(void) {
    pthread_mutex_lock(&g_gate);
    const int result = open_now();
    pthread_mutex_unlock(&g_gate);
    return result;
}

void screen_set(const struct ScreenState* s) { state_set(s); }

void screen_close(void) {
    pthread_mutex_lock(&g_gate);
    if (g_open) {
        const int stays = g_server->app != 0;
        state_farewell(!stays);
        const int64_t until = now_ms() + FAREWELL_MS;
        while (!state_all_seen() && now_ms() < until) usleep(FAREWELL_STEP_MS * 1000);
        if (!stays) {
            server_stop(g_server);
            g_server = 0;
        }
        state_closed();
        g_open = 0;
    }
    pthread_mutex_unlock(&g_gate);
}

int screen_serve(const struct ScreenApp* app) {
    pthread_mutex_lock(&g_gate);
    int result = -1;
    if (!g_server) {
        g_app = *app;
        g_server = start(&g_app);
        result = g_server ? 0 : -1;
    }
    pthread_mutex_unlock(&g_gate);
    return result;
}
int screen_show(void) {
    pthread_mutex_lock(&g_gate);
    const int result = g_server ? show(g_server) : -1;
    pthread_mutex_unlock(&g_gate);
    return result;
}
unsigned screen_port(void) {
    pthread_mutex_lock(&g_gate);
    const unsigned port = g_server ? g_server->port : 0;
    pthread_mutex_unlock(&g_gate);
    return port;
}
int screen_watched(void) { return watched(); }
void screen_unserve(void) {
    pthread_mutex_lock(&g_gate);
    if (g_server && g_server->app) {
        server_stop(g_server);
        g_server = 0;
        g_open = 0;
    }
    pthread_mutex_unlock(&g_gate);
}
