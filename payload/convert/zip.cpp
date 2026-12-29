#include "zip.h"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>

#include "convert.h"
#include "inflate.h"

namespace convert {
namespace {

constexpr uint32_t kEnd = 0x06054b50, kCentral = 0x02014b50, kLocal = 0x04034b50;
constexpr size_t kEndSize = 22, kCentralSize = 46, kLocalSize = 30, kComment = 0xFFFF;
constexpr uint32_t kMostDirectory = 16 << 20, kMostFile = 64 << 20;
enum { kStored = 0, kDeflated = 8 };

struct Fd {
    int fd;
    explicit Fd(const std::string& path) : fd(open(path.c_str(), O_RDONLY)) {}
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

}

std::vector<Zipped> zip_list(const std::string& path) {
    const Fd f(path);
    struct stat st;
    if (f.fd < 0 || fstat(f.fd, &st) || static_cast<uint64_t>(st.st_size) < kEndSize) return {};
    const uint64_t size = static_cast<uint64_t>(st.st_size);
    Bytes tail(static_cast<size_t>(std::min<uint64_t>(size, kEndSize + kComment)));
    if (!f.read(size - tail.size(), tail.data(), tail.size())) return {};
    size_t end = tail.size() - kEndSize + 1;
    while (end && at<uint32_t>(&tail[end - 1]) != kEnd) end--;
    if (!end--) return {};
    const uint32_t length = at<uint32_t>(&tail[end + 12]), from = at<uint32_t>(&tail[end + 16]);
    if (length > kMostDirectory || uint64_t{from} + length > size) return {};
    Bytes dir(length);
    if (!f.read(from, dir.data(), length)) return {};
    std::vector<Zipped> out;
    for (size_t i = 0; i + kCentralSize <= dir.size() && at<uint32_t>(&dir[i]) == kCentral;) {
        const uint8_t* const e = &dir[i];
        const size_t name = at<uint16_t>(e + 28), more = size_t{at<uint16_t>(e + 30)} + at<uint16_t>(e + 32);
        if (i + kCentralSize + name > dir.size()) break;
        out.push_back({std::string(reinterpret_cast<const char*>(e) + kCentralSize, name), at<uint16_t>(e + 10), at<uint32_t>(e + 20), at<uint32_t>(e + 24), at<uint32_t>(e + 42)});
        i += kCentralSize + name + more;
    }
    return out;
}

bool zip_read(const std::string& path, const Zipped& file, std::string* out) {
    const Fd f(path);
    uint8_t head[kLocalSize];
    if (f.fd < 0 || !file.size || file.size > kMostFile || file.stored > kMostFile || !f.read(file.header, head, sizeof head) || at<uint32_t>(head) != kLocal) return false;
    Bytes stored(file.stored);
    if (!f.read(uint64_t{file.header} + kLocalSize + at<uint16_t>(head + 26) + at<uint16_t>(head + 28), stored.data(), stored.size())) return false;
    out->resize(file.size);
    if (file.method == kStored && file.stored == file.size) return memcpy(&(*out)[0], stored.data(), stored.size()), true;
    return file.method == kDeflated && inflate_raw(stored.data(), stored.size(), &(*out)[0], out->size());
}

}
