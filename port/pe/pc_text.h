#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

constexpr uint32_t kTextGiver = 0x18, kPcTextSlot = 3, kPs5TextSlot = 8;

void text_push(uint64_t arg);
uint64_t* text_call();
struct TextStats { uint64_t lent, refused; };
TextStats text_stats();

}
}
