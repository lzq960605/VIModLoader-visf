#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

enum class Typed : uint8_t { Running, Done, Cancelled };
struct Keyboard {
    bool (*open)();
    Typed (*poll)();
    const uint16_t* (*text)();
};
using TypeKey = void (*)(uint32_t vk, bool up);
struct TypingInput {
    uint32_t fresh;
    bool listens;
    bool held_panel;
};
void typing_set(const Keyboard& keyboard);
bool typing_frame(const TypingInput& in, TypeKey key);
int typing_text(uint32_t vk, char* out, int cap);
bool typing_open();
bool typing_down(uint32_t vk);
void typing_combo(uint32_t vk, TypeKey key);
void typing_reset();

}
