#include "rules.h"

#include <stdio.h>

__attribute__((format(printf, 1, 2))) static inline int quiet(const char* format, ...) { (void)format; return 0; }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wundefined-internal"
#ifndef __PROSPERO__
#include "../tests/fake/nogame.h"
#endif
#include "../say.h"
#define printf quiet
#ifndef SAVES_DIR
#define SAVES_DIR ""
#endif
#include "../modfolder.h"
#include "../modneeds.h"
#undef printf
#pragma clang diagnostic pop

enum { PE_MACHINE = 4, PE_X64 = 0x8664, PE_AT = 0x3c };

void rules_look(const char* folder, void* who, RulesFile told) {
    struct ModSet s = {0};
    mods_add(&s, folder);
    for (int i = 0; i < s.count; i++) {
        const char* const name = s.list[i].name;
        told(who, s.list[i].path, is_mod_file(name) ? RULES_CODE : need_machine(name) >= 0 ? RULES_SCRIPT : 0);
    }
    mods_free(&s);
}
void rules_needs(const char* const* folders, int count, void* who, RulesNeed told) {
    struct ModSet s = {0};
    for (int i = 0; i < count; i++) mods_add(&s, folders[i]);
    mods_needs(&s, who, told);
    mods_free(&s);
}
int rules_is_root(const char* name) { return is_root_name(name); }
int rules_is_code(const char* name) { return is_dll_name(name); }
int rules_is_model(const char* name) { return is_pack_part(name) || name_ends(name, ".pft"); }
int rules_is_useless(const char* name) { return is_useless(name) || is_picture(name); }
int rules_ends(const char* name, const char* end) { return name_ends(name, end); }

int rules_runs_here(const char* path) {
    uint8_t head[4096];
    const int fd = open(path, O_RDONLY | O_NOFOLLOW);
    const ssize_t n = fd >= 0 ? read(fd, head, sizeof head) : -1;
    uint32_t at = 0;
    uint16_t machine = 0;
    if (fd >= 0) close(fd);
    if (n <= 0 || !dll_size(head, (size_t)n)) return 0;
    memcpy(&at, head + PE_AT, sizeof at);
    memcpy(&machine, head + at + PE_MACHINE, sizeof machine);
    return machine == PE_X64;
}
