#pragma once
#include <stddef.h>
#include <stdint.h>

#include "assets.h"

namespace vp {
namespace ui {

constexpr int kMadeFirst = 1 << 20;
constexpr int kMadeMost = 64;
constexpr int kMadeWide = 512, kMadeHigh = 256, kMadeLargest = 8192;

void made_memory(void* (*take)(size_t));
int made_put(int id, const uint32_t* px, int w, int h);
struct Made { AssetEntry entry; uint16_t w, h; const uint8_t* body; uint32_t version; };
bool made_find(int id, Made* out);
void made_reset();

}
}
