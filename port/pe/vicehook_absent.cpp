#include "vicehook.h"

namespace vp {
namespace pe {
namespace {

int64_t no() { return 0; }
int64_t unknown() { return -1; }

constexpr char kNoImage[] = "not available on PS5: the game's own images can't be read here";
int why_last(char* out, int cap) { return give_text(kNoImage, out, cap); }
int why_atlas_at(const char*, float, char* out, int cap) { return give_text(kNoImage, out, cap); }
int why_atlas_sdf(const char*, char* out, int cap) { return give_text(kNoImage, out, cap); }

void* pattern_find(const char*, int* count) {
    if (count) *count = 0;
    return nullptr;
}

constexpr int kKeptJobs = 256, kNoJob = -2, kFailed = -1;
constexpr char kNoRpf[] = "rpf mods can't be installed on PS5: the game's files can't be rebuilt here";
int g_jobs;
int rpf_job() { return ++g_jobs; }
bool rpf_there(int job) { return job > 0 && job <= g_jobs && job > g_jobs - kKeptJobs; }
int rpf_state(int job) { return rpf_there(job) ? kFailed : kNoJob; }
int rpf_output(int job, char* out, int cap) { return rpf_there(job) ? give_text(kNoRpf, out, cap) : -1; }
int rpf_info(char* out, int cap) { return give_text(kNoRpf, out, cap); }

int g_updates = -1;
int updates_state() { return g_updates; }
void updates_answer(int yes) { g_updates = yes != 0; }
int updates_status(int* requests) {
    if (requests) *requests = 0;
    return 0;
}

int flow_run(const char*, char* out, int cap) { return give_text("error: the story flow can't be reached on PS5", out, cap), 0; }
struct Flow { int running, ticking, busy, nodes; };
int flow_state(Flow* out) {
    if (out) *out = {};
    return 0;
}

const Row kRows[] = {
    VP_ROW_AS("gameAtlas", unknown), VP_ROW_AS("gameAtlasFont", no), VP_ROW_AS("gameAtlasGlyph", no), VP_ROW_AS("gameAtlasIcon", no),
    VP_ROW_AS("gameAtlasIconName", no), VP_ROW_AS("gameAtlasAt", unknown), VP_ROW_AS("gameAtlasAtGlyph", no), VP_ROW_AS("gameAtlasAtIcon", no),
    VP_ROW_AS("gameAtlasSdf", unknown), VP_ROW_AS("gameAtlasSdfGlyph", no), VP_ROW_AS("gameAtlasError", why_last),
    VP_ROW_AS("gameAtlasAtError", why_atlas_at), VP_ROW_AS("gameAtlasSdfError", why_atlas_sdf), VP_ROW_AS("catalogGet", unknown),
    VP_ROW_AS("catalogGetError", why_last), VP_ROW_AS("thumbGet", unknown), VP_ROW_AS("thumbGetError", why_last), VP_ROW_AS("streamFiles", unknown),
    VP_ROW_AS("radioStationAdd", no), VP_ROW_AS("radioStationRemove", no), VP_ROW_AS("radioStationIcon", no), VP_ROW_AS("radioStationTune", no),
    VP_ROW_AS("radioStationNow", no), VP_ROW_AS("updatesState", updates_state), VP_ROW_AS("updatesAnswer", updates_answer),
    VP_ROW_AS("updatesCheck", no), VP_ROW_AS("updatesStatus", updates_status), VP_ROW_AS("updatesList", no), VP_ROW_AS("pauseRowAdd", no),
    VP_ROW_AS("pauseRowRemove", no), VP_ROW_AS("pauseRowInfo", no), VP_ROW_AS("pauseRowPass", no), VP_ROW_AS("settingsSectionAdd", no),
    VP_ROW_AS("settingsSectionRemove", no), VP_ROW_AS("settingsRowAdd", no), VP_ROW_AS("settingsRowRemove", no), VP_ROW_AS("textLabelSet", no),
    VP_ROW_AS("textLabelClear", no), VP_ROW_AS("animSceneMake", no), VP_ROW_AS("animSceneRelease", no), VP_ROW_AS("animSceneBind", no),
    VP_ROW_AS("animSceneStart", no), VP_ROW_AS("animSceneEnter", no), VP_ROW_AS("animSceneState", unknown), VP_ROW_AS("animSceneSet", no),
    VP_ROW_AS("animSceneGet", no), VP_ROW_AS("animSceneList", no), VP_ROW_AS("textureSwapAdd", no), VP_ROW_AS("textureSwapRemove", no),
    VP_ROW_AS("textureReplace", no), VP_ROW_AS("textureSwapReads", unknown), VP_ROW_AS("gameImageSet", no), VP_ROW_AS("flowRun", flow_run),
    VP_ROW_AS("getFlowState", flow_state), VP_ROW_AS("setFlowRunning", no), VP_ROW_AS("getFlowActiveNodes", unknown),
    VP_ROW_AS("phoneThreads", unknown), VP_ROW_AS("phoneMessages", unknown), VP_ROW_AS("phoneMessageState", unknown),
    VP_ROW_AS("phoneContacts", unknown), VP_ROW_AS("phoneSims", unknown), VP_ROW_AS("phoneSimThreads", unknown), VP_ROW_AS("phoneReminders", unknown),
    VP_ROW_AS("presentRegister", no), VP_ROW_AS("presentUnregister", no), VP_ROW_AS("presentSeen", no), VP_ROW_AS("captureScreen", no),
    VP_ROW_AS("captureScreenState", unknown), VP_ROW_AS("hookInstall", no), VP_ROW_AS("hookRemove", no), VP_ROW_AS("patternFind", pattern_find),
    VP_ROW_AS("rpfModInstall", rpf_job), VP_ROW_AS("rpfModUninstall", rpf_job), VP_ROW_AS("rpfModList", rpf_job),
    VP_ROW_AS("rpfModJobState", rpf_state), VP_ROW_AS("rpfModJobOutput", rpf_output), VP_ROW_AS("rpfModInfo", rpf_info),
};
}

const Family kAbsentFamily = {table_of(kRows), &cannot, nullptr};

}
}
