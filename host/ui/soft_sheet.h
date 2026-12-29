#pragma once
#include <stdint.h>

#include "ui_natives.h"

namespace vp {
namespace ui {

void soft_sheet_install(SpriteTex tex);
uint8_t* soft_sheet_take(bool* lost);
void soft_sheet_let_go();
SpriteTex soft_sheet_texture();
uint32_t soft_sheet_side();
void soft_sheet_reset();

}
}
