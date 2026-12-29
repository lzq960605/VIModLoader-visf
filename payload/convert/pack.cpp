#include "pack.h"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <map>
#include <unordered_set>

#include "body.h"
#include "inflate.h"

namespace convert {
namespace {

constexpr char kRowColumn[] = "BA180AFB232D1B4B=";
constexpr uint32_t kAlign = 16, kPrefix = 16;
constexpr uint64_t kPage = 0x1000;
constexpr size_t kStep = 4 << 20;

int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
bool unhex(const std::string& s, Bytes* out) {
    out->clear();
    for (size_t i = 0; i + 1 < s.size(); i += 2) {
        const int a = digit(s[i]), b = digit(s[i + 1]);
        if (a < 0 || b < 0) return false;
        out->push_back(static_cast<uint8_t>(a << 4 | b));
    }
    return s.size() % 2 == 0;
}
std::vector<std::string> words(const std::string& line) {
    std::vector<std::string> out;
    for (size_t at = 0, end; (at = line.find_first_not_of(" \t\r", at)) != std::string::npos; at = end) {
        end = std::min(line.find_first_of(" \t\r", at), line.size());
        out.push_back(line.substr(at, end - at));
    }
    return out;
}

Why chunk_of(uint64_t w, unsigned long mode, Chunk* out) {
    uint64_t inflated, aligned, pad, flag;
    if (mode == 2) inflated = (w & 0xFFFFFF) << 4, aligned = (w >> 32 & 0xFFFFFF) << 4, pad = w >> 58 & 0xF, flag = w >> 62;
    else if (mode == 4) inflated = w & 0x0FFFFFFF, aligned = (w >> 28 & 0xFFFFFF) << 4, pad = w >> 52 & 0xF, flag = w >> 56 & 3;
    else return "unknown chunk mode";
    if (aligned < pad) return "impossible chunk";
    return *out = {static_cast<uint32_t>(inflated), static_cast<uint32_t>(aligned - pad), flag == 3}, nullptr;
}

Why parse(const std::string& line, std::vector<Entry>* out) {
    const std::vector<std::string> f = words(line);
    const bool redirect = f[0] == "redirect";
    if (!redirect && f[0] != "add") return "unknown order in the mod list";
    if (f.size() < (redirect ? 7u : 4u)) return "short line in the mod list";
    std::string row_text = redirect ? f[4] : "";
    for (size_t i = 4; !redirect && i < f.size(); i++) if (!f[i].compare(0, sizeof kRowColumn - 1, kRowColumn)) row_text = f[i].substr(sizeof kRowColumn - 1);
    Bytes row, chunks;
    if (!unhex(row_text, &row) || !unhex(redirect ? f[6] : f[3], &chunks) || chunks.size() % 8) return "broken line in the mod list";
    if (row.size() != 20) return nullptr;
    Entry e;
    e.archive = f[1], e.sysinfo = load<uint32_t>(&row[0]), e.gfxinfo = load<uint32_t>(&row[4]), e.offset = uint64_t{load<uint32_t>(&row[12])} * kAlign, e.type = load<uint32_t>(&row[16]);
    for (size_t i = 0; i < chunks.size(); i += 8) {
        Chunk c;
        if (Why why = chunk_of(load<uint64_t>(&chunks[i]), strtoul((redirect ? f[5] : f[2]).c_str(), nullptr, 16), &c)) return why;
        e.chunks.push_back(c);
    }
    return out->push_back(std::move(e)), nullptr;
}

using Marks = std::unordered_set<uint64_t>;
bool find_marks(const Tail& tail, Marks* out) {
    std::vector<uint8_t> room(kStep + kPrefix + 1);
    for (uint64_t at = 0; at + kPrefix < tail.size(); at += kStep) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(room.size(), tail.size() - at));
        if (!tail.read(at, room.data(), n)) return false;
        for (size_t i = 0; i < kStep && i + kPrefix < n; i += kAlign)
            if (room[i + kPrefix] == 0x78 && !load<uint64_t>(&room[i]) && !load<uint64_t>(&room[i + 8])) out->insert(at + i);
    }
    return true;
}
bool find_base(const std::vector<Entry*>& rows, const Marks& marks, uint64_t* base) {
    std::vector<uint64_t> fits;
    for (const uint64_t m : marks) {
        const uint64_t off = rows[0]->offset;
        if (off < m || (off - m) % kPage) continue;
        const uint64_t b = off - m;
        if (std::all_of(rows.begin(), rows.end(), [&](const Entry* e) { return e->offset >= b && marks.count(e->offset - b); })) fits.push_back(b);
    }
    if (fits.empty()) return false;
    return *base = *std::max_element(fits.begin(), fits.end()), true;
}

