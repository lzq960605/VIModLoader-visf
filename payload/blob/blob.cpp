#include <stdint.h>

#include "assets.h"
#include "compat.h"
#include "controls.h"
#include "console_host.h"
#include "events.h"
#include "game_clock.h"
#include "host_draw.h"
#include "host_money.h"
#include "host_look.h"
#include "host_camera.h"
#include "host_places.h"
#include "host_doors.h"
#include "host_lists.h"
#include "host_loose.h"
#include "host_menu.h"
#include "host_loader.h"
#include "host_pose.h"
#include "host_tuning.h"
#include "host_world.h"
#include "host_natives.h"
#include "host_pad.h"
#include "host_phone.h"
#include "ui_pass.h"
#include "host_textures.h"
#include "all_natives.h"
#include "host_script.h"
#include "host_slots.h"
#include "keys.h"
#include "lights.h"
#include "mark.h"
#include "extra.h"
#include "wake.h"
#include "native_bridge.h"
#include "look.h"
#include "money.h"
#include "phone.h"
#include "spawn.h"
#include "spawn_ahead.h"
#include "tick.h"
#include "savehold.h"
#include "menuhooks.h"
#include "pose.h"
#include "tuning.h"
#include "typing.h"
#include "watch.h"
#include "camera.h"
#include "places.h"
#include "world.h"
#include "world_lists.h"
#include "app_icons.h"
#include "menu.h"
#include "notify.h"
#include "pad.h"
#include "ime.h"
#include "padgate.h"
#include "probe.h"
#include "own_tex.h"
#include "page_sheet.h"
#include "soft_sheet.h"
#include "surface.h"
#include "phone_screen.h"
#include "paint.h"
#include "screen.h"
#include "shelf.h"
#include "ui.h"
#include "ui_natives.h"

#include VP_MOD_SOURCE

#include "../head.h"
#include "../modes.h"

#define VP_HIDDEN __attribute__((visibility("hidden")))

typedef void (*InitFn)();
struct Rela {
    uint64_t offset;
    uint64_t info;
    int64_t addend;
};
constexpr uint64_t kRelative = 8;

