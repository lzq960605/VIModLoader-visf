#include "own_tex.h"

#include <string.h>

#include "texobj.h"

namespace vp {
namespace ui {
namespace {

constexpr uint64_t kPage = 4096;
constexpr size_t kObject = 0x100;
constexpr size_t kBoxBehind = 0x10, kBoxNames = 0x20, kBoxCount = 0x28, kBoxTextures = 0x30, kBox = 0x80;
constexpr size_t kView = 0x28, kViewAt = 0x60, kViewCard = 0x18;
static_assert(kViewAt + kViewCard == kTexCard, "la misma ficha por los dos caminos");

OwnGame g_game;
alignas(16) uint8_t g_objects[kOwnTextures][kObject];
uint32_t (*g_cards)[kCardWords];
uint8_t g_box[kBox];
uint32_t g_names[kOwnTextures];
uint64_t g_textures[kOwnTextures];
bool g_made, g_refused;

bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }
template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class T> void put(uint8_t* p, size_t off, T v) { memcpy(p + off, &v, sizeof v); }
constexpr uint8_t kFormatBc1 = 71;
uint32_t side_of(int n) { return n < kOwnSmall || n == kOwnPlain ? 512 : 1024; }
uint32_t bytes_of(int n) { return side_of(n) * side_of(n) / (n == kOwnPlain ? 2 : 1); }
uint32_t name_of(int n) { return 1986002945u + static_cast<uint32_t>(n); }

void* aligned(size_t size) {
    void* const block = g_game.take(size + kPage);
    return block ? reinterpret_cast<void*>((reinterpret_cast<uint64_t>(block) + kPage - 1) & ~(kPage - 1)) : nullptr;
}

bool refuse(const char* why) {
    g_refused = true;
    if (g_game.say) g_game.say(why);
    return false;
}

bool make(uint64_t like) {
    if (!g_game.writable(like, kObject) || !bc7_pixels(like, 512) || at<uint64_t>(like + kView) != like + kViewAt) return refuse("texturas propias: la del juego no es como se espera");
    const uint64_t card = at<uint64_t>(like + kTexCard);
    if (!pointer(card) || card % 16 || !g_game.writable(card, kCardWords * 4)) return refuse("texturas propias: la ficha no es como se espera");
    const uint32_t* const theirs = reinterpret_cast<const uint32_t*>(card);
    if (card_width(theirs) != 512 || card_height(theirs) != 512) return refuse("texturas propias: la ficha dice otras medidas");
    if (!(g_cards = static_cast<uint32_t (*)[kCardWords]>(aligned(sizeof *g_cards * kOwnTextures)))) return refuse("texturas propias: sin memoria");
    for (int n = 0; n < kOwnTextures; n++) {
        uint8_t* const o = g_objects[n];
        const uint32_t side = side_of(n);
        memcpy(o, reinterpret_cast<const void*>(like), kObject);
        memcpy(g_cards[n], theirs, sizeof g_cards[n]);
        put(o, kView, reinterpret_cast<uint64_t>(o) + kViewAt), put(o, kTexCard, reinterpret_cast<uint64_t>(g_cards[n]));
        put(o, kTexWidth, static_cast<uint16_t>(side)), put(o, kTexHeight, static_cast<uint16_t>(side)), put(o, kTexBytes, bytes_of(n));
        if (n == kOwnPlain) put(o, kTexFormat, kFormatBc1);
        put(o, kTexPixels, uint64_t{0});
        g_names[n] = name_of(n), g_textures[n] = reinterpret_cast<uint64_t>(o);
    }
    tex_publish(g_cards, sizeof *g_cards * kOwnTextures);
    put(g_box, kBoxNames, reinterpret_cast<uint64_t>(g_names)), put(g_box, kBoxCount, static_cast<uint16_t>(kOwnTextures));
    put(g_box, kBoxTextures, reinterpret_cast<uint64_t>(g_textures));
    return g_made = true;
}

bool fill(int n) {
    uint8_t* const o = g_objects[n];
    if (tex_field<uint64_t>(reinterpret_cast<uint64_t>(o), kTexPixels)) return true;
    const uint32_t bytes = bytes_of(n);
    void* const pixels = aligned(bytes);
    if (!pixels) return false;
    memset(pixels, 0, bytes);
    tex_publish(pixels, bytes);
    card_blocks(g_cards[n], reinterpret_cast<uint64_t>(pixels), side_of(n), n == kOwnPlain ? kCardBc1 : kCardBc7);
    tex_publish(g_cards[n], sizeof g_cards[n]);
    put(o, kTexPixels, reinterpret_cast<uint64_t>(pixels));
    return true;
}

}

uint64_t texdict_find(const TexDicts& game, uint64_t dict, uint32_t* where) {
    constexpr uint32_t kNone = ~0u, kPlace = (1u << 22) - 1;
    constexpr size_t kEntry = 16, kEntryPlace = 8, kEntryNext = 12;
    const uint32_t count = at<uint32_t>(game.count);
    const uint64_t buckets = at<uint64_t>(game.buckets), entries = at<uint64_t>(game.entries), pool = at<uint64_t>(game.pool);
    if (!count || !pointer(buckets) || !pointer(entries) || !pointer(pool)) return 0;
    uint32_t n = at<uint32_t>(buckets + dict % count * 4);
    while (n != kNone && at<uint64_t>(entries + n * kEntry) != dict) n = at<uint32_t>(entries + n * kEntry + kEntryNext);
    const uint32_t place = n == kNone ? kNone : at<uint32_t>(entries + n * kEntry + kEntryPlace);
    if (place == kNone || (place & kPlace) == kPlace) return 0;
    *where = place & kPlace;
    const uint64_t box = at<uint64_t>(pool + uint64_t{at<uint32_t>(game.stride)} * (place & kPlace));
    return pointer(box) ? box : 0;
}

void own_tex_install(const OwnGame& game) {
    g_game = game, g_made = g_refused = false, g_cards = nullptr;
    memset(g_box, 0, sizeof g_box);
}

SpriteTex own_tex(int n) { return {g_game.like.dict, name_of(n)}; }

bool own_tex_ready() {
    if (g_refused || !g_game.dicts.count || !g_game.take) return false;
    uint32_t place = 0;
    const uint64_t box = texdict_find(g_game.dicts, g_game.like.dict, &place), mine = reinterpret_cast<uint64_t>(g_box);
    if (!box) return false;
    const uint64_t behind = at<uint64_t>(box + kBoxBehind);
    if (g_made && behind == mine) return true;
    if (behind && !pointer(behind)) return refuse("texturas propias: detras del diccionario hay algo raro");
    const struct { uint64_t names, textures; uint32_t count; } in = {at<uint64_t>(box + kBoxNames), at<uint64_t>(box + kBoxTextures), at<uint16_t>(box + kBoxCount)};
    uint64_t like = 0;
    for (uint32_t i = 0; pointer(in.names) && pointer(in.textures) && i < in.count; i++)
        if (at<uint32_t>(in.names + i * 4) == g_game.like.tex) like = at<uint64_t>(in.textures + i * 8);
    if (!pointer(like)) return refuse("texturas propias: no esta la que se copia");
    if (!g_game.writable(box + kBoxBehind, 8)) return refuse("texturas propias: ese diccionario no se deja cambiar");
    if (!g_made && !make(like)) return false;
    put(g_box, kBoxBehind, behind);
    __atomic_store_n(reinterpret_cast<uint64_t*>(box + kBoxBehind), mine, __ATOMIC_RELEASE);
    if (g_game.say) g_game.say("texturas propias: puestas");
    return true;
}

uint64_t own_tex_lookup(uint64_t dict, uint32_t name) {
    const uint32_t n = name - name_of(0);
    if (!g_made || dict != g_game.like.dict || n >= static_cast<uint32_t>(kOwnTextures) || !fill(static_cast<int>(n))) return 0;
    return g_textures[n];
}

}
}
