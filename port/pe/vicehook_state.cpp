#include "../../host/ui/decor.h"
#include "../../host/ui/pad.h"
#include "vicehook.h"

extern "C" {
int nativeExists(uint64_t id);
int gameInView();
int phoneScreenOpen();
int phoneScreenShow(int layer);
int eventEmit(const char* name, const char* json);
}

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kFirstPadKey = 0xC3;
constexpr uint32_t kPadKeys[] = {kPadCross, kPadCircle, kPadSquare, kPadTriangle, kPadR1, kPadL1, kPadL2, kPadR2, kPadUp, kPadDown,
                                 kPadLeft, kPadRight, kPadOptions, kPadPanel, kPadL3, kPadR3};
constexpr uint32_t kStopped = 500;
uint32_t g_frame_at;
constexpr int kPadKeyCount = sizeof kPadKeys / sizeof kPadKeys[0];
VP_MS int key_is_down(int vk) {
    if (vk < 1 || vk > 254 || host_ms() - g_frame_at > kStopped || !::gameInView() || input_withheld(__builtin_return_address(0))) return 0;
    const uint32_t key = static_cast<uint32_t>(vk);
    if (key >= kFirstPadKey && key < kFirstPadKey + kPadKeyCount) return (host_pad() & kPadKeys[key - kFirstPadKey]) != 0;
    return host_key_held(key);
}

constexpr uint32_t kStart = 0x10, kSticks = 0xC0000;
struct PadBit { uint32_t theirs, ours; };
constexpr PadBit kPadBits[] = {{0x1, kPadUp}, {0x2, kPadDown}, {0x4, kPadLeft}, {0x8, kPadRight}, {0x20, kPadPanel}, {0x40, kPadL3}, {0x80, kPadR3},
                               {0x100, kPadL1}, {0x200, kPadR1}, {0x1000, kPadCross}, {0x2000, kPadCircle}, {0x4000, kPadSquare},
                               {0x8000, kPadTriangle}, {0x10000, kPadL2}, {0x20000, kPadR2}};
int hold_pad(void*, const char*, uint32_t mask) {
    uint32_t known = kStart | kSticks, hide = 0;
    for (const PadBit& b : kPadBits) known |= b.theirs, hide |= mask & b.theirs ? b.ours : 0;
    if (mask & ~known) return 0;
    static bool told;
    if (mask & kSticks && !told) told = true, logf("[pe] holdGamePad: las palancas siguen llegando al juego");
    if (hide) host_hide_pad(hide);
    return hide != 0;
}

float text_height(const char* s, float size, int) { return s && *s && size > 0.f && number(size) ? size * 4.f / 3.f : 0.f; }

constexpr uint32_t kLoading = 1, kBlack = 2, kFading = 4, kSwitching = 64, kScene = 128, kDead = 256, kPhone = 1024, kMenu = 2048, kNotReady = 0x80000000u;
constexpr uint32_t kLateMs = 250;
struct Question { uint64_t id; uint32_t bit; bool of_player; };
constexpr Question kQuestions[] = {{0x6F9A64F38E2B40A7ull, kLoading, false},
                                   {0x20D007B80AB8D37Full, kBlack, false},
                                   {0x005D10DBF313339Cull, kFading, false},
                                   {0x184772FFFD0C6410ull, kFading, false},
                                   {0xAD6886E212DF34E0ull, kSwitching, false},
                                   {0x5729033625EDA6F2ull, kScene, false},
                                   {0x7736AFC7CCE82124ull, kDead, true}};
bool g_asked;
uint32_t g_state = kNotReady, g_known = kNotReady, g_seen;
void look() {
    uint32_t now = 0, known = kNotReady | kPhone | kMenu;
    const WorldRef me = player();
    const bool here = entity_there(me);
    for (const Question& q : kQuestions) {
        if (!nativeExists(q.id) || (q.of_player && !here)) continue;
        known |= q.bit;
        if ((q.of_player ? ask(q.id, me.a, me.b, 1) : ask(q.id))[0] & 0xff) now |= q.bit;
    }
    if (::phoneScreenOpen()) now |= kPhone;
    if (input_owned()) now |= kMenu;
    if (!here) now |= kNotReady;
    g_state = now, g_known = known, g_seen = host_ms();
}
uint32_t game_state(uint32_t* known) {
    if (!g_asked && tick_thread()) look();
    g_asked = true;
    const bool late = host_ms() - g_seen > kLateMs;
    if (known) *known = late ? kNotReady : g_known;
    return late ? kNotReady : g_state;
}

constexpr size_t kMostText = 255;
constexpr int kCards = 16, kGone = 6, kUp = 1;
struct Card { int id, layer; uint32_t since, ms; bool up, opened; char *sender, *text; };
Card g_cards[kCards];
int g_card, g_on_phone;
bool g_phone_was;

