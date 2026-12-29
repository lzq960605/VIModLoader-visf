#include "ui_natives.h"

#include "host_natives.h"
#include "native_bridge.h"

namespace vp {
namespace ui {
namespace {

constexpr NatInfo kTable[kNatCount] = {
    {Nat::GetAspectRatio, "_GET_ASPECT_RATIO", 0, Grade::Listo},
    {Nat::GetActualScreenResolution, "GET_ACTUAL_SCREEN_RESOLUTION", 2, Grade::Probable},
    {Nat::IsControlPressed, "IS_CONTROL_PRESSED", 2, Grade::Listo},
    {Nat::DisableControlAction, "DISABLE_CONTROL_ACTION", 3, Grade::Listo},
    {Nat::SpriteDict, "vp_ui_sprite_dict", kSpriteArgc, Grade::Probable},
    {Nat::SetRenderTarget, "SET_TEXT_RENDER_ID", 1, Grade::Listo},
};

constexpr bool table_in_order() {
    for (size_t i = 0; i < kNatCount; i++)
        if (static_cast<size_t>(kTable[i].key) != i) return false;
    return true;
}
static_assert(table_in_order(), "kTable debe seguir el orden de Nat");

struct Slot {
    bool resolved;
    bool forced;
    uint64_t id;
    NatStats stats;
};

Slot g_slots[kNatCount];
NativeIf g_if;
bool g_if_set;

size_t idx(Nat n) { return static_cast<size_t>(n); }

bool bridge_resolve(const char* name, uint64_t* id, void*) {
    const vp_host_nat* row = vp_host_native_by_name(name);
    if (!row) return false;
    *id = row->id;
    return true;
}

const char* host_name_of(uint64_t id) {
    for (int i = 0; i < vp_host_native_count; i++)
        if (vp_host_natives[i].id == id) return vp_host_natives[i].name;
    return nullptr;
}

bool bridge_call(uint64_t id, const uint64_t* args, size_t argc, uint64_t* ret, void*) {
    const uint64_t failed_before = vp::bridge_stats().calls_failed;
    vp_impl_nativeInit(id);
    for (size_t i = 0; i < argc; i++) vp_impl_nativePush64(args[i]);
    const uint64_t* r = vp_impl_nativeCall();
    if (vp::bridge_stats().calls_failed != failed_before) return false;
    if (ret && r) memcpy(ret, r, kRetCells * sizeof(uint64_t));
    return true;
}

const NativeIf& current_if() {
    if (!g_if_set) {
        g_if = bridge_native_if();
        g_if_set = true;
    }
    return g_if;
}

}

const NatInfo& nat_info(Nat n) { return kTable[idx(n)]; }

const char* grade_name(Grade g) {
    switch (g) {
    case Grade::Listo: return "listo";
    case Grade::Probable: return "probable";
    }
    return "?";
}

const char* call_status_name(CallStatus s) {
    switch (s) {
    case CallStatus::Ok: return "ok";
    case CallStatus::Pending: return "pending";
    case CallStatus::NotUsable: return "not-usable";
    case CallStatus::TooManyArgs: return "too-many-args";
    case CallStatus::Failed: return "failed";
    }
    return "?";
}

bool host_bridge_resolve(uint64_t id, vp::NativeTarget* out) {
    const uint64_t va = vp_host_native_va(id);
    if (va == 0) return vp::bridge_resolve_default(id, out);
    const vp::LockOf lock_of = vp::bridge_lock_of();
    out->handler_va = va;
    out->lock_va = lock_of ? lock_of(va) : 0;
    out->name = host_name_of(id);
    return true;
}

void install_host_resolver() { vp::bridge_set_resolver(&host_bridge_resolve); }

void sprite_args(SpriteTex t, float x, float y, float w, float h, const UvRect& uv, uint8_t r,
                 uint8_t g, uint8_t b, uint8_t a, uint64_t out[kSpriteArgc], float turn) {
    const uint64_t cells[kSpriteArgc] = {
        cell_u64(t.dict),    cell_u(t.tex),       cell_f(x + w * 0.5f), cell_f(y + h * 0.5f),
        cell_f(w),           cell_f(h),           cell_f(turn),         cell_i(r),
        cell_i(g),           cell_i(b),           cell_i(a),            cell_f(uv.u0),
        cell_f(uv.v0),       cell_f(uv.u1),       cell_f(uv.v1)};
    memcpy(out, cells, sizeof cells);
}

void sprite_rect_args(SpriteTex t, float x, float y, float w, float h, uint8_t r, uint8_t g,
                      uint8_t b, uint8_t a, uint64_t out[kSpriteArgc]) {
    sprite_args(t, x, y, w, h, UvRect{0.f, 0.f, 1.f, 1.f}, r, g, b, a, out);
}

NativeIf bridge_native_if() {
    NativeIf nif{};
    nif.resolve = bridge_resolve;
    nif.call = bridge_call;
    nif.max_argc = vp::kMaxArgs;
    nif.user = nullptr;
    return nif;
}

void set_native_if(const NativeIf* nif) {
    g_if = nif ? *nif : bridge_native_if();
    g_if_set = true;
    memset(g_slots, 0, sizeof g_slots);
}

size_t natives_resolve_all() {
    const NativeIf& nif = current_if();
    size_t n = 0;
    for (size_t i = 0; i < kNatCount; i++) {
        uint64_t id = 0;
        const bool ok = nif.resolve && nif.resolve(kTable[i].name, &id, nif.user);
        g_slots[i].resolved = ok;
        g_slots[i].id = ok ? id : 0;
        n += ok ? 1 : 0;
    }
    return n;
}

void nat_force(Nat n, bool on) { g_slots[idx(n)].forced = on; }

bool nat_resolved(Nat n) { return g_slots[idx(n)].resolved; }
bool nat_pending(Nat n) { return !g_slots[idx(n)].resolved; }

bool nat_usable(Nat n) {
    const Slot& s = g_slots[idx(n)];
    if (!s.resolved) return false;
    if (kTable[idx(n)].grade != Grade::Listo && !s.forced) return false;
    return kTable[idx(n)].argc <= current_if().max_argc;
}

CallStatus nat_call(Nat n, const uint64_t* args, size_t argc, uint64_t* ret) {
    Slot& s = g_slots[idx(n)];
    const NativeIf& nif = current_if();
    if (!s.resolved) {
        s.stats.refused++;
        return CallStatus::Pending;
    }
    if ((kTable[idx(n)].grade != Grade::Listo && !s.forced) || !nif.call) {
        s.stats.refused++;
        return CallStatus::NotUsable;
    }
    if (argc > nif.max_argc) {
        s.stats.refused++;
        return CallStatus::TooManyArgs;
    }
    uint64_t local[kRetCells] = {};
    uint64_t* out = ret ? ret : local;
    memset(out, 0, kRetCells * sizeof(uint64_t));
    if (!nif.call(s.id, args, argc, out, nif.user)) {
        s.stats.failed++;
        return CallStatus::Failed;
    }
    s.stats.calls_ok++;
    return CallStatus::Ok;
}

NatStats nat_stats(Nat n) { return g_slots[idx(n)].stats; }

void natives_reset() {
    g_if_set = false;
    memset(g_slots, 0, sizeof g_slots);
}

}
}
