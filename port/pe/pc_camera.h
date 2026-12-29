#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

constexpr uint32_t kPcCameraSwitch = 0xAA00F0;
constexpr uint32_t kPcCameraUpdate = 0x42240E0;
constexpr uint32_t kPcCameraSite = 0x4224439;
constexpr uint32_t kPcCameraCall = 0x4224457;
constexpr uint32_t kPcCameraDone = 0x4224497;
constexpr uint32_t kPcCameraFunctions = 0x65B7D70;

void pc_camera_install(uint64_t image);
bool pc_camera_changed();
bool pc_camera_opens(uint64_t at, uint64_t n);
void pc_camera_frame();
void pc_camera_turn();

int pc_camera_mode();
int pc_camera_mode_set(int view);

}
}
