#include <stdlib.h>

#include "host_api.h"
#include "win_sound.h"

namespace vp {
namespace pe {
namespace {

constexpr int32_t kOk = 0, kNoInterface = static_cast<int32_t>(0x80004002u), kBadPointer = static_cast<int32_t>(0x80004003u), kNoMemory = static_cast<int32_t>(0x8007000Eu),
                  kBadCall = static_cast<int32_t>(0x88960001u), kNoDevice = static_cast<int32_t>(0x80070490u), kUnsupported = static_cast<int32_t>(0x88890008u);
constexpr uint32_t kEndOfStream = 0x40, kLoopForever = 255, kNoSamples = 0x100, kUseFilter = 8;
constexpr int kVoices = 192, kSends = 4, kOutChannels = 2;

#pragma pack(push, 1)
struct Buffer { uint32_t flags, bytes; const uint8_t* data; uint32_t play_first, play_length, loop_first, loop_length, loops; void* context; };
struct State { void* context; uint32_t queued; uint64_t played; };
struct Send { uint32_t flags; struct Voice* to; };
struct Sends { uint32_t count; const Send* list; };
struct Details { uint32_t created, active, channels, rate; };
#pragma pack(pop)
static_assert(sizeof(Buffer) == 44 && sizeof(State) == 20 && sizeof(Send) == 12 && sizeof(Sends) == 12, "xaudio2.h");

using Entry = void*;
struct Filter { uint32_t kind; float cut, width; };
struct Callback { const Entry* table; };
struct Out { Voice* to; SoundGain gain; };
struct Voice {
    const Entry* table;
    enum Kind { Source, Submix, Master } kind;
    struct Engine* engine;
    uint32_t serial, flags, channels, rate;
    float volume, times, sides[2], every[8];
    Filter filter;
    Out outs[kSends];
    int out_count;
    int voice;
    bool on;
    uint32_t frame_size;
    const Callback* told;
    struct Record { void* context; bool last, begun; } records[kSoundQueue];
    uint32_t next_record;
};
struct Engine { const Entry* table; uint32_t refs; bool running; };
Voice* g_voices[kVoices];
uint32_t g_serial;

void once(bool& told, const char* what) {
    if (!told) told = true, logf("[pe] XAudio2: el mod pide %s, sin hacer", what);
}
bool alive(const Voice* v) {
    for (const Voice* one : g_voices)
        if (one && one == v) return true;
    return false;
}

SoundGain times(const SoundGain& a, const SoundGain& b) {
    SoundGain r;
    for (int c = 0; c < 2; c++) r.to_left[c] = a.to_left[0] * b.to_left[c] + a.to_left[1] * b.to_right[c], r.to_right[c] = a.to_right[0] * b.to_left[c] + a.to_right[1] * b.to_right[c];
    return r;
}
SoundGain gain_of(const Voice& v, int depth) {
    const SoundGain own = {{v.volume * v.sides[0], 0.f}, {0.f, v.volume * v.sides[1]}};
    if (v.kind == Voice::Master) return own;
    SoundGain sum = {};
    for (int i = 0; i < v.out_count && depth < 8; i++) {
        const Out& o = v.outs[i];
        if (!alive(o.to)) continue;
        const SoundGain one = times(times(gain_of(*o.to, depth + 1), o.gain), own);
        for (int c = 0; c < 2; c++) sum.to_left[c] += one.to_left[c], sum.to_right[c] += one.to_right[c];
    }
    return sum;
}
void apply_gain() {
    for (const Voice* v : g_voices)
        if (v && v->voice) sound_gain(v->voice, gain_of(*v, 0));
}
SoundGain usual_gain(uint32_t from, uint32_t to) {
    if (to == 1 && from > 1) return {{0.5f, 0.5f}, {0.5f, 0.5f}};
    return {{1.f, 0.f}, {0.f, 1.f}};
}
void apply_run() {
    for (const Voice* v : g_voices)
        if (v && v->voice) sound_run(v->voice, v->on && v->engine->running);
}

Voice::Record& record_of(Voice& v, uint64_t tag) { return v.records[tag % kSoundQueue]; }
bool busy(Voice& v) {
    SoundNow now;
    if (!v.told || !v.voice) return false;
    return sound_waiting(v.voice) || (v.on && v.engine->running && sound_now(v.voice, &now) && now.queued && !record_of(v, now.tag).begun);
}
bool any_busy(void*) {
    for (Voice* v : g_voices)
        if (v && busy(*v)) return true;
    return false;
}
void drop_done(Voice& v) {
    uint64_t tag;
    while (!v.told && sound_done(v.voice, &tag)) {}
}
template <class... A> void call(const Callback* c, int which, A... a) { reinterpret_cast<MsFn<void, const Callback*, A...>>(c->table[which])(c, a...); }
void tell(Voice& v) {
    constexpr int kStreamEnd = 2, kBegin = 3, kEnd = 4;
    const Callback* const c = v.told;
    const uint32_t serial = v.serial;
    uint64_t tag;
    SoundNow now;
    if (!sound_done(v.voice, &tag)) {
        if (!sound_now(v.voice, &now) || !now.queued) return;
        Voice::Record& r = record_of(v, now.tag);
        r.begun = true;
        return call(c, kBegin, r.context);
    }
    const Voice::Record r = record_of(v, tag);
    const auto still = [&] { return alive(&v) && v.serial == serial; };
    if (!r.begun) call(c, kBegin, r.context);
    if (still()) call(c, kEnd, r.context);
    if (r.last && still()) call(c, kStreamEnd);
}
void pump() {
    for (int i = 0; i < kVoices; i++)
        while (g_voices[i] && busy(*g_voices[i])) tell(*g_voices[i]);
}
constexpr SoundPump kPump = {&any_busy, &pump};

void GetVoiceDetails(Voice* v, Details* d) { *d = {v->flags, v->flags, v->channels, v->rate}; }
int32_t SetOutputVoices(Voice* v, const Sends* sends) {
    if (v->kind == Voice::Master) return kBadCall;
    Out outs[kSends] = {};
    int n = 0;
    if (sends) {
        if (sends->count > kSends) return kBadCall;
        for (; n < static_cast<int>(sends->count); n++) {
            Voice* const to = sends->list[n].to;
            if (!alive(to) || to->kind == Voice::Source) return kBadCall;
            outs[n] = {to, usual_gain(v->channels, to->channels)};
        }
    } else {
        for (Voice* to : g_voices)
            if (to && !n && to->kind == Voice::Master && to->engine == v->engine) outs[n++] = {to, usual_gain(v->channels, to->channels)};
        if (!n) return kBadCall;
    }
    memcpy(v->outs, outs, sizeof outs), v->out_count = n;
    return apply_gain(), kOk;
}
int32_t SetEffectChain(Voice*, const Sends* chain) {
    static bool told;
    if (chain && chain->count) once(told, "efectos");
    return kOk;
}
int32_t effect_switch(Voice*, uint32_t, uint32_t) { return kOk; }
void GetEffectState(Voice*, uint32_t, int* on) { *on = 0; }
int32_t SetEffectParameters(Voice*, uint32_t, const void*, uint32_t, uint32_t) { return kOk; }
int32_t GetEffectParameters(Voice*, uint32_t, void* out, uint32_t size) { return memset(out, 0, size), kOk; }
int32_t SetFilterParameters(Voice* v, const Filter* f, uint32_t) {
    static bool told;
    if (!f) return kBadCall;
    if (!(v->flags & kUseFilter)) return kOk;
    v->filter = *f;
    if (v->voice) sound_filter(v->voice, {static_cast<int>(f->kind), f->cut, f->width});
    else if (f->kind || f->cut < 1.f) once(told, "un filtro en una mezcla");
    return kOk;
}
void GetFilterParameters(Voice* v, Filter* f) { *f = v->filter; }
int32_t SetOutputFilterParameters(Voice*, Voice*, const Filter* f, uint32_t) {
    static bool told;
    if (f && (f->kind || f->cut < 1.f)) once(told, "un filtro en una salida");
    return kOk;
}
void GetOutputFilterParameters(Voice*, Voice*, Filter* f) { *f = {0, 1.f, 1.f}; }
bool number(float v) { return v > -16777216.f && v < 16777216.f; }
int32_t SetVolume(Voice* v, float volume, uint32_t) { return number(volume) ? v->volume = volume, apply_gain(), kOk : kBadCall; }
void GetVolume(Voice* v, float* volume) { *volume = v->volume; }
int32_t SetChannelVolumes(Voice* v, uint32_t channels, const float* volumes, uint32_t) {
    if (!volumes || channels != v->channels || channels > 8) return kBadCall;
    memcpy(v->every, volumes, channels * sizeof(float));
    v->sides[0] = volumes[0], v->sides[1] = volumes[channels > 1];
    return apply_gain(), kOk;
}
void GetChannelVolumes(Voice* v, uint32_t channels, float* volumes) { memcpy(volumes, v->every, (channels < 8 ? channels : 8) * sizeof(float)); }
Out* out_to(Voice* v, const Voice* to) {
    for (int i = 0; i < v->out_count; i++)
        if (v->outs[i].to == to || (!to && v->out_count == 1)) return &v->outs[i];
    return nullptr;
}
int32_t SetOutputMatrix(Voice* v, Voice* to, uint32_t from_count, uint32_t to_count, const float* m, uint32_t) {
    Out* const o = out_to(v, to);
    if (!o || !m || from_count != v->channels || to_count != o->to->channels) return kBadCall;
    const float* const right = to_count > 1 ? m + from_count : m;
    if (from_count == 1) o->gain = {{m[0], 0.f}, {0.f, right[0]}};
    else o->gain = {{m[0], m[1]}, {right[0], right[1]}};
    return apply_gain(), kOk;
}
void GetOutputMatrix(Voice* v, Voice* to, uint32_t from_count, uint32_t to_count, float* m) {
    const Out* const o = out_to(v, to);
    if (!o || !m) return;
    memset(m, 0, sizeof(float) * from_count * to_count);
    for (uint32_t side = 0; side < to_count && side < 2; side++) {
        const float* const g = side ? o->gain.to_right : o->gain.to_left;
        if (from_count == 1) m[side] = g[side];
        else m[side * from_count] = g[0], m[side * from_count + 1] = g[1];
    }
}
void DestroyVoice(Voice* v) {
    for (Voice*& slot : g_voices) {
        if (slot != v || !v) continue;
        slot = nullptr;
        if (v->voice) sound_close(v->voice);
        free(v);
        return apply_gain();
    }
}

int32_t Start(Voice* v, uint32_t, uint32_t) { return v->on = true, apply_run(), kOk; }
int32_t Stop(Voice* v, uint32_t, uint32_t) { return v->on = false, apply_run(), kOk; }
int32_t SubmitSourceBuffer(Voice* v, const Buffer* b, const void*) {
    if (!b || !b->data) return kBadCall;
    const uint32_t all = b->bytes / v->frame_size;
    if (b->play_first >= all || b->play_length > all - b->play_first) return kBadCall;
    drop_done(*v);
    SoundPart part = {};
    part.data = b->data, part.first = b->play_first, part.frames = b->play_length ? b->play_length : all - b->play_first;
    part.last = b->flags & kEndOfStream, part.tag = v->next_record;
    if (b->loops) {
        const uint32_t from = b->loop_first > b->play_first ? b->loop_first - b->play_first : 0;
        part.loops = b->loops >= kLoopForever ? kSoundForever : b->loops, part.loop_first = from;
        if (from >= part.frames) return kBadCall;
        part.loop_frames = b->loop_length < part.frames - from ? b->loop_length : 0;
    }
    record_of(*v, part.tag) = {b->context, part.last, false};
    return sound_queue(v->voice, part) ? v->next_record++, kOk : kBadCall;
}
int32_t FlushSourceBuffers(Voice* v) { return sound_flush(v->voice), drop_done(*v), kOk; }
int32_t Discontinuity(Voice*) { return kOk; }
int32_t ExitLoop(Voice* v, uint32_t) { return sound_exit_loop(v->voice), kOk; }
void GetState(Voice* v, State* s, uint32_t flags) {
    SoundNow now = {};
    drop_done(*v), sound_now(v->voice, &now);
    *s = {now.queued ? record_of(*v, now.tag).context : nullptr, static_cast<uint32_t>(now.queued), flags & kNoSamples ? 0 : now.played};
}
int32_t SetFrequencyRatio(Voice* v, float times, uint32_t) { return number(times) ? v->times = times, sound_speed(v->voice, times), kOk : kBadCall; }
void GetFrequencyRatio(Voice* v, float* times) { *times = v->times; }
int32_t SetSourceSampleRate(Voice* v, uint32_t rate) { return sound_speed(v->voice, v->times * static_cast<float>(rate) / static_cast<float>(v->rate)), kOk; }

int32_t GetChannelMask(Voice*, uint32_t* mask) { return *mask = 3, kOk; }

#define VP_ENTRY(f) reinterpret_cast<void*>(&Ms<&f>::call)
#define VP_VOICE                                                                                                                             \
    VP_ENTRY(GetVoiceDetails), VP_ENTRY(SetOutputVoices), VP_ENTRY(SetEffectChain), VP_ENTRY(effect_switch), VP_ENTRY(effect_switch),        \
        VP_ENTRY(GetEffectState), VP_ENTRY(SetEffectParameters), VP_ENTRY(GetEffectParameters), VP_ENTRY(SetFilterParameters),               \
        VP_ENTRY(GetFilterParameters), VP_ENTRY(SetOutputFilterParameters), VP_ENTRY(GetOutputFilterParameters), VP_ENTRY(SetVolume),        \
        VP_ENTRY(GetVolume), VP_ENTRY(SetChannelVolumes), VP_ENTRY(GetChannelVolumes), VP_ENTRY(SetOutputMatrix), VP_ENTRY(GetOutputMatrix), \
        VP_ENTRY(DestroyVoice)
const Entry kSubmixTable[] = {VP_VOICE}, kMasterTable[] = {VP_VOICE, VP_ENTRY(GetChannelMask)};
const Entry kSourceTable[] = {VP_VOICE, VP_ENTRY(Start), VP_ENTRY(Stop), VP_ENTRY(SubmitSourceBuffer), VP_ENTRY(FlushSourceBuffers), VP_ENTRY(Discontinuity),
                              VP_ENTRY(ExitLoop), VP_ENTRY(GetState), VP_ENTRY(SetFrequencyRatio), VP_ENTRY(GetFrequencyRatio), VP_ENTRY(SetSourceSampleRate)};
static_assert(sizeof kSubmixTable == 19 * 8 && sizeof kSourceTable == 29 * 8 && sizeof kMasterTable == 20 * 8, "xaudio2.h");

int32_t add_voice(Engine* e, Voice::Kind kind, const Entry* table, uint32_t channels, uint32_t rate, uint32_t flags, const Sends* sends, Voice** out) {
    for (Voice*& slot : g_voices) {
        if (slot) continue;
        Voice* const v = static_cast<Voice*>(malloc(sizeof(Voice)));
        if (!v) return kNoMemory;
        memset(static_cast<void*>(v), 0, sizeof *v);
        v->table = table, v->kind = kind, v->engine = e, v->serial = ++g_serial, v->flags = flags, v->channels = channels, v->rate = rate;
        v->volume = v->times = v->sides[0] = v->sides[1] = 1.f, v->filter = {0, 1.f, 1.f};
        for (float& one : v->every) one = 1.f;
        slot = v;
        const int32_t result = kind == Voice::Master ? kOk : SetOutputVoices(v, sends);
        if (result) return DestroyVoice(v), result;
        return *out = v, kOk;
    }
    return kNoMemory;
}
int32_t QueryInterface(Engine* e, const uint32_t* id, void** out) {
    if (!out) return kBadPointer;
    const bool unknown = id && !id[0] && !id[1] && id[2] == 0xC0 && id[3] == 0x46000000, ours = id && (id[0] == 0x2B02E3CF || id[0] == 0x60D8DAC8);
    return unknown || ours ? *out = e, e->refs++, kOk : (*out = nullptr, kNoInterface);
}
uint32_t AddRef(Engine* e) { return ++e->refs; }
uint32_t Release(Engine* e) {
    if (--e->refs) return e->refs;
    for (Voice* v : g_voices)
        if (v && v->engine == e) DestroyVoice(v);
    return free(e), 0;
}
int32_t RegisterForCallbacks(Engine*, void*) { return kOk; }
void UnregisterForCallbacks(Engine*, void*) {}
int32_t CreateSourceVoice(Engine* e, Voice** out, const WaveFormat* format, uint32_t flags, float, const Callback* told, const Sends* sends, const Sends* effects) {
    SoundFormat f;
    if (!out || !format) return kBadCall;
    if (!wave_format(format, &f)) return logf("[pe] XAudio2: formato %u, %u bits, %u canales: no se entiende", format->tag, format->bits, format->channels), kUnsupported;
    Voice* v = nullptr;
    if (const int32_t result = add_voice(e, Voice::Source, kSourceTable, f.channels, f.rate, flags, sends, &v)) return result;
    v->frame_size = f.channels * (f.bits / 8u), v->told = told, v->voice = sound_open(f);
    if (!v->voice) return DestroyVoice(v), logf("[pe] XAudio2: no caben mas sonidos"), kNoMemory;
    if (told) sound_pump(&kPump);
    SetEffectChain(v, effects), apply_gain();
    return *out = v, kOk;
}
int32_t CreateSubmixVoice(Engine* e, Voice** out, uint32_t channels, uint32_t rate, uint32_t flags, uint32_t, const Sends* sends, const Sends* effects) {
    if (!out || !channels || channels > 8) return kBadCall;
    return SetEffectChain(nullptr, effects), add_voice(e, Voice::Submix, kSubmixTable, channels, rate, flags, sends, out);
}
int32_t CreateMasteringVoice(Engine* e, Voice** out, uint32_t, uint32_t rate, uint32_t flags, const wchar_t*, const Sends* effects, uint32_t) {
    if (!out) return kBadCall;
    if (!host_sound()) return kNoDevice;
    return SetEffectChain(nullptr, effects), add_voice(e, Voice::Master, kMasterTable, kOutChannels, rate ? rate : kSoundRate, flags, nullptr, out);
}
int32_t StartEngine(Engine* e) { return e->running = true, apply_run(), kOk; }
void StopEngine(Engine* e) { e->running = false, apply_run(); }
int32_t CommitChanges(Engine*, uint32_t) { return kOk; }
void GetPerformanceData(Engine*, void* out) { memset(out, 0, 14 * sizeof(uint32_t)); }
void SetDebugConfiguration(Engine*, const void*, void*) {}
const Entry kEngineTable[] = {VP_ENTRY(QueryInterface), VP_ENTRY(AddRef), VP_ENTRY(Release), VP_ENTRY(RegisterForCallbacks), VP_ENTRY(UnregisterForCallbacks),
                              VP_ENTRY(CreateSourceVoice), VP_ENTRY(CreateSubmixVoice), VP_ENTRY(CreateMasteringVoice), VP_ENTRY(StartEngine), VP_ENTRY(StopEngine),
                              VP_ENTRY(CommitChanges), VP_ENTRY(GetPerformanceData), VP_ENTRY(SetDebugConfiguration)};

int32_t XAudio2Create(Engine** out, uint32_t, uint32_t) {
    if (!out) return kBadPointer;
    Engine* const e = static_cast<Engine*>(malloc(sizeof(Engine)));
    if (!e) return *out = nullptr, kNoMemory;
    *e = {kEngineTable, 1, true};
    return *out = e, kOk;
}
int32_t XAudio2CreateWithVersionInfo(Engine** out, uint32_t flags, uint32_t cores, uint32_t) { return XAudio2Create(out, flags, cores); }

const Row kRows[] = {VP_ROW(XAudio2Create), VP_ROW(XAudio2CreateWithVersionInfo)};
const Table kTable = table_of(kRows);

}

const Table* xaudio_table() { return &kTable; }

}
}
