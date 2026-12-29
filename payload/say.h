#pragma once
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef SAY_PATH
#define SAY_MAX (4l << 20)
#define SAY_KEPT 5
static FILE* g_say;

static void say_name(char* out, size_t room, int back) {
    if (!back) snprintf(out, room, "%s", SAY_PATH);
    else if (back == 1) snprintf(out, room, "%s.anterior.log", SAY_PATH);
    else snprintf(out, room, "%s.anterior%d.log", SAY_PATH, back);
}
static void say_open(void) {
    char from[256], to[256];
    for (int i = SAY_KEPT; i > 0; i--) say_name(from, sizeof from, i - 1), say_name(to, sizeof to, i), rename(from, to);
    g_say = fopen(SAY_PATH, "w");
    if (g_say) setvbuf(g_say, 0, _IOLBF, 0);
}
static void say_keep(void) { if (g_say) fflush(g_say), fsync(fileno(g_say)); }
static void say_raw(const char* text, size_t n) {
    fwrite(text, 1, n, stdout);
    if (g_say && ftell(g_say) < SAY_MAX) fwrite(text, 1, n, g_say);
}
__attribute__((format(printf, 1, 2))) static int say(const char* format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(text, sizeof text, format, args);
    va_end(args);
    say_raw(text, strlen(text));
    say_keep();
    return n;
}

struct Notice { char unknown[45], text[3075]; };
int sceKernelSendNotificationRequest(int, struct Notice*, size_t, int);
__attribute__((unused, format(printf, 1, 2))) static void notice(const char* format, ...) {
    struct Notice n;
    va_list args;
    memset(&n, 0, sizeof n);
    va_start(args, format);
    vsnprintf(n.text, sizeof n.text, format, args);
    va_end(args);
    say("aviso: %s\n", n.text);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}
#define printf say
#else
static void say_keep(void) {}
static void say_raw(const char* text, size_t n) { fwrite(text, 1, n, stdout); }
#endif
