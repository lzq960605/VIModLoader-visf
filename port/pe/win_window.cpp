#include "host_api.h"
#include "win.h"
#include "win_cursor.h"
#include "win_gdi.h"

namespace vp {
namespace pe {
namespace {

using Proc = MsFn<int64_t, void*, uint32_t, uint64_t, int64_t>;
constexpr int kClasses = 24, kWindows = 24, kQueue = 128, kName = 64, kProps = 32;
constexpr uint32_t kErrNoClass = 1407, kErrClassExists = 1410, kErrBadWindow = 1400;
enum : uint32_t { kCreate = 0x1, kDestroy = 0x2, kNcCreate = 0x81, kQuit = 0x12 };

struct Class { wchar_t name[kName]; Proc proc; void* cursor; };
struct Window {
    bool used, visible;
    Class* cls;
    uint32_t thread;
    int x, y, w, h;
    int surface;
    float opacity;
    int64_t user;
    Proc proc;
    uint32_t style, extra;
};
struct Prop { const Window* window; wchar_t name[kName]; void* value; };
struct Message { void* window; uint32_t what, pad; uint64_t w; int64_t l; uint32_t time; int32_t x, y; uint32_t extra; };
static_assert(sizeof(Message) == 48, "MSG");
struct Queued { bool used; uint32_t thread; Message m; };

Class g_classes[kClasses];
Window g_windows[kWindows];
Prop g_props[kProps];
Queued g_queue[kQueue];
Window g_game;
Window* g_front = &g_game;
int32_t g_cursor[2], g_clip[4];
float g_at[2];
bool g_clipped;
void* g_capture;
uint32_t g_message_time;
enum : uint32_t { kSetCursor = 0x20, kMouseMove = 0x200, kLeftDown = 0x201, kRightDown = 0x204, kWheel = 0x20A };
uint32_t g_buttons, g_clicked;
bool g_placed, g_pointer_on, g_no_cursor, g_shift;
int g_shows;
int g_pointer[2] = {-1, -1}, g_painted[2] = {-1, -1}, g_current, g_shape = kArrow;
char g_cursors[kCursorShapes];
void mouse_register();

int length(const wchar_t* s) { int n = 0; while (s[n]) n++; return n; }
bool same(const wchar_t* a, const wchar_t* b) {
    const auto low = [](wchar_t c) { return c >= 'A' && c <= 'Z' ? static_cast<wchar_t>(c + 32) : c; };
    while (*a && low(*a) == low(*b)) a++, b++;
    return low(*a) == low(*b);
}
void desktop(int* w, int* h) {
    float fw, fh;
    host_screen(&fw, &fh);
    *w = static_cast<int>(fw), *h = static_cast<int>(fh);
}
Window* find(void* h) {
    if (h == &g_game) {
        g_game.used = g_game.visible = true;
        desktop(&g_game.w, &g_game.h);
        return &g_game;
    }
    for (Window& w : g_windows)
        if (&w == h && w.used) return &w;
    return nullptr;
}
Window* need(void* h) {
    Window* const w = find(h);
    if (!w) set_error(kErrBadWindow);
    return w;
}
void place(const Window& w) {
    int dw, dh;
    desktop(&dw, &dh);
    if (w.surface < 0 || dw <= 0 || dh <= 0) return;
    const float sx = 1.f / static_cast<float>(dw), sy = 1.f / static_cast<float>(dh);
    host_surface_place(w.surface, static_cast<float>(w.x) * sx, static_cast<float>(w.y) * sy, static_cast<float>(w.w) * sx, static_cast<float>(w.h) * sy, w.visible ? w.opacity : 0.f);
}

struct ClassW { uint32_t style; Proc proc; int extra[2]; void *module, *icon, *cursor, *brush; const wchar_t *menu, *name; };
struct ClassExW { uint32_t size, style; Proc proc; int extra[2]; void *module, *icon, *cursor, *brush; const wchar_t *menu, *name; void* small_icon; };
uint16_t add_class(const wchar_t* name, Proc proc, void* cursor) {
    if (reinterpret_cast<uint64_t>(name) < 0x10000 || length(name) >= kName) return set_error(kErrBadParameter), 0;
    Class* room = nullptr;
    for (Class& c : g_classes) {
        if (c.name[0] && same(c.name, name)) return set_error(kErrClassExists), 0;
        if (!c.name[0] && !room) room = &c;
    }
    if (!room) return set_error(kErrNoMemory), 0;
    memcpy(room->name, name, static_cast<size_t>(length(name) + 1) * sizeof *name);
    room->proc = proc, room->cursor = cursor;
    return static_cast<uint16_t>(0xC000 + (room - g_classes));
}
uint16_t RegisterClassW(const ClassW* c) { return add_class(c->name, c->proc, c->cursor); }
uint16_t RegisterClassExW(const ClassExW* c) { return add_class(c->name, c->proc, c->cursor); }
int UnregisterClassW(const wchar_t* name, void*) {
    for (Class& c : g_classes)
        if (c.name[0] && reinterpret_cast<uint64_t>(name) >= 0x10000 && same(c.name, name)) return c = {}, 1;
    return answer(false, kErrNoClass);
}
Class* class_of(const wchar_t* name) {
    const uint64_t atom = reinterpret_cast<uint64_t>(name);
    for (Class& c : g_classes)
        if (c.name[0] && (atom < 0x10000 ? atom == 0xC000u + static_cast<uint64_t>(&c - g_classes) : same(c.name, name))) return &c;
    return nullptr;
}
void* SetCursor(void* cursor);
Window* find(void* h);
int64_t DefWindowProcW(void* h, uint32_t what, uint64_t, int64_t) {
    const Window* const w = what == kSetCursor ? find(h) : nullptr;
    if (w && w->cls && w->cls->cursor) return SetCursor(w->cls->cursor), 1;
    return what == kNcCreate;
}

int DestroyWindow(void* h);
void* CreateWindowExW(uint32_t extra, const wchar_t* cls, const wchar_t* name, uint32_t style, int x, int y, int w, int h, void* parent, void* menu, void* module, void* param) {
    constexpr uint32_t kVisible = 0x10000000;
    constexpr int kDefault = INT32_MIN;
    Class* const c = class_of(cls);
    mouse_register();
    if (!c) return set_error(kErrNoClass), nullptr;
    for (Window& n : g_windows) {
        if (n.used) continue;
        n = Window{true, (style & kVisible) != 0, c, thread_now()->id, x == kDefault ? 0 : x, y == kDefault ? 0 : y, w == kDefault ? 0 : w, h == kDefault ? 0 : h, -1, 1.f, 0, c->proc, style, extra};
        const struct { void *param, *module, *menu, *parent; int h, w, y, x; uint32_t style; const wchar_t *name, *cls; uint32_t extra; } made = {param, module, menu, parent, h, w, y, x, style, name, cls, 0};
        if (c->proc && (!c->proc(&n, kNcCreate, 0, reinterpret_cast<int64_t>(&made)) || c->proc(&n, kCreate, 0, reinterpret_cast<int64_t>(&made)) == -1)) return DestroyWindow(&n), nullptr;
        static int told;
        if (told < 12) told++, logf("[pe] ventana de %dx%d en %d,%d", n.w, n.h, n.x, n.y);
        return &n;
    }
    logf("[pe] no caben mas ventanas");
    return set_error(kErrNoMemory), nullptr;
}
int DestroyWindow(void* h) {
    Window* const w = h == &g_game ? nullptr : need(h);
    if (!w) return 0;
    if (w->surface >= 0) host_surface_close(w->surface);
    w->surface = -1, w->visible = false;
    if (g_front == w) g_front = &g_game;
    if (g_capture == w) g_capture = nullptr;
    if (w->proc) w->proc(w, kDestroy, 0, 0);
    for (Prop& p : g_props)
        if (p.window == w) p = {};
    for (Queued& q : g_queue)
        if (q.used && q.m.window == w) q.used = false;
    w->used = false;
    return 1;
}
int IsWindow(void* h) { return find(h) != nullptr; }
int IsWindowVisible(void* h) { const Window* const w = find(h); return w && w->visible; }
int IsIconic(void*) { return 0; }
int ShowWindow(void* h, int how) {
    Window* const w = need(h);
    if (!w || w == &g_game) return w != nullptr;
    const bool before = w->visible;
    w->visible = how != 0;
    if (!w->visible && g_front == w) g_front = &g_game;
    place(*w);
    return before;
}
int SetWindowPos(void* h, void* after, int x, int y, int cx, int cy, uint32_t flags) {
    enum : uint32_t { kNoSize = 1, kNoMove = 2, kNoOrder = 4, kNoActivate = 0x10, kShow = 0x40, kHide = 0x80 };
    Window* const w = need(h);
    if (!w || w == &g_game) return w != nullptr;
    if (!(flags & kNoMove)) w->x = x, w->y = y;
    if (!(flags & kNoSize)) w->w = cx, w->h = cy;
    if (flags & kShow) w->visible = true;
    if (flags & kHide) w->visible = false;
    const int64_t where = reinterpret_cast<int64_t>(after);
    if (!(flags & kNoOrder) && (where == 0 || where == -1) && w->surface >= 0) host_surface_raise(w->surface);
    if (!(flags & (kNoActivate | kHide)) && w->visible) g_front = w;
    place(*w);
    return 1;
}
int GetClientRect(void* h, int32_t* out) {
    const Window* const w = need(h);
    if (!w) return 0;
    out[0] = out[1] = 0, out[2] = w->w, out[3] = w->h;
    return 1;
}
int GetWindowRect(void* h, int32_t* out) {
    const Window* const w = need(h);
    if (!w) return 0;
    out[0] = w->x, out[1] = w->y, out[2] = w->x + w->w, out[3] = w->y + w->h;
    return 1;
}
int ClientToScreen(void* h, int32_t* point) {
    const Window* const w = need(h);
    if (w) point[0] += w->x, point[1] += w->y;
    return w != nullptr;
}
int ScreenToClient(void* h, int32_t* point) {
    const Window* const w = need(h);
    if (w) point[0] -= w->x, point[1] -= w->y;
    return w != nullptr;
}
int EnumWindows(MsFn<int, void*, int64_t> fn, int64_t user) {
    if (!fn(find(&g_game), user)) return 0;
    for (Window& w : g_windows)
        if (w.used && !fn(&w, user)) return 0;
    return 1;
}
int GetClassNameW(void* h, wchar_t* out, int cap) {
    const Window* const w = need(h);
    const wchar_t* const name = w && w->cls ? w->cls->name : L"sgaWindow";
    if (!w || cap <= 0) return 0;
    int n = 0;
    while (n < cap - 1 && name[n]) out[n] = name[n], n++;
    out[n] = 0;
    return n;
}
uint32_t GetWindowThreadProcessId(void* h, uint32_t* process) {
    const Window* const w = need(h);
    if (!w) return 0;
    if (process) *process = 1;
    return w == &g_game ? thread_game()->id : w->thread;
}
void* GetForegroundWindow() { return find(g_front) ? g_front : &g_game; }
int SetForegroundWindow(void* h) {
    Window* const w = need(h);
    if (!w || !w->visible) return 0;
    g_front = w;
    return 1;
}
constexpr int kUserData = -21, kProcedure = -4, kStyle = -16, kExtraStyle = -20;
uint32_t style_of(const Window* w) {
    constexpr uint32_t kPopup = 0x80000000, kShown = 0x10000000;
    return ((w == &g_game ? kPopup : w->style) & ~kShown) | (w->visible ? kShown : 0);
}
int64_t GetWindowLongPtrW(void* h, int what) {
    const Window* const w = need(h);
    if (!w) return 0;
    if (what == kStyle) return static_cast<int64_t>(style_of(w));
    if (what == kExtraStyle) return static_cast<int64_t>(w->extra);
    if (what != kUserData && what != kProcedure) return 0;
    if (what == kUserData) return w->user;
    return w->proc ? reinterpret_cast<int64_t>(w->proc) : reinterpret_cast<int64_t>(find_windows("DefWindowProcW"));
}
int64_t SetWindowLongPtrW(void* h, int what, int64_t v) {
    const int64_t before = GetWindowLongPtrW(h, what);
    Window* const w = find(h);
    if (w && what == kUserData) w->user = v;
    if (w && what == kStyle) w->style = static_cast<uint32_t>(v);
    if (w && what == kExtraStyle) w->extra = static_cast<uint32_t>(v);
    if (w && what == kProcedure) w->proc = reinterpret_cast<Proc>(v);
    return before;
}
int32_t GetWindowLongW(void* h, int what) { return static_cast<int32_t>(GetWindowLongPtrW(h, what)); }
int64_t CallWindowProcW(Proc proc, void* h, uint32_t what, uint64_t w, int64_t l) { return proc ? proc(h, what, w, l) : 0; }

Prop* prop_of(const Window* w, const wchar_t* name) {
    if (!w || reinterpret_cast<uint64_t>(name) < 0x10000) return nullptr;
    for (Prop& p : g_props)
        if (p.window == w && same(p.name, name)) return &p;
    return nullptr;
}
void* GetPropW(void* h, const wchar_t* name) { const Prop* const p = prop_of(need(h), name); return p ? p->value : nullptr; }
int SetPropW(void* h, const wchar_t* name, void* value) {
    const Window* const w = need(h);
    if (!w) return 0;
    if (Prop* const p = prop_of(w, name)) return p->value = value, 1;
    if (reinterpret_cast<uint64_t>(name) < 0x10000 || length(name) >= kName) return answer(false, kErrBadParameter);
    for (Prop& p : g_props) {
        if (p.window) continue;
        memcpy(p.name, name, static_cast<size_t>(length(name) + 1) * sizeof *name);
        return p.window = w, p.value = value, 1;
    }
    return answer(false, kErrNoMemory);
}
void* RemovePropW(void* h, const wchar_t* name) {
    Prop* const p = prop_of(need(h), name);
    void* const before = p ? p->value : nullptr;
    if (p) *p = {};
    return before;
}

int SetLayeredWindowAttributes(void* h, uint32_t, uint8_t alpha, uint32_t flags) {
    Window* const w = need(h);
    if (w && flags & 2) w->opacity = static_cast<float>(alpha) / 255.f, place(*w);
    return w != nullptr;
}
struct Blend { uint8_t op, flags, alpha, format; };
int UpdateLayeredWindow(void* h, void*, const int32_t* at, const int32_t* size, void* dc, const int32_t* from, uint32_t, const Blend* blend, uint32_t) {
    constexpr int kTurns = 6;
    Window* const w = need(h);
    if (!w || w == &g_game) return 0;
    if (at) w->x = at[0], w->y = at[1];
    if (size) w->w = size[0], w->h = size[1];
    if (blend) w->opacity = static_cast<float>(blend->alpha) / 255.f;
    Bits b;
    if (!dc) return place(*w), 1;
    const int x = from ? from[0] : 0, y = from ? from[1] : 0;
    if (!dc_bits(dc, &b) || x < 0 || y < 0 || w->w <= 0 || w->h <= 0 || x + w->w > b.w || y + w->h > b.h) return answer(false, kErrBadParameter);
    if (w->surface < 0) {
        w->surface = host_surface_open();
        static int told;
        if (told < 12) told++, logf("[pe] ventana pintada: %dx%d en %d,%d", w->w, w->h, w->x, w->y);
    }
    if (w->surface < 0) return answer(false, kErrNoMemory);
    const int surface = w->surface;
    for (int i = 0; w->visible && i < kTurns && host_surface_pending(surface); i++)
        if (!thread_yield(0)) break;
    if (!w->used || w->surface != surface) return answer(false, kErrBadWindow);
    const bool ok = host_surface_put(surface, b.px + static_cast<int64_t>(y) * b.stride + x, w->w, w->h, b.stride, &thread_breathe);
    if (ok && w == g_front) thread_paints();
    static int left = 60;
    uint32_t took;
    if (ok && left > 0 && input_answered(&took)) left--, logf("[pe] del boton a la ventana pintada: %u ms, turno de %u us", took, thread_turn_us());
    if (w->used && w->surface == surface) place(*w);
    return answer(ok, kErrNoMemory);
}
struct Layered { uint32_t bytes; void* to; const int32_t* at; const int32_t* size; void* from; const int32_t* start; uint32_t key; const Blend* blend; uint32_t flags; const int32_t* dirty; };
static_assert(sizeof(Layered) == 80, "UPDATELAYEREDWINDOWINFO");
int UpdateLayeredWindowIndirect(void* h, const Layered* l) {
    constexpr uint32_t kSameSize = 8, kErrIncorrectSize = 1462;
    const Window* const w = need(h);
    if (!w) return 0;
    if (!l || l->bytes != sizeof *l) return answer(false, kErrBadParameter);
    if (l->flags & kSameSize && l->size && (l->size[0] != w->w || l->size[1] != w->h)) return answer(false, kErrIncorrectSize);
    return UpdateLayeredWindow(h, l->to, l->at, l->size, l->from, l->start, l->key, l->blend, l->flags & ~kSameSize);
}

void post(uint32_t thread, void* window, uint32_t what, uint64_t w, int64_t l) {
    for (Queued& q : g_queue) {
        if (what != kMouseMove || !q.used || q.m.what != what || q.m.window != window) continue;
        q.m.w = w, q.m.l = l, q.m.x = g_cursor[0], q.m.y = g_cursor[1];
        return;
    }
    for (Queued& q : g_queue) {
        if (q.used) continue;
        q = {true, thread, {window, what, 0, w, l, clock_ms(), g_cursor[0], g_cursor[1], 0}};
        return;
    }
}
int PostMessageW(void* h, uint32_t what, uint64_t w, int64_t l) {
    if (h == &g_game) return 1;
    if (!h) return post(thread_now()->id, nullptr, what, w, l), 1;
    const Window* const to = need(h);
    if (to) post(to->thread, h, what, w, l);
    return to != nullptr;
}
int PostThreadMessageW(uint32_t thread, uint32_t what, uint64_t w, int64_t l) { return post(thread, nullptr, what, w, l), 1; }
void PostQuitMessage(int code) { post(thread_now()->id, nullptr, kQuit, static_cast<uint64_t>(code), 0); }
int64_t SendMessageW(void* h, uint32_t what, uint64_t w, int64_t l) {
    Window* const to = h == &g_game ? nullptr : need(h);
    return to && to->proc ? to->proc(h, what, w, l) : 0;
}
int PeekMessageW(Message* out, void* h, uint32_t least, uint32_t most, uint32_t flags) {
    const uint32_t me = thread_now()->id;
    for (Queued& q : g_queue) {
        if (!q.used || q.thread != me || (h && q.m.window != h) || ((least || most) && (q.m.what < least || q.m.what > most))) continue;
        *out = q.m;
        if (flags & 1) q.used = false, g_message_time = q.m.time;
        return 1;
    }
    return 0;
}
bool mail(void*) {
    for (const Queued& q : g_queue)
        if (q.used && q.thread == thread_now()->id) return true;
    return false;
}
int GetMessageW(Message* out, void* h, uint32_t least, uint32_t most) {
    while (!PeekMessageW(out, h, least, most, 1))
        if (!thread_yield(0)) return -1;
    return out->what != kQuit;
}
int TranslateMessage(const Message*) { return 0; }
int64_t DispatchMessageW(const Message* m) {
    if (!m->window) return 0;
    if (m->what == kMouseMove) SendMessageW(m->window, kSetCursor, reinterpret_cast<uint64_t>(m->window), 1 | kMouseMove << 16);
    return SendMessageW(m->window, m->what, m->w, m->l);
}
int WaitMessage() { return thread_wait(&mail, nullptr, kForever); }

using WaitMany = MsFn<uint32_t, uint32_t, void* const*, int, uint32_t>;
uint32_t MsgWaitForMultipleObjects(uint32_t count, void* const* handles, int all, uint32_t ms, uint32_t) {
    static const WaitMany wait = reinterpret_cast<WaitMany>(find_windows("WaitForMultipleObjects"));
    if (count == 0) return thread_pause(&mail, nullptr, ms) ? 0 : kWaitTimeout;
    const uint32_t from = clock_ms();
    for (;;) {
        const uint32_t got = wait(count, handles, all, 0);
        if (got != kWaitTimeout) return got;
        if (mail(nullptr)) return count;
        if ((ms != kForever && clock_ms() - from >= ms) || !thread_yield(0)) return kWaitTimeout;
    }
}
uint32_t MsgWaitForMultipleObjectsEx(uint32_t count, void* const* handles, uint32_t ms, uint32_t mask, uint32_t flags) {
    constexpr uint32_t kAll = 1;
    return MsgWaitForMultipleObjects(count, handles, flags & kAll, ms, mask);
}

int GetSystemMetrics(int what) {
    int w, h;
    desktop(&w, &h);
    switch (what) {
    case 0: case 16: case 61: case 78: return w;
    case 1: case 17: case 62: case 79: return h;
    case 80: return 1;
    default: return 0;
    }
}
int GetCursorPos(int32_t* out) { return out[0] = g_cursor[0], out[1] = g_cursor[1], 1; }
int SetCursorPos(int x, int y) {
    g_cursor[0] = x, g_cursor[1] = y;
    g_at[0] = static_cast<float>(x), g_at[1] = static_cast<float>(y);
    return g_placed = true, 1;
}
int ClipCursor(const int32_t* r) {
    g_clipped = r != nullptr;
    if (r) memcpy(g_clip, r, sizeof g_clip);
    return 1;
}
int GetClipCursor(int32_t* out) {
    if (!g_clipped) g_clip[0] = g_clip[1] = 0, desktop(&g_clip[2], &g_clip[3]);
    memcpy(out, g_clip, sizeof g_clip);
    return 1;
}
void* LoadCursorW(void* module, const wchar_t* name) {
    const uint64_t id = reinterpret_cast<uint64_t>(name);
    return &g_cursors[module || id >= 0x10000 ? static_cast<int>(kArrow) : cursor_shape_of(id)];
}
void* SetCursor(void* cursor) {
    void* const before = g_no_cursor ? nullptr : &g_cursors[g_shape];
    g_no_cursor = !cursor;
    g_shape = kArrow;
    for (int i = 0; i < kCursorShapes; i++)
        if (cursor == &g_cursors[i]) g_shape = i;
    return before;
}
int ShowCursor(int show) { return g_shows += show ? 1 : -1; }
void* SetCapture(void* h) { void* const before = g_capture; return g_capture = h, before; }
void* GetCapture() { return g_capture; }
int ReleaseCapture() { return g_capture = nullptr, 1; }
uint32_t GetDpiForWindow(void*) { return 96; }
uint32_t GetDpiForSystem() { return 96; }

bool on_screen(const Window& w) { return w.used && w.visible && w.surface >= 0 && w.opacity > 0; }
bool mouse_wanted() {
    if (!window_has_focus()) return false;
    for (const Window& w : g_windows)
        if (on_screen(w)) return true;
    return false;
}
Window* window_at(int x, int y) {
    const auto holds = [x, y](const Window& w) { return x >= w.x && y >= w.y && x < w.x + w.w && y < w.y + w.h; };
    if (g_front != &g_game && g_front->visible && holds(*g_front)) return g_front;
    for (Window& w : g_windows)
        if (on_screen(w) && holds(w)) return &w;
    return nullptr;
}

bool paint_pointer(int i) {
    if (g_pointer[i] < 0) g_pointer[i] = host_surface_open(), g_painted[i] = -1;
    if (g_pointer[i] < 0) return false;
    if (g_painted[i] == g_shape || host_surface_pending(g_pointer[i])) return true;
    const CursorImage image = cursor_image(g_shape, kPointerDesign);
    if (host_surface_put(g_pointer[i], image.px, image.w, image.h, image.w, [] {})) g_painted[i] = g_shape;
    return true;
}
void draw_pointer(int dw, int dh) {
    const bool show = g_pointer_on && g_shows >= 0 && !g_no_cursor;
    if (show && g_painted[g_current] != g_shape) {
        const int other = g_painted[g_current] < 0 ? g_current : g_current ^ 1;
        if (!paint_pointer(other)) paint_pointer(g_current);
        else if (g_painted[other] == g_shape && !host_surface_pending(g_pointer[other])) g_current = other;
    }
    for (int i = 0; i < 2; i++) {
        if (g_pointer[i] < 0 || g_painted[i] < 0) continue;
        const CursorImage image = cursor_image(g_painted[i], kPointerDesign);
        host_surface_place(g_pointer[i], g_at[0] / static_cast<float>(dw) - image.hot_x / 1920.f, g_at[1] / static_cast<float>(dh) - image.hot_y / 1080.f,
                           static_cast<float>(image.w) / 1920.f, static_cast<float>(image.h) / 1080.f, show && i == g_current ? 1.f : 0.f);
    }
    if (g_pointer[g_current] >= 0) host_surface_raise(g_pointer[g_current]);
}

void mouse_moved(const HostMouse& m) {
    const uint32_t buttons = (m.left ? 1u : 0) | (m.right ? 2u : 0), held = buttons | (m.shift ? 4u : 0);
    g_shift = m.shift && !m.off;
    if (!m.touched && !buttons && !g_buttons && !g_pointer_on) return;
    int dw, dh;
    desktop(&dw, &dh);
    if (dw <= 0 || dh <= 0) return;
    bool moved = false;
    if (m.touched) {
        if (!g_placed) g_at[0] = static_cast<float>(dw / 2), g_at[1] = static_cast<float>(dh / 2), g_placed = true, moved = true;
        g_pointer_on = true;
    }
    const float scale = static_cast<float>(dw) / 1920.f, step[2] = {m.dx * scale, m.dy * scale};
    const int32_t whole[4] = {0, 0, dw, dh};
    const int32_t* const room = g_clipped ? g_clip : whole;
    for (int i = 0; i < 2; i++) {
        const float least = static_cast<float>(room[i]), most = static_cast<float>(room[i + 2] - 1);
        float v = g_at[i] + step[i];
        v = v > most ? most : v;
        g_at[i] = v < least ? least : v;
    }
    const int x = static_cast<int>(g_at[0]), y = static_cast<int>(g_at[1]);
    moved = moved || x != g_cursor[0] || y != g_cursor[1];
    g_cursor[0] = x, g_cursor[1] = y;
    Window* const to = g_capture ? find(g_capture) : window_at(x, y);
    if (to && to != &g_game) {
        const auto point = [](int px, int py) { return static_cast<int64_t>(static_cast<uint32_t>((px & 0xffff) | (py & 0xffff) << 16)); };
        const int64_t local = point(x - to->x, y - to->y);
        if (moved) post(to->thread, to, kMouseMove, held, local);
        for (uint32_t i = 0; i < 2; i++) {
            const uint32_t bit = 1u << i, down = i ? kRightDown : kLeftDown;
            if ((buttons ^ g_buttons) & bit) post(to->thread, to, buttons & bit ? down : down + 1, held, local);
        }
        if (m.wheel) post(to->thread, to, kWheel, held | static_cast<uint64_t>(static_cast<uint16_t>(m.wheel)) << 16, point(x, y));
    }
    if ((buttons & ~g_buttons) || m.wheel) input_note();
    g_clicked |= buttons & ~g_buttons, g_buttons = buttons;
    if (m.off || (m.pad && !m.touched)) g_pointer_on = false;
    draw_pointer(dw, dh);
}
void mouse_register() {
    static bool done;
    if (!done) done = true, host_set_mouse(&mouse_wanted, &mouse_moved), host_set_window(&window_has_focus);
}

void* FindWindowExW(void*, void* after, const wchar_t* cls, const wchar_t* title) {
    bool past = !after;
    const auto fits = [&](void* h) {
        Window* const w = past ? find(h) : nullptr;
        past = past || h == after;
        return w && !title && (reinterpret_cast<uint64_t>(cls) < 0x10000 ? !cls : same(cls, w->cls ? w->cls->name : L"sgaWindow"));
    };
    if (fits(&g_game)) return &g_game;
    for (Window& w : g_windows)
        if (fits(&w)) return &w;
    return set_error(kErrNone), nullptr;
}
int GetWindowRgn(void*, void*) { return 0; }
int SetWindowRgn(void* h, void* region, int) { return !region && need(h) != nullptr; }
int EqualRect(const int32_t* a, const int32_t* b) { return a && b && !memcmp(a, b, 4 * sizeof *a); }
uint32_t GetMessageTime() { return g_message_time; }
void* SetThreadDpiAwarenessContext(void*) { return reinterpret_cast<void*>(int64_t{-4}); }

struct Focus { uint32_t size, flags; void *active, *focus, *capture, *menu, *moving, *caret; int32_t at[4]; };
int GetGUIThreadInfo(uint32_t thread, Focus* out) {
    if (!out || out->size != sizeof(Focus)) return answer(false, kErrBadParameter);
    void* const front = GetForegroundWindow();
    const bool has = !thread || thread == GetWindowThreadProcessId(front, nullptr);
    *out = Focus{sizeof(Focus), 0, has ? front : nullptr, has ? front : nullptr, has ? g_capture : nullptr, nullptr, nullptr, nullptr, {}};
    return 1;
}

char g_monitor;
struct Monitor { uint32_t size; int32_t all[4], work[4]; uint32_t flags; wchar_t name[32]; };
void* MonitorFromWindow(void* h, uint32_t otherwise) { return otherwise || find(h) ? &g_monitor : nullptr; }
int GetMonitorInfoW(void* h, Monitor* out) {
    constexpr uint32_t kShort = 40, kErrBadMonitor = 1461;
    if (h != &g_monitor) return answer(false, kErrBadMonitor);
    if (!out || (out->size != kShort && out->size != sizeof(Monitor))) return answer(false, kErrBadParameter);
    int w, high;
    desktop(&w, &high);
    const uint32_t size = out->size;
    Monitor m{size, {0, 0, w, high}, {0, 0, w, high}, 1, {}};
    constexpr char kName[] = "\\\\.\\DISPLAY1";
    for (size_t i = 0; i < sizeof kName; i++) m.name[i] = static_cast<wchar_t>(kName[i]);
    return memcpy(out, &m, size), 1;
}

void* SetWindowsHookExW(int, void*, void*, uint32_t) { return set_error(kErrAccess), nullptr; }
int UnhookWindowsHookEx(void*) { return answer(false, kErrBadHandle); }
int64_t CallNextHookEx(void*, int, uint64_t, int64_t) { return 0; }

const Row kRows[] = {
    VP_ROW(RegisterClassW), VP_ROW(RegisterClassExW), VP_ROW(UnregisterClassW), VP_ROW(DefWindowProcW), VP_ROW(CreateWindowExW), VP_ROW(DestroyWindow),
    VP_ROW(SetWindowsHookExW), VP_ROW(UnhookWindowsHookEx), VP_ROW(CallNextHookEx),
    VP_ROW(IsWindow), VP_ROW(IsWindowVisible), VP_ROW(IsIconic), VP_ROW(ShowWindow), VP_ROW(SetWindowPos), VP_ROW(GetClientRect), VP_ROW(GetWindowRect),
    VP_ROW(ClientToScreen), VP_ROW(ScreenToClient), VP_ROW(EnumWindows), VP_ROW(GetClassNameW), VP_ROW(GetWindowThreadProcessId), VP_ROW(GetForegroundWindow),
    VP_ROW(SetForegroundWindow), VP_ROW(GetWindowLongPtrW), VP_ROW(SetWindowLongPtrW), VP_ROW(CallWindowProcW), VP_ROW(GetWindowLongW), VP_ROW(FindWindowExW),
    VP_ROW(GetWindowRgn), VP_ROW(SetWindowRgn), VP_ROW(EqualRect), VP_ROW(GetMessageTime), VP_ROW(SetThreadDpiAwarenessContext), VP_ROW(GetGUIThreadInfo),
    VP_ROW(MonitorFromWindow), VP_ROW(GetMonitorInfoW),
    VP_ROW(GetPropW), VP_ROW(SetPropW), VP_ROW(RemovePropW), VP_ROW(SetLayeredWindowAttributes), VP_ROW(UpdateLayeredWindow), VP_ROW(UpdateLayeredWindowIndirect),
    VP_ROW(PostMessageW), VP_ROW(PostThreadMessageW), VP_ROW(PostQuitMessage), VP_ROW(SendMessageW), VP_ROW(PeekMessageW), VP_ROW(GetMessageW),
    VP_ROW(TranslateMessage), VP_ROW(DispatchMessageW), VP_ROW(WaitMessage), VP_ROW(MsgWaitForMultipleObjects), VP_ROW(MsgWaitForMultipleObjectsEx), VP_ROW(GetSystemMetrics),
    VP_ROW(GetCursorPos), VP_ROW(SetCursorPos), VP_ROW(ClipCursor), VP_ROW(GetClipCursor), VP_ROW(LoadCursorW), VP_ROW(SetCursor), VP_ROW(ShowCursor),
    VP_ROW(SetCapture), VP_ROW(GetCapture), VP_ROW(ReleaseCapture), VP_ROW(GetDpiForWindow), VP_ROW(GetDpiForSystem),
};
const Table kTable = table_of(kRows);

}

const Table* window_table() { return &kTable; }
int window_mouse_button(int vk) {
    const uint32_t bit = vk == 1 ? 1u : 2u;
    const int state = (g_buttons & bit ? 0x8000 : 0) | (g_clicked & bit ? 1 : 0);
    g_clicked &= ~bit;
    return state;
}
bool window_shift() { return g_shift; }
bool window_has_focus() { return g_front != &g_game && g_front->used && g_front->visible; }
bool window_in_charge() {
    if (!window_has_focus()) return false;
    int w, h;
    desktop(&w, &h);
    return w > 0 && h > 0 && static_cast<int64_t>(g_front->w) * g_front->h * 4 >= static_cast<int64_t>(w) * h * 3;
}

}
}
