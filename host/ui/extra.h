#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

constexpr int kExtraMax = 2600;

struct ExtraGame {
    uint64_t draw_one, blocks, active;
    uint32_t stride, count_off;
};

void extra_install(const ExtraGame& game);
bool extra_ready();

void extra_frame();
void extra_begin();
void extra_take();
void extra_end();
int extra_count();

void extra_reset();

}
}
