#include "host_api.h"

#include <stdio.h>
#include <string.h>

#include "all_natives.h"
#include "asked.h"
#include "app_icons.h"
#include "assets.h"
#include "bc7.h"
#include "controls.h"
#include "game_clock.h"
#include "images.h"
#include "made_images.h"
#include "keys.h"
#include "overlay.h"
#include "pad.h"
#include "padgate.h"
#include "pckeys.h"
#include "page_sheet.h"
#include "spaced.h"
#include "surface.h"
#include "screen.h"
#include "soundout.h"
#include "tick.h"
#include "turn_meter.h"
#include "typing.h"
#include "vfs.h"

extern "C" {
int sceKernelVirtualQuery(const void* address, int flags, void* info, size_t size);
void logLine(const char* s);
void* malloc(size_t);
void free(void*);
}

extern "C" {
void nativeInit(uint64_t id);
uint64_t* nativeCall();
}

namespace vp {
namespace {
struct Region {
    uint64_t begin, end;
    int64_t offset;
    int32_t protection;
    int32_t type;
    uint8_t rest[40];
};
static_assert(sizeof(Region) == 72, "SceKernelVirtualQueryInfo");
constexpr int kCanRead = 1, kCanWrite = 2;
constexpr int kThisOrNext = 1;
}

uint32_t host_ms() { return clock_ms(); }

const Region* region_of(uint64_t at) {
    constexpr int kKept = 8;
    static Region kept[kKept];
    static uint32_t when;
    static int next;
    const uint32_t now = clock_ms();
    if (now != when) {
        memset(kept, 0, sizeof kept);
        when = now;
    }
    for (const Region& r : kept)
        if (at >= r.begin && at < r.end) return &r;
    Region r{};
    int failed;
    {
        const Timed timed(kCostQuery);
        failed = sceKernelVirtualQuery(reinterpret_cast<const void*>(at), 0, &r, sizeof r);
    }
    if (failed || at < r.begin || at >= r.end) return nullptr;
    kept[next] = r;
    const Region* const found = &kept[next];
    next = (next + 1) % kKept;
    return found;
}

static bool allowed(uint64_t p, uint64_t n, int what) {
    if (n == 0 || p + n < p) return false;
    for (uint64_t at = p; at < p + n;) {
        const Region* const r = region_of(at);
        if (!r || (r->protection & what) != what) return false;
        at = r->end;
    }
    return true;
}
bool host_readable(uint64_t p, uint64_t n) { return allowed(p, n, kCanRead); }
bool host_writable(uint64_t p, uint64_t n) { return allowed(p, n, kCanWrite); }
HostRegion host_region(uint64_t at) {
    if (const Region* const r = region_of(at)) return {r->begin, r->end, true, (r->protection & kCanRead) != 0, (r->protection & kCanWrite) != 0};
    Region next{};
    const Timed timed(kCostQuery);
    const bool more = sceKernelVirtualQuery(reinterpret_cast<const void*>(at), kThisOrNext, &next, sizeof next) == 0 && next.begin > at;
    return {at, more ? next.begin : ~0ull, false, false, false};
}

bool (*g_menu_is_open)();
void host_set_menu(bool (*is_open)()) { g_menu_is_open = is_open, keys_set_muted(&host_menu_open); }
bool host_menu_open() { return g_menu_is_open && g_menu_is_open(); }
int host_key(uint32_t vk) { return keys_state(vk); }
bool host_key_held(uint32_t vk) { return keys_held(vk); }
int host_key_text(uint32_t vk, char* out, int cap) { return typing_text(vk, out, cap); }
void host_key_claim(uint32_t vk) { keys_claim(vk); }
void host_set_mouse(bool (*wanted)(), void (*moved)(const HostMouse&)) { keys_set_mouse(wanted, moved); }
void host_set_window(bool (*in_front)()) { controls_set_window(in_front); }
const char* host_button_names(const char* s, char* out, size_t room, bool symbols) { return pckeys_text(s, out, room, symbols); }
const char* host_key_name(const char* s, char* out, size_t room, bool symbols) { return pckeys_key(s, out, room, symbols); }
bool host_mod_has_pad() { return keys_mod_has_pad(); }
uint32_t host_pad() { return pad_physical(); }
bool host_asset_size(const char* path, uint32_t* w, uint32_t* h) {
    const int entry = asset_find(path);
    if (entry < 0) return false;
    *w = asset_at(entry)->w, *h = asset_at(entry)->h;
    return *w && *h;
}
bool host_has_asset(const char* path) { return asset_find(path) >= 0; }
void host_hide_pad(uint32_t buttons) { padgate_hide(buttons); }
bool host_sound() {
    static int state = -1;
    if (state >= 0) return state;
    const VfsFile* const f = vfs_find("mods/viceport.ini");
    const auto says = [&](const char* what) {
        const size_t n = strlen(what);
        for (uint32_t i = 0; f && f->data && i + n <= f->size; i++)
            if ((!i || f->data[i - 1] == '\n') && !memcmp(f->data + i, what, n)) return true;
        return false;
    };
    return state = soundout_start(says("sonido=apunta") ? SoundWay::Note : says("sonido=no") ? SoundWay::Off : SoundWay::Play);
}
void host_sound_frame() { soundout_frame(); }
int host_native_count() { return any_native_count(); }
void host_log(const char* line) { logLine(line); }
void host_rect(float x, float y, float w, float h, uint32_t rgba) {
    ui::asked(ui::Ask::Rect, 0, 0, rgba, x, y, w, h);
    ui::overlay_rect(x, y, w, h, rgba);
}
void host_text(const char* s, float x, float y, float size, uint32_t rgba, int align) {
    ui::asked(ui::Ask::Text, 0, align, rgba, x, y, 0.f, size, s, s ? static_cast<uint32_t>(strlen(s)) : 0);
    ui::overlay_text(s, x, y, size, rgba, align);
}
float host_text_width(const char* s, float size) {
    char shown[256];
    return ui::overlay_text_width(spaced_one(s) && spaced_measured(s) ? s : pckeys_text(s, shown, sizeof shown), size);
}
void host_screen(float* w, float* h) {
    const ui::ScreenSize px = ui::screen_size();
    *w = static_cast<float>(px.w), *h = static_cast<float>(px.h);
}
bool host_image(const char* path, float x, float y, float w, float h, uint32_t rgba) {
    const int id = ui::image_open(path);
    ui::asked(ui::Ask::Image, id, 1, rgba, x, y, w, h, path, path ? static_cast<uint32_t>(strlen(path)) : 0);
    if (id < 0) return false;
    if ((rgba & 0xff) == 0) return ui::image_prepare(id), true;
    ui::overlay_image_tint(id, x, y, w, h, rgba);
    return ui::image_ready(id);
}
bool host_start_script(void (*main)(), bool runs_paused) { return script_start(main, runs_paused); }
static bool paused_turn() {
    constexpr uint64_t kPauseMenuActive = 0x720E1FEEB8C2F549ull;
    nativeInit(kPauseMenuActive);
    const uint64_t* const paused = nativeCall();
    if (!paused || !*reinterpret_cast<const uint8_t*>(paused)) return false;
    keys_frame();
    return true;
}
void host_allow_pause() { tick_allow_pause(&paused_turn); }
void host_runs_paused() { script_runs_paused(); }
bool host_in_pause() { return tick_in_pause(); }
bool host_borrow_turn(uint32_t (*real_ms)(), uint32_t ms, void (*work)(void*), void* user) { return tick_borrow(real_ms, ms, work, user); }
void (*g_early)();
void host_set_early(void (*each_frame)()) { g_early = each_frame; }
void host_early() { if (g_early) g_early(); }
bool host_wait(uint32_t ms) { return vpWait(ms); }
bool host_wait_turn() { return vpWaitTurn(); }

int host_fetch(const char* name, void* dst, uint32_t room) {
    const int id = asset_find(name);
    const AssetEntry* const e = asset_at(id);
    return !e || e->size > room ? -2 : fetch_begin(id, dst);
}
int host_fetched(int slot) {
    const FetchState s = fetch_take(slot);
    return s == kFetchDone ? 1 : s == kFetchFailed ? -1 : 0;
}
bool host_page_show(const uint8_t* blocks, uint8_t* kept) { return ui::page_sheet_show(blocks, kept); }
void host_page_hide() { ui::page_sheet_hide(); }
void host_page_changed(int bx, int by, int bw, int bh) { ui::page_sheet_changed(bx, by, bw, bh); }
bool host_page_idle() { return ui::page_sheet_idle(); }

int host_image_make(int id, const uint32_t* px, int w, int h) { return ui::made_memory(&malloc), ui::made_put(id, px, w, h); }

uint64_t host_app_icon(const uint32_t* px, void (*breathe)()) {
    constexpr int kSide = ui::kAppIconSide;
    static uint8_t blocks[ui::kAppIconBytes];
    for (int y = 0; y < kSide; y += 4, breathe())
        for (int x = 0; x < kSide; x += 4) {
            uint32_t p[16];
            for (int i = 0; i < 16; i++) p[i] = px[(y + i / 4) * kSide + x + i % 4];
            ui::bc7_encode(p, blocks + (y / 4 * (kSide / 4) + x / 4) * 16);
        }
    ui::app_icons_memory(&malloc, &free);
    return ui::app_icon_add(blocks);
}
bool host_app_icons_ready() { return ui::app_icons_ready(); }

int host_surface_open() { return ui::surface_memory(&malloc, &free), ui::surface_open(); }
void host_surface_close(int id) { ui::surface_close(id); }
void host_surface_raise(int id) { ui::surface_raise(id); }
void host_surface_place(int id, float x, float y, float w, float h, float opacity) { ui::surface_place(id, x, y, w, h, opacity); }
bool host_surface_put(int id, const uint32_t* px, int w, int h, int stride, void (*breathe)()) {
    constexpr int kMostLines = 20;
    static int lines;
    static uint64_t shrunk;
    const bool ok = ui::surface_put(id, px, w, h, stride, breathe);
    const ui::SurfaceStats s = ui::surface_stats();
    if (ok && (s.halved || s.shrunk != shrunk) && lines < kMostLines) {
        char line[96];
        snprintf(line, sizeof line, "ventana borrosa: %dx%d, %d trozos a la mitad%s", w, h, static_cast<int>(s.halved), s.shrunk != shrunk ? ", y toda reducida" : "");
        lines++, logLine(line);
    }
    shrunk = s.shrunk;
    return ok;
}
bool host_surface_pending(int id) { return ui::surface_pending(id); }
}
