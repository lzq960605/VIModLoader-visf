#include "mark.h"

#include <stdio.h>

#include "host_mark.h"
#include "own_tex.h"
#include "texobj.h"

namespace vp {
namespace ui {

namespace {
constexpr uint32_t kSide = kMarkSide, kAcross = kSide / 4;
constexpr size_t kBytes = static_cast<size_t>(kSide) * kSide, kPage = 4096;
static_assert(sizeof kMarkThere == static_cast<size_t>(kMarkRows) * kAcross / 8, "un bit por bloque");

MarkGame g_game;
uint64_t g_pixels;
uint64_t g_texture;
uint64_t g_kind;
float g_grow[2];
bool g_told, g_told_size;

bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }
template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }

void say(const char* what, const uint32_t* c) {
    if (g_told || !g_game.say) return;
    g_told = true;
    char line[160];
    int n = snprintf(line, sizeof line, "logo de la pausa: %s", what);
    for (size_t i = 0; c && i < kCardWords && n > 0; i++) n += snprintf(line + n, sizeof line - n, " %x", c[i]);
    g_game.say(line);
}

void draw(uint8_t* to) {
    const uint8_t* next = kMarkBlocks;
    for (uint32_t y = 0; y < kAcross; y++)
        for (uint32_t x = 0; x < kAcross; x++) {
            const uint32_t n = y * kAcross + x;
            const bool there = y < static_cast<uint32_t>(kMarkRows) && (kMarkThere[n / 32] >> n % 32 & 1);
            memcpy(to + block16_offset(x, y, kSide), there ? next : kMarkEmpty, 16);
            if (there) next += 16;
        }
    tex_publish(to, kBytes);
}

uint64_t find(uint64_t dict, uint32_t name, uint32_t* where) {
    constexpr size_t kNames = 0x20, kNameCount = 0x28, kTextures = 0x30;
    const uint64_t box = texdict_find({g_game.count, g_game.buckets, g_game.entries, g_game.stride, g_game.pool}, dict, where);
    if (!box) return 0;
    const uint64_t names = at<uint64_t>(box + kNames), textures = at<uint64_t>(box + kTextures);
    for (uint32_t i = 0; i < at<uint16_t>(box + kNameCount); i++)
        if (at<uint32_t>(names + i * 4) == name) return at<uint64_t>(textures + i * 8);
    return 0;
}

bool drawn() {
    if (g_pixels) return true;
    void* const block = g_game.take(kBytes + kPage);
    if (!block) return false;
    g_pixels = (reinterpret_cast<uint64_t>(block) + kPage - 1) & ~static_cast<uint64_t>(kPage - 1);
    draw(reinterpret_cast<uint8_t*>(g_pixels));
    return true;
}

bool dress(uint64_t texture) {
    uint32_t* const card = reinterpret_cast<uint32_t*>(tex_field<uint64_t>(texture, kTexCard));
    if (!pointer(reinterpret_cast<uint64_t>(card)) || reinterpret_cast<uint64_t>(card) % 16 || !g_game.writable(reinterpret_cast<uint64_t>(card), kCardWords * 4)) return say("la textura no es como se espera", nullptr), false;
    const uint32_t width = tex_field<uint16_t>(texture, kTexWidth), height = tex_field<uint16_t>(texture, kTexHeight);
    if (!width || !height) return say("la textura no tiene medidas", nullptr), false;
    g_grow[0] = kMarkWide / static_cast<float>(width), g_grow[1] = kMarkHigh / static_cast<float>(height);
    if (g_pixels && card_pixels(card) == g_pixels) return true;
    if (card_width(card) != width || card_height(card) != height)
        return say("la ficha no es como se espera:", card), false;
    if (!drawn()) return say("sin memoria", nullptr), false;
    say("puesto. La ficha del juego era", card);
    card_blocks(card, g_pixels, kSide, kCardBc7);
    tex_publish(card, kCardWords * 4);
    return true;
}

constexpr size_t kFillImage = 0x10, kImageInside = 0x10, kInsideHolder = 0x60;
bool ours(uint64_t image) {
    if (!g_texture || !g_kind || !pointer(image) || at<uint64_t>(image) != g_kind) return false;
    const uint64_t inside = at<uint64_t>(image + kImageInside), holder = pointer(inside) ? at<uint64_t>(inside + kInsideHolder) : 0;
    if (!pointer(holder) || at<uint64_t>(holder) != g_texture) return false;
    const uint64_t card = at<uint64_t>(g_texture + kTexCard);
    return pointer(card) && g_game.writable(card, kCardWords * 4) && card_pixels(reinterpret_cast<const uint32_t*>(card)) == g_pixels;
}

void grow(float* size) {
    size[0] *= g_grow[0], size[1] *= g_grow[1];
    if (!g_told_size && g_game.say) g_told_size = true, g_game.say("logo de la pausa: a su tamano");
}

uint64_t texture_of(uint64_t image) {
    constexpr size_t kInsideTextures = 0x68;
    const uint64_t inside = pointer(image) ? at<uint64_t>(image + kImageInside) : 0;
    return pointer(inside) && at<uint64_t>(inside + kInsideHolder) == inside + kInsideTextures ? at<uint64_t>(inside + kInsideTextures) : 0;
}
}

void mark_install(const MarkGame& game) { g_game = game, g_pixels = g_texture = g_kind = 0, g_told = g_told_size = false; }

uint64_t mark_lookup(uint64_t owner, uint32_t flags, uint64_t dict, uint32_t name, __m128d tint) {
    uint32_t place = 0;
    const uint64_t texture = dict == g_game.dict && name == g_game.name ? find(dict, name, &place) : 0;
    if (!pointer(texture) || !dress(texture))
        return reinterpret_cast<uint64_t (*)(uint64_t, uint32_t, uint64_t, uint32_t, __m128d)>(g_game.lookup)(owner, flags, dict, name, tint);
    const uint64_t image = reinterpret_cast<uint64_t (*)(uint64_t, uint64_t, uint32_t, uint32_t, uint32_t, uint64_t, __m128d, __m128d)>(g_game.make)(
        owner, texture, 0, flags, place, 0, tint, _mm_unpackhi_pd(tint, tint));
    if (pointer(image)) g_kind = at<uint64_t>(image), g_texture = texture;
    return image;
}

uint64_t mark_add(uint64_t menu, uint64_t* image, float* size) {
    if (pointer(image[1]) && ours(at<uint64_t>(image[1] + kFillImage))) grow(size);
    return reinterpret_cast<uint64_t (*)(uint64_t, uint64_t*, float*)>(g_game.add)(menu, image, size);
}

uint64_t mark_measure(uint64_t to, uint64_t image, float* size, uint64_t from) {
    uint32_t place = 0;
    const uint64_t texture = from == g_game.measured_from ? texture_of(image) : 0;
    if (pointer(texture) && texture == find(g_game.dict, g_game.name, &place) && dress(texture)) grow(size);
    return reinterpret_cast<uint64_t (*)(uint64_t, uint64_t)>(g_game.measure)(to, image);
}

}
}
