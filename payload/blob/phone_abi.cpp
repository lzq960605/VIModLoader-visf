#include <stdint.h>

#include "ui_pass.h"
#include "events.h"
#include "overlay.h"
#include "phone.h"
#include "phone_screen.h"
#include "watch.h"

extern "C" {
int phoneAppAdd(uint32_t id, uint64_t icon) { return vp::phone_app_add(id, icon); }
int phoneAppRemove(uint32_t id) { return vp::phone_app_remove(id); }
int phoneAppShown(uint32_t id) { return vp::phone_app_shown(id); }
int phoneHomeApps(uint32_t* out, int cap) { return cap && !out ? -1 : vp::phone_home(out, nullptr, cap); }
int phoneHomeStatus(uint32_t* ids, uint32_t* flags, int cap) { return cap && (!ids || !flags) ? -1 : vp::phone_home(ids, flags, cap); }
int phoneHomeGeneration() { return vp::phone_home_generation(); }
uint32_t phoneFocusedApp() { return vp::phone_focused(); }
uint32_t phoneLastFocus() { return vp::phone_last_focus(); }
uint32_t phoneHomeFocus() { return vp::phone_home_focus(); }
int phoneTileName(uint32_t id, char* out, int cap) { return vp::phone_tile_name(id, out, cap); }
int phoneScreenShow(int layer) { return vp::ui::phone_screen_show(layer); }
int phoneScreenOpen() {
    vp::ui::ui_pass_ready();
    return vp::phone_open();
}

int layerBegin(int layer) { return vp::ui::layer_begin(layer); }
void layerEnd() { vp::ui::layer_end(); }
void layerDraw(int layer, float dx, float dy) { vp::ui::layer_draw(layer, dx, dy); }
void layerFree(int layer) { vp::ui::layer_free(layer); }

int nativeWatch(uint64_t id, vp::Watcher watcher) { return vp::watch_add(id, watcher); }

int eventSubscribe(void*, const char* name, vp::EventHandler handler, void* ctx) { return vp::event_subscribe(name, handler, ctx); }
int eventUnsubscribe(int id) { return vp::event_unsubscribe(id); }
int eventEmit(const char* name, const char* json) { return vp::event_emit(name, json); }
}
