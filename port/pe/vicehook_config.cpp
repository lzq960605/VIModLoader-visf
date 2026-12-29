#include "../rt/vfs.h"
#include "vicehook.h"
#include "win_files.h"

namespace vp {
namespace pe {
namespace {

constexpr size_t kMostIni = 1u << 20, kMostLog = 1u << 20;
constexpr int kInis = 32;
constexpr uint32_t kSaveMs = 500;

struct Span { const char *from, *to; size_t size() const { return static_cast<size_t>(to - from); } };
bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }
Span trimmed(Span s) {
    while (s.from < s.to && blank(*s.from)) s.from++;
    while (s.to > s.from && blank(s.to[-1])) s.to--;
    return s;
}
bool same(Span s, const char* name) { return s.size() == strlen(name) && !strncasecmp(s.from, name, s.size()); }

struct Ini {
    char path[kVfsName];
    char* text;
    size_t size;
    VfsStat seen;
    bool there, bad, dirty;
    int version;
    uint32_t looked, changed, used;
};
Ini g_inis[kInis];
uint32_t g_frame = 1;

bool utf8(const char* s, size_t n) {
    for (size_t i = 0; i < n;) {
        const uint8_t c = static_cast<uint8_t>(s[i]);
        const size_t more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
        if (!c || more == 9 || i + more >= n + (more == 0)) return false;
        for (size_t k = 1; k <= more; k++)
            if ((s[i + k] & 0xC0) != 0x80) return false;
        i += more + 1;
    }
    return true;
}
void read(Ini& f) {
    size_t size = 0;
    char* const data = f.there && f.seen.size <= kMostIni ? vfs_load(f.path, &size) : nullptr;
    const size_t skip = data && size >= 3 && !memcmp(data, "\xEF\xBB\xBF", 3) ? 3 : 0;
    free(f.text), f.text = static_cast<char*>(malloc(size - skip + 1)), f.size = 0;
    f.bad = !f.text || (f.there && !data) || (data && !utf8(data + skip, size - skip));
    if (f.text) {
        if (!f.bad && data) memcpy(f.text, data + skip, f.size = size - skip);
        f.text[f.size] = 0;
    }
    free(data);
}
void save(Ini& f) {
    f.dirty = false;
    if (!vfs_write(f.path, f.text, f.size)) logf("[pe] %s: no se pudo guardar", f.path);
    f.there = vfs_stat(f.path, &f.seen);
}
Ini* open(const char* path) {
    Ini *to = nullptr, *oldest = nullptr;
    for (Ini& f : g_inis) {
        if (!strcmp(f.path, path) && *path) to = &f;
        else if (!oldest || !f.path[0] || (oldest->path[0] && f.used < oldest->used)) oldest = &f;
    }
    const bool fresh = !to;
    if (fresh) {
        to = oldest;
        if (to->dirty) save(*to);
        free(to->text), *to = {}, snprintf(to->path, sizeof to->path, "%s", path);
    }
    to->used = g_frame;
    if (to->looked == g_frame || to->dirty) return to;
    to->looked = g_frame;
    VfsStat now = {};
    const bool there = vfs_stat(to->path, &now);
    if (!fresh && there == to->there && now.size == to->seen.size && now.time == to->seen.time) return to;
    to->there = there, to->seen = now, to->version++;
    return read(*to), to;
}

struct Place { Span line, value; const char* section_end; bool section; };
Place look(const Ini& f, const char* section, const char* key) {
    Place p = {};
    if (!section) section = "";
    bool inside = !*section;
    p.section = inside, p.section_end = f.text;
    for (const char* at = f.text; at && *at;) {
        const char* const nl = strchr(at, '\n');
        const Span whole = {at, nl ? nl + 1 : f.text + f.size}, s = trimmed({at, nl ? nl : whole.to});
        at = whole.to;
        if (s.from == s.to) continue;
        if (*s.from == '[') {
            const char* const close = static_cast<const char*>(memchr(s.from, ']', s.size()));
            if (inside && *section) return p;
            if (!*section) return p;
            inside = close && same(trimmed({s.from + 1, close}), section);
            if (inside) p.section = true, p.section_end = whole.to;
            continue;
        }
        if (!inside) continue;
        p.section_end = whole.to;
        const char* const eq = *s.from == ';' ? nullptr : static_cast<const char*>(memchr(s.from, '=', s.size()));
        if (!eq || !same(trimmed({s.from, eq}), key)) continue;
        Span v = {eq + 1, s.to};
        for (const char* c = v.from; c < v.to; c++)
            if (*c == ';' && blank(c[-1])) v.to = c;
        p.line = whole, p.value = trimmed(v);
        if (p.value.from == p.value.to) p.value = {eq + 1, eq + 1};
        return p;
    }
    return p;
}
bool splice(Ini& f, Span old, const char* const (&with)[5]) {
    size_t add = 0;
    for (const char* s : with) add += s ? strlen(s) : 0;
    const size_t before = static_cast<size_t>(old.from - f.text), after = f.size - before - old.size();
    if (before + add + after > kMostIni) return false;
    char* const next = static_cast<char*>(malloc(before + add + after + 1));
    if (!next) return false;
    memcpy(next, f.text, before);
    size_t n = before;
    for (const char* s : with)
        if (s) memcpy(next + n, s, strlen(s)), n += strlen(s);
    memcpy(next + n, old.to, after), next[n + after] = 0;
    free(f.text), f.text = next, f.size = n + after;
    f.dirty = true, f.changed = host_ms();
    return true;
}
bool fits(const char* s, bool name, char no) {
    if (!utf8(s, strlen(s)) || (name && (*s == ';' || *s == '['))) return false;
    for (const char* c = s; *c; c++)
        if (*c == '\n' || *c == '\r' || (no && *c == no) || (*c == ';' && c > s && blank(c[-1]))) return false;
    return true;
}
int set(Ini* f, const char* section, const char* key, const char* value) {
    if (!section) section = "";
    if (!f || f->bad || !f->text || !key || !*key || !fits(key, true, '=') || !fits(section, false, ']') || (value && !fits(value, false, 0))) return 0;
    const Place p = look(*f, section, key);
    if (p.line.from && !value) return splice(*f, p.line, {});
    if (p.line.from) return p.value.size() == strlen(value) && !memcmp(p.value.from, value, p.value.size()) ? 1 : splice(*f, p.value, {value});
    if (!value) return 1;
    const char* const end = p.section ? p.section_end : f->text + f->size;
    const bool open_line = end > f->text && end[-1] != '\n';
    Text line;
    if (open_line) line << "\r\n";
    if (!p.section) line << (f->size ? "\r\n[" : "[") << section << "]\r\n";
    line << key << "=" << value << "\r\n";
    return splice(*f, {end, end}, {line.c()});
}

bool local_of(const char* full, char out[kVfsName]) {
    wchar_t wide[kPathMax];
    return full && MultiByteToWideChar(CP_UTF8, 0, full, -1, wide, kPathMax) > 0 && local_path(wide, out, kVfsName) && *out;
}
bool beside(const void* caller, const char* end, char out[kVfsName]) {
    const Module* const m = module_at(caller);
    char full[kPathMax];
    if (!m || m->windows) return false;
    const int n = snprintf(full, sizeof full, "%s%s", kGameDir, m->path);
    char* const dot = n > 0 && n < static_cast<int>(sizeof full) ? strrchr(full, '.') : nullptr;
    if (!dot || dot + strlen(end) >= full + sizeof full) return false;
    return strcpy(dot, end), local_of(full, out);
}
bool ends(const char* s, const char* end) {
    const size_t n = strlen(s), m = strlen(end);
    return n > m && !strcasecmp(s + n - m, end);
}
bool given(const char* full, const char* end, char out[kVfsName]) {
    if (!local_of(full, out) || !ends(out, end)) return false;
    const char* const slash = strrchr(out, '/');
    const char* const leaf = slash ? slash + 1 : out;
    for (const char* theirs : {"vicehook.", "vicemenu.", "viceport."})
        if (!strncasecmp(leaf, theirs, strlen(theirs))) return false;
    return true;
}
Ini* own(const void* caller) {
    char path[kVfsName];
    return beside(caller, ".ini", path) ? open(path) : nullptr;
}
Ini* own_at(const char* full) {
    char path[kVfsName];
    return given(full, ".ini", path) ? open(path) : nullptr;
}

bool value_of(Ini* f, const char* section, const char* key, Span* out) {
    if (!f || f->bad || !f->text || !key || !*key) return false;
    const Place p = look(*f, section, key);
    return *out = p.value, p.line.from != nullptr;
}
bool number_at(Ini* f, const char* section, const char* key, char (&text)[64]) {
    Span v;
    if (!value_of(f, section, key, &v) || !v.size() || v.size() >= sizeof text) return false;
    memcpy(text, v.from, v.size()), text[v.size()] = 0;
    return true;
}
bool whole_number(const char* s, int* out) {
    const bool minus = *s == '-';
    if (*s == '-' || *s == '+') s++;
    const bool hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    if (hex) s += 2;
    if (!*s) return false;
    int64_t v = 0;
    for (; *s; s++) {
        const int d = *s >= '0' && *s <= '9' ? *s - '0' : hex && (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (*s | 32) - 'a' + 10 : -1;
        if (d < 0) return false;
        v = v * (hex ? 16 : 10) + d;
        if (v > int64_t{0xFFFFFFFF}) return false;
    }
    if (minus) v = -v;
    if (!hex && (v > INT32_MAX || v < INT32_MIN)) return false;
    return *out = static_cast<int>(static_cast<uint32_t>(v)), true;
}
bool decimal(const char* s, float* out) {
    const bool minus = *s == '-';
    if (*s == '-' || *s == '+') s++;
    double v = 0, unit = 1;
    int digits = 0;
    for (; *s >= '0' && *s <= '9'; s++, digits++) v = v * 10 + (*s - '0');
    if (*s == '.')
        for (s++; *s >= '0' && *s <= '9'; s++, digits++) v += (*s - '0') * (unit /= 10);
    if (digits && (*s | 32) == 'e') {
        int power;
        if (!whole_number(s + 1, &power) || power > 60 || power < -60) return false;
        for (; power > 0; power--) v *= 10;
        for (; power < 0; power++) v /= 10;
        s += strlen(s);
    }
    if (!digits || *s) return false;
    const float f = static_cast<float>(minus ? -v : v);
    return number(f) ? *out = f, true : false;
}
int give_value(Ini* f, const char* section, const char* key, const char* def, char* out, int cap) {
    Span v;
    if (!value_of(f, section, key, &v)) return def ? give_text(def, out, cap) : (give_text("", out, cap), -1);
    Text t;
    char* const copy = static_cast<char*>(malloc(v.size() + 1));
    if (!copy) return -1;
    memcpy(copy, v.from, v.size()), copy[v.size()] = 0;
    const int n = give_text(copy, out, cap);
    return free(copy), n;
}

#define CALLER __builtin_return_address(0)
VP_MS int get_int(const char* section, const char* key, int def) {
    char t[64];
    int v;
    return number_at(own(CALLER), section, key, t) && whole_number(t, &v) ? v : def;
}
VP_MS float get_float(const char* section, const char* key, float def) {
    char t[64];
    float v;
    return number_at(own(CALLER), section, key, t) && decimal(t, &v) ? v : def;
}
VP_MS int get_bool(const char* section, const char* key, int def) {
    char t[64];
    if (!number_at(own(CALLER), section, key, t)) return def;
    for (const char* yes : {"1", "true", "on"})
        if (!strcasecmp(t, yes)) return 1;
    for (const char* no : {"0", "false", "off"})
        if (!strcasecmp(t, no)) return 0;
    return def;
}
VP_MS int get_string(const char* section, const char* key, const char* def, char* out, int cap) { return give_value(own(CALLER), section, key, def, out, cap); }
VP_MS int set_own(const char* section, const char* key, const char* value) { return set(own(CALLER), section, key, value); }
VP_MS int version_own() {
    const Ini* const f = own(CALLER);
    return f ? f->version : 0;
}
int get_string_in(const char* path, const char* section, const char* key, const char* def, char* out, int cap) { return give_value(own_at(path), section, key, def, out, cap); }
int set_in(const char* path, const char* section, const char* key, const char* value) { return set(own_at(path), section, key, value); }
int version_in(const char* path) {
    const Ini* const f = own_at(path);
    return f ? f->version : 0;
}

int add_line(const char* path, const char* text) {
    struct Time { uint16_t year, month, weekday, day, hour, minute, second, ms; } t = {};
    static const auto local = reinterpret_cast<MsFn<void, Time*>>(find_windows("GetLocalTime"));
    const size_t n = text ? strlen(text) : kMostLog;
    if (n + 32 > kMostLog) return 0;
    local(&t);
    char when[32];
    const size_t head = static_cast<size_t>(snprintf(when, sizeof when, "%04u-%02u-%02u %02u:%02u:%02u ", t.year, t.month, t.day, t.hour, t.minute, t.second));
    char* const line = static_cast<char*>(malloc(head + n + 2));
    if (!line) return 0;
    memcpy(line, when, head), memcpy(line + head, text, n), memcpy(line + head + n, "\r\n", 2);
    VfsStat now = {};
    size_t at = vfs_stat(path, &now) ? static_cast<size_t>(now.size) : 0;
    if (at + head + n + 2 > kMostLog) {
        char old[kVfsName];
        if (snprintf(old, sizeof old, "%.*s.old.log", static_cast<int>(strlen(path) - 4), path) < static_cast<int>(sizeof old)) vfs_remove(old), vfs_rename(path, old);
        else vfs_remove(path);
        at = 0;
    } else if (now.disk >= 0 && at) vfs_bring(path);
    const bool ok = at ? vfs_write_at(path, at, line, head + n + 2) : vfs_write(path, line, head + n + 2);
    return free(line), ok;
}
VP_MS int log_own(const char* text) {
    char path[kVfsName];
    return beside(CALLER, ".log", path) && add_line(path, text);
}
int log_in(const char* full, const char* text) {
    char path[kVfsName];
    return given(full, ".log", path) && add_line(path, text);
}

void every_frame() {
    g_frame++;
    for (Ini& f : g_inis)
        if (f.dirty && host_ms() - f.changed >= kSaveMs) save(f);
}

const Row kRows[] = {
    VP_ROW_MS("configGetInt", get_int), VP_ROW_MS("configGetFloat", get_float), VP_ROW_MS("configGetBool", get_bool), VP_ROW_MS("configGetString", get_string),
    VP_ROW_MS("configSet", set_own), VP_ROW_MS("configVersion", version_own), VP_ROW_AS("configGetStringIn", get_string_in), VP_ROW_AS("configSetIn", set_in),
    VP_ROW_AS("configVersionIn", version_in), VP_ROW_MS("modLog", log_own), VP_ROW_AS("modLogIn", log_in),
};
}

const Family kConfigFamily = {table_of(kRows), nullptr, &every_frame};

}
}
