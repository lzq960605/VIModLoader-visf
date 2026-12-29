#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace ui {

constexpr size_t kNotifyQueue = 4;
constexpr size_t kNotifyTextMax = 200;
constexpr uint32_t kToastMs = 3000;

bool notify(const char* text);
void notify_frame();
void notify_set_text_enabled(bool on);

struct NotifyState {
    bool showing;
    uint32_t ms_left;
    const char* text;
    size_t queued;
};
NotifyState notify_state();

struct NotifyStats {
    uint64_t shown_toast;
    uint64_t dropped;
};
NotifyStats notify_stats();

void notify_reset();

}
}

extern "C" void vp_impl_showNotification(void* utf8);
