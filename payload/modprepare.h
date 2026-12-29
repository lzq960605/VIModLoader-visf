#pragma once
#include "modfolder.h"
#include "prepare.h"

#define PREPARE_EVERY 5

static void prepare_start(const struct PrepareHooks* hooks, const char* store) {
    prepare_begin(hooks, store);
    g_loose_refused = prepare_refused;
}
static enum PrepareState prepare_idle(const char* const* roots, int count) {
    static int wait;
    if (wait-- > 0) return PREPARE_SAME;
    const enum PrepareState state = prepare_look(roots, count, 1);
    wait = state == PREPARE_WAIT ? 0 : PREPARE_EVERY;
    return state;
}
static void add_converted(struct ModSet* s, int over) {
    const char* folder;
    for (int i = 0, is_over = 0; (folder = prepare_folder(i, &is_over)); i++) if (is_over == over) mods_add_ours(s, folder);
}
static void mods_gather(struct ModSet* s, const char* const* roots, int count) {
    add_converted(s, 0);
    for (int i = 0; i < count; i++) {
        if (i) printf("mods: tambien en %s\n", roots[i]);
        mods_add(s, roots[i]);
    }
    add_converted(s, 1);
    mods_share(s);
}
