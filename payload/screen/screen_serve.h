#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

struct ScreenReply { int status; char* json; size_t size; };
struct ScreenApp {
    void* who;
    void (*answer)(void* who, const char* order, size_t size, struct ScreenReply* reply);
    unsigned long long (*changes)(void* who);
    void (*say)(const char* text);
};

enum { SCREEN_PORT = 7442 };
int screen_serve(const struct ScreenApp* app);
int screen_show(void);
unsigned screen_port(void);
int screen_watched(void);
void screen_unserve(void);

#ifdef __cplusplus
}
#endif
