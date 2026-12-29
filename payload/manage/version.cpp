#include "version.h"

#include <ctype.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>

#include "rules.h"

namespace manage {
namespace {

constexpr size_t kMostText = 24, kMostFile = 8192, kMostCard = 65536, kLeastName = 4;
constexpr int kDeepestNote = 3;
constexpr uint32_t kPeAt = 0x3c, kPe64 = 0x20b, kResources = 2, kVersionCard = 16, kFolderBit = 0x80000000u;

std::string number_at(const std::string& s, size_t at) {
    if (at < s.size() && (s[at] == 'v' || s[at] == 'V')) at++;
    size_t to = at;
    int dots = 0;
    for (; to < s.size() && to - at <= kMostText; to++) {
        const unsigned char c = static_cast<unsigned char>(s[to]);
        if (c == '.') dots++;
        else if (!isdigit(c) && !(to > at && dots && (isalpha(c) || c == '-' || c == '+'))) break;
    }
    while (to > at && !isalnum(static_cast<unsigned char>(s[to - 1]))) to--;
    const std::string out = s.substr(at, to - at);
    if (out.size() > kMostText || !dots || out.find('.') == std::string::npos || !isdigit(static_cast<unsigned char>(out.empty() ? 0 : out[0]))) return {};
    return out.find_first_of("123456789") == std::string::npos ? std::string() : out;
}
std::string without_tail(std::string v) {
    if (std::count(v.begin(), v.end(), '.') == 3 && v.size() > 2 && !v.compare(v.size() - 2, 2, ".0")) v.resize(v.size() - 2);
    return v;
}

class Image {
public:
    explicit Image(const std::string& path) : fd_(open(path.c_str(), O_RDONLY | O_NOFOLLOW)) {}
    ~Image() { if (fd_ >= 0) close(fd_); }
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;

