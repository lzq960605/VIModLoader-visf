#include "../../host/ui/keyask.h"
#include "vicehook.h"

extern "C" {
void keyboardHandlerRegister(void* fn);
void blockGameInput(uint32_t what);
int getPadState(void* out);
}

namespace vp {
namespace pe {
namespace {

using KeyFn = MsFn<void, uint32_t, uint16_t, uint8_t, int, int, int, int>;
constexpr int kKeyFns = 32;
KeyFn g_keys[kKeyFns];
void on_key(uint32_t key, uint16_t repeats, uint8_t scan, int extended, int alt, int was_down, int is_up) {
    for (KeyFn f : g_keys) {
        if (!f || (!is_up && input_withheld(reinterpret_cast<const void*>(f)))) continue;
        if (thread_enter(thread_game())) f(key, repeats, scan, extended, alt, was_down, is_up);
    }
}
void keys_add(KeyFn fn) {
    if (!fn) return;
    for (KeyFn& f : g_keys)
        if (!f) return f = fn, keyboardHandlerRegister(reinterpret_cast<void*>(&on_key));
    logf("[pe] no caben mas avisos de tecla");
}
void keys_remove(KeyFn fn) {
    for (KeyFn& f : g_keys)
        if (f == fn) f = nullptr;
}
void block_key(int) {}

char letter_of(uint32_t vk) {
    if (vk >= 'A' && vk <= 'Z') return static_cast<char>(vk + 32);
    if ((vk >= '0' && vk <= '9') || vk == ' ') return static_cast<char>(vk);
    if (vk >= 0x60 && vk <= 0x69) return static_cast<char>('0' + vk - 0x60);
    static constexpr struct { uint8_t vk; char c; } kSigns[] = {{0x6A, '*'}, {0x6B, '+'}, {0x6D, '-'}, {0x6E, '.'}, {0x6F, '/'}, {0xBA, ';'}, {0xBB, '='}, {0xBC, ','},
        {0xBD, '-'}, {0xBE, '.'}, {0xBF, '/'}, {0xC0, '`'}, {0xDB, '['}, {0xDC, '\\'}, {0xDD, ']'}, {0xDE, '\''}};
    for (const auto& s : kSigns)
        if (s.vk == vk) return s.c;
    return 0;
}
int key_text(uint32_t vk, char* out, int cap) {
    constexpr uint32_t kPacket = 0xE7;
    if (vk == kPacket) return host_key_text(vk, out, cap);
    char text[2] = {letter_of(vk), 0};
    if (text[0] && (host_key(vk) & 0x8000)) text[0] = 0;
    return give_text(text, out, cap);
}

int hook_key(int which) { return which == 0 || which == 1 ? 0 : -1; }
int set_hook_key(int, int) { return 0; }
int pad_kind() { return 2; }

struct MouseCells { uint32_t size; float x, y; int inside; uint32_t buttons; int32_t wheel; };
int mouse_state(MouseCells* out) {
    if (out && out->size >= sizeof *out) *out = {out->size, 0.f, 0.f, 0, 0, 0};
    return 0;
}
constexpr size_t kPadBytes = 12;
VP_MS int pad_state(void* out) {
    if (!out || !tick_thread() || !input_withheld(__builtin_return_address(0))) return ::getPadState(out);
    memset(out, 0, kPadBytes);
    return 1;
}

constexpr int kClaims = 128, kAtOnce = 3;
struct Claim { int id; uint8_t keys[kAtOnce]; char *owner, *label; };
Claim g_claims[kClaims];
int g_claim_count, g_claim_id;
bool same_keys(const Claim& a, const Claim& b) { return !memcmp(a.keys, b.keys, sizeof a.keys); }

void combo(Text& to, const Claim& c) {
    const auto accompanies = [](uint8_t vk) { return vk >= 0x10 && vk <= 0x12; };
    bool first = true;
    for (const bool front : {true, false}) {
        for (const uint8_t vk : c.keys) {
            if (!vk || accompanies(vk) != front) continue;
            char name[24];
            keyask_name(vk, name, sizeof name);
            to << (first ? "" : "+") << (vk == 0x12 ? "Alt" : vk == 0x10 ? "Shift" : vk == 0x11 ? "Ctrl" : name);
            first = false;
        }
    }
}
int input_claim(void* module, const char* owner, const int* keys, int count, const char* label) {
    if (!keys || count < 1 || count > kAtOnce) return 0;
    Claim c{};
    int n = 0;
    for (int i = 0; i < count; i++) {
        if (!keys[i]) continue;
        if (keys[i] < 1 || keys[i] > 254) return 0;
        const uint8_t vk = static_cast<uint8_t>(keys[i]);
        int at = 0;
        while (at < n && c.keys[at] < vk) at++;
        if (at < n && c.keys[at] == vk) continue;
        for (int k = n++; k > at; k--) c.keys[k] = c.keys[k - 1];
        c.keys[at] = vk;
    }
    if (n == 0 || g_claim_count == kClaims) return 0;
    if (n == 1) host_key_claim(c.keys[0]);
    const Module* const m = module_at(module);
    c.id = ++g_claim_id;
    c.owner = keep_text(owner && *owner ? owner : m ? m->name : "a plugin"), c.label = keep_text(label && *label ? label : "(no label)");
    g_claims[g_claim_count++] = c;
    return c.id;
}
void input_release(int id) {
    for (int i = 0; i < g_claim_count; i++) {
        if (g_claims[i].id != id) continue;
        free(g_claims[i].owner), free(g_claims[i].label);
        memmove(&g_claims[i], &g_claims[i + 1], static_cast<size_t>(--g_claim_count - i) * sizeof g_claims[0]);
        return;
    }
}
int conflicts(const Claim& c, Text& who) {
    int n = 0;
    for (int i = 0; i < g_claim_count; i++) {
        const Claim& o = g_claims[i];
        if (o.id != c.id && same_keys(o, c)) who << (n++ ? "; " : "") << (o.owner ? o.owner : "") << ": " << (o.label ? o.label : "");
    }
    return n;
}
int input_conflicts(int id, char* out, int cap) {
    for (int i = 0; i < g_claim_count; i++) {
        if (g_claims[i].id != id) continue;
        Text who;
        const int n = conflicts(g_claims[i], who);
        who.give(out, cap);
        return n;
    }
    return give_text("", out, cap), -1;
}
int input_claims_text(char* out, int cap) {
    Text all;
    for (int i = 0; i < g_claim_count; i++) {
        const Claim& c = g_claims[i];
        Text who;
        combo(all, c);
        all << ": " << (c.label ? c.label : "") << " (" << (c.owner ? c.owner : "") << ")";
        if (conflicts(c, who)) all << ", also " << who.c();
        all << "\n";
    }
    all << "--\n--\n";
    return all.give(out, cap);
}

constexpr int kOwners = 64;
constexpr size_t kOwnerName = 100;
constexpr uint32_t kBlockAll = 15;
struct Owner { int id; const void* base; uint32_t block; char name[kOwnerName + 1]; };
Owner g_owners[kOwners];
int g_owner_count, g_owner_id;
const void* base_of(const void* address) {
    const Module* const m = module_at(address);
    return m ? m->base : nullptr;
}
int owner_push(void* module, const char* name, uint32_t block) {
    if (!good_text(name, kOwnerName) || g_owner_count == kOwners) return 0;
    Owner& o = g_owners[g_owner_count++];
    o = {++g_owner_id, base_of(module), block & kBlockAll, {}};
    strcpy(o.name, name);
    return o.id;
}
int owner_pop(int id) {
    for (int i = 0; i < g_owner_count; i++) {
        if (g_owners[i].id != id) continue;
        memmove(&g_owners[i], &g_owners[i + 1], static_cast<size_t>(--g_owner_count - i) * sizeof g_owners[0]);
        return 1;
    }
    return 0;
}
int owner_is_top(int id) { return g_owner_count && g_owners[g_owner_count - 1].id == id; }
int owner_top(char* name, int cap) {
    const Owner* const o = g_owner_count ? &g_owners[g_owner_count - 1] : nullptr;
    give_text(o ? o->name : "", name, cap);
    return o ? o->id : 0;
}
void each_frame() {
    if (g_owner_count && g_owners[g_owner_count - 1].block) ::blockGameInput(g_owners[g_owner_count - 1].block);
}

const Row kRows[] = {
    VP_ROW_AS("keyboardHandlerRegister", keys_add), VP_ROW_AS("keyboardHandlerUnregister", keys_remove), VP_ROW_AS("blockGameInput", ::blockGameInput),
    VP_ROW_AS("blockGameKey", block_key), VP_ROW_AS("keyToText", key_text), VP_ROW_AS("getHookKey", hook_key), VP_ROW_AS("setHookKey", set_hook_key),
    VP_ROW_AS("getMouseState", mouse_state), VP_ROW_MS("getPadState", pad_state), VP_ROW_AS("getPadKind", pad_kind),
    VP_ROW_AS("inputClaim", input_claim), VP_ROW_AS("inputRelease", input_release), VP_ROW_AS("inputConflicts", input_conflicts), VP_ROW_AS("inputClaimsText", input_claims_text),
    VP_ROW_AS("inputOwnerPush", owner_push), VP_ROW_AS("inputOwnerPop", owner_pop), VP_ROW_AS("inputOwnerIsTop", owner_is_top), VP_ROW_AS("inputOwnerTop", owner_top),
};
bool can(const char* name) { return strcmp(name, "getMouseState") && strcmp(name, "setHookKey"); }

}

bool input_owned() { return g_owner_count > 0; }
bool input_withheld(const void* address) {
    const void* const base = g_owner_count ? base_of(address) : nullptr;
    if (!base || g_owners[g_owner_count - 1].base == base) return false;
    for (int i = 0; i < g_owner_count; i++)
        if (g_owners[i].base == base) return true;
    return false;
}

const Family kInputFamily = {table_of(kRows), &can, &each_frame};

}
}
