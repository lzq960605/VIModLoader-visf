#include <stdlib.h>

#include "win_files.h"

namespace vp {
namespace pe {
namespace {

struct Text {
    char* p = nullptr;
    size_t n = 0, room = 0;
    bool ok = true;
    ~Text() { free(p); }
    void add(const char* s, size_t size) {
        if (n + size + 1 > room) {
            const size_t want = (n + size + 1) * 2;
            char* const more = static_cast<char*>(malloc(want));
            if (!more) { ok = false; return; }
            if (n) memcpy(more, p, n);
            free(p), p = more, room = want;
        }
        memcpy(p + n, s, size);
        p[n += size] = '\0';
    }
    void add(const char* s) { add(s, strlen(s)); }
};

struct Utf8Copy {
    char text[1024] = "";
    bool given;
    explicit Utf8Copy(const wchar_t* w) : given(w) { if (w) WideCharToMultiByte(CP_UTF8, 0, w, -1, text, sizeof text, nullptr, nullptr); }
};

void read_text(const char* path, Text* out) {
    size_t size = 0;
    char* const data = vfs_load(path, &size);
    if (!data) return out->add("", 0);
    const uint8_t* const b = reinterpret_cast<const uint8_t*>(data);
    if (size >= 2 && b[0] == 0xff && b[1] == 0xfe) {
        const int units = static_cast<int>((size - 2) / 2);
        const wchar_t* const w = reinterpret_cast<const wchar_t*>(data + 2);
        const int n = units ? WideCharToMultiByte(CP_UTF8, 0, w, units, nullptr, 0, nullptr, nullptr) : 0;
        char* const text = n > 0 ? static_cast<char*>(malloc(static_cast<size_t>(n))) : nullptr;
        if (text) out->add(text, static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, w, units, text, n, nullptr, nullptr)));
        else out->add("", 0);
        free(text);
    } else {
        const size_t skip = size >= 3 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf ? 3 : 0;
        out->add(data + skip, size - skip);
    }
    free(data);
}

struct Span { const char *from, *to; size_t size() const { return static_cast<size_t>(to - from); } };
bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }
Span trimmed(Span s) {
    while (s.from < s.to && blank(*s.from)) s.from++;
    while (s.to > s.from && blank(s.to[-1])) s.to--;
    return s;
}
bool same(Span s, const char* name) { return s.size() == strlen(name) && !strncasecmp(s.from, name, s.size()); }

struct IniLine {
    enum What { Other, Section, Entry } what;
    Span whole;
    Span name, value;
};
bool next_line(const char** at, IniLine* out) {
    if (!**at) return false;
    const char* end = strchr(*at, '\n');
    const Span whole = {*at, end ? end + 1 : *at + strlen(*at)};
    const Span s = trimmed({whole.from, end ? end : whole.to});
    *out = {IniLine::Other, whole, {}, {}};
    *at = whole.to;
    if (s.from == s.to || *s.from == ';') return true;
    if (*s.from == '[') {
        const char* const close = static_cast<const char*>(memchr(s.from, ']', s.size()));
        out->what = IniLine::Section, out->name = trimmed({s.from + 1, close ? close : s.to});
    } else if (const char* const eq = static_cast<const char*>(memchr(s.from, '=', s.size()))) {
        out->what = IniLine::Entry, out->name = trimmed({s.from, eq}), out->value = trimmed({eq + 1, s.to});
        const Span v = out->value;
        if (v.size() >= 2 && (*v.from == '"' || *v.from == '\'') && v.to[-1] == *v.from) out->value = {v.from + 1, v.to - 1};
    }
    return true;
}

void look_up(const char* text, const Utf8Copy& section, const Utf8Copy& key, const char* otherwise, Text* out, bool* list) {
    *list = !section.given || !key.given;
    bool inside = false;
    IniLine l;
    for (const char* at = text; next_line(&at, &l);) {
        if (l.what == IniLine::Section) {
            inside = section.given && same(l.name, section.text);
            if (!section.given) out->add(l.name.from, l.name.size()), out->add("", 1);
        } else if (l.what == IniLine::Entry && inside) {
            if (!key.given) out->add(l.name.from, l.name.size()), out->add("", 1);
            else if (same(l.name, key.text)) return out->add(l.value.from, l.value.size());
        }
    }
    if (!*list) out->add(otherwise);
    else out->add("", 0);
}

