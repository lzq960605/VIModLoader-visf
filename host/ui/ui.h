#pragma once
#include <stdint.h>

#include "font.h"
#include "screen.h"
#include "ui_natives.h"

namespace vp {
namespace ui {

struct UiCaps {
    bool rect;
    bool text;
    bool feed;
    bool aspect;
    bool resolution;
    bool pad;
};
UiCaps ui_caps();

Backend native_backend();

void ui_set_rect_texture(SpriteTex t);
SpriteTex ui_rect_texture();
TexLookup ui_texture_lookup();
void ui_set_image_texture(SpriteTex t);
void ui_set_font(SpriteTex t, TexLookup lookup);

struct NativeBackendStats {
    uint64_t rects;
    uint64_t texts;
    uint64_t images;
    uint64_t skipped_rects;
    uint64_t skipped_texts;
};
NativeBackendStats native_backend_stats();

void ui_repaint();
void ui_set_late(bool on);
void ui_new_frame();
void ui_after_scripts();
void ui_paint_begin();
void ui_paint_elem(const Elem& e, ScreenSize size);

void ui_refresh_screen_size();

bool ui_start(const Backend* backend = nullptr);
void ui_stop();
bool ui_running();
void ui_frame();

void ui_reset();

}
}
