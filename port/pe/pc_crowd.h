#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

constexpr uint32_t kPcPedsNear = 0x4F8D270, kPcPedGrid = 0xAB72E08;
constexpr uint32_t kPcClosestPed = 0x4BEB910;

uint64_t pc_crowd_table();
uint64_t pc_crowd_call();

}
}
