#pragma once
#include <stdint.h>

namespace vp {

void keyask_asked(uint32_t vk);
void keyask_named(uint32_t vk);
void keyask_listened(bool someone);
void keyask_claimed(uint32_t vk);
uint16_t keyask_frame();
uint32_t keyask_extra(int slot);
int keyask_slot(uint32_t vk);
bool keyask_moves(uint32_t vk);
void keyask_name(uint32_t vk, char* out, uint32_t room);
void keyask_reset();

}
