#pragma once
#include <stdint.h>

namespace vp {

using PadRead = int (*)(int handle, void* data);

void padgate_install(PadRead real);
int padgate_read(int handle, void* data);
void padgate_hide(uint32_t buttons);
void padgate_press(uint32_t buttons);
uint32_t padgate_hidden();
void padgate_reset();

}
