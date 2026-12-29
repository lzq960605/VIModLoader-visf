#pragma once
#include <stddef.h>

namespace vp {

inline bool letter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c & 0x80); }
inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline bool in_word(char c) { return letter(c) || digit(c) || c == '_' || c == '-' || c == '\''; }

inline bool starts(const char* s, const char* with) {
    while (*with && *s == *with) s++, with++;
    return !*with;
}
inline size_t gap_before(const char* s, size_t at) {
    size_t n = 0;
    while (n < at && s[at - n - 1] == ' ') n++;
    return n;
}
inline size_t gap_after(const char* s) {
    size_t n = 0;
    while (s[n] == ' ') n++;
    return n;
}

}
