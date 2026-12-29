#include "unzip.h"

#include <fcntl.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <set>

#include "unpack.h"

namespace manage {
namespace {

constexpr uint32_t kEnd = 0x06054b50, kEnd64 = 0x06064b50, kWhere64 = 0x07064b50, kCentral = 0x02014b50, kLocal = 0x04034b50;
constexpr size_t kEndSize = 22, kEnd64Size = 56, kWhere64Size = 20, kCentralSize = 46, kLocalSize = 30, kComment = 0xffff;
constexpr uint64_t kMostDirectory = 32 << 20;
constexpr uint16_t kStored = 0, kDeflated = 8, kSecret = 1, kBig = 1;
constexpr uint8_t kUnix = 3, kMac = 19;
constexpr size_t kMostName = 200;

struct Fd {
    int fd;
    explicit Fd(const std::string& path) : fd(open(path.c_str(), O_RDONLY | O_NOFOLLOW)) {}
    ~Fd() { if (fd >= 0) close(fd); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    bool read(uint64_t at, void* out, size_t n) const {
        for (uint8_t* to = static_cast<uint8_t*>(out); n;) {
            const ssize_t got = pread(fd, to, n, static_cast<off_t>(at));
            if (got <= 0) return false;
            to += got, at += static_cast<uint64_t>(got), n -= static_cast<size_t>(got);
        }
        return true;
    }
};
template <class T> T at(const uint8_t* p) { T v; memcpy(&v, p, sizeof v); return v; }

struct Directory { uint64_t from, size, count; };

Why find_directory(const Fd& f, uint64_t size, Directory* out) {
    std::vector<uint8_t> tail(static_cast<size_t>(std::min<uint64_t>(size, kEndSize + kComment)));
    if (size < kEndSize) return "broken";
    if (!f.read(size - tail.size(), tail.data(), tail.size())) return "lost";
    size_t end = tail.size() - kEndSize + 1;
    while (end && !(at<uint32_t>(&tail[end - 1]) == kEnd && end - 1 + kEndSize + at<uint16_t>(&tail[end + 19]) == tail.size())) end--;
    if (!end--) return "broken";
    const uint8_t* const e = &tail[end];
    if (at<uint16_t>(e + 4) != at<uint16_t>(e + 6)) return "broken";
    *out = {at<uint32_t>(e + 16), at<uint32_t>(e + 12), at<uint16_t>(e + 10)};
    uint64_t stop = size - tail.size() + end;
    if (out->from == UINT32_MAX || out->size == UINT32_MAX || out->count == UINT16_MAX) {
        uint8_t where[kWhere64Size], big[kEnd64Size];
        if (stop >= sizeof where && f.read(stop - sizeof where, where, sizeof where) && at<uint32_t>(where) == kWhere64) {
            const uint64_t there = at<uint64_t>(where + 8);
            if (there > size || size - there < sizeof big || !f.read(there, big, sizeof big) || at<uint32_t>(big) != kEnd64) return "broken";
            *out = {at<uint64_t>(big + 48), at<uint64_t>(big + 40), at<uint64_t>(big + 32)};
            stop = there;
        }
    }
    if (out->count > kMostFiles || out->size > kMostDirectory) return "many_files";
    return out->from > stop || out->size > stop - out->from ? "broken" : nullptr;
}

bool read_big(const uint8_t* extra, size_t n, Zipped* z) {
    uint64_t* const fields[] = {&z->size, &z->stored, &z->header};
    for (size_t i = 0; i + 4 <= n;) {
        const uint16_t id = at<uint16_t>(extra + i), size = at<uint16_t>(extra + i + 2);
        if (i + 4 + size > n) return false;
        if (id != kBig) { i += 4 + size_t{size}; continue; }
        const uint8_t *p = extra + i + 4, *const end = p + size;
        for (uint64_t* const field : fields) {
            if (*field != UINT32_MAX) continue;
            if (end - p < 8) return false;
            *field = at<uint64_t>(p), p += 8;
        }
        return true;
    }
    return true;
}

bool is_strange(const uint8_t* e) {
    const uint8_t from = e[5];
    const uint32_t mode = at<uint32_t>(e + 38) >> 16, type = mode & S_IFMT;
    return (from == kUnix || from == kMac) && type && type != S_IFREG && type != S_IFDIR;
}

Why read_entry(const std::vector<uint8_t>& dir, size_t* where, uint64_t directory, Zip* out) {
    const size_t i = *where;
    if (dir.size() - i < kCentralSize || at<uint32_t>(&dir[i]) != kCentral) return "broken";
    const uint8_t* const e = &dir[i];
    const size_t name = at<uint16_t>(e + 28), extra = at<uint16_t>(e + 30), all = kCentralSize + name + extra + at<uint16_t>(e + 32);
    if (dir.size() - i < all) return "broken";
    Zipped z = {{}, false, at<uint32_t>(e + 24), at<uint32_t>(e + 20), at<uint32_t>(e + 42), 0, at<uint32_t>(e + 16), at<uint16_t>(e + 10),
                std::string(reinterpret_cast<const char*>(e) + kCentralSize, name)};
    *where = i + all;
    if (!read_big(e + kCentralSize + name, extra, &z)) return "broken";
    if (is_strange(e) || !clean_name(z.raw, &z.name)) return "unsafe";
    z.folder = !z.raw.empty() && (z.raw.back() == '/' || z.raw.back() == '\\');
    if (z.name.empty()) return z.folder ? nullptr : "unsafe";
    if (at<uint16_t>(e + 8) & kSecret) return "locked";
    if (z.method != kStored && z.method != kDeflated) return "method";
    if (z.header > directory || z.stored > directory - z.header || (z.method == kStored && z.size != z.stored)) return "broken";
    out->files.push_back(std::move(z));
    return nullptr;
}

std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A'; return s; }

Why look_for_twins(const Zip& zip) {
    std::set<std::string> files, folders;
    for (const Zipped& z : zip.files) {
        const std::string name = lower(z.name);
        for (size_t at = name.find('/'); at != std::string::npos; at = name.find('/', at + 1)) folders.insert(name.substr(0, at));
        if (z.folder) folders.insert(name);
        else if (!files.insert(name).second) return "broken";
    }
    for (const std::string& name : files) if (folders.count(name)) return "broken";
    return nullptr;
}

}

bool clean_name(const std::string& raw, std::string* out) {
    out->clear();
    if (raw.empty() || raw[0] == '/' || raw[0] == '\\' || raw.find(':') != std::string::npos) return false;
    for (size_t from = 0; from <= raw.size();) {
        const size_t to = std::min(raw.find_first_of("/\\", from), raw.size());
        std::string part = raw.substr(from, to - from);
        from = to + 1;
        if (part.empty() || part == ".") continue;
        if (part == ".." || part.size() > kMostName) return false;
        for (char& c : part) {
            if (static_cast<unsigned char>(c) < ' ' || c == 0x7f) return false;
        }
        *out += (out->empty() ? "" : "/") + part;
    }
    return std::count(out->begin(), out->end(), '/') <= kDeepest;
}

Why zip_look(const std::string& path, Zip* out) {
    const Fd f(path);
    struct stat st;
    Directory d;
    if (f.fd < 0 || fstat(f.fd, &st)) return "lost";
    if (Why why = find_directory(f, static_cast<uint64_t>(st.st_size), &d)) return why;
    std::vector<uint8_t> dir(static_cast<size_t>(d.size));
    if (!f.read(d.from, dir.data(), dir.size())) return "lost";
    out->path = path, out->directory = d.from, out->files.clear();
    size_t at = 0;
    for (uint64_t i = 0; i < d.count; i++) if (Why why = read_entry(dir, &at, d.from, out)) return why;
    if (at != dir.size()) return "broken";
    return look_for_twins(*out);
}

Why zip_check(Zip* zip) {
    const Fd f(zip->path);
    if (f.fd < 0) return "lost";
    std::vector<Zipped*> order;
    for (Zipped& z : zip->files) order.push_back(&z);
    std::sort(order.begin(), order.end(), [](const Zipped* a, const Zipped* b) { return a->header < b->header; });
    uint64_t free = 0;
    for (Zipped* const z : order) {
        uint8_t head[kLocalSize];
        if (!f.read(z->header, head, sizeof head)) return "lost";
        std::string name(at<uint16_t>(head + 26), 0);
        z->data = z->header + kLocalSize + name.size() + at<uint16_t>(head + 28);
        if (z->header < free || at<uint32_t>(head) != kLocal || name.size() != z->raw.size() || at<uint16_t>(head + 8) != z->method) return "broken";
        if (z->data > zip->directory || z->stored > zip->directory - z->data) return "broken";
        if (!f.read(z->header + kLocalSize, &name[0], name.size())) return "lost";
        if (name != z->raw) return "broken";
        free = z->data + z->stored;
    }
    return nullptr;
}

Why zip_take(const Zip& zip, const Zipped& z, const std::string& to, Meter* meter) {
    const Fd f(zip.path);
    if (f.fd < 0) return "lost";
    Output out;
    Why why = out.open(to);
    if (why) return why;
    uint64_t at = z.data, left = z.stored;
    uint32_t crc = 0;
    const Take take = [&](uint8_t* room, size_t n) -> size_t {
        n = static_cast<size_t>(std::min<uint64_t>(n, left));
        if (n && !f.read(at, room, n)) { why = "lost"; return 0; }
        at += n, left -= n;
        return n;
    };
    const Give give = [&](const uint8_t* from, size_t n) {
        crc = crc32(crc, from, n);
        why = meter->stop ? "stopped" : out.write(from, n);
        if (!why) meter->done += n;
        return !why;
    };
    if (z.method == kStored) {
        std::vector<uint8_t> room(1 << 20);
        for (size_t n; !why && (n = take(room.data(), room.size()));) give(room.data(), n);
    } else if (unpack(take, give, z.size) == Unpacked::Bad && !why) why = "broken";
    if (!why && crc != z.crc) why = "broken";
    const Why ended = out.close();
    return why ? why : ended;
}

}
