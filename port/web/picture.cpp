#include "picture.h"

#include <string.h>

#include <algorithm>
#include <unordered_map>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#define STB_IMAGE_STATIC
static void* grow(void* p, size_t had, size_t want) {
    void* const n = malloc(want);
    if (n && p) memcpy(n, p, had < want ? had : want);
    if (n) free(p);
    return n;
}
#define STBI_MALLOC(n) malloc(n)
#define STBI_FREE(p) free(p)
#define STBI_REALLOC(p, n) grow(p, 0, n)
#define STBI_REALLOC_SIZED(p, had, n) grow(p, had, n)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_ASSERT(x) ((void)0)
#define STBI_MAX_DIMENSIONS 4096
#include "../../ref/stb/stb_image.h"
#pragma clang diagnostic pop

namespace web {
namespace {

constexpr size_t kMostBytes = 10u << 20;

struct Store {
    std::unordered_map<std::string, Ref<Picture>> all;
    std::vector<Picture*> queue;
    uint32_t clock = 0;
};
Store& store() { static Store* s = new Store; return *s; }

void enqueue(Picture* p) {
    std::vector<Picture*>& q = store().queue;
    if (std::find(q.begin(), q.end(), p) == q.end()) q.push_back(p);
}

struct Feed { const std::string* s; size_t at; void (*rest)(); };
int feed_read(void* u, char* to, int n) {
    Feed& f = *static_cast<Feed*>(u);
    const size_t k = std::min(static_cast<size_t>(n), f.s->size() - f.at);
    memcpy(to, f.s->data() + f.at, k);
    f.at += k;
    if (f.rest) f.rest();
    return static_cast<int>(k);
}
void feed_skip(void* u, int n) {
    Feed& f = *static_cast<Feed*>(u);
    const size_t to = f.at + static_cast<size_t>(n);
    f.at = n < 0 ? f.at - std::min(f.at, static_cast<size_t>(-n)) : std::min(to, f.s->size());
}
int feed_eof(void* u) { const Feed& f = *static_cast<Feed*>(u); return f.at >= f.s->size(); }
constexpr stbi_io_callbacks kFeed = {feed_read, feed_skip, feed_eof};

struct Taps { std::vector<int> from; std::vector<uint16_t> weight; int n; };
Taps taps(int in, int out) {
    const float step = static_cast<float>(in) / static_cast<float>(out), reach = std::max(1.f, step);
    Taps t{{}, {}, static_cast<int>(reach * 2) + 2};
    for (int i = 0; i < out; i++) {
        const float mid = (static_cast<float>(i) + 0.5f) * step;
        const int first = static_cast<int>(mid - reach + 0.5f);
        std::vector<float> w(static_cast<size_t>(t.n));
        float sum = 0;
        for (int k = 0; k < t.n; k++) {
            const float d = static_cast<float>(first + k) + 0.5f - mid, v = 1 - (d < 0 ? -d : d) / reach;
            sum += w[static_cast<size_t>(k)] = v > 0 ? v : 0;
        }
        int left = 256, biggest = 0;
        const size_t base = t.weight.size();
        for (int k = 0; k < t.n; k++) {
            const int v = static_cast<int>(w[static_cast<size_t>(k)] / sum * 256);
            t.weight.push_back(static_cast<uint16_t>(v)), left -= v;
            if (w[static_cast<size_t>(k)] > w[static_cast<size_t>(biggest)]) biggest = k;
        }
        t.weight[base + static_cast<size_t>(biggest)] = static_cast<uint16_t>(t.weight[base + static_cast<size_t>(biggest)] + left);
        t.from.push_back(first);
    }
    return t;
}

void resize(const uint8_t* in, int iw, int ih, Copy* out) {
    out->px.resize(static_cast<size_t>(out->w) * static_cast<size_t>(out->h));
    const Taps tx = taps(iw, out->w), ty = taps(ih, out->h);
    const size_t row = static_cast<size_t>(out->w) * 4;
    std::vector<uint8_t> wide(row * static_cast<size_t>(ih));
    for (int y = 0; y < ih; y++) {
        if ((y & 7) == 0) breathe();
        const uint8_t* s = in + static_cast<size_t>(y) * static_cast<size_t>(iw) * 4;
        uint8_t* d = &wide[static_cast<size_t>(y) * row];
        for (int x = 0; x < out->w; x++, d += 4) {
            const uint16_t* w = &tx.weight[static_cast<size_t>(x * tx.n)];
            uint32_t c[4] = {128, 128, 128, 128};
            for (int k = 0; k < tx.n; k++) {
                if (!w[k]) continue;
                const uint8_t* p = s + std::min(iw - 1, std::max(0, tx.from[static_cast<size_t>(x)] + k)) * 4;
                for (int i = 0; i < 4; i++) c[i] += p[i] * w[k];
            }
            for (int i = 0; i < 4; i++) d[i] = static_cast<uint8_t>(c[i] >> 8);
        }
    }
    std::vector<uint32_t> sum(row);
    for (int y = 0; y < out->h; y++) {
        if ((y & 7) == 0) breathe();
        std::fill(sum.begin(), sum.end(), 128u);
        const uint16_t* w = &ty.weight[static_cast<size_t>(y * ty.n)];
        for (int k = 0; k < ty.n; k++) {
            if (!w[k]) continue;
            const uint8_t* s = &wide[static_cast<size_t>(std::min(ih - 1, std::max(0, ty.from[static_cast<size_t>(y)] + k))) * row];
            const uint32_t v = w[k];
            for (size_t i = 0; i < row; i++) sum[i] += s[i] * v;
        }
        uint8_t* d = reinterpret_cast<uint8_t*>(&out->px[static_cast<size_t>(y) * static_cast<size_t>(out->w)]);
        for (size_t i = 0; i < row; i++) d[i] = static_cast<uint8_t>(sum[i] >> 8);
    }
}

void trim() {
    for (;;) {
        size_t bytes = 0;
        Picture* owner = nullptr;
        size_t which = 0;
        uint32_t oldest = store().clock;
        for (auto& e : store().all)
            for (size_t i = 0; i < e.second->copies.size(); i++) {
                const Copy& c = e.second->copies[i];
                bytes += c.px.size() * 4;
                if (c.used < oldest) oldest = c.used, owner = e.second.get(), which = i;
            }
        if (bytes <= kMostBytes || !owner) return;
        owner->copies.erase(owner->copies.begin() + static_cast<ptrdiff_t>(which));
    }
}

void fail(Picture* p) { p->state = Picture::Failed, p->want_w = 0, p->file.clear(); }

void make_copy(Picture* p) {
    Feed f{&p->file, 0, host.breathe};
    int w = 0, h = 0, n = 0;
    uint8_t* px = stbi_load_from_callbacks(&kFeed, &f, &w, &h, &n, 4);
    if (!px) { logf("imagen: no se entiende %s (%s)", p->path.c_str(), stbi_failure_reason()); fail(p); return; }
    if (n == 2 || n == 4)
        for (size_t i = 0, e = static_cast<size_t>(w) * static_cast<size_t>(h); i < e; i++)
            for (int k = 0; k < 3; k++) px[i * 4 + static_cast<size_t>(k)] = static_cast<uint8_t>(px[i * 4 + static_cast<size_t>(k)] * px[i * 4 + 3] / 255);
    Copy c{p->want_w, p->want_h, {}, ++store().clock};
    resize(px, w, h, &c);
    stbi_image_free(px);
    p->want_w = p->want_h = 0;
    p->file = std::string();
    p->copies.push_back(std::move(c));
    trim();
}

}

Ref<Picture> picture(const std::string& path) {
    Ref<Picture>& p = store().all[path];
    if (!p) p = Ref<Picture>(new Picture), p->path = path;
    return p;
}
void picture_want(Picture* p) {
    if (p->state != Picture::Idle) return;
    p->state = Picture::Wanted;
    enqueue(p);
}
const Copy* picture_at(Picture* p, int w, int h) {
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return nullptr;
    for (Copy& c : p->copies) if (c.w == w && c.h == h) return c.used = ++store().clock, &c;
    if (p->state == Picture::Failed) return nullptr;
    p->want_w = w, p->want_h = h;
    picture_want(p);
    enqueue(p);
    return nullptr;
}

Picture* pictures_step(bool* changed) {
    std::vector<Picture*>& q = store().queue;
    *changed = false;
    for (size_t i = 0; i < q.size(); i++) {
        Picture* const p = q[i];
        if (p->state != Picture::Failed && p->file.empty()) {
            const Got got = host.load(p->path.c_str(), &p->file);
            if (got == Got::Waiting) continue;
            if (got == Got::Missing || p->file.empty()) fail(p);
        }
        q.erase(q.begin() + static_cast<ptrdiff_t>(i));
        *changed = true;
        if (p->state == Picture::Failed) return p;
        if (p->state == Picture::Wanted) {
            Feed f{&p->file, 0, host.breathe};
            int n = 0;
            if (!stbi_info_from_callbacks(&kFeed, &f, &p->w, &p->h, &n)) { fail(p); return p; }
            p->state = Picture::Ready;
        }
        if (p->want_w) make_copy(p);
        return p;
    }
    return nullptr;
}
bool pictures_busy() { return !store().queue.empty(); }
void pictures_drop() { store().queue.clear(), store().all.clear(); }

bool picture_size(const std::string& file, int* w, int* h) {
    Feed f{&file, 0, nullptr};
    int n = 0;
    return stbi_info_from_callbacks(&kFeed, &f, w, h, &n) != 0;
}
uint32_t* picture_decode(const std::string& file, int* w, int* h, void (*rest)()) {
    Feed f{&file, 0, rest};
    int n = 0;
    return reinterpret_cast<uint32_t*>(stbi_load_from_callbacks(&kFeed, &f, w, h, &n, 4));
}

bool inflate(const void* from, size_t n, void* to, size_t size) {
    return stbi_zlib_decode_buffer(static_cast<char*>(to), static_cast<int>(size), static_cast<const char*>(from), static_cast<int>(n)) == static_cast<int>(size);
}

}