extern "C" {
VP_HIDDEN void vp_hook_stub();
VP_HIDDEN void vp_asm_stub();
VP_HIDDEN void vp_frame_stub();
VP_HIDDEN extern uint64_t g_frame_tramp;
VP_HIDDEN void vp_blob_frame();
VP_HIDDEN void vp_turn_stub();
VP_HIDDEN void vp_blob_turn();
VP_HIDDEN void vp_logo_stub();
VP_HIDDEN uint64_t vp_blob_measure(uint64_t to, uint64_t image, float* size, uint64_t from);
VP_HIDDEN int vp_blob_pad(int handle, void* data);
VP_HIDDEN extern uint8_t vp_turn_due;
VP_HIDDEN extern uint64_t g_watches;
VP_HIDDEN void vp_watch_stub_0();
VP_HIDDEN void vp_watch_stub_1();
VP_HIDDEN void vp_watch_stub_2();
VP_HIDDEN void vp_watch_stub_3();
VP_HIDDEN void vp_watch_stub_4();
VP_HIDDEN void vp_watch_stub_5();
VP_HIDDEN void vp_watch_stub_6();
VP_HIDDEN void vp_watch_stub_7();
VP_HIDDEN void vp_watch_stub_8();
VP_HIDDEN void vp_watch_stub_9();
VP_HIDDEN void vp_watch_stub_10();
VP_HIDDEN void vp_watch_stub_11();
VP_HIDDEN void vp_watch_stub_12();
VP_HIDDEN void vp_watch_stub_13();
VP_HIDDEN void vp_watch_stub_14();
VP_HIDDEN void vp_watch_stub_15();
VP_HIDDEN void vp_blob_watch(uint32_t slot, void* ctx);
VP_HIDDEN void logLine(const char* s);
VP_HIDDEN extern uint64_t g_tramp;
VP_HIDDEN extern InitFn __init_array_start[];
VP_HIDDEN extern InitFn __init_array_end[];
VP_HIDDEN extern const Rela __rela_start[];
VP_HIDDEN extern const Rela __rela_end[];
VP_HIDDEN extern const uint64_t __relr_start[];
VP_HIDDEN extern const uint64_t __relr_end[];
VP_HIDDEN extern char __bss_start[];
VP_HIDDEN extern char _end[];
VP_HIDDEN void vp_blob_init();
VP_HIDDEN uint64_t vp_blob_tick(void* ctx, uint64_t body_va);
VP_HIDDEN extern VpHead g_head;
VP_HIDDEN char vp_log_text[VP_LOG_SIZE];

__attribute__((section(".head"), used)) VpHead g_head = {
    VP_HEAD_MAGIC, VP_HEAD_ABI, (uint64_t)&vp_hook_stub, (uint64_t)&g_tramp, VP_MODE_FULL, (uint64_t)&_end, (uint64_t)&vp_asm_stub, 0, {0, 0, 0, 0},
    (uint64_t)&vp_frame_stub, (uint64_t)&g_frame_tramp, 0, {0, 0, 0}, 0, (uint64_t)&vp_log_text, 0, 0, 0, 0,
    (uint64_t)&vp::padgate_read, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, (uint64_t)&vp::ui::mark_lookup, (uint64_t)&vp::ui::mark_add, VP_GAME_NUMBER, 0, 0, 0, (uint64_t)&vp_blob_pad, (uint64_t)&vp_turn_stub, 0};
}
static_assert(offsetof(VpHead, dbg) == 56, "stub.S escribe en dbg con este offset");
static_assert(offsetof(VpHead, turn_real) == 432, "stub.S salta por ahi");
static_assert(sizeof(VpWatch) == 32 && offsetof(VpWatch, original) == 24, "stub.S lee la tabla con estos numeros");
static_assert(sizeof(VpWatch) == sizeof(vp::WatchSlot) && offsetof(VpWatch, original) == offsetof(vp::WatchSlot, original) &&
              VP_WATCHES == vp::kWatchSlots && VP_WATCH_WANTED == vp::kWatchWanted && VP_WATCH_ON == vp::kWatchOn &&
              VP_WATCH_FAILED == vp::kWatchFailed, "head.h y watch.h describen la misma tabla");

#ifdef VP_HAS_PORT
extern "C" int sceKernelVirtualQuery(const void* address, int flags, void* info, size_t size);
static bool can_write(uint64_t at, uint64_t size) {
    struct { uint64_t begin, end, offset; int32_t protection; uint8_t rest[44]; } zone = {};
    static_assert(sizeof zone == 72, "SceKernelVirtualQueryInfo");
    return !sceKernelVirtualQuery((const void*)at, 0, &zone, sizeof zone) && at >= zone.begin && at + size <= zone.end && zone.protection & 2;
}
#else
static bool can_write(uint64_t, uint64_t) { return true; }
#endif

