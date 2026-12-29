#pragma once
#include <stddef.h>

namespace vp {

struct PadWord {
    const char* xbox;
    const char* word;
    const char* symbol;
};
bool padword_after_press(const char* s, size_t at);
const PadWord* padword_exact(const char* s, size_t n);
const PadWord* padword_at(const char* s, size_t at, bool alone);
void padword_label(const char* s);

}