bool plain(const char* s) {
    if (!good_text(s, kMostText)) return false;
    for (; *s; s++)
        if (static_cast<uint8_t>(*s) < 0x20 || *s == 0x7F) return false;
    return true;
}
Card* card_of(int id) {
    for (Card& c : g_cards)
        if (id > 0 && c.id == id) return &c;
    return nullptr;
}
void take_down(Card& c) {
    c.up = false, free(c.sender), free(c.text), c.sender = c.text = nullptr;
    if (g_on_phone == c.id) g_on_phone = 0, ::phoneScreenShow(0);
}
int card(const char* sender, const char* text, uint64_t, float seconds, int layer) {
    if (!tick_thread() || !plain(sender) || !plain(text) || !(seconds > 0.f && seconds <= 60.f) || layer < 0) return 0;
    char *const who = keep_text(sender), *const what = keep_text(text);
    if (!who || !what) return free(who), free(what), 0;
    Card& c = g_cards[g_card % kCards];
    if (c.up) take_down(c);
    ::phoneScreenOpen();
    c = {++g_card, layer, host_ms(), static_cast<uint32_t>(seconds * 1000.f) + 1, true, false, who, what};
    return c.id;
}
int card_status(int id) {
    const Card* const c = tick_thread() ? card_of(id) : nullptr;
    return !c ? -1 : c->up ? kUp : kGone;
}
int card_opened(int id) {
    const Card* const c = card_of(id);
    return c && c->opened;
}
void card_clear(int id) {
    Card* const c = tick_thread() ? card_of(id) : nullptr;
    if (c && c->up) take_down(*c);
    else if (c && g_on_phone == id) g_on_phone = 0, ::phoneScreenShow(0);
}
void draw_card(const Card& c) {
    constexpr float kWide = 0.22f, kHigh = 0.09f, kLeft = 0.982f - kWide, kTop = 0.04f;
    const auto style = [](float size, uint32_t rgba) {
        ui::TextStyle s = {};
        s.size = sizeof s, s.text_size = size, s.rgba = rgba, s.fit = ui::kFitShrink;
        return s;
    };
    ui::decor_gradient(kLeft, kTop, kWide, kHigh, 0x0A0C12E6, 0x0A0C12E6, false, 0.01f, 0.f);
    ui::text_drawn(c.sender, kLeft + 0.01f, kTop + 0.01f, kWide - 0.02f, 0.026f, style(0.021f, 0xFFD27AFF));
    ui::text_drawn(c.text, kLeft + 0.01f, kTop + 0.04f, kWide - 0.02f, kHigh - 0.048f, style(0.019f, ~0u));
}
void cards_frame() {
    if (!g_card) return;
    Card* newest = nullptr;
    for (Card& c : g_cards) {
        if (!c.up) continue;
        if (host_ms() - c.since >= c.ms) { c.up = false, free(c.sender), free(c.text), c.sender = c.text = nullptr; continue; }
        if (!newest || c.id > newest->id) newest = &c;
    }
    const bool open = ::phoneScreenOpen() != 0;
    if (open && !g_phone_was && newest) {
        char json[32];
        newest->opened = true;
        if (newest->layer && ::phoneScreenShow(newest->layer)) g_on_phone = newest->id;
        snprintf(json, sizeof json, "{\"id\":%d}", newest->id), ::eventEmit("phone_card", json);
    }
    if (!open && g_on_phone) g_on_phone = 0, ::phoneScreenShow(0);
    g_phone_was = open;
    if (newest && ::gameInView()) draw_card(*newest);
}

int no_badge(uint32_t, int) { return 0; }
int no_call(void*) { return -1; }
int pause_save(uint32_t ms, const char*) { return tick_thread() && !ms; }
int none_refused() { return 0; }
int saves_state() { return -1; }
int saves_info(char* out, int cap) { return give_text("\n\nthe saves can't be copied or put back on PS5: use the console's own backup", out, cap); }
int saves_list(char* out, int cap) { return give_text("", out, cap); }
int saves_no() { return 0; }
int saves_restore(const char*) { return 0; }
int plugin_on(const char*) { return 0; }
int mod_aside(const char*, char* why, int cap) { return give_text("", why, cap), 0; }

bool can(const char* name) {
    for (const char* no : {"phoneAppBadge", "phoneCall", "holdPauseSave", "pauseSavesRefused", "savesState", "savesInfo", "savesList", "savesBackup", "savesRestore", "savesCancel"})
        if (!strcmp(name, no)) return false;
    return true;
}
void every_frame() {
    g_frame_at = host_ms();
    if (g_asked) look();
    cards_frame();
}
const Row kRows[] = {
    VP_ROW_MS("keyIsDown", key_is_down), VP_ROW_AS("holdGamePad", hold_pad), VP_ROW_AS("getTextHeight", text_height), VP_ROW_AS("gameState", game_state),
    VP_ROW_AS("hudTextCard", card), VP_ROW_AS("hudTextCardStatus", card_status), VP_ROW_AS("hudTextCardOpened", card_opened), VP_ROW_AS("hudTextCardClear", card_clear),
    VP_ROW_AS("phoneAppBadge", no_badge), VP_ROW_AS("phoneCall", no_call), VP_ROW_AS("holdPauseSave", pause_save), VP_ROW_AS("pauseSavesRefused", none_refused),
    VP_ROW_AS("savesState", saves_state), VP_ROW_AS("savesInfo", saves_info), VP_ROW_AS("savesList", saves_list), VP_ROW_AS("savesBackup", saves_no),
    VP_ROW_AS("savesRestore", saves_restore), VP_ROW_AS("savesCancel", saves_no), VP_ROW_AS("turnPluginOn", plugin_on), VP_ROW_AS("getModAside", mod_aside),
};
}

const Family kStateFamily = {table_of(kRows), &can, &every_frame};

}
}
