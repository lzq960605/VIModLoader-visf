#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

void bc7_encode(const uint32_t px[16], uint8_t out[16]);
void bc7_decode(const uint8_t in[16], uint32_t px[16]);

}
}
