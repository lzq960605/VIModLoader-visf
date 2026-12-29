#include "body.h"

#include <algorithm>

namespace convert {
namespace {

constexpr uint64_t kIndexKind = uint64_t{0x1380} << 32 | 8 << 16 | 4;
constexpr uint32_t kForms = 0x104, kSizes = 0xD0, kPacked = 0x138, kLayout = 0x140;

struct Link { uint32_t to, at; };
bool operator<(const Link& a, const Link& b) { return a.to != b.to ? a.to < b.to : a.at < b.at; }

struct Range { const Link *first, *last; };
Range links_to(const std::vector<Link>& all, uint32_t to) {
    const auto low = std::lower_bound(all.begin(), all.end(), Link{to, 0});
    const Link *const first = all.data() + (low - all.begin()), *const end = all.data() + all.size(), *last = first;
    while (last != end && last->to == to) last++;
    return {first, last};
}

bool lanes_of(const Body& body, uint32_t vertex, Geometry* out) {
    const uint32_t at = body.follow(uint64_t{vertex} + 0x40);
    if (at == kNone || !body.holds(at, kLayout)) return false;
    const uint64_t packed = body.get<uint64_t>(at + kPacked);
    if (!(packed & 1)) return false;
    out->vertices = static_cast<uint32_t>(packed >> 10);
    for (uint32_t k = 0; k < kChannels; k++) out->lanes[k] = {body.get<uint32_t>(at + 4 * k), body.data[at + kSizes + k], body.data[at + kForms + k]};
    return true;
}

}

uint32_t Body::follow(uint64_t at, Kind kind) const {
    const uint64_t word = get<uint64_t>(at);
    const uint32_t to = static_cast<uint32_t>(word & kOffset);
    return word >> 28 == kind && to < (kind == kVirtual ? size : gfx) ? to : kNone;
}

bool Body::buffer(uint32_t object, Span* out) const {
    const uint32_t start = follow(uint64_t{object} + 0x18, kPhysical);
    const uint64_t bytes = uint64_t{get<uint32_t>(uint64_t{object} + 8)} * get<uint16_t>(uint64_t{object} + 12);
    if (start == kNone || start + bytes > gfx) return false;
    return *out = {start, static_cast<uint32_t>(bytes)}, true;
}

bool geometries(const Body& body, std::vector<Geometry>* out) {
    std::vector<Link> links;
    for (uint32_t at = 0; at + 8 <= body.size; at += 8) {
        const uint32_t to = body.follow(at);
        if (to != kNone) links.push_back({to, at});
    }
    std::sort(links.begin(), links.end());
    for (uint32_t index = 0; body.holds(uint64_t{index} + 0x20, 0); index += 8) {
        if (body.get<uint64_t>(index + 0x0C) != kIndexKind || body.follow(index + 0x18, kPhysical) == kNone) continue;
        const Range records = links_to(links, index);
        for (const Link* r = records.first; r != records.last; r++) {
            const Range owners = links_to(links, r->at);
            for (const Link* o = owners.first; o != owners.last; o++) {
                const uint32_t vertex = o->at >= 0x40 ? body.follow(o->at - 0x40 + 8) : kNone;
                Geometry g = {index, vertex, r->at, 0, {}};
                if (vertex != kNone && body.holds(vertex, 0x48) && lanes_of(body, vertex, &g)) out->push_back(g);
            }
        }
    }
    return !out->empty();
}

}
