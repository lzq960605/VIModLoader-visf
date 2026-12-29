#include "paint.h"

#include <string.h>

#include "native_call.h"
#include "shelf.h"

namespace vp {
namespace {

constexpr uint64_t kAbout = 0x10, kAlone = 0x19, kParts = 0x2C, kPartList = 0x30, kKinds = 0x50, kHas = 0x58, kCommon = 0x70, kKindsFrom = 0x71;
constexpr uint8_t kHasParts = 8;
constexpr uint32_t kColourKind = 3, kMostParts = 256, kChecks = 4;
constexpr uint64_t kLinkFirst = 0x10, kLinkSecond = 0x14, kRgb = 0x14;

PaintGame g_game;
PaintStats g_stats;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47); }

bool is_link(uint64_t link) {
    return pointer(link) && reinterpret_cast<bool (*)(uint64_t, uint32_t)>(at<uint64_t>(at<uint64_t>(link)))(link, g_game.link_type);
}
uint64_t link_of(uint64_t item) {
    if (!(at<uint8_t>(item + kHas) & kHasParts)) return 0;
    const uint32_t common = at<uint8_t>(item + kCommon), all = at<uint32_t>(item + kParts);
    const uint64_t kinds = at<uint64_t>(item + kKinds), parts = at<uint64_t>(item + kPartList);
    if (all <= common || all - common > kMostParts || !pointer(kinds) || !pointer(parts)) return 0;
    for (uint32_t i = 0; i < all - common; i++) {
        if (at<uint32_t>(kinds + (uint64_t{at<uint8_t>(item + kKindsFrom)} + i) * 4) != kColourKind) continue;
        const uint64_t part = at<uint64_t>(parts + (uint64_t{common} + i) * 8), link = pointer(part) ? at<uint64_t>(part + kAbout) : 0;
        if (is_link(link)) return link;
    }
    return 0;
}

bool ready() { return shelf_ready(g_game.item_catalog) && shelf_ready(g_game.colour_catalog); }

void answer(NativeCtx* c) {
    const auto game = reinterpret_cast<void (*)(NativeCtx*)>(g_game.native_va);
    uint32_t rgb[3];
    if (c->argc != 4 || !c->args[1] || !c->args[2] || !c->args[3]) return game(c);
    const bool is = paint_colour(static_cast<uint32_t>(c->args[0]), rgb);
    const auto place = [&](int i) { return reinterpret_cast<uint32_t*>(c->args[i + 1]); };
    if (g_stats.checked < kChecks && is) {
        g_stats.checked++;
        game(c);
        bool same = (c->ret[0] & 0xFF) == 1;
        for (int i = 0; i < 3; i++) same = same && *place(i) == rgb[i];
        if (!same) g_stats.wrong++;
        return;
    }
    g_stats.answered++;
    c->ret[0] = is;
    for (int i = 0; is && i < 3; i++) *place(i) = rgb[i];
}

}

void paint_install(const PaintGame& game) { g_game = game, g_stats = {}; }
uint64_t paint_native(uint64_t id) {
    if (!id || id != g_game.native_id || !g_game.native_va || g_stats.wrong || !ready()) return 0;
    return reinterpret_cast<uint64_t>(&answer);
}
bool paint_colour(uint32_t number, uint32_t rgb[3]) {
    const uint64_t item = shelf_find(g_game.item_catalog, number);
    if (!item || at<uint8_t>(item + kAlone) != 1) return false;
    const uint64_t link = link_of(item);
    if (!link) return false;
    const uint32_t first = at<uint32_t>(link + kLinkFirst);
    const uint64_t colour = shelf_find(g_game.colour_catalog, first ? first : at<uint32_t>(link + kLinkSecond));
    if (!colour || (first ? !at<uint8_t>(colour + kAlone) : at<uint8_t>(colour + kAlone) != 1)) return false;
    const uint64_t about = at<uint64_t>(colour + kAbout);
    if (!pointer(about)) return false;
    const uint32_t packed = at<uint32_t>(about + kRgb);
    for (int i = 0; i < 3; i++) rgb[i] = packed >> (8 * i) & 0xFF;
    return true;
}
PaintStats paint_stats() { return g_stats; }

}
