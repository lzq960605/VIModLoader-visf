#pragma once
#include <stddef.h>
#include <stdint.h>

#include "mask.h"

namespace vp {
namespace ui {

constexpr size_t kMaxElems = 2216;
constexpr size_t kTextMax = 112;

struct Rgba {
    uint8_t r, g, b, a;
};

enum class Kind : uint8_t { Rect, Text, Image };

struct Elem {
    Kind kind;
    int8_t layer;
    uint16_t seq;
    float x, y, w, h;
    float turn;
    Rgba colour;
    float scale;
    uint8_t font;
    bool centre;
    int image;
    bool cut;
    Box clip;
    char text[kTextMax];
};

struct ScreenSize {
    uint32_t w, h;
};
constexpr ScreenSize kDefaultSize = {1920, 1080};

struct PxRect {
    float x, y, w, h;
};
PxRect to_px(const Elem& e, ScreenSize s);

struct Backend {
    void (*begin)(ScreenSize size, uint64_t frame, void* user);
    void (*elem)(const Elem& e, ScreenSize size, void* user);
    void (*list)(const Elem* const* e, size_t n, ScreenSize size, void* user);
    void (*end)(void* user);
    void* user;
};

void screen_set_backend(const Backend* b);
void screen_set_size(ScreenSize s);
ScreenSize screen_size();

void screen_begin();
bool rect(float x, float y, float w, float h, Rgba c, int layer = 0, float turn = 0.f);
bool text(const char* s, float x, float y, float scale, Rgba c, int layer = 0,
          uint8_t font = 0, bool centre = false);
bool image(int id, float x, float y, float w, float h, Rgba c, int layer = 0);
void screen_clip(const Box* clip);
bool outline(float x, float y, float w, float h, float thick_px, Rgba c, int layer = 0);
bool screen_submit();
void screen_flush();
void screen_set_repaint(bool on);
void screen_repaint();

struct ScreenStats {
    uint64_t built;
    uint64_t flushed;
    uint64_t overwritten;
    uint64_t dropped;
    uint64_t refused;
    uint64_t no_backend;
    uint64_t queue_full;
    size_t last_count;
};
ScreenStats screen_stats();
size_t screen_building_count();

void screen_reset();

}
}
