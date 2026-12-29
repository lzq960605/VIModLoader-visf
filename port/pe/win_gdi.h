#pragma once
#include <stdint.h>

#include "abi.h"

namespace vp {
namespace pe {

struct Bits { uint32_t* px; int w, h, stride; };

bool dc_bits(void* dc, Bits* out);
void input_note();
bool window_shift();
int window_mouse_button(int vk);
void input_hide_from_game();
bool input_waiting();
bool input_answered(uint32_t* ms);
bool window_has_focus();
bool window_in_charge();

const Table* window_table();
const Table* input_table();
const Table* gdi_table();
const Table* gdiplus_table();
const Table* gdiplus_text_table();

}
}
