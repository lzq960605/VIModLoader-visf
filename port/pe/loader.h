#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace pe {
int load_mods(uint8_t* room, size_t size);
void load_vise();
void load_page_plugins();
}
}
