#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ui_natives.h"

extern "C" uint32_t vp_app_icons;

namespace vp {
namespace ui {

constexpr int kAppIconSide = 128, kAppIconMost = 16;
constexpr uint32_t kAppIconBytes = kAppIconSide * kAppIconSide;
constexpr uint64_t kGreyIcon = 0x7F76'BAFA'77B6'7264ull;

struct PictureGame { uint64_t store, txd; };

void app_icons_install(const PictureGame& game, SpriteTex sheet, void (*log)(const char*));
void app_icons_memory(void* (*take)(size_t), void (*give)(void*));
uint64_t app_icon_add(const uint8_t blocks[kAppIconBytes]);
bool app_icons_ready();
bool app_icons_any();
void app_icons_frame(bool phone_out);

struct AppIconStats { uint32_t asked, given, grey; uint64_t writes; };
AppIconStats app_icons_stats();
void app_icons_reset();

}
}
