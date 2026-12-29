#include <algorithm>
#include <map>
#include <memory>

#include "body.h"
#include "linear.h"

namespace convert {
namespace {

constexpr uint32_t kHead = 0x80, kHeadWords = 32, kSizeWord = 23, kAxesWord = 27, kScaleWord = 31, kBoneWord = 8, kCellWord = 17, kLaneWords = 18;
constexpr uint32_t kOwnForm = 0x8000;
constexpr double kOne = 65535, kExact = 0.001, kWrong = 0.003, kLargest = 3;
constexpr double kShare = 0.01;
constexpr int kSteps = 7, kLaps = 8;
constexpr size_t kLeast = 12;

struct Spot { double v[3]; };
struct Cell { uint16_t cell, in[3]; };
struct Mesh {
    uint32_t cells_at;
    std::vector<Spot> places;
    std::vector<uint16_t> bones;
    std::vector<Cell> cells;
};
struct Tally { uint32_t bone, n; };
struct Cage {
    uint32_t cell;
    std::vector<Tally> owners;
    std::vector<uint32_t> from, vertex;
    bool known;
    double corner[kEight][3], low[3], high[3];
    int piece;
};

void blend(const double in[3], double out[kEight]) {
    for (int c = 0; c < kEight; c++) out[c] = (c & 4 ? in[0] : 1 - in[0]) * (c & 2 ? in[1] : 1 - in[1]) * (c & 1 ? in[2] : 1 - in[2]);
}
double off_by(const double corner[kEight][3], const double in[3], const double place[3]) {
    double w[kEight], sum = 0;
    blend(in, w);
    for (int k = 0; k < 3; k++) {
        double at = 0;
        for (int c = 0; c < kEight; c++) at += w[c] * corner[c][k];
        sum += (at - place[k]) * (at - place[k]);
    }
    return sqrt(sum);
}
void inside_of(const Cell& c, double out[3]) { for (int k = 0; k < 3; k++) out[k] = c.in[k] / kOne; }

bool mesh_at(const Body& body, uint32_t at, Mesh* out) {
    const uint8_t* const p = body.physical(at);
    const uint64_t room = body.gfx - at;
    uint32_t starts[kLaneWords], n = 0;
    for (uint32_t k = 0; k < kLaneWords; k++) if (const uint32_t w = load<uint32_t>(p + 4 * k)) starts[n++] = w >> 7;
    std::sort(starts, starts + n);
    const uint32_t bone_word = load<uint32_t>(p + 4 * kBoneWord), bones = bone_word >> 7, cells = load<uint32_t>(p + 4 * kCellWord) >> 7;
    if (n < 2 || !bones || !cells || starts[1] < kHead) return false;
    const uint32_t count = (starts[1] - kHead) / 8, *const after = std::upper_bound(starts, starts + n, bones);
    uint32_t size, bytes;
    switch (bone_word & 0x7F) {
        case 74: size = 8, bytes = 2; break;
        case 37: size = 4, bytes = 1; break;
        case 12: size = 16, bytes = 4; break;
        default: {
            const bool last = after == starts + n, wide = !last && *after - bones >= 2 * count;
            size = last || wide ? 2 : 1, bytes = wide ? 2 : 1;
        }
    }
    if (!count || cells + uint64_t{8} * count > room || bones + uint64_t{size} * count > room || kHead + uint64_t{8} * count > room) return false;
    static constexpr int kOrders[3][3] = {{2, 1, 0}, {1, 2, 0}, {0, 1, 2}};
    const uint32_t axes = load<uint32_t>(p + 4 * kAxesWord);
    if (axes > 2) return false;
    double from[3], step[3];
    for (int k = 0; k < 3; k++) from[k] = load<float>(p + 0x60 + 4 * k), step[k] = load<float>(p + 0x70 + 4 * k);
    out->cells_at = at + cells;
    out->places.resize(count), out->bones.resize(count), out->cells.resize(count);
    memcpy(out->cells.data(), p + cells, sizeof(Cell) * count);
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *const r = p + kHead + 8 * i, *const b = p + bones + size * i;
        const uint32_t grid[3] = {uint32_t{r[0]} | uint32_t{r[2]} << 8 | uint32_t{r[3]} << 16, uint32_t{r[1]} | uint32_t{r[4]} << 8 | uint32_t{r[5]} << 16, uint32_t{r[6]} | uint32_t{r[7]} << 8};
        for (int k = 0; k < 3; k++) { const int a = kOrders[axes][k]; out->places[i].v[k] = grid[a] * step[a] + from[a]; }
        out->bones[i] = static_cast<uint16_t>((bytes == 1 ? *b : bytes == 2 ? load<uint16_t>(b) : load<uint32_t>(b)) & 0xFFF);
    }
    return true;
}

std::vector<uint32_t> heads(const Body& body) {
    std::vector<uint32_t> out;
    const uint8_t* const p = body.physical(0);
    for (uint64_t at = 0; at + 4 * kHeadWords <= body.gfx; at += 4)
        if (load<uint32_t>(p + at + 4 * kSizeWord) == 0x200 && load<uint32_t>(p + at + 4 * kScaleWord) == 0x40800000 && load<uint32_t>(p + at + 4 * kAxesWord) < 3 && (load<uint32_t>(p + at) & 0xFFF) == 0x42)
            out.push_back(static_cast<uint32_t>(at));
    return out;
}

double middle(std::vector<double>* v) {
    const size_t half = v->size() / 2;
    std::nth_element(v->begin(), v->begin() + static_cast<ptrdiff_t>(half), v->end());
    const double high = (*v)[half];
    return v->size() % 2 ? high : (high + *std::max_element(v->begin(), v->begin() + static_cast<ptrdiff_t>(half))) / 2;
}

void find_corners(const std::vector<Mesh>& stock, Cage* cage) {
    const size_t n = cage->vertex.size();
    std::vector<Row> weights(n);
    std::vector<const double*> places(n);
    std::vector<uint8_t> keep(n, 1);
    std::vector<double> off(n), kept;
    for (size_t i = 0; i < n; i++) {
        const Mesh& m = stock[cage->from[i]];
        double in[3];
        inside_of(m.cells[cage->vertex[i]], in), blend(in, weights[i].v);
        places[i] = m.places[cage->vertex[i]].v;
    }
    for (int lap = 0; lap < kLaps; lap++) {
        Least least;
        for (size_t i = 0; i < n; i++) if (keep[i]) least.add(weights[i].v, places[i]);
        if (static_cast<size_t>(least.rows) < kLeast) return;
        const bool enough = least.solve(cage->corner);
        double most = 0;
        kept.clear();
        for (size_t i = 0; i < n; i++) {
            double sum = 0;
            for (int k = 0; k < 3; k++) {
                double at = 0;
                for (int c = 0; c < kEight; c++) at += weights[i].v[c] * cage->corner[c][k];
                sum += (at - places[i][k]) * (at - places[i][k]);
            }
            off[i] = sqrt(sum);
            if (keep[i]) kept.push_back(off[i]), most = std::max(most, off[i]);
        }
        const double half = middle(&kept);
        if (enough && half < kExact / 4 && most < kExact) {
            cage->known = true;
            for (int k = 0; k < 3; k++) {
                cage->low[k] = cage->high[k] = cage->corner[0][k];
                for (int c = 1; c < kEight; c++) cage->low[k] = std::min(cage->low[k], cage->corner[c][k]), cage->high[k] = std::max(cage->high[k], cage->corner[c][k]);
                if (cage->high[k] - cage->low[k] > kLargest) cage->known = false;
            }
            return;
        }
        for (size_t i = 0; i < n; i++) keep[i] = off[i] <= std::max(half * 2, kExact / 10);
    }
}

double solved(const Cage& cage, const double place[3], double in[3]) {
    in[0] = in[1] = in[2] = 0.5;
    for (int step = 0; step < kSteps; step++) {
        double miss[3] = {place[0], place[1], place[2]}, slope[3][3] = {};
        for (int c = 0; c < kEight; c++) {
            const double a = c & 4 ? in[0] : 1 - in[0], b = c & 2 ? in[1] : 1 - in[1], d = c & 1 ? in[2] : 1 - in[2];
            const double w = a * b * d, by[3] = {c & 4 ? b * d : -b * d, c & 2 ? a * d : -a * d, c & 1 ? a * b : -a * b};
            for (int x = 0; x < 3; x++) {
                miss[x] -= w * cage.corner[c][x];
                for (int k = 0; k < 3; k++) slope[x][k] += by[k] * cage.corner[c][x];
            }
        }
        double square[3][3], right[3], move[3];
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) square[i][j] = slope[0][i] * slope[0][j] + slope[1][i] * slope[1][j] + slope[2][i] * slope[2][j] + (i == j ? 1e-9 : 0);
            right[i] = slope[0][i] * miss[0] + slope[1][i] * miss[1] + slope[2][i] * miss[2];
        }
        solve3(square, right, move);
        for (int k = 0; k < 3; k++) in[k] = std::min(std::max(in[k] + move[k], 0.0), 1.0);
    }
    return off_by(cage.corner, in, place);
}

