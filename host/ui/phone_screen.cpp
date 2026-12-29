#include "phone_screen.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "overlay.h"
#include "page_sheet.h"
#include "phone.h"
#include "phone_ids.h"
#include "ui.h"
#include "ui_natives.h"
#include "ui_pass.h"

namespace vp {
namespace ui {
namespace {

constexpr int32_t kFirstId = 3;
constexpr uint32_t kMaxFixed = 64;
constexpr uint32_t kMaxExtra = 256;
constexpr uint32_t kMaxGroups = 4096;
constexpr int kGroupSlots = 16;
constexpr uint8_t kEmptySlot = 0x80;
constexpr uint64_t kFixedStride = 0x90;
constexpr uint64_t kViewStride = 0x80;
constexpr uint64_t kRowOfFour = 0x210, kRowOfOne = 0x88;
constexpr uint64_t kLowestPointer = 1u << 16;
constexpr uint64_t kUserEnd = 1ull << 47;
constexpr uint8_t kNotReady = 0xc;
constexpr uint16_t kNoIndex = 0xffff;
constexpr uint16_t kPhoneW = 512, kPhoneH = 1024;
constexpr uint32_t kPhoneNames[] = {joaat("le_screen_b_smartphone_01a"), joaat("le_screen_b_smartphone_04a"),
                                    joaat("le_screen_b_smartphone_10a")};

constexpr uint32_t kPanelAfter = 45;
constexpr float kPhoneAspect = static_cast<float>(kPhoneW) / kPhoneH;

struct View {
    uint8_t unknown[8];
    uint32_t name;
    uint8_t unknown2[0x44];
    uint64_t target;
    uint8_t unknown3[0x12];
    uint16_t index;
    uint8_t unknown4;
    uint8_t flags;
    uint8_t unknown5[0x12];
};
static_assert(sizeof(View) == kViewStride && offsetof(View, target) == 0x50 && offsetof(View, index) == 0x6a &&
              offsetof(View, flags) == 0x6d, "forma leida en el codigo del juego");

struct TableHead { uint32_t groups, used; uint64_t data; };

ScreenTables g_tables;
void (*g_log)(const char*);
int g_shown;
PhoneTarget g_last;
bool g_listed;
uint32_t g_missing;

template <typename T> T at(uint64_t p) {
    T v;
    memcpy(&v, reinterpret_cast<const void*>(p), sizeof v);
    return v;
}
bool plausible(uint64_t p) { return p >= kLowestPointer && p < kUserEnd && p % 8 == 0; }

struct Found { uint64_t target; int32_t id; uint16_t w, h; uint32_t name; uint64_t model; };
using Visit = void (*)(const Found& f, void* user);

void visit_view(uint64_t p, uint32_t name, uint64_t model, int32_t first_id, Visit visit, void* user) {
    const View v = at<View>(p);
    if ((v.flags & kNotReady) || !plausible(v.target)) return;
    const uint64_t texture = at<uint64_t>(v.target + 8);
    if (!plausible(texture)) return;
    visit({v.target, first_id, at<uint16_t>(texture + 0x38), at<uint16_t>(texture + 0x3a), name ? name : v.name, model}, user);
}

void visit_table(uint64_t head, int views, uint64_t row, int32_t base, Visit visit, void* user) {
    const TableHead t = at<TableHead>(head);
    if (t.groups == 0 || t.groups > kMaxGroups || !plausible(t.data)) return;
    const uint64_t group = kGroupSlots * (1 + row);
    for (uint32_t g = 0; g < t.groups; g++) {
        const uint64_t at_group = t.data + g * group;
        for (int s = 0; s < kGroupSlots; s++) {
            if (at<uint8_t>(at_group + static_cast<uint64_t>(s)) == kEmptySlot) continue;
            const uint64_t p = at_group + kGroupSlots + static_cast<uint64_t>(s) * row;
            for (int k = 0; k < views; k++) {
                const uint64_t view = p + 8 + static_cast<uint64_t>(k) * kViewStride;
                if (at<uint16_t>(view + offsetof(View, index)) == kNoIndex) continue;
                const int16_t id = static_cast<int16_t>(base + at<uint16_t>(view + offsetof(View, index)));
                visit_view(view, 0, at<uint64_t>(p), id + k, visit, user);
            }
        }
    }
}

void visit_all(Visit visit, void* user) {
    const uint32_t fixed = at<uint32_t>(g_tables.fixed_count);
    if (fixed > kMaxFixed) return;
    for (uint32_t i = 0; i < fixed; i++) {
        const uint64_t p = g_tables.fixed + i * kFixedStride;
        const uint32_t name = at<uint32_t>(p);
        if (name) visit_view(p + 8, name, 0, kFirstId + static_cast<int32_t>(i), visit, user);
    }
    const int32_t base = static_cast<int32_t>(fixed) + kFirstId;
    visit_table(g_tables.by_model, 4, kRowOfFour, base, visit, user);
    visit_table(g_tables.by_entity, 4, kRowOfFour, base, visit, user);
    visit_table(g_tables.single, 1, kRowOfOne, base, visit, user);
    const uint32_t extra = at<uint32_t>(g_tables.extra_count);
    for (uint32_t i = 0; i < extra && extra <= kMaxExtra; i++) {
        const uint64_t p = g_tables.extra + i * kViewStride;
        if (at<uint16_t>(p + offsetof(View, index)) == kNoIndex) continue;
        visit_view(p, 0, 0, static_cast<int16_t>(base + at<uint16_t>(p + offsetof(View, index))), visit, user);
    }
}

void locked_visit(Visit visit, void* user) {
    using LockFn = void (*)(uint64_t);
    if (!g_tables.fixed || !g_tables.take || !g_tables.release) return;
    reinterpret_cast<LockFn>(g_tables.take)(g_tables.lock);
    visit_all(visit, user);
    reinterpret_cast<LockFn>(g_tables.release)(g_tables.lock);
}

void pick(const Found& f, void* user) {
    PhoneTarget* best = static_cast<PhoneTarget*>(user);
    bool named = false;
    for (uint32_t n : kPhoneNames) named = named || f.name == n;
    for (uint64_t m : kPhoneModels) named = named || f.model == m;
    if (f.id < kFirstId || best->by_name || (!named && (best->id || f.w != kPhoneW || f.h != kPhoneH))) return;
    *best = {f.id, f.w, f.h, named};
}

struct ById { int32_t id; uint64_t target; };
void match_id(const Found& f, void* user) {
    ById* want = static_cast<ById*>(user);
    if (f.id == want->id) want->target = f.target;
}

void list_one(const Found& f, void*) {
    char line[128];
    snprintf(line, sizeof line, "movil:   textura %d: %ux%u nombre %u modelo %u:%u", f.id, unsigned{f.w}, unsigned{f.h}, f.name,
             static_cast<uint32_t>(f.model >> 32), static_cast<uint32_t>(f.model));
    g_log(line);
}

void report(const PhoneTarget& t) {
    if (!g_log || (t.id == g_last.id && g_listed)) return;
    char line[96];
    if (t.id) snprintf(line, sizeof line, "movil: su textura es la %d (%ux%u, %s)", t.id, unsigned{t.w}, unsigned{t.h}, t.by_name ? "nombre" : "tamano");
    else snprintf(line, sizeof line, "movil: no encuentro su textura");
    g_log(line);
    if (!g_listed) locked_visit(list_one, nullptr);
    g_listed = true;
}

void emit_phone(const Elem& e, void* user) {
    const PhoneTarget& t = *static_cast<const PhoneTarget*>(user);
    ui_paint_elem(e, {t.w, t.h});
}

float panel_width(const PhoneView& v, ScreenSize px) { return v.height * kPhoneAspect * static_cast<float>(px.h) / static_cast<float>(px.w); }

void emit_panel(const Elem& e, void*) {
    const ScreenSize px = screen_size();
    const PhoneView v = vp_phone_view;
    const float w = panel_width(v, px);
    Elem at_panel = e;
    at_panel.x = v.right - w + e.x * w;
    at_panel.y = v.top + e.y * v.height;
    at_panel.w = e.w * w;
    at_panel.h = e.h * v.height;
    at_panel.scale = e.scale * v.height;
    ui_paint_elem(at_panel, px);
}

void draw_page(float x, float y, float w, float h) {
    for (int half = 0; half < 2; half++) {
        uint64_t a[kSpriteArgc];
        sprite_rect_args(page_sheet_half(half), x, y + h * 0.5f * static_cast<float>(half), w, h * 0.5f, 255, 255, 255, 255, a);
        nat_call(Nat::SpriteDict, a, kSpriteArgc, nullptr);
    }
}

bool set_target(int32_t id) {
    const uint64_t cell[1] = {cell_i(id)};
    return nat_call(Nat::SetRenderTarget, cell, 1, nullptr) == CallStatus::Ok;
}

}

PhoneView vp_phone_view = {0, 0.96f, 0.30f, 0.62f};

void phone_screen_install(const ScreenTables& t, void (*log)(const char*)) {
    g_tables = t;
    g_log = log;
}

bool phone_screen_show(int layer) {
    if (layer != 0 && !layer_exists(layer)) return false;
    vp::phone_open();
    g_shown = layer;
    return true;
}

PhoneTarget phone_screen_find() {
    PhoneTarget t{};
    locked_visit(pick, &t);
    return t;
}

uint64_t phone_screen_view(int32_t id) {
    ById want{id, 0};
    locked_visit(match_id, &want);
    return want.target;
}

PhoneTarget phone_screen_last() { return g_last; }

void phone_screen_paint() {
    const bool page = page_sheet_sync(), layer = g_shown && layer_exists(g_shown);
    if ((!page && !layer) || !vp::phone_open()) {
        ui_pass_repeat(0);
        return;
    }
    const bool on_top = ui_pass_ready() && !vp_phone_view.panel;
    PhoneTarget t = phone_screen_find();
    report(t);
    g_last = t;
    g_missing = t.id ? 0 : g_missing + 1;
    ui_pass_repeat(on_top ? t.id : 0);
    ui_paint_begin();
    if (on_top && t.id && set_target(t.id)) {
        if (page) draw_page(0.f, 0.f, 1.f, 1.f);
        if (layer) layer_each(g_shown, static_cast<float>(t.w) / static_cast<float>(t.h), emit_phone, &t);
        set_target(0);
    } else if (!on_top || g_missing > kPanelAfter) {
        const PhoneView v = vp_phone_view;
        const float w = panel_width(v, screen_size());
        if (page) draw_page(v.right - w, v.top, w, v.height);
        if (layer) layer_each(g_shown, kPhoneAspect, emit_panel, nullptr);
    }
}

void phone_screen_reset() {
    g_tables = ScreenTables{};
    g_missing = 0;
    g_log = nullptr;
    g_shown = 0;
    g_last = PhoneTarget{};
    g_listed = false;
}

}
}
