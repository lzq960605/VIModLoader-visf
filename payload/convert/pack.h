#pragma once
#include <string>

#include "convert.h"

namespace convert {

struct Chunk { uint32_t inflated, stored; bool zlib; };
struct Entry {
    std::string archive;
    uint64_t offset;
    uint32_t sysinfo, gfxinfo, type;
    std::vector<Chunk> chunks;
    int tail = -1;
    uint64_t at = 0;
};
constexpr uint32_t kModel = 3;

class Tail {
public:
    bool open(const std::vector<std::string>& files);
    bool read(uint64_t at, void* out, size_t n) const;
    uint64_t size() const { return size_; }
    void close();
private:
    struct Part { int fd; uint64_t from, size; };
    std::vector<Part> parts_;
    uint64_t size_ = 0;
};

struct Pack {
    std::vector<Entry> entries;
    std::vector<Tail> tails;
};
Why open_pack(const std::string& index, const std::vector<std::vector<std::string>>& tails, Pack* out);
Why body_of(const Pack& pack, const Entry& e, Bytes* scratch, Bytes* out);
std::string name_of(const Bytes& body);

}
