#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define MINIMP3_IMPLEMENTATION
#include "mp3.h"
#pragma clang diagnostic pop

#include <string.h>

namespace vp {
namespace {

constexpr size_t kWindow = 64u << 10, kOverlap = 4u << 10;
constexpr int kEmptyWindows = 2;
constexpr uint32_t kDecoderDelay = 529;

uint32_t big32(const uint8_t* p) { return uint32_t{p[0]} << 24 | uint32_t{p[1]} << 16 | uint32_t{p[2]} << 8 | p[3]; }
uint32_t little32(const uint8_t* p) { return uint32_t{p[3]} << 24 | uint32_t{p[2]} << 16 | uint32_t{p[1]} << 8 | p[0]; }

struct Bytes { const uint8_t* data; size_t size; };

void drop_front(Bytes& b, size_t n) { n = n < b.size ? n : b.size, b.data += n, b.size -= n; }
void drop_tags(Bytes& b) {
    constexpr size_t kId3 = 10, kId3Old = 128, kApe = 32;
    while (b.size >= kId3 && !memcmp(b.data, "ID3", 3)) {
        const uint8_t* const p = b.data;
        const size_t length = size_t{p[6] & 127u} << 21 | size_t{p[7] & 127u} << 14 | size_t{p[8] & 127u} << 7 | (p[9] & 127u);
        drop_front(b, kId3 + length + (p[5] & 16 ? kId3 : 0));
    }
    if (b.size >= kId3Old && !memcmp(b.data + b.size - kId3Old, "TAG", 3)) b.size -= kId3Old;
    if (b.size >= kApe && !memcmp(b.data + b.size - kApe, "APETAGEX", 8)) {
        const uint8_t* const p = b.data + b.size - kApe;
        const size_t length = size_t{little32(p + 12)} + (p[23] & 128 ? kApe : 0);
        if (length >= kApe && length <= b.size) b.size -= length;
    }
}
bool out_of_wav(Bytes& b) {
    constexpr uint32_t kMp3Tag = 85;
    if (b.size < 12 || memcmp(b.data, "RIFF", 4) || memcmp(b.data + 8, "WAVE", 4)) return true;
    bool known = false;
    for (drop_front(b, 12); b.size >= 8;) {
        const uint8_t* const p = b.data;
        const size_t said = little32(p + 4), length = said < b.size - 8 ? said : b.size - 8;
        if (!memcmp(p, "fmt ", 4) && length >= 2) known = (p[8] | p[9] << 8) == kMp3Tag;
        if (!memcmp(p, "data", 4)) return b.data += 8, b.size = length, known;
        drop_front(b, 8 + length + (length & 1));
    }
    return false;
}

struct Step { int frames; bool silent; mp3dec_frame_info_t info; };
int samples_in(const mp3dec_frame_info_t& i) { return i.layer == 1 ? 384 : i.layer == 3 && i.hz < 32000 ? 576 : 1152; }
bool any_byte(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (p[i]) return true;
    return false;
}
Step step(const Bytes& b, size_t& at, mp3dec_t& state, const Mp3& like, int16_t* out, uint32_t* lost) {
    const auto lose = [&](size_t from, size_t n) { if (lost && any_byte(b.data + from, n)) *lost += static_cast<uint32_t>(n); };
    for (int empty = 0; at < b.size && empty < kEmptyWindows;) {
        const size_t left = b.size - at, window = left < kWindow ? left : kWindow;
        Step s = {};
        const int got = mp3dec_decode_frame(&state, b.data + at, static_cast<int>(window), out, &s.info);
        if (!s.info.hz || s.info.frame_bytes <= 0) {
            const size_t past = window == left ? left : window - kOverlap;
            lose(at, past), at += past, empty++;
            continue;
        }
        const size_t from = at, junk = static_cast<size_t>(s.info.frame_offset);
        at += static_cast<size_t>(s.info.frame_bytes);
        if (like.format.rate && (static_cast<uint32_t>(s.info.hz) != like.format.rate || s.info.layer != like.layer)) {
            lose(from, at - from);
            continue;
        }
        lose(from, junk);
        s.frames = samples_in(s.info), s.silent = out && !got;
        return s;
    }
    if (at < b.size) lose(at, b.size - at), at = b.size;
    return {};
}

struct Info { bool found; uint32_t steps, before, after; };
Info info_of(const uint8_t* p, size_t size, const mp3dec_frame_info_t& f) {
    if (f.layer != 3) return {};
    const bool first_kind = f.hz >= 32000;
    const size_t side = first_kind ? (f.channels == 1 ? 17 : 32) : (f.channels == 1 ? 9 : 17);
    constexpr size_t kVbri = 4 + 32;
    if (size >= kVbri + 4 && !memcmp(p + kVbri, "VBRI", 4)) return {true, 0, 0, 0};
    const auto here = [&](size_t at) { return size >= at + 8 && (!memcmp(p + at, "Xing", 4) || !memcmp(p + at, "Info", 4)); };
    size_t i = 4 + side;
    if (!here(i) && !here(i += 2)) return {};
    Info out = {true, 0, 0, 0};
    const uint32_t has = big32(p + i + 4);
    i += 8;
    if (has & 1 && size >= i + 4) out.steps = big32(p + i);
    i += (has & 1 ? 4 : 0) + (has & 2 ? 4 : 0) + (has & 4 ? 100 : 0) + (has & 8 ? 4 : 0);
    constexpr size_t kName = 21;
    if (size < i + kName + 3 || !p[i]) return out;
    const uint8_t* const q = p + i + kName;
    out.before = (uint32_t{q[0]} << 4 | q[1] >> 4) + kDecoderDelay;
    out.after = (q[1] & 15u) << 8 | q[2];
    out.after = out.after > kDecoderDelay ? out.after - kDecoderDelay : 0;
    return out;
}

}

bool mp3_open(const uint8_t* file, size_t size, Mp3* out) {
    Bytes b = {file, size};
    if (!file || !out_of_wav(b)) return false;
    drop_tags(b);
    Mp3 m = {};
    mp3dec_t state = {};
    size_t at = 0;
    Step s = step(b, at, state, m, nullptr, &m.lost);
    if (!s.frames) return false;
    m.format = {static_cast<uint32_t>(s.info.hz), static_cast<uint16_t>(s.info.channels), 16, false}, m.layer = s.info.layer;
    const size_t whole = static_cast<size_t>(s.info.frame_bytes - s.info.frame_offset);
    const Info info = info_of(b.data + at - whole, whole, s.info);
    const size_t start = info.found ? at : at - whole;
    const uint64_t each = static_cast<uint64_t>(s.frames);
    uint64_t total = info.found ? 0 : each;
    while ((s = step(b, at, state, m, nullptr, &m.lost)).frames) total += static_cast<uint64_t>(s.frames);
    const uint64_t said = info.steps * each;
    if (said > total) m.missing = static_cast<uint32_t>(said - total < UINT32_MAX ? said - total : UINT32_MAX);
    if (info.before < total) m.skip = info.before, total -= info.before;
    const uint64_t want = said > uint64_t{info.before} + info.after ? said - info.before - info.after : total;
    if (want < total && total - want <= uint64_t{info.after}) total = want;
    m.data = b.data + start, m.size = b.size - start, m.frames = static_cast<uint32_t>(total < UINT32_MAX ? total : UINT32_MAX);
    *out = m;
    return total > 0;
}

int mp3_read(const Mp3& m, Mp3Reader& r, int16_t* out) {
    const Bytes b = {m.data, m.size};
    while (r.given < m.frames) {
        const Step s = step(b, r.at, r.state, m, out, nullptr);
        if (!s.frames) return 0;
        const uint32_t all = static_cast<uint32_t>(s.frames), channels = m.format.channels, has = static_cast<uint32_t>(s.info.channels);
        if (s.silent) memset(out, 0, all * channels * sizeof *out), r.silent += all;
        else if (has > channels) for (uint32_t i = 0; i < all; i++) out[i] = static_cast<int16_t>((out[i * 2] + out[i * 2 + 1]) / 2);
        else if (has < channels) for (uint32_t i = all; i--;) out[i * 2] = out[i * 2 + 1] = out[i];
        const uint32_t over = m.skip - r.skipped < all ? m.skip - r.skipped : all;
        r.skipped += over;
        if (over == all) continue;
        const uint32_t rest = m.frames - r.given, n = all - over < rest ? all - over : rest;
        if (over) memmove(out, out + over * channels, n * channels * sizeof *out);
        r.given += n;
        return static_cast<int>(n);
    }
    return 0;
}

}
