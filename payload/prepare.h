#pragma once
#include "screen/screen.h"
#ifdef __cplusplus
extern "C" {
#endif

struct PrepareHooks {
    void (*say)(const char* text);
    void (*notice)(const char* text);
    int (*open)(void);
    void (*set)(const struct ScreenState*);
    void (*close)(void);
};
enum PrepareState {
    PREPARE_SAME,
    PREPARE_WAIT,
    PREPARE_READY,
    PREPARE_MISSING,
    PREPARE_BAD,
};
void prepare_begin(const struct PrepareHooks* hooks, const char* store);
enum PrepareState prepare_look(const char* const* roots, int count, int may_work);
const char* prepare_folder(int i, int* over);
int prepare_refused(const char* path);

#ifdef __cplusplus
}
#endif