namespace {

void relocate() {
    const uint64_t base = (uint64_t)&g_head;
    const uint64_t far = g_head.data + vp_far_at(g_head.saves_size, g_head.assets_size);
    const auto real = [=](uint64_t linked) { return linked < VP_FAR ? base + linked : far + (linked - VP_FAR); };
    const uint32_t* const sites = (const uint32_t*)(far + g_head.far_sites);
    for (uint64_t i = 0; i < g_head.far_site_count; i++) {
        uint64_t v;
        __builtin_memcpy(&v, (const void*)(base + sites[i]), 8);
        v += far - VP_FAR - base;
        __builtin_memcpy((void*)(base + sites[i]), &v, 8);
    }
    for (const Rela* r = __rela_start; r != __rela_end; r++)
        if (r->info == kRelative) *(uint64_t*)real(r->offset) = real((uint64_t)r->addend);
    uint64_t* where = nullptr;
    for (const uint64_t* r = __relr_start; r != __relr_end; r++) {
        if (*r & 1) {
            for (int i = 0; i < 63; i++)
                if (*r >> (i + 1) & 1) where[i] = real(where[i]);
            where += 63;
        } else {
            where = (uint64_t*)real(*r);
            *where = real(*where);
            where++;
        }
    }
}

__attribute__((noinline)) bool stack_aligned() {
    uint64_t rbp;
    __asm__ volatile("movq %%rbp, %0" : "=r"(rbp));
    return rbp % 16 == 0;
}

uint64_t simulated_thread_base() { return g_head.thread_base; }

uint64_t handler_of(const char* name) {
    const vp_host_nat* row = vp_host_native_by_name(name);
    return row ? row->va : 0;
}

bool start_clock() {
    return vp::clock_install({handler_of("GET_FRAME_COUNT"), handler_of("GET_SYSTEM_TIME"),
                              handler_of("GET_ID_OF_THIS_THREAD"), handler_of("IS_THREAD_ACTIVE"), VP_MENU_TOLD_TABLE});
}

void keys_cb(void*) {
    vp::keys_frame();
    vp::wake_frame();
    vp::saves_frame();
    vp::queue_push(keys_cb, nullptr);
}

uint64_t watch_address(uint64_t id) {
    static const uint64_t ped = vp_host_native_by_name("PLAYER_PED_ID")->id;
    const int row = id == ped ? -1 : vp::any_native_row(id);
    return row >= 0 && (vp_native_watchable[row / 8] >> row % 8 & 1) ? vp::any_native_va(id) : 0;
}

void install_phone() {
    static const uint64_t stubs[] = {
        (uint64_t)&vp_watch_stub_0, (uint64_t)&vp_watch_stub_1, (uint64_t)&vp_watch_stub_2,
        (uint64_t)&vp_watch_stub_3, (uint64_t)&vp_watch_stub_4, (uint64_t)&vp_watch_stub_5,
        (uint64_t)&vp_watch_stub_6, (uint64_t)&vp_watch_stub_7, (uint64_t)&vp_watch_stub_8,
        (uint64_t)&vp_watch_stub_9, (uint64_t)&vp_watch_stub_10, (uint64_t)&vp_watch_stub_11,
        (uint64_t)&vp_watch_stub_12, (uint64_t)&vp_watch_stub_13, (uint64_t)&vp_watch_stub_14, (uint64_t)&vp_watch_stub_15};
    static_assert(sizeof stubs / sizeof *stubs == vp::kWatchSlots, "una entrada por hueco (stub.S)");
    vp::watch_install(stubs, &watch_address);
    g_watches = (uint64_t)vp::watch_table();
    g_head.watches = g_watches;
    vp::phone_install({VP_VM_NEW_OBJECT, VP_VM_YOUNG, VP_VM_OLD, VP_VM_CARDS, VP_VM_ARRAY_TYPE, VP_VM_NEW_ARRAY, VP_LABEL_TEXT_FN}, &logLine);
    vp::money_install({VP_MONEY_PLAYER, VP_MONEY_OWNER_OF, VP_MONEY_COUNT, VP_MONEY_ACCOUNTS, VP_MONEY_FIND_REMOVALS, VP_MONEY_FIND_SLOTS,
                       VP_MONEY_OPEN, VP_MONEY_COMMIT, VP_MONEY_ABORT, VP_MONEY_DESTROY, VP_MONEY_REMOVE, VP_MONEY_REMOVAL_TYPE,
                       VP_MONEY_MAKE_CHANGE, VP_MONEY_ADD_CHANGE, VP_MONEY_FREE_CHANGE, VP_MONEY_NEW_ID, VP_MONEY_RELEASE}, &logLine);
    vp::world_install({VP_WORLD_ENTITY_OBJECT, static_cast<uint32_t>(VP_WORLD_VEHICLE_CLASS), VP_WORLD_VEHICLE_PARTS, VP_WORLD_POLICE_OF,
                       VP_WORLD_POLICE_LOCK, VP_WORLD_LOCK_TAKE, VP_WORLD_LOCK_RELEASE, VP_WORLD_FIT_PART, VP_WORLD_UNFIT_PART,
                       VP_WORLD_ITEM_CATALOG, VP_WORLD_KIT_CATALOG, VP_WORLD_ITEM_BASE, VP_PAINT_COLOUR_CATALOG, VP_WORLD_WEATHER, VP_VM_OLD, VP_VM_ARRAY_TYPE, VP_VM_SIZE});
    vp::paint_install({VP_PAINT_NATIVE_ID, VP_PAINT_NATIVE_VA, VP_WORLD_ITEM_CATALOG, VP_PAINT_COLOUR_CATALOG, static_cast<uint32_t>(VP_PAINT_LINK_TYPE)});
    vp::places_install({VP_PLACES_MISSION_FLAG, VP_PLACES_PROPERTIES, VP_PLACES_INTERIORS, VP_PLACES_ACTIONS, static_cast<uint32_t>(VP_PLACES_ACTION_COUNT)});
    vp::lists_install({{VP_LOOK_PED_POOL, VP_LISTS_CAR_POOL, VP_OBJECT_POOL}, VP_LISTS_NAME_OF, VP_LISTS_AIR_NAMES, VP_LISTS_AIR_VALUES, VP_LISTS_AIR_PUSH, VP_LABEL_TEXT_FN});
    vp::tuning_install({VP_TUNING_RELATIONSHIP, VP_TUNING_WEAPON_OF, VP_TUNING_SHEET, VP_TUNING_SPREAD, VP_TUNING_BLOOM, VP_TUNING_RECOVERY, VP_TUNING_SHOT, VP_TUNING_STORY_FLAG});
    vp::menuhooks_install({VP_MENU_LAYOUT, VP_MENU_EVENT, VP_LOOSE_GET_DEVICE, *(void* (**)(size_t))VP_SLOT_malloc, g_head.by_data != 0,
                            {VP_MENU_TOLD_FN, VP_MENU_TOLD_SCOPE, VP_MENU_TOLD_EVENT, static_cast<uint32_t>(VP_MENU_TOLD_AT), VP_MENU_LATE_EVENT,
                             static_cast<uint32_t>(VP_MENU_LATE_AT), static_cast<uint32_t>(VP_MENU_LATE_ENTRY)},
                            {VP_MENU_QUEUE, VP_LOCK_TAKE_FN, VP_LOCK_RELEASE_FN}});
    vp::pose_install({VP_POSE_SKELETON_OF, VP_POSE_BONE_OF, VP_POSE_PASS, VP_POSE_PLACES_OF, VP_POSE_COMPONENT, VP_POSE_PARTS, VP_POSE_JOB,
                      static_cast<uint32_t>(VP_LOOK_PED_CLASS), *(void* (**)(size_t))VP_SLOT_malloc,
                      {VP_POSE_TREE_ENTITY_PART, VP_POSE_TREE_BLEND_METHOD, VP_POSE_BONE_OF, static_cast<uint32_t>(VP_POSE_TREE_TRACK_MOVE), static_cast<uint32_t>(VP_POSE_TREE_TRACK_TURN),
                       static_cast<uint32_t>(VP_POSE_TREE_TRACK_SIZE), *(void* (**)(size_t))VP_SLOT_malloc, VP_POSE_TREE_CLOTH_METHOD, VP_POSE_TREE_NODE_BASES}, g_head.by_data != 0});
    vp::camera_install({VP_CAMERA_COMPONENTS, static_cast<uint32_t>(VP_CAMERA_KEY), VP_CAMERA_FUNCTIONS, static_cast<uint32_t>(VP_CAMERA_ACTIVE)});
    vp::look_install({static_cast<uint32_t>(VP_LOOK_PED_CLASS), VP_LOOK_MODELS, VP_LOOK_MODEL_THERE, VP_LOOK_MODEL_FILES, VP_LOOK_MODEL_APART,
                      VP_LOOK_WHOLE_KEY, VP_LOOK_WHOLE_FILE, VP_LOOK_PUT_ON, VP_LOOK_PED_INFO, VP_LOOK_PIECES, VP_LOOK_TAKE_OFF, VP_LOOK_TAKE_OFF_ITEM,
                      VP_LOOK_PIECE_KEY, VP_LOOK_PIECE_READY, VP_LOOK_PIECE_LOAD, VP_LOOK_OUTFIT_NEW, VP_LOOK_OUTFIT_TIE, VP_LOOK_OUTFIT_FREE, VP_LOOK_OUTFIT_FILL,
                      VP_LOOK_OUTFIT_BUILD, VP_LOOK_BUILT, VP_LOOK_BUILT_COPY, VP_LOOK_FAILED, VP_LOOK_FAILED_COPY, VP_LOOK_NOTHING, VP_LOOK_PED_POOL});
    vp::ui::phone_screen_install({VP_SCREENS_LOCK, VP_LOCK_TAKE_FN, VP_LOCK_RELEASE_FN, VP_SCREENS_FIXED_COUNT, VP_SCREENS_FIXED,
                                  VP_SCREENS_BY_MODEL, VP_SCREENS_BY_ENTITY, VP_SCREENS_SINGLE, VP_SCREENS_EXTRA_COUNT,
                                  VP_SCREENS_EXTRA}, &logLine);
    vp::ui::ui_pass_install({VP_PASS_SCRIPTS, VP_PASS_UI}, &vp::ui::phone_screen_view);
}

void phone_cb(void*) {
    vp::phone_frame();
    vp::events_frame();
    vp::queue_push(phone_cb, nullptr);
}
void ahead_cb(void*) {
    vp::ahead_tick();
    vp::queue_push(ahead_cb, nullptr);
}

void after_scripts() {
    vp::ui::ui_after_scripts();
    vp::pose_frame(vp::clock_ms());
}

uint64_t find_texture(uint64_t dict, uint32_t name) {
    const uint64_t own = vp::ui::own_tex_lookup(dict, name);
    return own ? own : ((vp::ui::TexLookup)VP_TEX_LOOKUP_FN)(dict, name);
}

void use_sheets(const vp::ui::SpriteTex tex[vp::ui::kSurfaceTextures], vp::ui::SpriteTex soft) {
    vp::ui::surface_let_go(), vp::ui::soft_sheet_let_go();
    vp::ui::page_sheet_install(tex);
    vp::ui::surface_install(tex);
    vp::ui::soft_sheet_install(soft);
    vp::ui::app_icons_install({VP_PICTURE_STORE, VP_PICTURE_TXD}, tex[vp::ui::kSurfaceNeeded], &logLine);
}
void own_sheets() {
    static bool used;
    if (!vp::ui::own_tex_ready() || used || vp::ui::page_sheet_shown()) return;
    vp::ui::SpriteTex tex[vp::ui::kSurfaceTextures];
    static_assert(vp::ui::kOwnTextures == vp::ui::kSurfaceTextures + 2 && vp::ui::kOwnSmall == vp::ui::kSurfaceSmall, "las de mas: la primera grande, para los recortes suaves, y la ultima, para las demas imagenes");
    for (int t = 0; t < vp::ui::kSurfaceTextures; t++) tex[t] = vp::ui::own_tex(t < vp::ui::kSurfaceSmall ? t : t + 1);
    use_sheets(tex, vp::ui::own_tex(vp::ui::kSurfaceSmall));
    vp::ui::ui_set_image_texture(vp::ui::own_tex(vp::ui::kOwnPlain));
    used = true;
}
void paint_all() { own_sheets(), vp::ui::ui_repaint(); }

void start_ui() {
    vp::ui::ui_start();
    vp::ui::nat_force(vp::ui::Nat::SpriteDict, true);
    vp::ui::ui_set_rect_texture({VP_TEX_WHITE_DICT, VP_TEX_WHITE_NAME});
    vp::ui::ui_set_font({VP_TEX_FONT_DICT, VP_TEX_FONT_NAME}, &find_texture);
    vp::ui::ui_set_image_texture({VP_TEX_IMAGES_DICT, VP_TEX_IMAGES_NAME});
    static const vp::ui::SpriteTex kPages[vp::ui::kPageTextures] = {{VP_TEX_PAGE0_DICT, VP_TEX_PAGE0_NAME}, {VP_TEX_PAGE1_DICT, VP_TEX_PAGE1_NAME},
                                                                   {VP_TEX_PAGE2_DICT, VP_TEX_PAGE2_NAME}, {VP_TEX_PAGE3_DICT, VP_TEX_PAGE3_NAME}};
    static const vp::ui::SpriteTex kSheets[vp::ui::kSurfaceTextures] = {kPages[0], kPages[1], kPages[2], kPages[3],
        {VP_TEX_SHEET4_DICT, VP_TEX_SHEET4_NAME}, {VP_TEX_SHEET5_DICT, VP_TEX_SHEET5_NAME}, {VP_TEX_SHEET6_DICT, VP_TEX_SHEET6_NAME},
        {VP_TEX_SHEET7_DICT, VP_TEX_SHEET7_NAME}, {VP_TEX_SHEET8_DICT, VP_TEX_SHEET8_NAME},
        {VP_TEX_SHEET9_DICT, VP_TEX_SHEET9_NAME}, {VP_TEX_SHEET10_DICT, VP_TEX_SHEET10_NAME}};
    use_sheets(kSheets, {VP_TEX_SHEET6_DICT, VP_TEX_SHEET6_NAME});
    vp::ui::own_tex_install({{VP_LOGO_COUNT, VP_LOGO_BUCKETS, VP_LOGO_ENTRIES, VP_LOGO_STRIDE, VP_LOGO_POOL}, {VP_TEX_SHEET6_DICT, VP_TEX_SHEET6_NAME},
                             *(void* (**)(size_t))VP_SLOT_malloc, &can_write, &logLine});
    vp::ui::screen_set_repaint(true);
    vp::pad_set_state({(const volatile uint32_t*)VP_PAD_BUTTONS, (const volatile uint8_t*)VP_PAD_CONNECTED});
    vp::keys_set_touch((const volatile uint8_t*)VP_PAD_TOUCH);
    vp::queue_push(keys_cb, nullptr);
    vp::queue_push(phone_cb, nullptr);
    vp::queue_push(ahead_cb, nullptr);
    if (g_head.frame_hook) {
        vp::ui::extra_install({VP_DRAW_ONE_FN, VP_DRAW_BLOCKS, VP_DRAW_ACTIVE, VP_DRAW_STRIDE, VP_DRAW_COUNT_OFF});
        vp::ui::ui_set_late(true);
        vp::tick_set_after(&after_scripts);
    }
    vp::tick_set_paint(g_head.frame_hook ? &vp::lights_frame : &paint_all, &vp::clock_new_frame);
}

uint32_t sprites_in_active_block() {
    const uint32_t active = *(const volatile uint32_t*)VP_DRAW_ACTIVE;
    return *(const volatile uint32_t*)(VP_DRAW_BLOCKS + (uint64_t)active * VP_DRAW_STRIDE + VP_DRAW_COUNT_OFF);
}

bool starts_mod(uint64_t mode) { return mode != VP_MODE_ZEN; }
bool starts_ui(uint64_t mode) { return mode != VP_MODE_ZEN && mode != VP_MODE_SINUI; }
bool runs_tick(uint64_t mode) { return mode != VP_MODE_NOBODY; }
bool runs_body(uint64_t mode) { return mode != VP_MODE_TICK; }

}

