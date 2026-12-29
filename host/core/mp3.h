#pragma once
#include "minimp3/minimp3.h"
#include "sound.h"

namespace vp {

constexpr int kMp3Most = MINIMP3_MAX_SAMPLES_PER_FRAME / 2;

struct Mp3 {
    const uint8_t* data;
    size_t size;
    SoundFormat format;
    int layer;
    uint32_t skip, frames;
    uint32_t lost, missing;
};
bool mp3_open(const uint8_t* file, size_t size, Mp3* out);

struct Mp3Reader {
    mp3dec_t state;
    size_t at;
    uint32_t skipped, given, silent;
};
int mp3_read(const Mp3& m, Mp3Reader& r, int16_t* out);

}
