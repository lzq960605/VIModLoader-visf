#pragma once
#include <string.h>

enum VpMode {
    VP_MODE_FULL = 0,
    VP_MODE_NOBODY = 1,
    VP_MODE_TICK = 2,
    VP_MODE_SINUI = 5,
    VP_MODE_ZEN = 6,
    VP_MODE_VACIO = 7,
    VP_MODE_INIT = 8,
    VP_MODE_RAW = 9,
    VP_MODE_ASM = 10,
    VP_MODE_LOOK = 11,
    VP_MODE_RESERVE = 12,
    VP_MODE_DATA = 13,
    VP_MODE_UNKNOWN = -1
};

static inline int vp_mode_has_frame_hook(int mode) { return mode == VP_MODE_FULL; }

static inline int vp_mode_from_text(const char* s) {
    static const struct { char name[8]; int mode; } kModes[] = {
        {"full", VP_MODE_FULL},   {"nobody", VP_MODE_NOBODY}, {"tick", VP_MODE_TICK},
        {"sinui", VP_MODE_SINUI}, {"zen", VP_MODE_ZEN},       {"vacio", VP_MODE_VACIO},
        {"init", VP_MODE_INIT},   {"raw", VP_MODE_RAW},       {"asm", VP_MODE_ASM},
        {"mira", VP_MODE_LOOK},   {"reserva", VP_MODE_RESERVE}, {"datos", VP_MODE_DATA},
    };
    size_t n = 0;
    while (s[n] && s[n] != '\n' && s[n] != '\r' && s[n] != ' ') n++;
    for (size_t i = 0; i < sizeof kModes / sizeof kModes[0]; i++)
        if (strlen(kModes[i].name) == n && memcmp(kModes[i].name, s, n) == 0) return kModes[i].mode;
    return VP_MODE_UNKNOWN;
}
