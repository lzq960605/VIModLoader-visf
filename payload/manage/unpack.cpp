#include "unpack.h"

#include <string.h>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace manage {
namespace {

constexpr int kLongest = 15, kFast = 10;
constexpr size_t kWindow = 32768, kRoom = kWindow + (256 << 10), kInput = 64 << 10, kMostCopy = 258;
constexpr int kLetters = 288, kDistances = 32, kEndOfBlock = 256;

struct Left {};
struct Bad {};

struct Code {
    std::array<uint16_t, 1 << kFast> fast;
    std::array<uint16_t, kLongest + 1> count;
    std::array<uint16_t, kLetters> letter;

    void build(const uint8_t* bits, int n) {
        std::array<uint16_t, kLongest + 2> at = {}, next = {};
        fast.fill(0), count.fill(0);
        for (int i = 0; i < n; i++) count[bits[i]]++;
        count[0] = 0;
        int left = 1, used = 0;
        for (int b = 1; b <= kLongest; b++) {
            left = left * 2 - count[b], used += count[b];
            if (left < 0) throw Bad{};
            at[b + 1] = static_cast<uint16_t>(at[b] + count[b]);
            next[b + 1] = static_cast<uint16_t>((next[b] + count[b]) << 1);
        }
        if (left && used > 1) throw Bad{};
        for (int i = 0; i < n; i++) {
            const int b = bits[i];
            if (!b) continue;
            letter[at[b]++] = static_cast<uint16_t>(i);
            const unsigned code = next[b]++;
            if (b > kFast) continue;
            unsigned back = 0;
            for (int k = 0; k < b; k++) back |= (code >> k & 1) << (b - 1 - k);
            for (; back < fast.size(); back += 1u << b) fast[back] = static_cast<uint16_t>(i << 4 | b);
        }
    }
};

class Unpacker {
public:
    Unpacker(const Take& take, const Give& give, uint64_t size) : take_(take), give_(give), left_(size), in_(kInput), out_(kRoom) {}
    void run() {
        for (bool last = false; !last;) {
            last = bits(1);
            const unsigned kind = bits(2);
            if (kind == 0) stored();
            else if (kind == 1) block(fixed().first, fixed().second);
            else if (kind == 2) dynamic(), block(letters_, distances_);
            else throw Bad{};
        }
        flush();
        if (left_) throw Bad{};
    }

private:
    const Take& take_;
    const Give& give_;
    uint64_t left_, hold_ = 0;
    int held_ = 0;
    size_t in_at_ = 0, in_end_ = 0, at_ = 0, given_ = 0;
    std::vector<uint8_t> in_, out_;
    Code letters_, distances_;

    void fill() {
        while (held_ <= 56) {
            if (in_at_ == in_end_) {
                in_at_ = 0, in_end_ = take_(in_.data(), in_.size());
                if (!in_end_) return;
            }
            hold_ |= static_cast<uint64_t>(in_[in_at_++]) << held_, held_ += 8;
        }
    }
    void drop(int n) {
        if (n > held_) throw Bad{};
        hold_ >>= n, held_ -= n;
    }
    unsigned bits(int n) {
        if (held_ < n) fill();
        const unsigned v = static_cast<unsigned>(hold_ & ((uint64_t{1} << n) - 1));
        return drop(n), v;
    }
    int letter(const Code& code) {
        if (held_ < kLongest) fill();
        if (const unsigned hit = code.fast[hold_ & (code.fast.size() - 1)]) return drop(hit & 15), static_cast<int>(hit >> 4);
        int value = 0, first = 0, index = 0;
        for (int b = 1; b <= kLongest; b++) {
            value |= static_cast<int>(hold_ >> (b - 1) & 1);
            if (value - first < code.count[b]) return drop(b), code.letter[static_cast<size_t>(index + value - first)];
            index += code.count[b], first = (first + code.count[b]) << 1, value <<= 1;
        }
        throw Bad{};
    }

