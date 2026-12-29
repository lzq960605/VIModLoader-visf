#pragma once
#include <stdint.h>

namespace vp {
namespace ui {

struct ScreenTables {
    uint64_t lock, take, release;
    uint64_t fixed_count, fixed;
    uint64_t by_model, by_entity;
    uint64_t single;
    uint64_t extra_count, extra;
};

struct PhoneTarget {
    int32_t id;
    uint16_t w, h;
    bool by_name;
};

struct PhoneView {
    uint32_t panel;
    float right, top, height;
};
extern "C" __attribute__((visibility("hidden"))) PhoneView vp_phone_view;

void phone_screen_install(const ScreenTables& t, void (*log)(const char*));
bool phone_screen_show(int layer);
uint64_t phone_screen_view(int32_t id);
void phone_screen_paint();
PhoneTarget phone_screen_find();
PhoneTarget phone_screen_last();
void phone_screen_reset();

}
}
