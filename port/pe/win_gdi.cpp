#include "win_gdi.h"

#include "host_api.h"

#include "win.h"

namespace vp {
namespace pe {
namespace {

enum : uint32_t { kDc = 0x56504443, kBitmap = 0x5650424d };
struct Bitmap { uint32_t magic; Bits bits; bool selected, dead; };
struct Dc { uint32_t magic; Bitmap* bitmap; };
Bitmap g_stock{kBitmap, {}, false, false};

template <class T> T* as(void* p, uint32_t magic) {
    T* const t = static_cast<T*>(p);
    return t && host_readable(reinterpret_cast<uint64_t>(p), sizeof(T)) && t->magic == magic ? t : nullptr;
}
template <class T> void bury(T* t) { t->magic = 0, free(t); }

void* CreateCompatibleDC(void*) {
    Dc* const dc = static_cast<Dc*>(malloc(sizeof(Dc)));
    if (dc) *dc = {kDc, &g_stock};
    return dc;
}
void release(Bitmap* b) {
    b->selected = false;
    if (b->dead) free(b->bits.px), bury(b);
}
int DeleteDC(void* p) {
    Dc* const dc = as<Dc>(p, kDc);
    if (!dc) return 0;
    if (dc->bitmap != &g_stock) release(dc->bitmap);
    bury(dc);
    return 1;
}
void* SelectObject(void* p, void* object) {
    Dc* const dc = as<Dc>(p, kDc);
    Bitmap* const b = as<Bitmap>(object, kBitmap);
    if (!dc || !b) return nullptr;
    Bitmap* const before = dc->bitmap;
    if (before != &g_stock) before->selected = false;
    dc->bitmap = b;
    b->selected = b != &g_stock;
    return before;
}
int DeleteObject(void* object) {
    Bitmap* const b = as<Bitmap>(object, kBitmap);
    if (!b || b == &g_stock) return b != nullptr;
    b->dead = true;
    if (!b->selected) release(b);
    return 1;
}

struct InfoHeader { uint32_t size; int32_t w, h; uint16_t planes, bits; uint32_t compression; };
void* CreateDIBSection(void*, const InfoHeader* info, uint32_t, void** pixels, void*, uint32_t) {
    constexpr int kMost = 8192;
    const int h = info ? (info->h < 0 ? -info->h : info->h) : 0;
    if (pixels) *pixels = nullptr;
    if (!info || !pixels || info->bits != 32 || info->w <= 0 || h <= 0 || info->w > kMost || h > kMost) return set_error(kErrBadParameter), nullptr;
    if (info->h > 0) {
        static bool told;
        if (!told) told = true, logf("[pe] mapa de bits de abajo arriba: se vera del reves");
    }
    Bitmap* const b = static_cast<Bitmap*>(malloc(sizeof(Bitmap)));
    uint32_t* const px = static_cast<uint32_t*>(calloc(static_cast<size_t>(info->w) * static_cast<size_t>(h), 4));
    if (!b || !px) {
        logf("[pe] sin memoria para una ventana de %dx%d", info->w, h);
        return free(b), free(px), set_error(kErrNoMemory), nullptr;
    }
    *b = {kBitmap, {px, info->w, h, info->w}, false, false};
    *pixels = px;
    return b;
}
int GdiFlush() { return 1; }

const Row kRows[] = {
    VP_ROW(CreateCompatibleDC), VP_ROW(DeleteDC), VP_ROW(SelectObject), VP_ROW(DeleteObject), VP_ROW(CreateDIBSection), VP_ROW(GdiFlush),
};
const Table kTable = table_of(kRows);

}

const Table* gdi_table() { return &kTable; }

bool dc_bits(void* p, Bits* out) {
    const Dc* const dc = as<Dc>(p, kDc);
    if (!dc || !dc->bitmap->bits.px) return false;
    *out = dc->bitmap->bits;
    return true;
}

}
}