    void flush() {
        if (at_ > given_ && !give_(&out_[given_], at_ - given_)) throw Left{};
        if (at_ > kWindow) memmove(out_.data(), &out_[at_ - kWindow], kWindow), at_ = kWindow;
        given_ = at_;
    }
    void room_for(size_t n) {
        if (n > left_) throw Bad{};
        left_ -= n;
        if (at_ + n > out_.size()) flush();
    }
    void copy(size_t back, size_t n) {
        room_for(n);
        if (back > at_) throw Bad{};
        for (const uint8_t* from = &out_[at_ - back]; n--;) out_[at_++] = *from++;
    }
    void stored() {
        drop(held_ % 8);
        const unsigned n = bits(16);
        if ((bits(16) ^ 0xffff) != n) throw Bad{};
        for (unsigned i = 0; i < n; i++) room_for(1), out_[at_++] = static_cast<uint8_t>(bits(8));
    }
    static const std::pair<Code, Code>& fixed() {
        static const std::pair<Code, Code> both = [] {
            std::pair<Code, Code> c;
            std::array<uint8_t, kLetters> n;
            for (int i = 0; i < kLetters; i++) n[static_cast<size_t>(i)] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            c.first.build(n.data(), kLetters);
            n.fill(5);
            c.second.build(n.data(), kDistances);
            return c;
        }();
        return both;
    }
    void dynamic() {
        static constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int letters = static_cast<int>(bits(5)) + 257, distances = static_cast<int>(bits(5)) + 1, codes = static_cast<int>(bits(4)) + 4;
        std::array<uint8_t, kLetters + kDistances> n = {};
        if (letters > 286 || distances > 30) throw Bad{};
        for (int i = 0; i < codes; i++) n[kOrder[i]] = static_cast<uint8_t>(bits(3));
        letters_.build(n.data(), 19);
        n = {};
        for (int i = 0; i < letters + distances;) {
            const int what = letter(letters_);
            if (what < 16) { n[static_cast<size_t>(i++)] = static_cast<uint8_t>(what); continue; }
            if (what == 16 && !i) throw Bad{};
            const uint8_t same = what == 16 ? n[static_cast<size_t>(i - 1)] : 0;
            int times = what == 16 ? 3 + static_cast<int>(bits(2)) : what == 17 ? 3 + static_cast<int>(bits(3)) : 11 + static_cast<int>(bits(7));
            if (i + times > letters + distances) throw Bad{};
            while (times--) n[static_cast<size_t>(i++)] = same;
        }
        if (!n[kEndOfBlock]) throw Bad{};
        letters_.build(n.data(), letters);
        distances_.build(n.data() + letters, distances);
    }
    void block(const Code& letters, const Code& distances) {
        static constexpr uint16_t kLength[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static constexpr uint8_t kLengthMore[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static constexpr uint16_t kBack[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        for (;;) {
            const int what = letter(letters);
            if (what < kEndOfBlock) { room_for(1), out_[at_++] = static_cast<uint8_t>(what); continue; }
            if (what == kEndOfBlock) return;
            const int size = what - kEndOfBlock - 1;
            if (size >= 29) throw Bad{};
            const size_t n = kLength[size] + bits(kLengthMore[size]);
            const int back = letter(distances);
            if (back >= 30) throw Bad{};
            copy(kBack[back] + bits(back < 2 ? 0 : (back - 2) / 2), n);
        }
    }
};

}

Unpacked unpack(const Take& take, const Give& give, uint64_t size) {
    static_assert(kRoom > kWindow + kMostCopy, "una copia cabe siempre detras de la ventana");
    try {
        Unpacker(take, give, size).run();
        return Unpacked::Good;
    } catch (const Bad&) { return Unpacked::Bad; } catch (const Left&) { return Unpacked::Left; }
}

uint32_t crc32(uint32_t before, const uint8_t* from, size_t n) {
    static const std::array<std::array<uint32_t, 256>, 4> table = [] {
        std::array<std::array<uint32_t, 256>, 4> t;
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v >> 1 ^ (v & 1 ? 0xedb88320u : 0);
            t[0][i] = v;
        }
        for (size_t k = 1; k < 4; k++) for (size_t i = 0; i < 256; i++) t[k][i] = t[k - 1][i] >> 8 ^ t[0][t[k - 1][i] & 255];
        return t;
    }();
    uint32_t v = ~before;
    for (; n >= 4; n -= 4, from += 4) {
        uint32_t four;
        memcpy(&four, from, sizeof four);
        v ^= four;
        v = table[3][v & 255] ^ table[2][v >> 8 & 255] ^ table[1][v >> 16 & 255] ^ table[0][v >> 24];
    }
    while (n--) v = v >> 8 ^ table[0][(v ^ *from++) & 255];
    return ~v;
}

}
