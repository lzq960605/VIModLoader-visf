#include "posetree.h"

#include <string.h>

namespace vp {
namespace {

TreeGame g_game;
TreeSeen g_seen;
TreeStats g_stats;

template <class T> T at(uint64_t p) { T v; memcpy(&v, reinterpret_cast<const void*>(p), sizeof v); return v; }
template <class T> T* in(uint64_t p) { return reinterpret_cast<T*>(p); }
bool pointer(uint64_t p) { return p >= 0x10000 && !(p >> 47) && !(p & 7); }

constexpr uint64_t kEntityNumber = 0x9C, kDirector = 0x30, kComponents = 0xA0, kComponentCount = 0x190, kMethod = 0x20, kPhase = 0x10;
constexpr uint64_t kState = 0x1CE, kTree = 0x38, kRoot = 0x90;
constexpr uint64_t kNodeWants = 0x16, kNodeChild = 0x18, kNodeNext = 0x1C, kNodeObservers = 0x30, kNodeTree = 0x38, kNodeWork = 0x30;
constexpr uint64_t kClothSolver = 0x40, kSolverFlags = 0x207;
constexpr uint8_t kStartOver = 0x10;
constexpr uint32_t kRefWhere = ~0u >> 1, kMostDeep = 16, kMostNodes = 256, kBaseStep = 0x10;
constexpr uint64_t kListCount = 0x0C, kListFirst = 0x10, kPieceSkeleton = 0x60;
constexpr uint64_t kAboutCount = 0x30, kAboutBytes = 0x34, kAboutMark = 0x28, kSkeletonMark = 0x1B8;
constexpr uint64_t kPartCount = 0x14, kParts = 0x18, kBoneCount = 0x6C;
constexpr uint32_t kMostComponents = 30, kMostPieces = 32, kMostParts = 64, kMostTracks = 8192;
constexpr uint32_t kMixed = 0x10007;
constexpr uint16_t kWantsMixed = 1u << (kMixed & 0xF);
constexpr uint32_t kEmptyFloats = 8;

struct Track { uint32_t tag, track; uint8_t kind, more; uint16_t where; };
static_assert(sizeof(Track) == 12, "como los guarda el juego");
struct Values { float* values; uint64_t about; };
struct Mixed { const Values* values; uint64_t list; };
struct Message { const Mixed* mixed; uint32_t what; };

struct Observer {
    const void* const* methods;
    uint64_t node, next;
    uint32_t refs, pad;
    uint64_t tree, skeleton, mark[2];
    uint32_t bones, idle, phase, values, seen, above, cloths;
    bool wanted;
    Place* place;
};
static_assert(offsetof(Observer, node) == 0x08 && offsetof(Observer, next) == 0x10 && offsetof(Observer, refs) == 0x18, "como lo lee el juego");
Observer* g_observers;

Place empty_place(uint32_t floats) {
    const uint16_t w = static_cast<uint16_t>(kPlaceShared | (floats - kEmptyFloats));
    return {w, w, w, {0, 0}};
}
bool find_places(Observer* o, uint64_t about, uint64_t skeleton) {
    const uint64_t mark[2] = {at<uint64_t>(about + kAboutMark), at<uint64_t>(skeleton + kSkeletonMark)};
    if (o->bones && !memcmp(mark, o->mark, sizeof mark)) return true;
    const uint32_t bones = skeleton_bones(skeleton), n = at<uint32_t>(about + kAboutCount), floats = at<uint32_t>(about + kAboutBytes) / 4;
    const uint64_t tracks = at<uint64_t>(about);
    o->bones = o->values = 0;
    if (!bones || bones > kMostPlaces || n > kMostTracks || !pointer(tracks & ~7ull) || floats < kEmptyFloats || floats > kPlaceWhere) return false;
    const Place none = empty_place(floats);
    for (uint32_t i = 0; i < bones; i++) o->place[i] = none;
    for (uint32_t i = 0; i < n; i++) {
        const Track t = at<Track>(tracks + i * sizeof(Track));
        const int which = t.track == g_game.track_move ? 0 : t.track == g_game.track_turn ? 1 : t.track == g_game.track_size ? 2 : -1;
        if (which < 0 || t.where + 4u > floats) continue;
        const uint64_t r = in<uint64_t(uint64_t, uint32_t)>(g_game.bone_of)(skeleton, t.tag);
        const uint32_t bone = static_cast<uint32_t>(r >> 32);
        if ((r & 1) && bone < bones) (which == 0 ? o->place[bone].move : which == 1 ? o->place[bone].turn : o->place[bone].size) = t.where, o->values++;
    }
    memcpy(o->mark, mark, sizeof mark);
    return o->bones = bones, true;
}
bool has_skeleton(uint64_t list, uint64_t skeleton) {
    const uint32_t n = pointer(list) ? at<uint32_t>(list + kListCount) : 0;
    for (uint32_t i = 0; i < n && i < kMostPieces; i++) {
        const uint64_t piece = at<uint64_t>(list + kListFirst + i * 8);
        if (pointer(piece) && at<uint64_t>(piece + kPieceSkeleton) == skeleton) return true;
    }
    return false;
}
void told(Observer* o, const Message* m) {
    if (m->what != kMixed || !m->mixed || !m->mixed->values) return;
    const uint64_t skeleton = __atomic_load_n(&o->skeleton, __ATOMIC_ACQUIRE);
    const Values v = *m->mixed->values;
    if (!skeleton || !v.values || !pointer(v.about) || !has_skeleton(m->mixed->list, skeleton)) return;
    if (!find_places(o, v.about, skeleton)) { __atomic_add_fetch(&g_stats.odd, 1u, __ATOMIC_RELAXED); return; }
    __atomic_add_fetch(&g_stats.seen, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&o->seen, 1u, __ATOMIC_RELAXED);
    g_seen(skeleton, v.values, o->place, o->bones);
}
void nothing(Observer*) {}
void wants(Observer*, const uint64_t* node) { __atomic_or_fetch(in<uint16_t>(*node + kNodeWants), kWantsMixed, __ATOMIC_ACQ_REL); }
uint64_t none(Observer*) { return 0; }
const void* const kMethods[] = {reinterpret_cast<const void*>(&nothing), reinterpret_cast<const void*>(&nothing), reinterpret_cast<const void*>(&nothing),
                                reinterpret_cast<const void*>(&told), reinterpret_cast<const void*>(&wants), reinterpret_cast<const void*>(&none),
                                reinterpret_cast<const void*>(&none), reinterpret_cast<const void*>(&none)};

constexpr uint32_t kRest = 4;
bool busy(uint64_t blend) { return __atomic_load_n(in<uint8_t>(blend + kState), __ATOMIC_ACQUIRE) != 0; }
void put_on(Observer* o, uint64_t tree, uint64_t node, uint64_t skeleton) {
    o->methods = kMethods, o->refs = 2, o->tree = tree, o->bones = o->idle = o->values = o->seen = 0, o->node = node;
    __atomic_store_n(&o->skeleton, skeleton, __ATOMIC_RELEASE);
    uint64_t first = __atomic_load_n(in<uint64_t>(node + kNodeObservers), __ATOMIC_ACQUIRE);
    do o->next = first;
    while (!__atomic_compare_exchange_n(in<uint64_t>(node + kNodeObservers), &first, reinterpret_cast<uint64_t>(o), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    wants(o, &node);
}
void take_off(Observer* o) {
    constexpr int kMostInList = 256;
    uint64_t* link = in<uint64_t>(o->node + kNodeObservers);
    for (int i = 0; i < kMostInList && *link; i++, link = in<uint64_t>(*link + offsetof(Observer, next))) {
        if (*link != reinterpret_cast<uint64_t>(o)) continue;
        __atomic_store_n(link, o->next, __ATOMIC_RELEASE);
        break;
    }
    o->node = 0, o->idle = 0;
}
Observer* observer_for(uint64_t tree) {
    for (int i = 0; i < kMostTrees; i++)
        if (g_observers[i].node && g_observers[i].tree == tree) return &g_observers[i];
    return nullptr;
}
Observer* rested() {
    for (int i = 0; i < kMostTrees; i++)
        if (!g_observers[i].node && g_observers[i].idle >= kRest) return &g_observers[i];
    for (int i = 0; i < kMostTrees; i++)
        if (g_observers[i].node && !g_observers[i].wanted && !g_observers[i].skeleton) return take_off(&g_observers[i]), nullptr;
    return nullptr;
}
template <class F> void each_blend(uint64_t object, F&& each) {
    const uint64_t part = in<uint64_t(uint32_t)>(g_game.entity_part)(at<uint32_t>(object + kEntityNumber));
    const uint64_t director = pointer(part) ? at<uint64_t>(part + kDirector) : 0;
    const uint32_t n = pointer(director) ? at<uint32_t>(director + kComponentCount) : 0;
    for (uint32_t i = 0; i < n && i < kMostComponents; i++) {
        const uint64_t c = at<uint64_t>(director + kComponents + i * 8), methods = pointer(c) ? at<uint64_t>(c) : 0;
        if (pointer(methods) && at<uint64_t>(methods + kMethod) == g_game.blend_method) each(c);
    }
}

void swap(Place** a, Place** b) {
    Place* const was = *a;
    *a = *b, *b = was;
}

uint64_t node_at(uint32_t ref) { return ref & kRefWhere ? at<uint64_t>(g_game.node_bases + (ref >> 31) * kBaseStep) + (ref & kRefWhere) : 0; }
bool is_cloth(uint64_t node) {
    const uint64_t methods = at<uint64_t>(node);
    return pointer(methods) && at<uint64_t>(methods + kNodeWork) == g_game.cloth_method;
}
struct Spot { uint64_t node, cloth; uint32_t above; };
Spot find_spot(uint64_t root, uint64_t tree) {
    Spot spot = {root, 0, 0};
    uint64_t node = root;
    for (uint32_t i = 0; g_game.cloth_method && g_game.node_bases && i < kMostDeep; i++) {
        const uint64_t child = node_at(at<uint32_t>(node + kNodeChild));
        if (!pointer(child) || at<uint64_t>(child + kNodeTree) != tree || (at<uint32_t>(child + kNodeNext) & kRefWhere)) break;
        if (is_cloth(node)) spot = {child, node, spot.above + 1};
        node = child;
    }
    return spot;
}
uint32_t count_cloths(uint64_t root) {
    uint64_t left[kMostDeep * 4] = {root};
    uint32_t n = 1, cloths = 0;
    for (uint32_t seen = 0; g_game.cloth_method && g_game.node_bases && n && seen < kMostNodes; seen++) {
        const uint64_t node = left[--n];
        cloths += is_cloth(node);
        const uint64_t more[2] = {node_at(at<uint32_t>(node + kNodeChild)), node == root ? 0 : node_at(at<uint32_t>(node + kNodeNext))};
        for (const uint64_t m : more)
            if (pointer(m) && n < sizeof left / sizeof *left) left[n++] = m;
    }
    return cloths;
}
bool start_over(uint64_t cloth) {
    const uint64_t solver = cloth ? at<uint64_t>(cloth + kClothSolver) : 0;
    if (!pointer(solver)) return false;
    __atomic_or_fetch(in<uint8_t>(solver + kSolverFlags), kStartOver, __ATOMIC_ACQ_REL);
    return true;
}

}

uint32_t skeleton_bones(uint64_t skeleton) {
    const uint32_t parts = at<uint32_t>(skeleton + kPartCount);
    if (parts > kMostParts) return 0;
    uint32_t n = 0;
    for (uint32_t i = 0; i < parts; i++) {
        const uint64_t part = at<uint64_t>(skeleton + kParts + i * 8);
        if (!pointer(part)) return 0;
        n += at<uint16_t>(part + kBoneCount);
    }
    return n;
}

void posetree_install(const TreeGame& game, TreeSeen seen) { g_game = game, g_seen = seen, g_observers = nullptr, g_stats = {}; }
bool posetree_known() { return g_game.entity_part && g_game.blend_method && g_game.bone_of && g_game.memory && g_seen; }
void posetree_begin() {
    if (!g_observers && posetree_known() && (g_observers = static_cast<Observer*>(g_game.memory(sizeof(Observer) * kMostTrees)))) {
        memset(static_cast<void*>(g_observers), 0, sizeof(Observer) * kMostTrees);
        for (int i = 0; i < kMostTrees; i++) g_observers[i].idle = kRest;
    }
    for (int i = 0; g_observers && i < kMostTrees; i++) {
        Observer& o = g_observers[i];
        o.wanted = false;
        if (!o.node && o.idle < kRest) o.idle++;
    }
}
static TreeFollow follow_blend(uint64_t blend, uint64_t skeleton, bool settle) {
    const uint64_t tree = blend + kTree, root = __atomic_load_n(in<uint64_t>(tree + kRoot), __ATOMIC_ACQUIRE);
    if (!pointer(root) || at<uint64_t>(root + kNodeTree) != tree) return g_stats.odd += root != 0, TreeFollow::None;
    const Spot spot = find_spot(root, tree);
    Observer* o = observer_for(tree);
    if (o && o->node == spot.node) {
        __atomic_store_n(&o->skeleton, skeleton, __ATOMIC_RELEASE);
        o->wanted = true;
        return settle && !busy(blend) && start_over(spot.cloth) ? TreeFollow::Settled : TreeFollow::Seen;
    }
    constexpr uint32_t kPatience = 90;
    static uint32_t waited;
    waited = busy(blend) ? waited + 1 : 0;
    if (waited && waited < kPatience) return g_stats.busy++, o ? o->wanted = true, TreeFollow::Seen : TreeFollow::None;
    Observer* const before = o;
    if (o) take_off(o);
    o = rested();
    if (o && before) swap(&o->place, &before->place);
    if (!o || (!o->place && !(o->place = static_cast<Place*>(g_game.memory(sizeof(Place) * kMostPlaces))))) return TreeFollow::None;
    o->phase = at<uint8_t>(blend + kPhase), o->above = spot.above, o->cloths = waited ? 0 : count_cloths(root);
    put_on(o, tree, spot.node, skeleton);
    o->wanted = true;
    return TreeFollow::Seen;
}
TreeFollow posetree_follow(uint64_t object, uint64_t skeleton, bool settle) {
    TreeFollow most = TreeFollow::None;
    const auto one = [&](uint64_t blend) {
        const TreeFollow r = follow_blend(blend, skeleton, settle);
        if (r > most) most = r;
    };
    if (g_observers && object) each_blend(object, one);
    return most;
}
uint32_t posetree_views(uint64_t skeleton, TreeView* out, uint32_t most) {
    uint32_t n = 0;
    for (int i = 0; g_observers && i < kMostTrees && n < most; i++) {
        const Observer& o = g_observers[i];
        if (o.node && o.skeleton == skeleton) out[n++] = {o.phase, o.values, __atomic_load_n(&o.seen, __ATOMIC_RELAXED), o.above, o.cloths};
    }
    return n;
}
void posetree_end() {
    g_stats.on = 0;
    for (int i = 0; g_observers && i < kMostTrees; i++) {
        Observer& o = g_observers[i];
        g_stats.on += o.node && o.wanted;
        if (!o.node || o.wanted) continue;
        __atomic_store_n(&o.skeleton, uint64_t{0}, __ATOMIC_RELEASE);
    }
}
TreeStats posetree_stats() { return g_stats; }

}