    std::string card() {
        uint32_t pe = 0, head = 0;
        uint16_t sections = 0, optional = 0, magic = 0;
        if (fd_ < 0 || !get(kPeAt, &pe) || !get(uint64_t{pe} + 6, &sections) || !get(uint64_t{pe} + 20, &optional) || !get(uint64_t{pe} + 24, &magic)) return {};
        if (magic != kPe64 || !get(uint64_t{pe} + 24 + 112 + 8 * kResources, &head) || !head) return {};
        table_ = uint64_t{pe} + 24 + optional, sections_ = sections;
        const uint64_t root = file_at(head);
        uint32_t at = 0, spot[2];
        if (!root || !child(root, 0, kVersionCard, &at)) return {};
        for (int level = 0; level < 2 && at & kFolderBit; level++) if (!child(root, at & ~kFolderBit, 0, &at)) return {};
        if (at & kFolderBit || !get(root + at, &spot)) return {};
        const uint64_t from = file_at(spot[0]);
        if (!from || !spot[1] || spot[1] > kMostCard) return {};
        std::string out(spot[1], 0);
        return read_all(from, &out[0], out.size()) ? out : std::string();
    }

private:
    bool read_all(uint64_t at, void* to, size_t n) { return pread(fd_, to, n, static_cast<off_t>(at)) == static_cast<ssize_t>(n); }
    template <class T> bool get(uint64_t at, T* to) { return read_all(at, to, sizeof *to); }
    uint64_t file_at(uint32_t rva) {
        for (uint32_t i = 0; i < sections_; i++) {
            uint32_t s[4];
            if (!get(table_ + 40 * uint64_t{i} + 8, &s)) return 0;
            if (rva >= s[1] && rva - s[1] < s[2]) return uint64_t{s[3]} + (rva - s[1]);
        }
        return 0;
    }
    bool child(uint64_t root, uint32_t folder, uint32_t id, uint32_t* out) {
        uint16_t count[2];
        if (!get(root + folder + 12, &count)) return false;
        for (uint32_t i = 0; i < uint32_t{count[0]} + count[1]; i++) {
            uint32_t entry[2];
            if (!get(root + folder + 16 + 8 * uint64_t{i}, &entry)) return false;
            if (!id || entry[0] == id) { *out = entry[1]; return true; }
        }
        return false;
    }
    int fd_;
    uint64_t table_ = 0;
    uint32_t sections_ = 0;
};

std::string from_card(const std::string& path) {
    const std::string card = Image(path).card();
    for (const char* const key : {"ProductVersion", "FileVersion"}) {
        std::string wide;
        for (const char* c = key; *c; c++) wide += *c, wide += '\0';
        size_t at = card.find(wide + std::string(2, '\0'));
        if (at == std::string::npos) continue;
        std::string text;
        for (at += wide.size() + 2; at + 1 < card.size() && !card[at] && !card[at + 1]; at += 2) {}
        for (; at + 1 < card.size() && card[at] && !card[at + 1] && text.size() <= kMostText; at += 2) text += card[at];
        const std::string v = without_tail(number_at(text, 0));
        if (!v.empty()) return v;
    }
    return {};
}

std::string start_of(const std::string& path) {
    std::string out(kMostFile, 0);
    const int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW);
    const ssize_t n = fd >= 0 ? read(fd, &out[0], out.size()) : 0;
    if (fd >= 0) close(fd);
    out.resize(n > 0 ? static_cast<size_t>(n) : 0);
    return out;
}
std::string from_key(const std::string& text) {
    const std::string low = lower(text), key = "version";
    for (size_t at = 0; (at = low.find(key, at)) != std::string::npos; at += key.size()) {
        size_t before = at, to = at + key.size();
        while (before && strchr(" \t\"'", low[before - 1])) before--;
        if (before && !strchr("\n\r{,", low[before - 1])) continue;
        while (to < low.size() && strchr(" \t\"'", low[to])) to++;
        if (to >= low.size() || (low[to] != '=' && low[to] != ':')) continue;
        for (to++; to < low.size() && strchr(" \t\"'", low[to]);) to++;
        const std::string v = number_at(text, to);
        if (!v.empty()) return v;
    }
    return {};
}
bool same_name(const std::string& a, const std::string& b) {
    const size_t n = std::min(a.size(), b.size());
    return n >= kLeastName && !a.compare(0, n, b, 0, n);
}
std::string from_title(const std::string& text, const std::vector<std::string>& names) {
    const size_t from = text.find_first_not_of("\xef\xbb\xbf \t\r\n#*=");
    if (from == std::string::npos) return {};
    const std::string line = text.substr(from, text.find_first_of("\r\n", from) - from);
    for (size_t at = 1; at < line.size(); at++) {
        if (isalnum(static_cast<unsigned char>(line[at - 1])) || line[at - 1] == '.') continue;
        const std::string v = number_at(line, at), title = v.empty() ? v : plain_name(line.substr(0, at));
        if (v.empty()) continue;
        return std::any_of(names.begin(), names.end(), [&](const std::string& n) { return same_name(title, n); }) ? v : std::string();
    }
    return {};
}

bool starts(const std::string& s, const char* with) { return !s.compare(0, strlen(with), with); }
bool is_manifest(const std::string& name) {
    return name.find("manifest") != std::string::npos || starts(name, "modinfo") || starts(name, "mod.") || rules_ends(name.c_str(), ".mod.json") || name == "package.json";
}
bool is_readme(const std::string& name) { return starts(name, "readme") || starts(name, "leggimi") || starts(name, "leeme") || starts(name, "liesmich") || starts(name, "lisezmoi"); }

std::string base_name(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string folder_name(const std::string& path) {
    const size_t cut = path.rfind('/');
    return cut == std::string::npos ? std::string() : base_name(path.substr(0, cut));
}

std::string from_notes(const Unit& u, const std::vector<Leaf>& leaves, bool manifests) {
    std::vector<std::string> paths;
    for (const Leaf& l : leaves) {
        const std::string name = lower(base_name(l.name));
        if (!l.folder && std::count(l.name.begin(), l.name.end(), '/') <= kDeepestNote && (manifests ? is_manifest(name) : is_readme(name))) paths.push_back(l.name);
    }
    std::stable_sort(paths.begin(), paths.end(), [](const std::string& a, const std::string& b) { return std::count(a.begin(), a.end(), '/') < std::count(b.begin(), b.end(), '/'); });
    std::string found;
    for (const std::string& path : paths) {
        const std::string text = start_of(join(u.folder, path));
        std::string v = manifests ? from_key(text) : std::string();
        if (v.empty()) v = from_title(text, {plain_name(u.name), plain_name(folder_name(path))});
        if (v.empty()) continue;
        if (!found.empty() && v != found) return {};
        found = v;
    }
    return found;
}

}

std::string plain_name(const std::string& name) {
    std::string out;
    for (const char c : lower(name)) if (isalnum(static_cast<unsigned char>(c))) out += c;
    return out;
}

std::string version_of(const Unit& u, const std::vector<Leaf>& leaves) {
    if (u.kind == Kind::Archive || u.name.empty()) return {};
    std::vector<std::string> code;
    for (const Leaf& l : leaves) if (!l.folder && rules_is_code(l.name.c_str())) code.push_back(l.name);
    for (const std::string& path : code)
        if (code.size() == 1 || plain_name(stem_of(base_name(path))) == plain_name(u.name))
            if (const std::string v = from_card(join(u.folder, path)); !v.empty()) return v;
    for (const bool manifests : {true, false})
        if (const std::string v = from_notes(u, leaves, manifests); !v.empty()) return v;
    std::string all;
    for (const std::string& path : code) {
        const std::string v = from_card(join(u.folder, path));
        if (v.empty() || (!all.empty() && v != all)) return {};
        all = v;
    }
    return all;
}

}