struct Part { std::vector<uint32_t> bones; std::vector<const Cage*> cages; };
bool share(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) { return std::any_of(a.begin(), a.end(), [&](uint32_t x) { return std::find(b.begin(), b.end(), x) != b.end(); }); }

std::vector<Part> parts(const std::vector<std::unique_ptr<Cage>>& cages) {
    std::vector<Part> groups;
    for (const auto& cage : cages) {
        if (!cage->known) continue;
        double total = 0;
        for (const Tally& t : cage->owners) total += t.n;
        Part one;
        for (const Tally& t : cage->owners) if (t.n > kShare * total) one.bones.push_back(t.bone);
        one.cages.push_back(cage.get());
        std::vector<Part> rest;
        const std::vector<uint32_t> own = one.bones;
        for (Part& g : groups) {
            if (!share(g.bones, own)) { rest.push_back(std::move(g)); continue; }
            for (const uint32_t b : g.bones) if (std::find(one.bones.begin(), one.bones.end(), b) == one.bones.end()) one.bones.push_back(b);
            one.cages.insert(one.cages.end(), g.cages.begin(), g.cages.end());
        }
        groups.swap(rest), groups.push_back(std::move(one));
    }
    return groups;
}

uint32_t name_of(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) h += static_cast<uint8_t>(*s), h += h << 10, h ^= h >> 6;
    return h += h << 3, h ^= h >> 11, h + (h << 15);
}
Why pieces(const Body& body, std::vector<int>* out) {
    static constexpr const char* kLids[] = {"door_dside_f", "door_dside_r", "door_pside_f", "door_pside_r", "bonnet", "boot"};
    const uint32_t drawable = body.follow(0x18), skeleton = drawable == kNone ? kNone : body.follow(uint64_t{drawable} + 0x18);
    if (skeleton == kNone) return nullptr;
    const uint32_t table = body.follow(uint64_t{skeleton} + 0x38), parents = body.follow(uint64_t{skeleton} + 0x40), count = body.get<uint16_t>(uint64_t{skeleton} + 0x6C);
    if (table == kNone || parents == kNone) return nullptr;
    if (!body.holds(table, 64 * count) || !body.holds(parents, 2 * count)) return "el esqueleto se sale de su seccion";
    const auto parent = [&](uint32_t k) { return int{body.get<int16_t>(parents + 2 * k)}; };
    for (uint32_t k = 0; k < count; k++) if (parent(k) >= static_cast<int>(k)) return "un hueso va antes que su padre";
    out->assign(count, 0);
    int number = 0;
    for (const char* const lid : kLids) {
        uint32_t root = 0;
        while (root < count && body.get<uint32_t>(table + 64 * root + 0x3C) != name_of(lid)) root++;
        if (root == count) continue;
        std::vector<bool> dragged(count);
        dragged[root] = true, number++;
        for (uint32_t k = root + 1; k < count; k++) dragged[k] = parent(k) >= 0 && dragged[static_cast<uint32_t>(parent(k))];
        for (uint32_t k = 0; k < count; k++) if (dragged[k]) (*out)[k] = number;
    }
    return nullptr;
}
int piece_of(const std::vector<int>& piece, uint32_t bone) { return bone < piece.size() ? piece[bone] : 0; }
int carried(const Cage& cage, const std::vector<int>& piece) {
    uint32_t most[8] = {};
    int seen[8], n = 0;
    for (const Tally& t : cage.owners) {
        const int p = piece_of(piece, t.bone);
        if (std::find(seen, seen + n, p) == seen + n) seen[n++] = p;
        most[p] += t.n;
    }
    int best = seen[0];
    for (int i = 1; i < n; i++) if (most[seen[i]] > most[best]) best = seen[i];
    return best;
}

