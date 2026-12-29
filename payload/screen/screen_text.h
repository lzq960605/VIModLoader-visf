#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { JSON_WORST = 6 };

struct Text { char* at; size_t used, size; };

static void put(struct Text* t, const char* s, size_t n) {
    if (n > t->size - t->used) n = t->size - t->used;
    memcpy(t->at + t->used, s, n);
    t->used += n;
}
static void put_word(struct Text* t, const char* s) { put(t, s, strlen(s)); }

static int utf8_tail(unsigned char c) { return (c & 0xc0) == 0x80; }
static size_t utf8_said(unsigned char c) {
    return c < 0x80 ? 1 : c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
}
static size_t utf8_letter(const unsigned char* s, size_t left) {
    const size_t n = utf8_said(*s);
    if (!n || n > left) return 0;
    for (size_t i = 1; i < n; i++) if (!utf8_tail(s[i])) return 0;
    if ((*s == 0xe0 && s[1] < 0xa0) || (*s == 0xed && s[1] > 0x9f)) return 0;
    if ((*s == 0xf0 && s[1] < 0x90) || (*s == 0xf4 && s[1] > 0x8f)) return 0;
    return n;
}
static int utf8_cut(const unsigned char* s, size_t left) {
    if (utf8_said(*s) <= left) return 0;
    for (size_t i = 1; i < left; i++) if (!utf8_tail(s[i])) return 0;
    return 1;
}

static void put_text(struct Text* t, const char* text, size_t size) {
    const unsigned char* s = (const unsigned char*)text;
    size_t left = strnlen(text, size);
    put_word(t, "\"");
    while (left && !utf8_cut(s, left)) {
        const size_t n = utf8_letter(s, left);
        char code[8];
        if (!n) put_word(t, "\xef\xbf\xbd");
        else if (n == 1 && (*s < ' ' || *s == '"' || *s == '\\' || *s == '<' || *s == 0x7f)) {
            snprintf(code, sizeof code, "\\u%04x", *s);
            put_word(t, code);
        } else put(t, (const char*)s, n);
        s += n ? n : 1;
        left -= n ? n : 1;
    }
    put_word(t, "\"");
}