static void start_all();
static void start_mod();

void vp_blob_init() {
    if (!stack_aligned()) return;
    g_head.init_state = 2;
    if (g_head.saves_size + g_head.assets_size + g_head.far_size + g_head.disk_size == 0) return start_all();
    const uint64_t disk = vp_disk_at(g_head.saves_size, g_head.assets_size, g_head.far_size), size = disk + g_head.disk_size;
    const uint64_t block = (uint64_t)(*(void* (**)(size_t))VP_SLOT_malloc)(size + VP_DATA_ALIGN);
    if (!block) return;
    const uint64_t data = (block + VP_DATA_ALIGN - 1) & ~(uint64_t)(VP_DATA_ALIGN - 1);
    for (uint64_t at = 0; at < size; at += 4096) ((volatile uint8_t*)data)[at] = ((volatile uint8_t*)data)[size - 1] = 0;
    if (g_head.saves_size) g_head.saves = data;
    if (g_head.assets_size) g_head.assets = data + vp_index_at(g_head.saves_size);
    if (g_head.disk_size) g_head.disk = data + disk;
    g_head.init_state = VP_INIT_DATA;
    __atomic_store_n(&g_head.data, data, __ATOMIC_RELEASE);
}

static void start_all() {
    g_head.init_state = VP_INIT_DATA;
    relocate();
    for (char* p = __bss_start; p != _end; p++) *p = 0;
    for (InitFn* f = __init_array_start; f != __init_array_end; f++) (*f)();
    vp::console_init();
    vp::spawn_install(VP_SCRIPT_ROOTS, g_head.thread_base ? &simulated_thread_base : nullptr);
    if (g_head.assets) vp::assets_mount((const void*)g_head.assets, g_head.assets_size);
    g_head.fetches = (uint64_t)vp::fetch_table();
    if (!start_clock()) return;
    install_phone();
    vp::ui::mark_install({VP_LOGO_FN, VP_LOGO_MAKE, VP_LOGO_ADD, VP_LOGO_COUNT, VP_LOGO_BUCKETS, VP_LOGO_ENTRIES, VP_LOGO_STRIDE, VP_LOGO_POOL, VP_LOGO_DICT, VP_LOGO_NAME,
                          *(void* (**)(size_t))VP_SLOT_malloc,  &can_write, &logLine, VP_LOGO_SIZE_FN, VP_LOGO_SIZE_FROM});
    if (g_head.by_data) g_head.menu_told = (uint64_t)&vp::menuhooks_begin;
    if (g_head.by_data) g_head.logo_lookup = 0, g_head.logo_add = VP_LOGO_SIZE_SLOT ? (uint64_t)&vp_logo_stub : 0;
    g_head.init_state = 4;
#ifdef VP_HAS_PORT
    vp::disk_mount((void*)g_head.disk, g_head.disk_size);
    __atomic_store_n(&g_head.reads, (uint64_t)vp::disk_reads(), __ATOMIC_RELEASE);
    if (!vp_port_mount((const void*)g_head.saves, g_head.saves_size)) return;
    g_head.files = (uint64_t)vp::vfs_table();
#endif
#ifdef VP_PORT_EARLY
    if (starts_mod(g_head.mode)) VP_PORT_EARLY();
#endif
    __atomic_store_n(&g_head.init_state, VP_INIT_WAIT, __ATOMIC_RELEASE);
}