struct Cages {
    std::vector<std::unique_ptr<Cage>> all;
    std::vector<Cage*> by_cell = std::vector<Cage*>(kOwnForm, nullptr);
    std::vector<Part> groups;
    std::vector<int> piece;
};

uint32_t refit(const Mesh& mesh, const Cages& cages, std::vector<Cell>* out) {
    struct Bad { uint32_t bone, vertex; double best; };
    std::vector<Bad> bad;
    for (uint32_t i = 0; i < mesh.cells.size(); i++) {
        const Cell& c = mesh.cells[i];
        const Cage* const cage = c.cell < kOwnForm ? cages.by_cell[c.cell] : nullptr;
        if (!cage || !cage->known) continue;
        double in[3];
        inside_of(c, in);
        const double off = off_by(cage->corner, in, mesh.places[i].v);
        if (off > kWrong) bad.push_back({mesh.bones[i], i, off});
    }
    std::sort(bad.begin(), bad.end(), [](const Bad& a, const Bad& b) { return a.bone != b.bone ? a.bone < b.bone : a.vertex < b.vertex; });
    uint32_t changed = 0;
    for (size_t first = 0, end; first < bad.size(); first = end) {
        const uint32_t bone = bad[first].bone;
        for (end = first; end < bad.size() && bad[end].bone == bone;) end++;
        std::vector<const Cage*> room;
        for (const Part& p : cages.groups) if (std::find(p.bones.begin(), p.bones.end(), bone) != p.bones.end()) room = p.cages;
        if (room.empty()) {
            for (size_t i = first; i < end; i++) room.push_back(cages.by_cell[mesh.cells[bad[i].vertex].cell]);
            std::sort(room.begin(), room.end(), [](const Cage* a, const Cage* b) { return a->cell < b->cell; });
            room.erase(std::unique(room.begin(), room.end()), room.end());
        }
        if (!cages.piece.empty()) room.erase(std::remove_if(room.begin(), room.end(), [&](const Cage* c) { return c->piece != piece_of(cages.piece, bone); }), room.end());
        for (size_t i = first; i < end; i++) {
            const double* const place = mesh.places[bad[i].vertex].v;
            Cell& to = (*out)[bad[i].vertex];
            for (const Cage* const cage : room) {
                double sum = 0, in[3];
                for (int k = 0; k < 3; k++) { const double d = std::max({cage->low[k] - place[k], place[k] - cage->high[k], 0.0}); sum += d * d; }
                if (!(sqrt(sum) < bad[i].best - kExact / 10)) continue;
                const double miss = solved(*cage, place, in);
                if (!(miss < bad[i].best - kExact / 10)) continue;
                bad[i].best = miss, to.cell = static_cast<uint16_t>(cage->cell);
                for (int k = 0; k < 3; k++) to.in[k] = static_cast<uint16_t>(nearbyint(in[k] * kOne));
            }
            changed += !!memcmp(&to, &mesh.cells[bad[i].vertex], sizeof to);
        }
    }
    return changed;
}

}

