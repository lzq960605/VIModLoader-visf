#include "reuse.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "half.h"

namespace convert {
namespace {

constexpr int kMiddle = 0x7FF, kStep = 16;

int reach(const Triangle* t, int n) {
    int top = 0, most = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t* const v = t[i].v;
        top = std::max({top, int{v[0]}, int{v[1]}, int{v[2]}});
        most = std::max(most, top - std::min({v[0], v[1], v[2]}));
    }
    return most;
}
bool in_order(const Triangle* t, int n, int vertices) {
    int top = -1;
    for (int i = 0; i < n; i++)
        for (const int c : t[i].v) {
            if (c > top + 1) return false;
            top = std::max(top, c);
        }
    return top + 1 == vertices;
}

struct Named {
    int nv, nt;
    uint16_t names[kMost];
    Triangle triangles[kMost];
};
void name(const Meshlet& m, Named* out) {
    uint8_t to[kMost];
    out->nv = 0, out->nt = m.nt;
    uint16_t order[kMost];
    for (int i = 0; i < m.nv; i++) order[i] = static_cast<uint16_t>(i);
    std::sort(order, order + m.nv, [&](int a, int b) { return m.vertices[a] < m.vertices[b]; });
    for (int i = 0; i < m.nv; i++) {
        const uint16_t v = m.vertices[order[i]];
        if (!out->nv || out->names[out->nv - 1] != v) out->names[out->nv++] = v;
        to[order[i]] = static_cast<uint8_t>(out->nv - 1);
    }
    for (int i = 0; i < m.nt; i++)
        for (int c = 0; c < 3; c++) out->triangles[i].v[c] = to[m.triangles[i].v[c]];
}

struct Slots { int16_t at[kMost]; };
void forget(Slots* s) { memset(s, 0xFF, sizeof *s); }

int placed(const Triangle& t, const Slots& slots, int count, uint8_t fresh[3], uint8_t spots[3]) {
    uint8_t each[3];
    int n = 0;
    for (const uint8_t v : t.v)
        if (std::find(each, each + n, v) == each + n) each[n++] = v;
    bool is_new[3] = {};
    int made = 0;
    for (int i = 0; i < n; i++) is_new[i] = slots.at[each[i]] < 0, made += is_new[i];
    for (;;) {
        int far = -1;
        for (int i = 0; i < n; i++)
            if (!is_new[i] && count + made - 1 - slots.at[each[i]] > kReach && (far < 0 || slots.at[each[i]] < slots.at[each[far]])) far = i;
        if (far < 0) break;
        is_new[far] = true, made++;
    }
    int k = 0;
    uint8_t at[3];
    for (int i = 0; i < n; i++) {
        at[i] = static_cast<uint8_t>(is_new[i] ? count + k : slots.at[each[i]]);
        if (is_new[i]) fresh[k++] = each[i];
    }
    if (spots)
        for (int c = 0; c < 3; c++) spots[c] = at[std::find(each, each + n, t.v[c]) - each];
    return made;
}

struct Set {
    uint64_t w[2];
    void add(int n) { w[n >> 6] |= uint64_t{1} << (n & 63); }
    void drop(int n) { w[n >> 6] &= ~(uint64_t{1} << (n & 63)); }
    int size() const { return __builtin_popcountll(w[0]) + __builtin_popcountll(w[1]); }
};

void walk(const Named& from, uint8_t order[kMost]) {
    Set around[kMost] = {}, left = {};
    for (int n = 0; n < from.nt; n++) {
        left.add(n);
        for (const int v : from.triangles[n].v) around[v].add(n);
    }
    Slots slots;
    forget(&slots);
    int count = 0;
    for (int done = 0; done < from.nt; done++) {
        const int first = left.w[0] ? __builtin_ctzll(left.w[0]) : 64 + __builtin_ctzll(left.w[1]);
        Set near = {};
        for (int v = 0; v < from.nv; v++)
            if (slots.at[v] >= 0 && count - slots.at[v] <= kReach) near.w[0] |= around[v].w[0], near.w[1] |= around[v].w[1];
        if (!near.w[0] && !near.w[1]) near.add(first);
        int best = -1, best_key = 0;
        uint8_t fresh[3];
        for (int half = 0; half < 2; half++)
            for (uint64_t w = near.w[half]; w; w &= w - 1) {
                const int n = half * 64 + __builtin_ctzll(w);
                const uint8_t* const v = from.triangles[n].v;
                const int key = placed(from.triangles[n], slots, count, fresh, nullptr) << 8 | std::min({around[v[0]].size(), around[v[1]].size(), around[v[2]].size()});
                if (best < 0 || key < best_key) best = n, best_key = key;
            }
        const int made = placed(from.triangles[best], slots, count, fresh, nullptr);
        for (int i = 0; i < made; i++) slots.at[fresh[i]] = static_cast<int16_t>(count++);
        left.drop(best);
        for (const int v : from.triangles[best].v) around[v].drop(best);
        order[done] = static_cast<uint8_t>(best);
    }
}

void packed(const uint32_t bounds[3], const Named& from, const uint8_t* order, int n, Meshlets* out) {
    Slots slots;
    const auto fresh_one = [&] {
        out->emplace_back();
        memcpy(out->back().bounds, bounds, sizeof out->back().bounds), out->back().nv = out->back().nt = 0;
        forget(&slots);
    };
    fresh_one();
    for (int i = 0; i < n; i++) {
        const Triangle& t = from.triangles[order[i]];
        uint8_t fresh[3], spots[3];
        int made = placed(t, slots, out->back().nv, fresh, spots);
        if (out->back().nv + made > kMost || out->back().nt == kMost) fresh_one(), made = placed(t, slots, 0, fresh, spots);
        Meshlet& m = out->back();
        for (int k = 0; k < made; k++) slots.at[fresh[k]] = static_cast<int16_t>(m.nv), m.vertices[m.nv++] = from.names[fresh[k]];
        memcpy(m.triangles[m.nt++].v, spots, 3);
    }
}
int vertices_of(const Meshlets& all) {
    int n = 0;
    for (const Meshlet& m : all) n += m.nv;
    return n;
}

bool repeated(const Meshlet& m, Meshlets* out) {
    for (int at = 0; at < 3 && m.nv < kMost; at++) {
        Meshlet extra = m;
        uint8_t* const last = extra.triangles[m.nt - 1].v;
        extra.vertices[extra.nv++] = m.vertices[last[at]], last[at] = static_cast<uint8_t>(m.nv);
        if (in_order(extra.triangles, extra.nt, extra.nv) && reach(extra.triangles, extra.nt) <= kReach) return out->assign(1, extra), true;
    }
    return false;
}
bool set_apart(const Meshlet& m, Meshlets* out) {
    Named from;
    name(m, &from);
    for (int n = 0; n < m.nt && m.nt > 1; n++) {
        uint8_t order[kMost];
        int k = 0;
        for (int i = 0; i < m.nt; i++) if (i != n) order[k++] = static_cast<uint8_t>(i);
        order[k] = static_cast<uint8_t>(n);
        out->clear();
        packed(m.bounds, from, order, k, out), packed(m.bounds, from, order + k, 1, out);
        if ((vertices_of(*out) - m.nv) % 2) return true;
    }
    return false;
}

struct Sphere { double centre[3], radius; };
Sphere sphere(const uint32_t b[3]) {
    const uint32_t raw[3] = {b[1], b[1] >> 12, b[2]};
    Sphere s;
    for (int k = 0; k < 3; k++) s.centre[k] = (static_cast<int>(raw[k] & 0xFFF) - kMiddle) / double{kStep};
    return s.radius = half_to_double(static_cast<uint16_t>(b[0] >> 16)), s;
}
double apart(const double a[3], const double b[3]) { return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
void around_both(const uint32_t a[3], const uint32_t b[3], uint32_t out[3]) {
    const Sphere one = sphere(a), two = sphere(b);
    int raw[3];
    double centre[3];
    for (int k = 0; k < 3; k++) raw[k] = static_cast<int>(nearbyint((one.centre[k] + two.centre[k]) / 2 * kStep)) + kMiddle, centre[k] = (raw[k] - kMiddle) / double{kStep};
    const double radius = std::max(apart(centre, one.centre) + one.radius, apart(centre, two.centre) + two.radius);
    uint16_t h = double_to_half(radius);
    if (half_to_double(h) < radius) h++;
    out[0] = uint32_t{h} << 16, out[1] = static_cast<uint32_t>(raw[0] | raw[1] << 12), out[2] = static_cast<uint32_t>(raw[2]);
}

struct Loose { int triangle; uint32_t bone; };
int free_corners(const Meshlet& m, const std::vector<uint32_t>& bones, Loose out[kMost]) {
    int uses[kMost] = {}, n = 0;
    for (int i = 0; i < m.nt; i++) for (const int c : m.triangles[i].v) uses[c]++;
    for (int i = 0; i < m.nt; i++) {
        const uint8_t* const v = m.triangles[i].v;
        const uint32_t bone = bones[m.vertices[v[0]]];
        if (bones[m.vertices[v[1]]] == bone && bones[m.vertices[v[2]]] == bone && uses[v[0]] == 1 && uses[v[1]] == 1 && uses[v[2]] == 1) out[n++] = {i, bone};
    }
    return n;
}
void swap_in(Meshlet* m, const uint8_t corners[3], const uint16_t vertices[3], const uint32_t bounds[3]) {
    for (int c = 0; c < 3; c++) m->vertices[corners[c]] = vertices[c];
    memcpy(m->bounds, bounds, sizeof m->bounds);
}
bool one_bone(const Meshlet& m, const std::vector<uint32_t>& bones) {
    for (int i = 1; i < m.nv; i++) if (bones[m.vertices[i]] != bones[m.vertices[0]]) return false;
    return true;
}

}

uint32_t only_bone(const Meshlet& m, const std::vector<uint32_t>& bones) { return one_bone(m, bones) ? bones[m.vertices[0]] : kMany; }

void fitted(const Meshlet& m, Meshlets* out) {
    if (in_order(m.triangles, m.nt, m.nv) && reach(m.triangles, m.nt) <= kReach) return out->push_back(m);
    Named from;
    name(m, &from);
    uint8_t same[kMost], other[kMost];
    for (int i = 0; i < m.nt; i++) same[i] = static_cast<uint8_t>(i);
    walk(from, other);
    Meshlets one, two;
    packed(m.bounds, from, same, m.nt, &one), packed(m.bounds, from, other, m.nt, &two);
    const bool first = one.size() != two.size() ? one.size() < two.size() : vertices_of(one) <= vertices_of(two);
    const Meshlets& best = first ? one : two;
    out->insert(out->end(), best.begin(), best.end());
}

bool evened(Meshlets* all) {
    if (vertices_of(*all) % 2 == 0) return true;
    Meshlets way;
    for (size_t k = 0; k < all->size(); k++) {
        if (!repeated((*all)[k], &way) && !set_apart((*all)[k], &way)) continue;
        (*all)[k] = way[0];
        all->insert(all->begin() + static_cast<ptrdiff_t>(k) + 1, way.begin() + 1, way.end());
        return true;
    }
    return false;
}

bool mixed(Meshlets* all, const std::vector<uint32_t>& bones) {
    Meshlets out = *all;
    for (size_t k = 0; k < out.size(); k++) {
        if (!one_bone(out[k], bones)) continue;
        Loose mine[kMost], theirs[kMost];
        if (!free_corners(out[k], bones, mine)) return false;
        const uint8_t* const corners = out[k].triangles[mine[0].triangle].v;
        double best = INFINITY;
        size_t with = 0;
        Meshlet pair[2];
        for (size_t j = 0; j < out.size(); j++) {
            const int n = j == k ? 0 : free_corners(out[j], bones, theirs);
            for (int i = 0; i < n; i++) {
                if (theirs[i].bone == mine[0].bone) continue;
                const uint8_t* const spots = out[j].triangles[theirs[i].triangle].v;
                uint16_t given[3], taken[3];
                for (int c = 0; c < 3; c++) given[c] = out[k].vertices[corners[c]], taken[c] = out[j].vertices[spots[c]];
                uint32_t bounds[3];
                around_both(out[k].bounds, out[j].bounds, bounds);
                Meshlet a = out[k], b = out[j];
                swap_in(&a, corners, taken, bounds), swap_in(&b, spots, given, bounds);
                if (one_bone(a, bones) || one_bone(b, bones)) continue;
                const double radius = sphere(bounds).radius;
                if (radius < best) best = radius, with = j, pair[0] = a, pair[1] = b;
                break;
            }
        }
        if (best == INFINITY) return false;
        out[k] = pair[0], out[with] = pair[1];
    }
    return *all = out, true;
}

}