bool letter(uint8_t c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '+' || c == '-'; }

}

bool Tail::open(const std::vector<std::string>& files) {
    for (const std::string& path : files) {
        struct stat st;
        const int fd = ::open(path.c_str(), O_RDONLY);
        if (fd < 0) return false;
        if (fstat(fd, &st)) return ::close(fd), false;
        parts_.push_back({fd, size_, static_cast<uint64_t>(st.st_size)}), size_ += static_cast<uint64_t>(st.st_size);
    }
    return size_ > 0;
}
bool Tail::read(uint64_t at, void* out, size_t n) const {
    uint8_t* to = static_cast<uint8_t*>(out);
    for (const Part& p : parts_) {
        while (n && at >= p.from && at < p.from + p.size) {
            const ssize_t got = pread(p.fd, to, static_cast<size_t>(std::min<uint64_t>(n, p.from + p.size - at)), static_cast<off_t>(at - p.from));
            if (got <= 0) return false;
            to += got, at += static_cast<uint64_t>(got), n -= static_cast<size_t>(got);
        }
    }
    return !n;
}
void Tail::close() {
    for (const Part& p : parts_) ::close(p.fd);
    parts_.clear(), size_ = 0;
}

Why open_pack(const std::string& index, const std::vector<std::vector<std::string>>& tails, Pack* out) {
    for (size_t at = 0; at < index.size();) {
        const size_t end = std::min(index.find('\n', at), index.size());
        const std::string line = index.substr(at, end - at);
        at = end + 1;
        if (line[0] == '#' || line.find_first_not_of(" \t\r") == std::string::npos) continue;
        if (Why why = parse(line, &out->entries)) return why;
    }
    std::map<std::string, std::vector<Entry*>> archives;
    for (Entry& e : out->entries) archives[e.archive].push_back(&e);
    for (const auto& files : tails) {
        Tail tail;
        Marks marks;
        if (!tail.open(files) || !find_marks(tail, &marks)) return "a .o6tail could not be read";
        out->tails.push_back(tail);
        for (auto& one : archives) {
            uint64_t base;
            if (one.second[0]->tail >= 0 || !find_base(one.second, marks, &base)) continue;
            for (Entry* e : one.second) e->tail = static_cast<int>(out->tails.size()) - 1, e->at = e->offset - base;
        }
    }
    return nullptr;
}

Why body_of(const Pack& pack, const Entry& e, Bytes* scratch, Bytes* out) {
    if (e.tail < 0) return "its file is not in the mod";
    size_t size = 0, stored = 0, at = 0, to = 0;
    for (const Chunk& c : e.chunks) size += c.inflated, stored += (size_t{c.stored} + kAlign - 1) & ~size_t{kAlign - 1};
    if (size != uint64_t{e.sysinfo & kSize} + (e.gfxinfo & kSize)) return "its chunks do not add up to its size";
    if (e.chunks.empty()) return "no chunks";
    stored = stored - ((size_t{e.chunks.back().stored} + kAlign - 1) & ~size_t{kAlign - 1}) + e.chunks.back().stored;
    scratch->resize(stored), out->resize(size);
    if (!pack.tails[static_cast<size_t>(e.tail)].read(e.at + kPrefix, scratch->data(), stored)) return "truncated body";
    for (const Chunk& c : e.chunks) {
        const uint8_t* const from = scratch->data() + at;
        if (!c.zlib && c.stored != c.inflated) return "a chunk has the wrong size";
        if (!c.zlib) memcpy(out->data() + to, from, c.stored);
        else if (!inflate(from, c.stored, out->data() + to, c.inflated)) return "a chunk does not decompress";
        at += (size_t{c.stored} + kAlign - 1) & ~size_t{kAlign - 1}, to += c.inflated;
    }
    return nullptr;
}

std::string name_of(const Bytes& body) {
    constexpr size_t kMostLetters = 96;
    for (const uint8_t *const first = body.data(), *const end = first + body.size(), *at = first; (at = static_cast<const uint8_t*>(memchr(at, '#', static_cast<size_t>(end - at)))); at++) {
        if (at - first < 3 || at[-1] != '.') continue;
        const uint8_t *from = at - 1, *kind = at + 1;
        while (kind < end && *kind >= 'a' && *kind <= 'z') kind++;
        if (kind == end || *kind || kind - at < 3 || kind - at > 4) continue;
        while (from > first && letter(from[-1])) from--;
        if (at - 1 - from < 2 || static_cast<size_t>(at - 1 - from) > kMostLetters || (from > first && from[-1] > 0x20 && from[-1] < 0x7F)) continue;
        std::string name(from, at - 1);
        for (char& c : name) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        return name;
    }
    return {};
}

}
