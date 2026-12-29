#pragma once
#include <stddef.h>

namespace vp {

constexpr int kEventSubscribers = 16;
constexpr int kEventQueue = 16;
constexpr size_t kEventName = 64;
constexpr size_t kEventText = 256;

using EventHandler = void (*)(const char* name, const char* json, void* ctx);

int event_subscribe(const char* name, EventHandler h, void* ctx);
bool event_unsubscribe(int id);
bool event_emit(const char* name, const char* json);
void events_frame();
void events_reset();

}