static void start_mod() {
    vp::padgate_install((vp::PadRead)g_head.pad_real);
    vp::ime_install();
    if (starts_mod(g_head.mode)) DllMain(nullptr, 1, nullptr);
#ifdef VP_HAS_PORT
    if (starts_ui(g_head.mode)) vp_port_scripts();
#endif
    if (starts_ui(g_head.mode)) start_ui();
    vp::probe_start();
    vp::bridge_set_arg_filter(&vp::compat_args);
    vp::bridge_set_result_filter(&vp::controls_result);
    vp::bridge_set_around(&vp::shelf_lend, &vp::shelf_take_back);
    vp::bridge_set_resolver(&vp::resolve_any_native);
    __atomic_store_n(&g_head.init_state, VP_INIT_DONE, __ATOMIC_RELEASE);
}

uint64_t vp_blob_tick(void* ctx, uint64_t body_va) {
    const uint64_t mode = g_head.mode;
    uint64_t rax = 0;
    __atomic_fetch_add(&g_head.dbg[0], 1, __ATOMIC_RELAXED);
    if (mode == VP_MODE_VACIO) return 0;
    if (runs_tick(mode)) {
        vp::tick_enter(ctx);
        __atomic_store_n(&g_head.dbg[1], vp::tick_stats().frames, __ATOMIC_RELAXED);
    }
    if (runs_body(mode)) {
        rax = vp_invoke_aligned(body_va, ctx);
        __atomic_fetch_add(&g_head.dbg[2], 1, __ATOMIC_RELAXED);
    }
    __atomic_fetch_add(&g_head.dbg[3], 1, __ATOMIC_RELAXED);
    return rax;
}

