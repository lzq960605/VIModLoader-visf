#include "sound.h"

#include <string.h>

namespace vp {
namespace {

constexpr float kLoudest = 0.98f, kFaintest = 1.f / 65536.f;
constexpr uint32_t kSlowest = 100, kFastest = 384000;
constexpr int kPatience = 20000;

constexpr int kTaps = 16, kPhases = 256;
float g_curve[kPhases + 1][kTaps];

struct Pair { float left, right; };
struct Voice {
    int id;
    SoundFormat format;
    bool on, dry;
    float times;
    SoundGain want, have;
    SoundPart parts[kSoundQueue];
    int first, count;
    uint32_t at, loops;
    bool begun;
    uint64_t done[kSoundQueue];
    int done_first, done_count;
    uint64_t played;
    float near_by[2][kTaps * 2];
    int oldest;
    bool primed;
    int tail;
    float between;
    SoundFilter filter;
    bool filtered;
    Pair low, band;
};
Voice g_voices[kSoundVoices];
int g_next;
bool g_taken;
float g_sum[2 * 1024];

bool try_take() { return !__atomic_test_and_set(&g_taken, __ATOMIC_ACQUIRE); }
struct Lock {
    Lock() { while (!try_take()) __builtin_ia32_pause(); }
    ~Lock() { __atomic_clear(&g_taken, __ATOMIC_RELEASE); }
};
Voice* voice_of(int id) {
    if (id > 0)
        for (Voice& v : g_voices)
            if (v.id == id) return &v;
    return nullptr;
}

template <class T> T at(const uint8_t* p) { T v; memcpy(&v, p, sizeof v); return v; }
float sample(const uint8_t* p, const SoundFormat& f) {
    if (f.real) { const float v = at<float>(p); return v > -8.f && v < 8.f ? v : 0.f; }
    switch (f.bits) {
        case 8: return static_cast<float>(*p - 128) / 128.f;
        case 16: return static_cast<float>(at<int16_t>(p)) / 32768.f;
        case 24: return static_cast<float>(static_cast<int32_t>(static_cast<uint32_t>(p[0] | p[1] << 8 | p[2] << 16) << 8) >> 8) / 8388608.f;
        default: return static_cast<float>(at<int32_t>(p)) / 2147483648.f;
    }
}
Pair frame_at(const Voice& v, const SoundPart& part, uint32_t i) {
    constexpr float kSide = 0.707f;
    const uint32_t step = v.format.bits / 8u, size = step * v.format.channels;
    const uint8_t* const p = part.data + static_cast<size_t>(i) * size;
    const float first = sample(p, v.format);
    if (v.format.channels == 1) return {first, first};
    Pair out = {first, sample(p + step, v.format)};
    for (uint32_t c = 2; c < v.format.channels; c++) {
        const bool centre = c == 2 && v.format.channels != 4;
        if (c == 3 && v.format.channels > 4) continue;
        const float more = sample(p + c * step, v.format) * kSide;
        if (centre || c % 2 == 0) out.left += more;
        if (centre || c % 2 == 1) out.right += more;
    }
    return out;
}

void finish(Voice& v) {
    if (v.done_count < kSoundQueue) v.done[(v.done_first + v.done_count++) % kSoundQueue] = v.parts[v.first].tag;
    if (v.parts[v.first].last) v.played = 0;
    v.first = (v.first + 1) % kSoundQueue, v.count--, v.begun = false;
}
float filter_side(const SoundFilter& f, float in, float& low, float& band) {
    low += f.cut * band;
    const float high = in - low - f.width * band;
    band += f.cut * high;
    return f.kind == 0 ? low : f.kind == 1 ? band : f.kind == 2 ? high : high + low;
}
bool pull(Voice& v, Pair* out) {
    while (v.count) {
        const SoundPart& p = v.parts[v.first];
        if (!v.begun) v.begun = true, v.at = 0, v.loops = p.loops;
        const uint32_t end = p.loop_first + (p.loop_frames ? p.loop_frames : p.frames - p.loop_first);
        if (v.loops && v.at >= end && end > p.loop_first) {
            v.at = p.loop_first;
            if (v.loops != kSoundForever) v.loops--;
        }
        if (v.at < p.frames) {
            *out = frame_at(v, p, p.first + v.at++), v.played++;
            if (v.filtered) *out = {filter_side(v.filter, out->left, v.low.left, v.band.left), filter_side(v.filter, out->right, v.low.right, v.band.right)};
            return true;
        }
        finish(v);
    }
    *out = {0.f, 0.f};
    return false;
}
void advance(Voice& v) {
    Pair next;
    if (pull(v, &next)) v.tail = kTaps - 1;
    else if (v.tail) v.tail--;
    v.near_by[0][v.oldest] = v.near_by[0][v.oldest + kTaps] = next.left;
    v.near_by[1][v.oldest] = v.near_by[1][v.oldest + kTaps] = next.right;
    v.oldest = (v.oldest + 1) % kTaps;
}
double sine_pi(double x) {
    const int turns = static_cast<int>(x < 0 ? x - 0.5 : x + 0.5);
    const double a = (x - turns) * 3.14159265358979323846, b = a * a;
    const double s = a * (1 - b / 6 * (1 - b / 20 * (1 - b / 42 * (1 - b / 72 * (1 - b / 110 * (1 - b / 156))))));
    return turns & 1 ? -s : s;
}
void make_curve() {
    constexpr double kPi = 3.14159265358979323846, kHalf = kTaps / 2;
    for (int p = 0; p <= kPhases; p++) {
        double sum = 0, row[kTaps];
        for (int t = 0; t < kTaps; t++) {
            const double x = t - (kHalf - 1) - static_cast<double>(p) / kPhases, w = x / kHalf;
            const double c = sine_pi(w + 0.5), c2 = 2 * c * c - 1;
            const bool centre = x < 1e-9 && x > -1e-9;
            row[t] = (centre ? 1 : sine_pi(x) / (kPi * x)) * (w > -1 && w < 1 ? 0.42 + 0.5 * c + 0.08 * c2 : 0);
            sum += row[t];
        }
        for (int t = 0; t < kTaps; t++) g_curve[p][t] = static_cast<float>(row[t] / sum);
    }
}
using Four = float __attribute__((vector_size(16)));
void between(const Voice& v, float out[2]) {
    const float place = v.between * static_cast<float>(kPhases);
    const int p = static_cast<int>(place) < kPhases ? static_cast<int>(place) : kPhases - 1;
    const float part = place - static_cast<float>(p);
    Four sum[2] = {};
    for (int t = 0; t < kTaps; t += 4) {
        Four a, b, left, right;
        memcpy(&a, &g_curve[p][t], sizeof a), memcpy(&b, &g_curve[p + 1][t], sizeof b);
        memcpy(&left, &v.near_by[0][v.oldest + t], sizeof left), memcpy(&right, &v.near_by[1][v.oldest + t], sizeof right);
        const Four weight = a + (b - a) * part;
        sum[0] += left * weight, sum[1] += right * weight;
    }
    for (int c = 0; c < 2; c++) out[c] = sum[c][0] + sum[c][1] + sum[c][2] + sum[c][3];
}
bool add_voice(Voice& v, float* sum, int frames) {
    if (!v.primed) {
        if (!v.count) return false;
        memset(v.near_by, 0, sizeof v.near_by);
        v.between = 0.f, v.primed = true;
        for (int i = 0; i <= kTaps / 2; i++) advance(v);
    }
    const float step = static_cast<float>(v.format.rate) * v.times / static_cast<float>(kSoundRate), part = 1.f / static_cast<float>(frames);
    float now[4], turn[4];
    memcpy(now, &v.have, sizeof now), memcpy(turn, &v.want, sizeof turn);
    for (int k = 0; k < 4; k++) turn[k] = (turn[k] - now[k]) * part;
    for (int i = 0; i < frames; i++) {
        if (!v.tail && !v.count) { v.primed = false; break; }
        float both[2];
        between(v, both);
        const float left = both[0], right = both[1];
        const float t = static_cast<float>(i);
        sum[i * 2] += left * (now[0] + turn[0] * t) + right * (now[1] + turn[1] * t);
        sum[i * 2 + 1] += left * (now[2] + turn[2] * t) + right * (now[3] + turn[3] * t);
        v.between += step;
        while (v.between >= 1.f) v.between -= 1.f, advance(v);
    }
    v.have = v.want;
    return true;
}
int16_t to_level(float v) {
    const float size = v < 0.f ? -v : v;
    if (size > kLoudest) {
        const float over = size - kLoudest, top = kLoudest + (1.f - kLoudest) * over / (over + 1.f);
        v = v < 0.f ? -top : top;
    }
    const float level = v * 32768.f;
    const int n = static_cast<int>(level < 0.f ? level - 0.5f : level + 0.5f);
    return static_cast<int16_t>(n > 32767 ? 32767 : n < -32768 ? -32768 : n);
}
float level_ok(float v) { return v > -16.f ? v < 16.f ? v : 16.f : v <= -16.f ? -16.f : 0.f; }

}

bool sound_format_ok(const SoundFormat& f) {
    return f.rate >= kSlowest && f.rate <= kFastest && f.channels >= 1 && f.channels <= 8 && (f.real ? f.bits == 32 : f.bits == 8 || f.bits == 16 || f.bits == 24 || f.bits == 32);
}
int sound_open(const SoundFormat& f) {
    if (!sound_format_ok(f)) return 0;
    const Lock lock;
    if (g_curve[0][kTaps / 2 - 1] == 0.f) make_curve();
    for (Voice& v : g_voices) {
        if (v.id) continue;
        memset(static_cast<void*>(&v), 0, sizeof v);
        g_next = g_next < INT32_MAX ? g_next + 1 : 1;
        v.format = f, v.times = 1.f, v.want = v.have = {{1.f, 0.f}, {0.f, 1.f}}, v.id = g_next;
        return v.id;
    }
    return 0;
}
void sound_close(int id) {
    const Lock lock;
    if (Voice* const v = voice_of(id)) v->id = 0;
}
bool sound_queue(int id, const SoundPart& part) {
    const Lock lock;
    Voice* const v = voice_of(id);
    if (!v || !part.data || !part.frames || v->count + v->done_count >= kSoundQueue || part.loop_first >= part.frames || part.loop_frames > part.frames - part.loop_first) return false;
    v->parts[(v->first + v->count++) % kSoundQueue] = part;
    return true;
}
void sound_run(int id, bool on) {
    const Lock lock;
    if (Voice* const v = voice_of(id)) v->on = on;
}
void sound_volume(int id, float left, float right) { sound_gain(id, {{left > 0.f ? left : 0.f, 0.f}, {0.f, right > 0.f ? right : 0.f}}); }
void sound_gain(int id, const SoundGain& g) {
    const Lock lock;
    Voice* const v = voice_of(id);
    if (!v) return;
    v->want = {{level_ok(g.to_left[0]), level_ok(g.to_left[1])}, {level_ok(g.to_right[0]), level_ok(g.to_right[1])}};
    if (!v->primed) v->have = v->want;
}
void sound_filter(int id, const SoundFilter& f) {
    const Lock lock;
    Voice* const v = voice_of(id);
    if (!v || !(f.cut >= 0.f && f.cut <= 1.f && f.width > 0.f && f.width <= 1.5f) || f.kind < 0 || f.kind > 3) return;
    v->filter = f, v->filtered = f.kind || f.cut < 1.f;
    if (!v->filtered) v->low = v->band = {0.f, 0.f};
}
void sound_speed(int id, float times) {
    const Lock lock;
    if (Voice* const v = voice_of(id)) v->times = times > 0.001f ? times < 32.f ? times : 32.f : 0.001f;
}
bool sound_now(int id, SoundNow* out) {
    const Lock lock;
    const Voice* const v = voice_of(id);
    if (!v) return false;
    *out = {v->count, v->played, v->count ? v->parts[v->first].tag : 0};
    return true;
}
bool sound_done(int id, uint64_t* tag) {
    const Lock lock;
    Voice* const v = voice_of(id);
    if (!v || !v->done_count) return false;
    *tag = v->done[v->done_first];
    v->done_first = (v->done_first + 1) % kSoundQueue, v->done_count--;
    return true;
}
bool sound_waiting(int id) {
    const Lock lock;
    const Voice* const v = voice_of(id);
    return v && v->done_count;
}
void sound_flush(int id) {
    const Lock lock;
    Voice* const v = voice_of(id);
    if (!v) return;
    const bool keep = v->on && v->begun;
    const SoundPart now = v->parts[v->first];
    const uint32_t at = v->at, loops = v->loops;
    const uint64_t played = v->played;
    if (keep) v->first = (v->first + 1) % kSoundQueue, v->count--;
    while (v->count) finish(*v);
    v->played = played;
    if (keep) v->parts[v->first] = now, v->count = 1, v->begun = true, v->at = at, v->loops = loops;
    else v->primed = false, v->tail = 0;
}
void sound_exit_loop(int id) {
    const Lock lock;
    if (Voice* const v = voice_of(id)) v->loops = 0;
}

bool sound_mix(int16_t* out, int frames) {
    memset(out, 0, static_cast<size_t>(frames) * 4);
    if (frames <= 0 || frames > 1024) return false;
    int waited = 0;
    while (!try_take()) {
        if (++waited == kPatience) return false;
        __builtin_ia32_pause();
    }
    bool any = false;
    for (Voice& v : g_voices) {
        if (!v.id || !v.on) continue;
        if (!any) memset(g_sum, 0, static_cast<size_t>(frames) * 2 * sizeof(float));
        any = true;
        add_voice(v, g_sum, frames);
    }
    __atomic_clear(&g_taken, __ATOMIC_RELEASE);
    if (!any) return false;
    bool heard = false;
    for (int i = 0; i < frames * 2; i++) {
        const float s = g_sum[i];
        heard |= s > kFaintest || s < -kFaintest;
        out[i] = to_level(s);
    }
    return heard;
}

bool sound_wav(const uint8_t* file, size_t size, SoundFormat* format, const uint8_t** data, uint32_t* frames) {
    constexpr uint16_t kPcm = 1, kReal = 3, kExtensible = 0xFFFE;
    if (!file || size < 12 || memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4)) return false;
    SoundFormat f = {};
    bool known = false;
    for (size_t i = 12; i + 8 <= size;) {
        const uint8_t* const chunk = file + i;
        const size_t left = size - i - 8, said = at<uint32_t>(chunk + 4), length = said < left ? said : left;
        if (!memcmp(chunk, "fmt ", 4) && length >= 16) {
            uint16_t kind = at<uint16_t>(chunk + 8);
            if (kind == kExtensible && length >= 26) kind = at<uint16_t>(chunk + 8 + 24);
            f = {at<uint32_t>(chunk + 12), at<uint16_t>(chunk + 10), at<uint16_t>(chunk + 22), kind == kReal};
            known = (kind == kPcm || kind == kReal) && sound_format_ok(f);
            if (!known) return false;
        } else if (!memcmp(chunk, "data", 4)) {
            if (!known) return false;
            const size_t n = length / (f.bits / 8u * f.channels);
            *format = f, *data = chunk + 8, *frames = static_cast<uint32_t>(n);
            return n > 0;
        }
        i += 8 + length + (length & 1);
    }
    return false;
}

}
