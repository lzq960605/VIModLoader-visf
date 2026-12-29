#include <math.h>

#include "../../host/core/mp3.h"
#include "../../host/core/sound.h"
#include "../rt/vfs.h"
#include "vicehook.h"
#include "win_files.h"
#include "win_sound.h"

namespace vp {
namespace pe {
namespace {

constexpr size_t kMostFile = 32u << 20, kKeepFile = 1u << 20;
constexpr int kSounds = 256, kFiles = 64;
constexpr uint32_t kSteps = 2, kStepsATurn = 6;
constexpr int kBlocks = 48;

struct File {
    char path[kVfsName];
    uint64_t size, time;
    char* bytes;
    SoundFormat format;
    const uint8_t* data;
    uint32_t frames, used;
    Mp3 mp3;
    bool told;
    int users;
    enum { None, Wanted, Ready, Bad } state;
};
File g_files[kFiles];
uint32_t g_turn;

void drop(File& f) { free(f.bytes), memset(static_cast<void*>(&f), 0, sizeof f); }
File* file_for(const char* path, const VfsStat& now) {
    File *empty = nullptr, *oldest = nullptr;
    for (File& f : g_files) {
        if (f.state && f.size == now.size && f.time == now.time && !strcmp(f.path, path)) return f.used = ++g_turn, &f;
        if (!f.state) empty = empty ? empty : &f;
        else if (!f.users && f.state != File::Wanted && (!oldest || f.used < oldest->used)) oldest = &f;
    }
    if (!empty && oldest) drop(*oldest), empty = oldest;
    if (!empty) return nullptr;
    snprintf(empty->path, sizeof empty->path, "%s", path);
    empty->size = now.size, empty->time = now.time, empty->used = ++g_turn, empty->state = File::Wanted;
    return empty;
}
void let_go(File* f) {
    if (--f->users <= 0 && (f->state == File::Bad || (f->state == File::Ready && f->size > kKeepFile))) drop(*f);
}
bool understand(File& f, size_t size) {
    const uint8_t* const p = reinterpret_cast<uint8_t*>(f.bytes);
    if (sound_wav(p, size, &f.format, &f.data, &f.frames)) return true;
    if (!mp3_open(p, size, &f.mp3)) return false;
    f.format = f.mp3.format, f.frames = f.mp3.frames;
    if (f.mp3.lost) logf("[pe] sonido %s: MP3 roto, %u bytes no son sonido y se saltan", f.path, f.mp3.lost);
    if (f.mp3.missing) logf("[pe] sonido %s: MP3 cortado, faltan %u ms", f.path, static_cast<uint32_t>(f.mp3.missing * 1000ull / f.format.rate));
    return true;
}
void load(File& f) {
    char path[kVfsName];
    memcpy(path, f.path, sizeof path);
    size_t size = 0;
    f.bytes = f.size <= kMostFile ? vfs_load(path, &size) : nullptr;
    const char* const why = f.size > kMostFile ? "pasa de 32 MB" : !f.bytes ? "no se pudo leer" : understand(f, size) ? nullptr : "no es un WAV ni un MP3 que se entienda";
    f.state = why ? File::Bad : File::Ready;
    if (!why) return;
    logf("[pe] sonido %s: %s", f.path, why);
    free(f.bytes), f.bytes = nullptr;
}

struct Stream {
    Mp3Reader reader;
    uint32_t blocks, next;
    uint32_t had, steps;
    bool ended;
    int16_t* samples;
};
constexpr uint32_t kBlock = kSteps * kMp3Most;
Stream* new_stream(const File& f, bool loop) {
    const uint32_t need = f.frames / kBlock + 2, blocks = loop || need > kBlocks ? kBlocks : need;
    Stream* const s = static_cast<Stream*>(malloc(sizeof(Stream) + size_t{blocks} * kBlock * f.format.channels * sizeof(int16_t)));
    if (!s) return nullptr;
    memset(static_cast<void*>(s), 0, sizeof *s);
    return s->blocks = blocks, s->samples = reinterpret_cast<int16_t*>(s + 1), s;
}

struct Sound {
    int id, voice;
    File* file;
    Stream* stream;
    float volume, heard, range;
    uint64_t played;
    bool placed, loop, over;
    Vec3 at;
};
Sound g_sounds[kSounds];
int g_next;
const char* g_error = "";
bool g_worker;

Sound* sound_of(int id) {
    if (id > 0)
        for (Sound& s : g_sounds)
            if (s.id == id) return &s;
    return nullptr;
}
float clamp(float v) { return v > 0.f ? v < 1.f ? v : 1.f : 0.f; }
void close(Sound& s) {
    if (s.voice) sound_close(s.voice);
    free(s.stream);
    if (s.file) let_go(s.file);
    s = {};
}
void finish(Sound& s, uint64_t played) {
    if (s.voice) sound_close(s.voice);
    free(s.stream);
    if (s.file) let_go(s.file);
    s.voice = 0, s.file = nullptr, s.stream = nullptr, s.over = true, s.played = played;
}
void fill(Sound& s) {
    Stream& t = *s.stream;
    File& f = *s.file;
    const uint32_t channels = f.format.channels;
    SoundNow now;
    for (uint64_t tag; sound_done(s.voice, &tag);) {}
    for (uint32_t turn = 0; turn < kStepsATurn && !t.ended && sound_now(s.voice, &now) && static_cast<uint32_t>(now.queued) < t.blocks;) {
        int16_t* const block = t.samples + size_t{t.next} * kBlock * channels;
        while (t.steps < kSteps && turn < kStepsATurn && !t.ended) {
            int got = mp3_read(f.mp3, t.reader, block + t.had * channels);
            if (!got && t.reader.silent && !f.told) f.told = true, logf("[pe] sonido %s: MP3 roto, %u ms no se entienden y van en silencio", f.path, static_cast<uint32_t>(t.reader.silent * 1000ull / f.format.rate));
            if (!got && s.loop && t.reader.given) {
                memset(static_cast<void*>(&t.reader), 0, sizeof t.reader);
                got = mp3_read(f.mp3, t.reader, block + t.had * channels);
            }
            t.ended = !got, t.had += static_cast<uint32_t>(got), t.steps++, turn++;
        }
        if (t.steps < kSteps && !t.ended) return;
        SoundPart part = {};
        part.data = reinterpret_cast<const uint8_t*>(block), part.frames = t.had;
        if (t.had) sound_queue(s.voice, part), t.next = (t.next + 1) % t.blocks;
        t.had = t.steps = 0;
    }
}
void begin(Sound& s) {
    File& f = *s.file;
    s.voice = f.state == File::Ready ? sound_open(f.format) : 0;
    if (!s.voice) return finish(s, 0);
    sound_volume(s.voice, s.heard, s.heard);
    if (f.data) {
        SoundPart part = {};
        part.data = f.data, part.frames = f.frames, part.loops = s.loop ? kSoundForever : 0;
        sound_queue(s.voice, part);
    } else {
        if (!(s.stream = new_stream(f, s.loop))) return logf("[pe] sonido %s: no hay memoria para descomprimirlo", f.path), finish(s, 0);
        fill(s);
    }
    sound_run(s.voice, true);
}
void worker() {
    constexpr uint32_t kRest = 15;
    for (;;) {
        for (File& f : g_files)
            if (f.state == File::Wanted) load(f);
        for (Sound& s : g_sounds)
            if (s.stream) fill(s);
            else if (s.id && !s.voice && !s.over && s.file->state >= File::Ready) begin(s);
        host_wait(kRest);
    }
}

int fail(const char* why) { return g_error = why, 0; }
int start(const wchar_t* path, float volume, int loop, const Vec3* at, float range) {
    g_error = "";
    char local[kVfsName];
    VfsStat there;
    if (!path || !*path) return fail("no file named");
    if (!local_path(path, local, sizeof local) || !vfs_stat(local, &there)) return fail("no such file");
    if (at && !(range > 0.f)) return fail("the range must be above 0");
    if (!host_sound()) return fail("no sound device");
    Sound* s = nullptr;
    for (Sound& one : g_sounds)
        if (!one.id && !s) s = &one;
    for (Sound& one : g_sounds)
        if (!s || (s->id && one.over && (!s->over || one.id < s->id))) s = one.over ? &one : s;
    File* const file = s ? file_for(local, there) : nullptr;
    if (!file) return fail("too many sounds");
    if (!g_worker && !(g_worker = host_start_script(&worker, true))) return fail("no thread to decode it");
    file->users++;
    if (s->id) close(*s);
    *s = {++g_next, 0, file, nullptr, clamp(volume), 0.f, range, 0, at != nullptr, loop != 0, false, at ? *at : Vec3{}};
    s->heard = at ? 0.f : s->volume;
    return s->id;
}
int play(const wchar_t* path, float volume, int loop) { return start(path, volume, loop, nullptr, 0.f); }
int play_at(const wchar_t* path, Vec3 at, float range, float volume, int loop) { return start(path, volume, loop, &at, range); }
int error(char* out, int cap) { return give_text(g_error, out, cap); }
int stop(int id) {
    Sound* const s = sound_of(id);
    return s ? close(*s), 1 : 0;
}
int set_volume(int id, float volume) {
    Sound* const s = sound_of(id);
    if (!s) return 0;
    s->volume = clamp(volume);
    if (!s->placed) s->heard = s->volume, sound_volume(s->voice, s->heard, s->heard);
    return 1;
}
int move(int id, Vec3 to) {
    Sound* const s = sound_of(id);
    return s && s->placed ? s->at = to, 1 : 0;
}
int playing(int id) {
    const Sound* const s = sound_of(id);
    return s ? !s->over : -1;
}
int state(int id, uint64_t* samples, float* volume) {
    const Sound* const s = sound_of(id);
    if (!s) return 0;
    SoundNow now = {0, s->played, 0};
    if (s->voice) sound_now(s->voice, &now);
    if (samples) *samples = now.played;
    if (volume) *volume = s->heard;
    return 1;
}

void every_frame() {
    constexpr uint64_t kCamera = 0xF467A691A6ACDFDFull;
    host_sound_frame();
    bool asked = false;
    float eye[3] = {};
    for (Sound& s : g_sounds) {
        SoundNow now;
        if (!s.id) continue;
        if (s.voice && sound_now(s.voice, &now) && !now.queued && (!s.stream || s.stream->ended)) finish(s, now.played);
        if (!s.placed || s.over) continue;
        if (!asked) asked = true, memcpy(eye, ask(kCamera), sizeof eye);
        const float x = eye[0] - s.at.x, y = eye[1] - s.at.y, z = eye[2] - s.at.z, far = sqrtf(x * x + y * y + z * z);
        s.heard = far < s.range ? s.volume * (1.f - far / s.range) : 0.f;
        if (s.voice) sound_volume(s.voice, s.heard, s.heard);
    }
}

const Row kRows[] = {
    VP_ROW_AS("audioPlay", play), VP_ROW_AS("audioPlayAt", play_at), VP_ROW_AS("audioStop", stop), VP_ROW_AS("audioMove", move),
    VP_ROW_AS("audioVolume", set_volume), VP_ROW_AS("audioPlaying", playing), VP_ROW_AS("audioState", state), VP_ROW_AS("audioError", error),
};
bool can(const char*) { return host_sound(); }
}

int sound_file(const wchar_t* path, bool loop) { return play(path, 1.f, loop); }
bool sound_file_playing(int id) { return playing(id) == 1; }
void sound_file_stop(int id) { stop(id); }
const Family kSoundFamily = {table_of(kRows), &can, &every_frame};

}
}