void vp_blob_watch(uint32_t slot, void* ctx) { vp::watch_dispatch(slot, (vp::NativeCtx*)ctx); }

void vp_blob_frame() {
    uint64_t fresh = 0;
    if (__atomic_compare_exchange_n(&g_head.init_state, &fresh, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        vp_blob_init();
        return;
    }
    uint64_t ready = VP_DATA_READY;
    if (fresh == VP_INIT_DATA &&
        __atomic_compare_exchange_n(&g_head.data_state, &ready, VP_DATA_TAKEN, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return start_all();
#ifdef VP_HAS_PORT
    if (fresh == VP_INIT_WAIT || (fresh == VP_INIT_DONE && g_head.frame_hook)) vp::host_early();
#endif
    if (fresh == VP_INIT_WAIT && __atomic_load_n(&g_head.go, __ATOMIC_ACQUIRE) &&
        __atomic_compare_exchange_n(&g_head.init_state, &fresh, 4, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return start_mod();
    if (fresh != VP_INIT_DONE || !g_head.frame_hook) return;
    __atomic_fetch_add(&g_head.frame_dbg[0], 1, __ATOMIC_RELAXED);
    vp::menuhooks_look();
    vp::ui::ui_new_frame();
    if ((vp::tick_stalled_frame() && !vp::typing_open() && !vp::tick_paused_lately()) || sprites_in_active_block() != 0) return;
    const bool painted = vp::tick_paint_now(&paint_all);
    __atomic_fetch_add(&g_head.frame_dbg[painted ? 1 : 2], 1, __ATOMIC_RELAXED);
}

__attribute__((section(".data"))) static uint8_t g_in_frame = 0;
static void frame_alone() {
    if (__atomic_exchange_n(&g_in_frame, 1, __ATOMIC_ACQUIRE)) return;
    vp_blob_frame();
    __atomic_store_n(&g_in_frame, 0, __ATOMIC_RELEASE);
}

void vp_blob_turn() {
    if (__atomic_exchange_n(&vp_turn_due, 0, __ATOMIC_ACQ_REL)) frame_alone();
}

static bool sets_the_pace(int handle) {
    constexpr int kSilence = 30;
    static int pace = -1, quiet = kSilence;
    if (handle != pace && ++quiet <= kSilence) return false;
    pace = handle, quiet = 0;
    return true;
}

uint64_t vp_blob_measure(uint64_t to, uint64_t image, float* size, uint64_t from) { return vp::ui::mark_measure(to, image, size, from); }

int vp_blob_pad(int handle, void* data) {
    if (sets_the_pace(handle)) {
        const bool done = __atomic_load_n(&g_head.init_state, __ATOMIC_ACQUIRE) == VP_INIT_DONE;
        if (!done || __atomic_exchange_n(&vp_turn_due, 1, __ATOMIC_ACQ_REL)) frame_alone();
    }
    if (__atomic_load_n(&g_head.init_state, __ATOMIC_ACQUIRE) == VP_INIT_DONE) return vp::padgate_read(handle, data);
    return ((vp::PadRead)g_head.pad_real)(handle, data);
}
