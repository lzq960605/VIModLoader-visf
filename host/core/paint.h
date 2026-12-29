#pragma once
#include <stdint.h>

namespace vp {

struct PaintGame {
    uint64_t native_id;
    uint64_t native_va;
    uint64_t item_catalog, colour_catalog;
    uint32_t link_type;
};
void paint_install(const PaintGame& game);
uint64_t paint_native(uint64_t id);

bool paint_colour(uint32_t item, uint32_t rgb[3]);
struct PaintStats { uint32_t answered, checked, wrong; };
PaintStats paint_stats();

}
