#pragma once
#include "convert.h"

namespace convert {

constexpr int kReach = 28;
constexpr int kMost = 128;
constexpr uint32_t kMany = 0xFFFF;

struct Triangle { uint8_t v[3]; };
struct Meshlet {
    uint32_t bounds[3];
    int nv, nt;
    uint16_t vertices[kMost];
    Triangle triangles[kMost];
};
using Meshlets = std::vector<Meshlet>;

void fitted(const Meshlet& m, Meshlets* out);
bool evened(Meshlets* all);
bool mixed(Meshlets* all, const std::vector<uint32_t>& bones);
uint32_t only_bone(const Meshlet& m, const std::vector<uint32_t>& bones);

}
