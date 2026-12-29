#include "compat.h"

#include <string.h>

#include "host_natives.h"
#include "keys.h"
#include "lights.h"
#include "pad.h"
#include "padgate.h"
#include "sheets.h"
#include "ui_natives.h"
#include "wake.h"

namespace vp {
namespace {

struct IconAlias { uint32_t missing, instead; };
constexpr IconAlias kIcons[] = {
    {ui::joaat("blip_safehouse"), ui::joaat("blip_house")},
};

constexpr uint32_t kActions = kPadArrows | kPadCross | kPadCircle | kPadSquare | kPadTriangle | kPadL1 | kPadR1 |
                              kPadL2 | kPadR2 | kPadL3 | kPadR3;

uint64_t id_of(const char* name) {
    const vp_host_nat* row = vp_host_native_by_name(name);
    return row ? row->id : 0;
}

}

void compat_args(uint64_t id, uint64_t* args, size_t argc) {
    lights_args(id, args, argc);
    wake_args(id, args, argc);
    static const uint64_t blip_sprite = id_of("SET_BLIP_SPRITE");
    static const uint64_t request_model = id_of("REQUEST_MODEL");
    static const uint64_t no_firing = id_of("DISABLE_PLAYER_FIRING");
    if (id == blip_sprite && argc >= 2) {
        for (const IconAlias& a : kIcons)
            if (static_cast<uint32_t>(args[1]) == a.missing) args[1] = a.instead;
    } else if (id == request_model && argc) {
        sheet_wanted(args[0]);
    } else if (id == no_firing && argc >= 2 && static_cast<uint32_t>(args[1]) != 0 && keys_mod_has_input()) {
        padgate_hide(kActions);
    }
}

}
