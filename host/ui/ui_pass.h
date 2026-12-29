#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

struct PassGame { uint64_t scripts, ui; };

using TargetView = uint64_t (*)(int32_t id);

void ui_pass_install(const PassGame& game, TargetView view);
bool ui_pass_ready();
void ui_pass_repeat(int32_t id);
void ui_pass_reset();

}
}
