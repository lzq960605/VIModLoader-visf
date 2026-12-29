#pragma once
#include <stdint.h>

#include "font.h"
#include "ui_natives.h"

namespace vp {
namespace ui {

constexpr uint32_t kImageCellW = 160;
constexpr uint32_t kImageCellH = 92;
constexpr uint32_t kImageBytes = kImageCellW / 4 * (kImageCellH / 4) * 8;
constexpr int kPhotosPerSheet = 15;

struct ImagePart {
    SpriteTex tex;
    UvRect uv;
    float x, y, w, h;
    float opacity;
};

int image_open(const char* path);
int image_light(int id);
bool image_size(int id, uint16_t* w, uint16_t* h);

void images_sync(TexLookup lookup, SpriteTex tex);
bool image_part(int id, ImagePart* out);
bool image_ready(int id);
void image_prepare(int id);

struct ImageStats {
    uint64_t uploads;
    uint64_t failed;
    uint64_t reloads;
    uint64_t rejected;
};
ImageStats image_stats();
void images_reset();

}
}
