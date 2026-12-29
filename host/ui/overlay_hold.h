#pragma once
#include <stddef.h>
#include <stdint.h>

#include "screen.h"

namespace vp {
namespace ui {

constexpr size_t kOverlayMax = 2200;
constexpr uint32_t kHoldMs = 350;

struct Item {
    Kind kind;
    int8_t owner;
    uint8_t align;
    uint8_t mask;
    uint16_t next;
    int image;
    float x, y, w, h;
    float turn;
    uint32_t rgba;
    char text[kTextMax];
};
struct List {
    Item items[kOverlayMax];
    size_t count;
};

void hold_slow(List& shown, uint32_t now_ms);
void hold_reset();

}
}
