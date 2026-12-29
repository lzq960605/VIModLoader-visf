#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

void bc1_encode(const uint32_t px[16], uint32_t seen, uint8_t out[8]);
void bc1_decode(const uint8_t in[8], uint32_t px[16]);

}
}
