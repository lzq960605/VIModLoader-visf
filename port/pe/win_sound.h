#pragma once
#include "../../host/core/sound.h"
#include "win.h"

namespace vp {
namespace pe {

#pragma pack(push, 1)
struct WaveFormat {
    uint16_t tag, channels;
    uint32_t rate, bytes_per_second;
    uint16_t block, bits, extra;
    uint16_t valid_bits;
    uint32_t mask;
    uint16_t sub_tag;
};
#pragma pack(pop)
bool wave_format(const WaveFormat* f, SoundFormat* out);

struct SoundPump { bool (*ready)(void*); void (*work)(); };
void sound_pump(const SoundPump* pump);

int sound_file(const wchar_t* path, bool loop);
bool sound_file_playing(int id);
void sound_file_stop(int id);

const Table* sound_table();
const Table* xaudio_table();

}
}