Why cages(Bytes& data, uint32_t sysinfo, uint32_t gfxinfo, uint32_t* moved) {
    const Body body(data, sysinfo, gfxinfo);
    *moved = 0;
    std::vector<Geometry> all;
    if (!body.whole() || !geometries(body, &all)) return "no se encuentra ninguna geometria";
    std::vector<uint32_t> used;
    for (const Geometry& g : all) {
        Span span;
        if (!body.buffer(g.vertex, &span)) return "bufer fuera de la seccion fisica";
        used.push_back(span.start);
    }
    std::sort(used.begin(), used.end()), used.erase(std::unique(used.begin(), used.end()), used.end());
    std::vector<Mesh> stock, ours;
    for (const uint32_t at : heads(body)) {
        Mesh m;
        if (mesh_at(body, at, &m)) (std::binary_search(used.begin(), used.end(), at) ? ours : stock).push_back(std::move(m));
    }
    Cages cages;
    for (uint32_t k = 0; k < stock.size(); k++) {
        const Mesh& m = stock[k];
        std::vector<uint32_t> fresh;
        for (const Cell& c : m.cells) if (c.cell < kOwnForm && !cages.by_cell[c.cell]) {
            cages.by_cell[c.cell] = new Cage(), cages.by_cell[c.cell]->cell = c.cell, fresh.push_back(c.cell);
        }
        std::sort(fresh.begin(), fresh.end());
        for (const uint32_t c : fresh) cages.all.emplace_back(cages.by_cell[c]);
        for (uint32_t i = 0; i < m.cells.size(); i++) {
            if (m.cells[i].cell >= kOwnForm) continue;
            Cage& cage = *cages.by_cell[m.cells[i].cell];
            cage.from.push_back(k), cage.vertex.push_back(i);
            const auto own = std::find_if(cage.owners.begin(), cage.owners.end(), [&](const Tally& t) { return t.bone == m.bones[i]; });
            if (own == cage.owners.end()) cage.owners.push_back({m.bones[i], 1});
            else own->n++;
        }
    }
    if (Why why = pieces(body, &cages.piece)) return why;
    bool any = false;
    for (const auto& cage : cages.all) {
        find_corners(stock, cage.get()), any = any || cage->known;
        if (!cages.piece.empty()) cage->piece = carried(*cage, cages.piece);
    }
    if (!any) return nullptr;
    cages.groups = parts(cages.all);
    for (const Mesh& m : ours) {
        std::vector<Cell> made = m.cells;
        *moved += refit(m, cages, &made);
        memcpy(body.physical(m.cells_at), made.data(), made.size() * sizeof(Cell));
    }
    return nullptr;
}

Why model(Bytes& body, uint32_t sysinfo, uint32_t gfxinfo, Changed* out) {
    *out = {gfxinfo, 0, 0};
    if (Why why = meshes(body, sysinfo, &out->gfxinfo, &out->meshes)) return why;
    return cages(body, sysinfo, out->gfxinfo, &out->vertices);
}

}
