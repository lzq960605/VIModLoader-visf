#include "base.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <unordered_map>

namespace web {

Host host;

void logf(const char* f, ...) {
    char line[256];
    va_list ap;
    va_start(ap, f);
    vsnprintf(line, sizeof line, f, ap);
    va_end(ap);
    host.log(line);
}

namespace {
struct Names {
    std::vector<const std::string*> text;
    std::unordered_map<uint64_t, std::vector<Atom>> by_hash;
    const std::string nothing;
    Names() { text.push_back(&nothing); }
};
Names& names() {
    static Names* n = new Names;
    return *n;
}
uint64_t hash_of(const char* s, size_t n) {
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < n; i++) h = (h ^ static_cast<uint8_t>(s[i])) * 1099511628211ull;
    return h;
}
}

Atom atom(const char* s, size_t n) {
    if (n == 0) return 0;
    Names& t = names();
    std::vector<Atom>& same = t.by_hash[hash_of(s, n)];
    for (Atom a : same)
        if (t.text[a]->size() == n && !memcmp(t.text[a]->data(), s, n)) return a;
    t.text.push_back(new std::string(s, n));
    same.push_back(static_cast<Atom>(t.text.size() - 1));
    return same.back();
}
Atom atom(const char* s) { return atom(s, strlen(s)); }
const std::string& text_of(Atom a) { return *names().text[a]; }

std::string lowered(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = lower(c);
    return out;
}
std::string trimmed(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && is_space(s[a])) a++;
    while (b > a && is_space(s[b - 1])) b--;
    return s.substr(a, b - a);
}
bool starts(const std::string& s, const char* with) { return s.compare(0, strlen(with), with) == 0; }
bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

bool number(const char** s, float* out) {
    const char* p = *s;
    bool minus = false;
    if (*p == '-' || *p == '+') minus = *p++ == '-';
    const char* const first = p;
    double v = 0;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    size_t digits = static_cast<size_t>(p - first);
    if (*p == '.' && p[1] >= '0' && p[1] <= '9') {
        double unit = 0.1;
        for (p++; *p >= '0' && *p <= '9'; p++, unit /= 10, digits++) v += (*p - '0') * unit;
    }
    if (digits == 0) return false;
    if ((*p == 'e' || *p == 'E') && ((p[1] >= '0' && p[1] <= '9') || (p[1] == '-' && p[2] >= '0' && p[2] <= '9'))) {
        const bool down = p[1] == '-';
        int e = 0;
        for (p += down ? 2 : 1; *p >= '0' && *p <= '9'; p++) e = e * 10 + (*p - '0');
        for (; e > 0; e--) v = down ? v / 10 : v * 10;
    }
    *out = static_cast<float>(minus ? -v : v);
    *s = p;
    return true;
}

uint32_t next_char(const char** s, const char* end) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(*s);
    const uint8_t* const e = reinterpret_cast<const uint8_t*>(end);
    uint32_t c = *p++;
    const int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) c &= 0x3fu >> more;
    for (int i = 0; i < more && p < e && (*p & 0xc0) == 0x80; i++) c = c << 6 | (*p++ & 0x3f);
    *s = reinterpret_cast<const char*>(p);
    return c;
}
void put_char(std::string* s, uint32_t c) {
    if (c < 0x80) { *s += static_cast<char>(c); return; }
    if (c < 0x800) *s += static_cast<char>(0xc0 | c >> 6);
    else {
        if (c < 0x10000) *s += static_cast<char>(0xe0 | c >> 12);
        else *s += static_cast<char>(0xf0 | c >> 18), *s += static_cast<char>(0x80 | (c >> 12 & 0x3f));
        *s += static_cast<char>(0x80 | (c >> 6 & 0x3f));
    }
    *s += static_cast<char>(0x80 | (c & 0x3f));
}

Rect join(const Rect& a, const Rect& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    const float x = a.x < b.x ? a.x : b.x, y = a.y < b.y ? a.y : b.y;
    const float r = a.right() > b.right() ? a.right() : b.right(), d = a.bottom() > b.bottom() ? a.bottom() : b.bottom();
    return {x, y, r - x, d - y};
}
Rect meet(const Rect& a, const Rect& b) {
    const float x = a.x > b.x ? a.x : b.x, y = a.y > b.y ? a.y : b.y;
    const float r = a.right() < b.right() ? a.right() : b.right(), d = a.bottom() < b.bottom() ? a.bottom() : b.bottom();
    return r > x && d > y ? Rect{x, y, r - x, d - y} : Rect{};
}

}
