#include <algorithm>
#include <map>

#include "body.h"
#include "reuse.h"

namespace convert {
namespace {

constexpr uint32_t kHasWords = 1u << 31, kHasBones = 1u << 30, kOneBone = 1u << 29;
constexpr uint32_t kRecordBones = 1u << 31, kRigid = 1u << 7;
constexpr uint32_t kBounds = 0xFFFF0000;
constexpr int kHighVertex = 14, kHighTriangle = 15, kTagShift = 21;
constexpr uint32_t kMostListed = 1 << 17, kTagMask = 0x7FF;
constexpr uint32_t kMapPointer = 8, kMapHead = 16, kMapEntry = 8, kMapGfx = 9;

using Words = std::vector<uint32_t>;
using Bones = std::vector<uint32_t>;

uint32_t bone_count(const Body& body) {
    const uint32_t drawable = body.follow(0x18), skeleton = drawable == kNone ? kNone : body.follow(uint64_t{drawable} + 0x18);
    return skeleton == kNone ? 0 : body.get<uint16_t>(uint64_t{skeleton} + 0x6C);
}

Why vertex_bones(const Body& body, const Geometry& g, Bones* out) {
    out->clear();
    const Lane &joints = g.lanes[kJoints], &weights = g.lanes[kWeights];
    if (!joints.form) return nullptr;
    struct Form { uint8_t form; int count, bytes; uint32_t mask; };
    static constexpr Form kForms[] = {{0x3E, 1, 1, 0xFF}, {0x39, 1, 2, 0xFFFF}, {0x0C, 4, 2, 0xFFFF}, {0x1E, 4, 1, 0xFF}, {0x03, 4, 4, 0xFFF}};
    const Form* const f = std::find_if(std::begin(kForms), std::end(kForms), [&](const Form& one) { return one.form == joints.form; });
    if (f == std::end(kForms) || f->count * f->bytes != joints.size) return "indices de hueso en forma desconocida";
    if (f->count > 1 && !weights.form) return "varios huesos por vertice y ningun peso";
    Span span;
    if (!body.buffer(g.vertex, &span)) return "bufer fuera de la seccion fisica";
    if (uint64_t{joints.offset} + uint64_t{joints.size} * g.vertices > span.size || (f->count > 1 && uint64_t{weights.offset} + uint64_t{4} * g.vertices > span.size))
        return "los huesos se salen de su bufer";
    const uint8_t *at = body.physical(span.start) + joints.offset, *weight = body.physical(span.start) + weights.offset;
    out->resize(g.vertices);
    for (uint32_t& bone : *out) {
        if (f->count == 1) {
            bone = f->bytes == 1 ? *at : load<uint16_t>(at);
        } else {
            uint32_t only = kNone;
            for (int k = 0; k < 4; k++) {
                if (!weight[k]) continue;
                const uint32_t one = (f->bytes == 1 ? at[k] : f->bytes == 2 ? load<uint16_t>(at + 2 * k) : load<uint32_t>(at + 4 * k)) & f->mask;
                only = only == kNone || only == one ? one : kMany;
                if (only == kMany) break;
            }
            bone = only == kNone ? kMany : only;
            weight += 4;
        }
        at += joints.size;
    }
    return nullptr;
}

Why unpacked(const uint32_t* words, uint32_t n, uint32_t vertices, Meshlets* out) {
    if (n < 3 || !(words[0] & kHasWords)) return "la lista de trozos no empieza por su cabecera";
    const uint32_t meshlets = words[0] & 0xFFFF, tris = words[1], listed = words[2];
    const uint64_t first_tri = 3 + uint64_t{4} * meshlets, first_vert = first_tri + tris;
    if (first_vert + (uint64_t{listed} + 1) / 2 > n) return "la lista de trozos es mas corta de lo que dice";
    const uint8_t* const names = reinterpret_cast<const uint8_t*>(words + first_vert);
    uint32_t tri = 0, vert = 0;
    out->reserve(meshlets + 16);
    for (uint32_t k = 0; k < meshlets; k++) {
        const uint32_t *const row = words + 3 + 4 * k, counts = row[0], nv = (counts & 0x7F) + 1, nt = (counts >> 7 & 0x7F) + 1;
        if ((counts & ~kBounds & ~0x3FFFu) != (vert >> 16 << kHighVertex | tri >> 16 << kHighTriangle) || row[1] != ((vert & 0xFFFF) | tri << 16) || tri + nt > tris || vert + nv > listed)
            return "un trozo no empieza donde acaba el anterior";
        out->emplace_back();
        Meshlet& m = out->back();
        m.bounds[0] = counts & kBounds, m.bounds[1] = row[2], m.bounds[2] = row[3], m.nv = static_cast<int>(nv), m.nt = static_cast<int>(nt);
        for (uint32_t i = 0; i < nv; i++) {
            m.vertices[i] = load<uint16_t>(names + 2 * (vert + i));
            if (m.vertices[i] >= vertices) return "la lista nombra un vertice que no existe";
        }
        for (uint32_t i = 0; i < nt; i++) {
            const uint32_t w = words[first_tri + tri + i];
            for (int c = 0; c < 3; c++)
                if ((m.triangles[i].v[c] = w >> 7 * c & 0x7F) >= nv) return "un triangulo usa un vertice que no es de su trozo";
        }
        tri += nt, vert += nv;
    }
    return tri == tris && vert == listed ? nullptr : "los trozos no suman lo que dice la cabecera";
}

Why meshlet_bones(uint32_t head, const Meshlets& all, const Bones& bones, Bones* out) {
    out->clear();
    if (bones.empty() && !(head & kOneBone)) return "ni los vertices ni la cabecera dicen el hueso";
    for (const Meshlet& m : all) out->push_back(bones.empty() ? head >> 17 & 0xFFF : only_bone(m, bones));
    return nullptr;
}
bool all_equal(const Bones& b) { return std::adjacent_find(b.begin(), b.end(), [](uint32_t x, uint32_t y) { return x != y; }) == b.end(); }

void halves(const std::vector<uint16_t>& from, Words* out) {
    for (size_t i = 0; i < from.size(); i += 2) out->push_back(from[i] | (i + 1 < from.size() ? uint32_t{from[i + 1]} << 16 : 0));
}

Why mended(const uint32_t* words, uint32_t n, uint32_t vertices, const Bones& bones, uint32_t limit, Words* out) {
    Meshlets were, all;
    if (Why why = unpacked(words, n, vertices, &were)) return why;
    all.reserve(were.size() + were.size() / 4 + 8);
    for (const Meshlet& m : were) fitted(m, &all);
    const uint32_t head = words[0];
    Bones stated;
    if (head & kHasBones) {
        if (!evened(&all) && !bones.empty()) {
            if (Why why = meshlet_bones(head, all, bones, &stated)) return why;
            if (!all_equal(stated)) mixed(&all, bones);
        }
        if (Why why = meshlet_bones(head, all, bones, &stated)) return why;
    }
    if (all.size() > 0xFFFF) return "demasiados trozos";
    uint32_t listed = 0, corners = 0;
    for (const Meshlet& m : all) listed += static_cast<uint32_t>(m.nv), corners += static_cast<uint32_t>(m.nt);
    if (std::max(listed, corners) > kMostListed) return "la lista de vertices o de triangulos no cabe en 17 bits";
    for (const uint32_t b : stated) if (b != kMany && b >= limit) return "un trozo va a un hueso que no existe";
    if (listed % 2 && !all_equal(stated)) return "no hay forma de que los vertices sean pares";

    out->clear(), out->reserve(3 + 4 * all.size() + corners + listed / 2 + all.size() / 2 + 8);
    out->push_back((head & ~0xFFFFu) | static_cast<uint32_t>(all.size())), out->push_back(corners), out->push_back(listed);
    uint32_t vert = 0, tri = 0;
    for (const Meshlet& m : all) {
        const uint32_t high = vert >> 16 << kHighVertex | tri >> 16 << kHighTriangle;
        out->push_back(m.bounds[0] | high | static_cast<uint32_t>(m.nv - 1) | static_cast<uint32_t>(m.nt - 1) << 7);
        out->push_back((vert & 0xFFFF) | tri << 16), out->push_back(m.bounds[1]), out->push_back(m.bounds[2]);
        vert += static_cast<uint32_t>(m.nv), tri += static_cast<uint32_t>(m.nt);
    }
    std::vector<uint16_t> names;
    names.reserve(listed + 1);
    for (size_t k = 0; k < all.size(); k++) {
        const Meshlet& m = all[k];
        for (int i = 0; i < m.nt; i++) out->push_back(m.triangles[i].v[0] | m.triangles[i].v[1] << 7 | m.triangles[i].v[2] << 14 | (static_cast<uint32_t>(k) & kTagMask) << kTagShift);
        names.insert(names.end(), m.vertices, m.vertices + m.nv);
    }
    if (listed % 2) names.push_back(static_cast<uint16_t>(stated.empty() ? 0 : stated[0]));
    halves(names, out);
    names.assign(stated.begin(), stated.end());
    halves(names, out);
    out->resize((out->size() + 3) & ~size_t{3});
    return nullptr;
}

struct Record { uint16_t meshlets, triangles; uint32_t stated; };
struct Placed { Span span; uint32_t owner; };

Why relaid(const Body& body, const std::map<uint32_t, Words>& fresh, std::vector<uint32_t> vertex_buffers, const std::map<uint32_t, Record>& records, uint32_t* lacks) {
    std::vector<Placed> spans;
    std::sort(vertex_buffers.begin(), vertex_buffers.end());
    vertex_buffers.erase(std::unique(vertex_buffers.begin(), vertex_buffers.end()), vertex_buffers.end());
    for (const auto& one : fresh) vertex_buffers.push_back(one.first);
    for (const uint32_t owner : vertex_buffers) {
        Placed p = {{}, owner};
        if (!body.buffer(owner, &p.span)) return "bufer fuera de la seccion fisica";
        spans.push_back(p);
    }
    std::sort(spans.begin(), spans.end(), [](const Placed& a, const Placed& b) { return a.span.start != b.span.start ? a.span.start < b.span.start : a.span.size < b.span.size; });
    const uint32_t first = spans[0].span.start;
    const auto blank = [&](uint32_t from, uint32_t to) { return std::all_of(body.data.begin() + body.size + from, body.data.begin() + body.size + to, [](uint8_t b) { return !b; }); };
    uint32_t end = first;
    uint64_t at = first;
    std::vector<uint32_t> starts;
    for (const Placed& p : spans) {
        if (p.span.start < end || !blank(end, p.span.start)) return "hay algo mas entre los buferes de las mallas";
        end = p.span.start + p.span.size;
        const auto made = fresh.find(p.owner);
        const uint64_t size = made == fresh.end() ? p.span.size : made->second.size() * 4;
        uint64_t to = (at + 15) & ~uint64_t{15};
        if (to < body.cut && body.cut < to + size) to = body.cut;
        starts.push_back(static_cast<uint32_t>(to)), at = to + size;
    }
    if (!blank(end, body.gfx)) return "hay algo mas detras de las mallas";
    if (at > body.gfx) return *lacks = static_cast<uint32_t>(at - body.gfx), "falta hueco para las mallas";
    for (const auto& one : records) {
        uint8_t* const to = &body.data[one.first + 8];
        store(to, one.second.meshlets), store(to + 2, one.second.triangles), store(to + 4, one.second.stated);
    }
    const size_t n = spans.size();
    const auto shift = [&](size_t i) { if (!fresh.count(spans[i].owner)) memmove(body.data.data() + body.size + starts[i], body.data.data() + body.size + spans[i].span.start, spans[i].span.size); };
    for (size_t i = 0; i < n; i++) if (starts[i] < spans[i].span.start) shift(i);
    for (size_t i = n; i-- > 0;) if (starts[i] > spans[i].span.start) shift(i);
    uint32_t done = first;
    for (size_t i = 0; i < n; i++) {
        const auto made = fresh.find(spans[i].owner);
        const uint32_t size = made == fresh.end() ? spans[i].span.size : static_cast<uint32_t>(made->second.size() * 4);
        std::fill(body.data.begin() + body.size + done, body.data.begin() + body.size + std::max(done, starts[i]), 0);
        done = std::max(done, starts[i] + size);
        store(&body.data[spans[i].owner + 0x18], uint64_t{kPhysical} << 28 | starts[i]);
        if (made == fresh.end()) continue;
        store(&body.data[spans[i].owner + 8], static_cast<uint32_t>(made->second.size()));
        memcpy(body.data.data() + body.size + starts[i], made->second.data(), size);
    }
    std::fill(body.data.begin() + body.size + done, body.data.end(), 0);
    return nullptr;
}

uint32_t pieces(uint32_t size) { return !!(size & kFirstPiece) + !!(size & ~kFirstPiece); }

Why grow(Bytes* data, uint32_t sysinfo, uint32_t gfxinfo, uint32_t extra) {
    const Body body(*data, sysinfo, gfxinfo);
    const uint32_t at = body.follow(kMapPointer), size = body.gfx + extra;
    uint8_t expected[kMapHead] = {};
    expected[8] = static_cast<uint8_t>(pieces(body.size)), expected[kMapGfx] = static_cast<uint8_t>(pieces(body.gfx));
    if (at == kNone || !body.holds(at, kMapHead) || memcmp(&(*data)[at], expected, sizeof expected)) return "el mapa de bloques no cuadra con la cabecera";
    if (pieces(size) != pieces(body.gfx)) {
        const uint32_t end = at + kMapHead + kMapEntry * (pieces(body.size) + pieces(size));
        bool free = end <= body.size;
        for (uint32_t i = at + kMapHead; free && i < end; i++) free = !(*data)[i];
        for (uint32_t i = 0; free && i + 8 <= body.size; i += 8) {
            const uint64_t word = body.get<uint64_t>(i);
            free = word >> 28 != kVirtual || (word & kOffset) <= at || (word & kOffset) >= end;
        }
        if (!free) return "el mapa de bloques no tiene sitio para otro trozo";
        (*data)[at + kMapGfx] = static_cast<uint8_t>(pieces(size));
    }
    return data->reserve(data->size() + extra), data->resize(data->size() + extra), nullptr;
}

}

Why meshes(Bytes& data, uint32_t sysinfo, uint32_t* gfxinfo, uint32_t* changed) {
    std::map<uint32_t, Words> fresh;
    std::map<uint32_t, Record> records;
    std::vector<uint32_t> vertex_buffers;
    {
        const Body body(data, sysinfo, *gfxinfo);
        if (!body.whole()) return "el cuerpo no mide lo que dicen sus secciones";
        const uint32_t limit = bone_count(body);
        if (!limit) return "el fragmento no lleva esqueleto";
        std::vector<Geometry> all;
        if (!geometries(body, &all)) return "no se encuentra ninguna geometria";
        *changed = 0;
        for (const Geometry& g : all) {
            Span span;
            if (!body.buffer(g.index, &span)) return "bufer fuera de la seccion fisica";
            Words words(span.size / 4), made;
            memcpy(words.data(), body.physical(span.start), words.size() * 4);
            const uint16_t meshlets = body.get<uint16_t>(g.record + 8), triangles = body.get<uint16_t>(g.record + 10);
            const uint32_t stated = body.get<uint32_t>(g.record + 12);
            if (words.size() < 3 || meshlets != (words[0] & 0xFFFF) || triangles != (words[1] & 0xFFFF) || (stated >> 8 & 0x7FFFFF) != words[2]) return "el registro de trozos no cuadra con la lista";
            Bones bones;
            if (Why why = vertex_bones(body, g, &bones)) return why;
            for (const uint32_t b : bones) if (b != kMany && b >= limit) return "un vertice va a un hueso que no existe";
            if (Why why = mended(words.data(), static_cast<uint32_t>(words.size()), g.vertices, bones, limit, &made)) return why;
            const auto before = fresh.find(g.index);
            if (before != fresh.end() && before->second != made) return "dos geometrias comparten una lista y piden huesos distintos";
            const uint32_t marks = (words[0] & kHasBones ? kRecordBones : 0) | (g.lanes[kWeights].form ? 0 : kRigid);
            const Record record = {static_cast<uint16_t>(made[0]), static_cast<uint16_t>(made[1]), made[2] << 8 | (stated & (kRigid - 1)) | marks};
            *changed += before == fresh.end() && (made != words || record.meshlets != meshlets || record.triangles != triangles || record.stated != stated);
            records[g.record] = record, vertex_buffers.push_back(g.vertex);
            if (before == fresh.end()) fresh.emplace(g.index, std::move(made));
        }
    }
    const uint32_t from = *gfxinfo;
    for (uint32_t extra = 0, lacks = 0;; lacks = 0) {
        *gfxinfo = from + extra;
        const Why why = relaid(Body(data, sysinfo, *gfxinfo), fresh, vertex_buffers, records, &lacks);
        if (!lacks) return why;
        const uint32_t more = (lacks + 15) & ~15u;
        if (Why no = grow(&data, sysinfo, *gfxinfo, more)) return no;
        extra += more;
    }
}

}
