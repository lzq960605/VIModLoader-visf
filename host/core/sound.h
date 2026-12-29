#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

constexpr int kSoundRate = 48000, kSoundVoices = 128, kSoundQueue = 64;
constexpr uint32_t kSoundForever = ~0u;

struct SoundFormat { uint32_t rate; uint16_t channels, bits; bool real; };
struct SoundPart {
    const uint8_t* data;
    uint32_t first, frames;
    uint32_t loop_first, loop_frames;
    uint32_t loops;
    uint64_t tag;
    bool last;
};
struct SoundNow { int queued; uint64_t played; uint64_t tag; };

bool sound_format_ok(const SoundFormat& f);
int sound_open(const SoundFormat& f);
void sound_close(int voice);
bool sound_queue(int voice, const SoundPart& part);
void sound_run(int voice, bool on);
void sound_volume(int voice, float left, float right);
struct SoundGain { float to_left[2], to_right[2]; };
void sound_gain(int voice, const SoundGain& gain);
struct SoundFilter { int kind; float cut, width; };
void sound_filter(int voice, const SoundFilter& f);
void sound_speed(int voice, float times);
bool sound_now(int voice, SoundNow* out);
bool sound_done(int voice, uint64_t* tag);
bool sound_waiting(int voice);
void sound_flush(int voice);
void sound_exit_loop(int voice);

bool sound_mix(int16_t* out, int frames);

bool sound_wav(const uint8_t* file, size_t size, SoundFormat* format, const uint8_t** data, uint32_t* frames);

}
