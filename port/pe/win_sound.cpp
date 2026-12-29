#include "win_sound.h"

#include "host_api.h"

namespace vp {
namespace pe {

bool wave_format(const WaveFormat* f, SoundFormat* out) {
    constexpr uint16_t kPcm = 1, kReal = 3, kExtensible = 0xFFFE;
    if (!f) return false;
    const uint16_t tag = f->tag == kExtensible && f->extra >= 22 ? f->sub_tag : f->tag;
    *out = {f->rate, f->channels, f->bits, tag == kReal};
    return (tag == kPcm || tag == kReal) && sound_format_ok(*out);
}
namespace {
VP_MS uint32_t pump_thread(void* arg) {
    const SoundPump* const p = static_cast<const SoundPump*>(arg);
    constexpr uint32_t kForever = ~0u;
    for (;;)
        if (thread_wait(p->ready, nullptr, kForever)) p->work();
}
}
void sound_pump(const SoundPump* pump) {
    static const SoundPump* running[4];
    for (const SoundPump*& r : running) {
        if (r == pump) return;
        if (r) continue;
        if (thread_create(&pump_thread, const_cast<SoundPump*>(pump))) r = pump;
        else logf("[pe] sonido: sin hilo para avisar al mod");
        return;
    }
}

namespace {

constexpr uint32_t kBadDevice = 2, kBadHandle32 = 5, kNoDriver = 6, kNoMemory = 7, kBadParameter = 11, kBadFormat = 32, kStillPlaying = 33, kUnprepared = 34;
constexpr uint32_t kDone = 1, kPrepared = 2, kLoopFirst = 4, kLoopLast = 8, kInQueue = 16;
constexpr uint32_t kQuery = 1, kHow = 0x70000, kWindow = 0x10000, kFunction = 0x30000, kEvent = 0x50000;
constexpr uint32_t kOpened = 0x3BB, kClosed = 0x3BC, kPlayed = 0x3BD;

struct WaveHeader {
    const uint8_t* data;
    uint32_t bytes, recorded;
    uint64_t user;
    uint32_t flags, loops;
    void *next, *reserved;
};
static_assert(sizeof(WaveHeader) == 48, "WAVEHDR");
struct WaveOut {
    int voice;
    uint32_t frame_size, how;
    uint64_t callback, instance;
    uint32_t volume;
};
WaveOut g_outs[16];

WaveOut* out_of(void* h) {
    for (WaveOut& o : g_outs)
        if (&o == h && o.voice) return &o;
    return nullptr;
}
void tell(const WaveOut& o, uint32_t what, void* header) {
    void* const h = const_cast<WaveOut*>(&o);
    if (o.how == kFunction) reinterpret_cast<MsFn<void, void*, uint32_t, uint64_t, uint64_t, uint64_t>>(o.callback)(h, what, o.instance, reinterpret_cast<uint64_t>(header), 0);
    void* const to = reinterpret_cast<void*>(o.callback);
    if (o.how == kEvent) reinterpret_cast<MsFn<int, void*>>(find_windows("SetEvent"))(to);
    if (o.how == kWindow) reinterpret_cast<MsFn<int, void*, uint32_t, uint64_t, int64_t>>(find_windows("PostMessageW"))(to, what, reinterpret_cast<uint64_t>(h), reinterpret_cast<int64_t>(header));
}
bool collect(WaveOut& o) {
    uint64_t tag;
    if (!sound_done(o.voice, &tag)) return false;
    WaveHeader* const h = reinterpret_cast<WaveHeader*>(tag);
    h->flags = (h->flags & ~kInQueue) | kDone;
    return tell(o, kPlayed, h), true;
}
bool any_played(void*) {
    for (const WaveOut& o : g_outs)
        if (o.voice && sound_waiting(o.voice)) return true;
    return false;
}
void pump_out() {
    for (WaveOut& o : g_outs)
        while (o.voice && collect(o)) {}
}
constexpr SoundPump kPump = {&any_played, &pump_out};

uint32_t waveOutOpen(void** out, uint32_t device, const WaveFormat* format, uint64_t callback, uint64_t instance, uint32_t flags) {
    SoundFormat f;
    if (device && device != ~0u) return kBadDevice;
    if (!wave_format(format, &f)) return kBadFormat;
    if (!host_sound()) return out ? *out = nullptr : nullptr, kNoDriver;
    if (flags & kQuery) return 0;
    if (!out) return kBadParameter;
    for (WaveOut& o : g_outs) {
        if (o.voice) continue;
        const int voice = sound_open(f);
        if (!voice) break;
        o = {voice, f.channels * (f.bits / 8u), flags & kHow, callback, instance, ~0u};
        *out = &o;
        sound_run(voice, true), sound_pump(&kPump), tell(o, kOpened, nullptr);
        return 0;
    }
    return *out = nullptr, kNoMemory;
}
uint32_t waveOutPrepareHeader(void* h, WaveHeader* header, uint32_t size) {
    if (!out_of(h)) return kBadHandle32;
    if (!header || size < sizeof *header - 8) return kBadParameter;
    return header->flags = (header->flags | kPrepared) & ~(kDone | kInQueue), 0;
}
uint32_t waveOutUnprepareHeader(void* h, WaveHeader* header, uint32_t) {
    if (!out_of(h)) return kBadHandle32;
    if (!header) return kBadParameter;
    if (header->flags & kInQueue) return kStillPlaying;
    return header->flags &= ~kPrepared, 0;
}
uint32_t waveOutWrite(void* h, WaveHeader* header, uint32_t) {
    WaveOut* const o = out_of(h);
    if (!o) return kBadHandle32;
    if (!header) return kBadParameter;
    if (!(header->flags & kPrepared)) return kUnprepared;
    if (header->flags & kInQueue) return kStillPlaying;
    SoundPart part = {};
    part.data = header->data, part.frames = header->bytes / o->frame_size, part.tag = reinterpret_cast<uint64_t>(header);
    const bool alone = (header->flags & (kLoopFirst | kLoopLast)) == (kLoopFirst | kLoopLast);
    if (alone && header->loops > 1) part.loops = header->loops - 1;
    if (!part.data) return kBadParameter;
    if (!part.frames) return header->flags |= kDone, tell(*o, kPlayed, header), 0;
    header->flags = (header->flags & ~kDone) | kInQueue;
    if (sound_queue(o->voice, part)) return 0;
    return header->flags &= ~kInQueue, kNoMemory;
}
uint32_t waveOutReset(void* h) {
    WaveOut* const o = out_of(h);
    if (!o) return kBadHandle32;
    sound_run(o->voice, false), sound_flush(o->voice);
    while (o->voice && collect(*o)) {}
    return sound_run(o->voice, true), 0;
}
uint32_t waveOutClose(void* h) {
    WaveOut* const o = out_of(h);
    SoundNow now;
    if (!o) return kBadHandle32;
    if (sound_now(o->voice, &now) && now.queued) return kStillPlaying;
    while (o->voice && collect(*o)) {}
    sound_close(o->voice), tell(*o, kClosed, nullptr);
    return *o = {}, 0;
}
uint32_t run_out(void* h, bool on) {
    WaveOut* const o = out_of(h);
    return o ? sound_run(o->voice, on), 0 : kBadHandle32;
}
uint32_t waveOutPause(void* h) { return run_out(h, false); }
uint32_t waveOutRestart(void* h) { return run_out(h, true); }
uint32_t waveOutSetVolume(void* h, uint32_t volume) {
    WaveOut* const o = out_of(h);
    if (!o) return kBadHandle32;
    o->volume = volume;
    return sound_volume(o->voice, static_cast<float>(volume & 0xFFFF) / 65535.f, static_cast<float>(volume >> 16) / 65535.f), 0;
}
uint32_t waveOutGetVolume(void* h, uint32_t* volume) {
    const WaveOut* const o = out_of(h);
    return !o ? kBadHandle32 : !volume ? kBadParameter : (*volume = o->volume, 0);
}
uint32_t waveOutGetNumDevs() { return host_sound() ? 1 : 0; }

constexpr uint32_t kAsync = 1, kMemory = 4, kLoop = 8, kNoStop = 16, kPurge = 0x40, kAlias = 0x10000, kResource = 0x40004;
int g_file, g_voice;

bool simple_playing() {
    SoundNow now;
    return sound_file_playing(g_file) || (g_voice && sound_now(g_voice, &now) && now.queued);
}
void simple_stop() {
    sound_file_stop(g_file), g_file = 0;
    if (g_voice) sound_close(g_voice), g_voice = 0;
}
int play_memory(const uint8_t* wav, bool loop) {
    SoundFormat f;
    SoundPart part = {};
    uint32_t size;
    memcpy(&size, wav + 4, sizeof size);
    if (!sound_wav(wav, size_t{size} + 8, &f, &part.data, &part.frames) || !(g_voice = sound_open(f))) return 0;
    part.loops = loop ? kSoundForever : 0;
    return sound_queue(g_voice, part), sound_run(g_voice, true), 1;
}
int PlaySoundW(const wchar_t* name, void*, uint32_t flags) {
    if (flags & kNoStop && simple_playing()) return 0;
    simple_stop();
    if (!name || flags & kPurge) return 1;
    if (!host_sound()) return 0;
    const bool loop = (flags & (kLoop | kAsync)) == (kLoop | kAsync);
    if (flags & kAlias || (flags & kResource) == kResource) {
        static bool told;
        if (!told) told = true, logf("[pe] PlaySound: pide un sonido de Windows, que aqui no hay");
        return 0;
    }
    if (!(flags & kMemory ? play_memory(reinterpret_cast<const uint8_t*>(name), loop) : (g_file = sound_file(name, loop)))) return 0;
    if (!(flags & kAsync)) thread_wait([](void*) { return !simple_playing(); }, nullptr, ~0u);
    return 1;
}
int PlaySoundA(const char* name, void* module, uint32_t flags) {
    wchar_t wide[kPathMax];
    if (!name || flags & kMemory || (flags & kResource) == kResource) return PlaySoundW(reinterpret_cast<const wchar_t*>(name), module, flags);
    return MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, kPathMax) > 0 && PlaySoundW(wide, module, flags);
}
int sndPlaySoundW(const wchar_t* name, uint32_t flags) { return PlaySoundW(name, nullptr, flags); }
int sndPlaySoundA(const char* name, uint32_t flags) { return PlaySoundA(name, nullptr, flags); }

const Row kRows[] = {
    VP_ROW(waveOutOpen), VP_ROW(waveOutPrepareHeader), VP_ROW(waveOutUnprepareHeader), VP_ROW(waveOutWrite), VP_ROW(waveOutReset), VP_ROW(waveOutClose),
    VP_ROW(waveOutPause), VP_ROW(waveOutRestart), VP_ROW(waveOutSetVolume), VP_ROW(waveOutGetVolume), VP_ROW(waveOutGetNumDevs),
    VP_ROW(PlaySoundW), VP_ROW(PlaySoundA), VP_ROW(sndPlaySoundW),
    VP_ROW(sndPlaySoundA),
};
const Table kTable = table_of(kRows);

}

const Table* sound_table() { return &kTable; }

}
}
