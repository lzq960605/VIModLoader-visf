#pragma once
#include <stdint.h>

namespace vp {

struct CameraGame {
    uint64_t components;
    uint32_t key;
    uint64_t functions;
    uint32_t active;
};
void camera_install(const CameraGame& game);
bool camera_known();

constexpr uint32_t kCameraSize = 0x100;
constexpr uint32_t kCameraMode = 0x98;
constexpr uint32_t kCameraOnce = 0xA4;
constexpr uint32_t kCameraRequest = 0xA8;
constexpr int32_t kViewNone = -1, kViewThird = 0, kViewFirst = 2;

uint64_t camera_component(bool (*readable)(uint64_t at, uint64_t n));
bool camera_ask(uint64_t component, uint32_t field, int32_t was, int32_t view);

}
