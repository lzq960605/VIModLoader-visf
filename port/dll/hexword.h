#pragma once
#include <stdint.h>

namespace vp {

inline uint64_t hex_word(const char** at) {
    uint64_t v = 0;
    const char* c = *at;
    for (; (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'f'); c++) v = v << 4 | static_cast<uint64_t>(*c <= '9' ? *c - '0' : *c - 'a' + 10);
    *at = *c == ' ' ? c + 1 : c;
    return v;
}

}