uint32_t GetPrivateProfileStringW(const wchar_t* section, const wchar_t* key, const wchar_t* otherwise, wchar_t* out, uint32_t cap, const wchar_t* file) {
    char path[kVfsName];
    if (!out || !cap) return 0;
    Text text, found;
    const bool named = to_local(file, path);
    if (named) read_text(path, &text);
    else text.add("", 0);
    bool list;
    look_up(text.p ? text.p : "", Utf8Copy(section), Utf8Copy(key), Utf8Copy(otherwise).text, &found, &list);
    const uint32_t ends = list ? 2 : 1;
    if (cap < ends) return out[0] = 0, 0;
    const int need = found.n ? MultiByteToWideChar(CP_UTF8, 0, found.p, static_cast<int>(found.n), nullptr, 0) : 0;
    wchar_t* const wide = need > 0 ? static_cast<wchar_t*>(malloc(static_cast<size_t>(need) * sizeof *wide)) : nullptr;
    uint32_t n = 0;
    if (wide) {
        MultiByteToWideChar(CP_UTF8, 0, found.p, static_cast<int>(found.n), wide, need);
        for (; n < static_cast<uint32_t>(need) && n + ends < cap + (list ? 1 : 0); n++) out[n] = wide[n];
    }
    free(wide);
    if (list && n && n + 1 > cap - 1) n = cap - 2, out[n] = 0;
    out[n] = 0;
    if (list && n + 1 < cap) out[n + 1] = 0;
    set_error(named ? kErrNone : kErrFileNotFound);
    return n;
}
uint32_t GetPrivateProfileIntW(const wchar_t* section, const wchar_t* key, int otherwise, const wchar_t* file) {
    wchar_t text[32];
    if (!GetPrivateProfileStringW(section, key, nullptr, text, 32, file)) return static_cast<uint32_t>(otherwise);
    const wchar_t* p = text;
    const bool minus = *p == '-';
    uint32_t v = 0;
    for (p += minus; *p >= '0' && *p <= '9'; p++) v = v * 10 + static_cast<uint32_t>(*p - '0');
    return minus ? 0 - v : v;
}

int WritePrivateProfileStringW(const wchar_t* section, const wchar_t* key, const wchar_t* value, const wchar_t* file) {
    char path[kVfsName];
    if (!section || !to_local(file, path)) return section ? 0 : answer(true, 0);
    const Utf8Copy in(section), what(key), now(value);
    Text text, out;
    read_text(path, &text);
    bool inside = false, seen = false, done = !key || !value;
    const auto put = [&] { out.add(what.text), out.add("="), out.add(now.text), out.add("\r\n"), done = true; };
    IniLine l;
    size_t filled = 0;
    Text tail;
    for (const char* at = text.p ? text.p : ""; next_line(&at, &l);) {
        if (l.what == IniLine::Section) {
            if (inside && !done) {
                tail.n = 0, tail.add(out.p + filled, out.n - filled), out.n = filled;
                put(), out.add(tail.p, tail.n);
            }
            inside = same(l.name, in.text), seen = seen || inside;
        }
        if (inside && !key) continue;
        if (inside && l.what == IniLine::Entry && same(l.name, what.text)) {
            if (value && !done) put();
            filled = out.n;
            continue;
        }
        out.add(l.whole.from, l.whole.size());
        if (l.whole.to[-1] != '\n') out.add("\r\n");
        if (l.what != IniLine::Other) filled = out.n;
    }
    if (!done) {
        if (!seen) out.add("["), out.add(in.text), out.add("]\r\n");
        else tail.n = 0, tail.add(out.p + filled, out.n - filled), out.n = filled;
        put();
        if (seen) out.add(tail.p, tail.n);
    }
    return answer(text.ok && out.ok && tail.ok && vfs_write(path, out.p ? out.p : "", out.n), kErrAccess);
}

const Row kRows[] = {VP_ROW(GetPrivateProfileStringW), VP_ROW(GetPrivateProfileIntW), VP_ROW(WritePrivateProfileStringW)};
const Table kTable = table_of(kRows);

}

const Table* ini_table() { return &kTable; }

}
}
