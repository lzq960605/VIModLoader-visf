#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { RULES_CODE = 1, RULES_SCRIPT };
typedef void (*RulesFile)(void* who, const char* path, int runs);
void rules_look(const char* folder, void* who, RulesFile told);

typedef void (*RulesNeed)(void* who, const char* path, const char* what);
void rules_needs(const char* const* folders, int count, void* who, RulesNeed told);

int rules_is_root(const char* name);
int rules_is_code(const char* name);
int rules_is_model(const char* name);
int rules_is_useless(const char* name);
int rules_ends(const char* name, const char* end);
int rules_runs_here(const char* path);

#ifdef __cplusplus
}
#endif
