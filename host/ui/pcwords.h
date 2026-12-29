#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

struct PcWord { const char* text; size_t gone; };
PcWord pcword_at(const char* s, size_t at, bool symbols);

const char* pcword_exact(const char* s, bool symbols);
constexpr uint32_t kPcUndo = 1, kPcRedo = 2;
const char* pcword_shortcut(const char* s);
uint32_t pcword_shortcuts();

}
