#include "pcimage.h"
#include "vicehook.h"

extern "C" uint32_t getHookVersion();

namespace vp {
namespace pe {
namespace {

constexpr const char* kLogPath = "C:\\VicePort\\ViceHook.log";

int layer_name(char* out, int cap) { return give_text("VicePort (eboot.bin; game image PS5 1.0.2.1)", out, cap); }
int log_path(char* out, int cap) { return give_text(kLogPath, out, cap); }
int build_name(char* out, int cap) { return give_text("Xbox Series 1.0.2.1", out, cap); }
uint32_t game_version() { return kPcBuild; }
int hook_build(char* out, int cap) {
    char b[48];
    const uint32_t v = ::getHookVersion();
    snprintf(b, sizeof b, "%u.%u.%u dev viceport", v >> 16, v >> 8 & 0xff, v & 0xff);
    return give_text(b, out, cap);
}
int patterns(char* out, int cap) { return give_text("0 of 0 engine patterns resolved (PS5 build: resolved ahead of time)", out, cap); }
bool story_known() { return false; }
void* game_image(size_t* size) {
    if (size) *size = pc_size();
    return reinterpret_cast<void*>(pc_base());
}

int plugin_info(int index, char* name, int cap, uint32_t* error) {
    const Module* const m = module_plugin(index);
    if (error) *error = m ? kErrNone : kErrNotFound;
    if (!m) return give_text("", name, cap), -1;
    return give_text(m->name, name, cap);
}
int plugin_needs(int, char* out, int cap) { return give_text("", out, cap); }
float plugin_time(int index, float* most) {
    if (!module_plugin(index)) return -1.f;
    if (most) *most = 0.f;
    return 0.f;
}
void reload_plugins() { logf("[pe] el mod pide recargar los mods: aqui no se puede"); }
void unload_handler(void*, void (*)()) {}
void perf_log(int) {}
int support_bundle(char* path, int cap) { return give_text("", path, cap), 0; }

int hook_feature(const char* name) { return vicehook_can(name); }

const Row kRows[] = {
    VP_ROW_AS("getLayerName", layer_name), VP_ROW_AS("getLogPath", log_path), VP_ROW_AS("getGameBuildName", build_name), VP_ROW_AS("getGameVersion", game_version),
    VP_ROW_AS("getHookVersion", ::getHookVersion), VP_ROW_AS("getHookBuild", hook_build), VP_ROW_AS("getPatterns", patterns), VP_ROW_AS("gameStoryKnown", story_known),
    VP_ROW_AS("getGameImage", game_image), VP_ROW_AS("getHookFeature", hook_feature), VP_ROW_AS("getNativeCount", host_native_count),
    VP_ROW_AS("getPluginCount", module_plugins), VP_ROW_AS("getPluginInfo", plugin_info), VP_ROW_AS("getPluginNeeds", plugin_needs), VP_ROW_AS("getPluginTime", plugin_time),
    VP_ROW_AS("pluginsReload", reload_plugins), VP_ROW_AS("requestPluginReload", reload_plugins), VP_ROW_AS("unloadHandlerRegister", unload_handler),
    VP_ROW_AS("setPerfLog", perf_log), VP_ROW_AS("supportBundle", support_bundle),
};
bool can(const char* name) {
    for (const char* no : {"pluginsReload", "requestPluginReload", "supportBundle", "setPerfLog", "getPluginTime"})
        if (!strcmp(name, no)) return false;
    return true;
}
}

const Family kAboutFamily = {table_of(kRows), &can, nullptr};

}
}
