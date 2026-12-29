#pragma once
#include <stdint.h>

#include "ui_natives.h"

namespace vp {
namespace ui {

constexpr int kPictures = 32;
constexpr int kIconSide = 128, kIconsPerRow = 4, kIconCells = kIconsPerRow * kIconsPerRow;

struct PictureCrop { uint16_t x, y, w, h; };
struct Picture {
    SpriteTex tex;
    PictureCrop crop;
};

PictureCrop picture_cell(int cell);
bool picture_set(uint64_t name, const Picture& picture);
bool picture_find(uint64_t name, Picture* out);
bool picture_remove(uint64_t name);
void pictures_clear();

}
}
