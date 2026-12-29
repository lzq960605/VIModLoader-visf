#pragma once
#include <stddef.h>
#include <string.h>
#include <strings.h>

static int starts(const char* s, size_t n, const char* with) { return n >= strlen(with) && !memcmp(s, with, strlen(with)); }
static size_t request_end(const char* s, size_t n) {
    for (size_t i = 4; i <= n; i++) if (!memcmp(s + i - 4, "\r\n\r\n", 4)) return i;
    return 0;
}
static int header_find(const char* s, size_t head, const char* name, const char** value, size_t* size) {
    const size_t letters = strlen(name);
    const char* const end = s + head - 2;
    int times = 0;
    for (const char* line = memchr(s, '\n', head); line && ++line < end; line = memchr(line, '\n', (size_t)(end - line))) {
        const char* stop = memchr(line, '\r', (size_t)(end + 1 - line));
        if (!stop) break;
        if ((size_t)(stop - line) <= letters || line[letters] != ':' || strncasecmp(line, name, letters)) continue;
        const char* at = line + letters + 1;
        while (at < stop && (*at == ' ' || *at == '\t')) at++;
        while (stop > at && (stop[-1] == ' ' || stop[-1] == '\t')) stop--;
        *value = at;
        *size = (size_t)(stop - at);
        times++;
    }
    return times;
}
static int header_wrong(const char* s, size_t head, const char* name, const char* want) {
    const char* value = 0;
    size_t size = 0;
    if (header_find(s, head, name, &value, &size) != 1 || size != strlen(want)) return 1;
    unsigned char differ = 0;
    for (size_t i = 0; i < size; i++) differ |= (unsigned char)(value[i] ^ want[i]);
    return differ != 0;
}
static long request_body(const char* s, size_t head) {
    const char* value = 0;
    size_t size = 0;
    long n = 0;
    if (header_find(s, head, "Transfer-Encoding", &value, &size)) return -1;
    const int times = header_find(s, head, "Content-Length", &value, &size);
    if (!times) return 0;
    if (times > 1 || !size || size > 9) return -1;
    for (size_t i = 0; i < size; i++) {
        if (value[i] < '0' || value[i] > '9') return -1;
        n = n * 10 + value[i] - '0';
    }
    return n;
}
