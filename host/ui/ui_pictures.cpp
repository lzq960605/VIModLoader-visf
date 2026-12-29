#include "ui_pictures.h"

namespace vp {
namespace ui {
namespace {

struct Slot {
    uint32_t seq;
    uint32_t tex;
    uint64_t name;
    uint64_t dict;
    uint64_t crop;
};
Slot g_slots[kPictures];

template <typename T> T get(const T& v) { return __atomic_load_n(&v, __ATOMIC_RELAXED); }
template <typename T> void set(T& v, T to) { __atomic_store_n(&v, to, __ATOMIC_RELAXED); }

uint64_t pack(const PictureCrop& c) {
    return uint64_t{c.x} | uint64_t{c.y} << 16 | uint64_t{c.w} << 32 | uint64_t{c.h} << 48;
}
PictureCrop unpack(uint64_t v) {
    return {static_cast<uint16_t>(v), static_cast<uint16_t>(v >> 16), static_cast<uint16_t>(v >> 32),
            static_cast<uint16_t>(v >> 48)};
}

void write(Slot& s, uint64_t name, const Picture& p) {
    const uint32_t seq = get(s.seq);
    set(s.seq, seq + 1);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    set(s.name, name);
    set(s.dict, p.tex.dict);
    set(s.tex, p.tex.tex);
    set(s.crop, pack(p.crop));
    __atomic_store_n(&s.seq, seq + 2, __ATOMIC_RELEASE);
}

Slot* slot_of(uint64_t name) {
    for (Slot& s : g_slots)
        if (get(s.name) == name) return &s;
    return nullptr;
}

}

PictureCrop picture_cell(int cell) {
    if (cell < 0 || cell >= kIconCells) return {0, 0, 0, 0};
    return {static_cast<uint16_t>(cell % kIconsPerRow * kIconSide), static_cast<uint16_t>(cell / kIconsPerRow * kIconSide),
            kIconSide, kIconSide};
}

bool picture_set(uint64_t name, const Picture& picture) {
    if (!name || !sprite_tex_set(picture.tex)) return false;
    Slot* s = slot_of(name);
    if (!s) s = slot_of(0);
    if (!s) return false;
    write(*s, name, picture);
    return true;
}

bool picture_find(uint64_t name, Picture* out) {
    if (!name) return false;
    for (const Slot& s : g_slots) {
        const uint32_t before = __atomic_load_n(&s.seq, __ATOMIC_ACQUIRE);
        if ((before & 1u) || get(s.name) != name) continue;
        const Picture p = {{get(s.dict), get(s.tex)}, unpack(get(s.crop))};
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (get(s.seq) != before) return false;
        *out = p;
        return true;
    }
    return false;
}

bool picture_remove(uint64_t name) {
    Slot* const s = name ? slot_of(name) : nullptr;
    if (!s) return false;
    write(*s, 0, {{0, 0}, {0, 0, 0, 0}});
    return true;
}

void pictures_clear() {
    for (Slot& s : g_slots)
        if (get(s.name)) write(s, 0, {{0, 0}, {0, 0, 0, 0}});
}

}
}
