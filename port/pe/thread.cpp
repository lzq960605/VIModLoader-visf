#include "thread.h"
#include "vicehook.h"

#include <stdlib.h>
#include <string.h>

#include "../../host/core/game_clock.h"
#include "../../host/core/native_bridge.h"
#include "host_api.h"
#include "../win32/pcimage.h"
#include "pc_menu.h"
#include "pc_places.h"
#include "pc_pose.h"
#include "pc_tuning.h"
#include "pc_weather.h"
#include "pc_script.h"
#include "pc_tick.h"
#include "pc_world.h"
#include "turn.h"
#include "win.h"
#include "win_gdi.h"

extern "C" int gettimeofday(void* tv, void* zone);
extern "C" void vp_fiber_switch(void** save_sp, void* new_sp);

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kDetach = 3, kAttach = 2;

Thread* g_threads[kThreads];
Thread* g_now;
Sysarch g_sysarch;
const Image* g_images[kTlsModules];
int g_image_count;
Thread* g_waiting[kThreads];
int g_first, g_waiting_count;
uint32_t g_skipped;
int g_skips;
constexpr int kSkipsAFrame = 8;

uint64_t g_entered;
Turn g_turn;
FrameShare g_share;
Thread* g_painter;
}
uint64_t real_us() {
    int64_t tv[2] = {};
    gettimeofday(tv, nullptr);
    return static_cast<uint64_t>(tv[0]) * 1000000 + static_cast<uint32_t>(tv[1]);
}
namespace {

bool set_gs(Teb* teb) {
    constexpr int kGet = 130, kSet = 131;
    uint64_t want = reinterpret_cast<uint64_t>(teb), now = 0;
    return g_sysarch && g_sysarch(kSet, &want) == 0 && g_sysarch(kGet, &now) == 0 && now == want;
}

bool give_tls(Thread* t, int module) {
    const Image& m = *g_images[module];
    uint8_t* const block = static_cast<uint8_t*>(malloc(m.tls_size + m.tls_zero + 16));
    if (!block) return false;
    memcpy(block, m.tls_data, m.tls_size);
    memset(block + m.tls_size, 0, m.tls_zero);
    t->tls[module] = block;
    return true;
}

}
struct UnicodeText { uint16_t size, room; const wchar_t* text; };
struct ProcessParameters {
    uint32_t room, size, flags, debug;
    uint64_t console[2], streams[3];
    UnicodeText folder;
    uint64_t folder_handle;
    UnicodeText libraries, image, command;
    uint8_t rest[0x440 - 0x80];
};
static_assert(offsetof(ProcessParameters, image) == 0x60 && sizeof(ProcessParameters) == 0x440, "RTL_USER_PROCESS_PARAMETERS");
struct ModuleList { uint32_t size, ready; uint64_t session; void* lists[6]; uint8_t rest[0x18]; };
struct Peb {
    uint8_t flags[8];
    uint64_t mutant;
    const void* image;
    ModuleList* modules;
    ProcessParameters* parameters;
    uint8_t rest[0x118 - 0x28];
    uint32_t major, minor;
    uint16_t build, service;
    uint32_t platform;
    uint8_t end[0x7d0 - 0x128];
};
static_assert(offsetof(Peb, parameters) == 0x20 && offsetof(Peb, major) == 0x118 && sizeof(Peb) == 0x7d0, "PEB");
namespace {

Peb* process_block() {
    static ProcessParameters parameters;
    static ModuleList modules;
    static Peb peb;
    if (peb.parameters) return &peb;
    static const wchar_t kGame[] = L"game.exe";
    const UnicodeText game = {sizeof kGame - sizeof *kGame, sizeof kGame, kGame};
    parameters.room = parameters.size = sizeof parameters, parameters.flags = 1;
    parameters.image = parameters.command = game;
    modules.size = 0x58, modules.ready = 1;
    for (int i = 0; i < 6; i++) modules.lists[i] = &modules.lists[i & ~1];
    peb.image = reinterpret_cast<const void*>(pc_base()), peb.modules = &modules, peb.parameters = &parameters;
    peb.major = 10, peb.build = 19045, peb.platform = 2;
    return &peb;
}

Thread* make_thread() {
    for (int i = 0; i < kThreads; i++) {
        Thread*& t = g_threads[i];
        if (t && t->used) continue;
        if (!t) t = static_cast<Thread*>(malloc(sizeof(Thread)));
        if (!t) return nullptr;
        memset(t, 0, sizeof *t);
        t->used = true;
        t->id = 0x1000 + 4 * static_cast<uint32_t>(i);
        t->teb.self = reinterpret_cast<uint64_t>(&t->teb);
        t->teb.thread_id = t->id;
        t->teb.stack_base = ~0ull;
        t->teb.tls = t->tls;
        t->teb.peb = process_block();
        for (int m = 0; m < g_image_count; m++)
            if (!give_tls(t, m)) return nullptr;
        return t;
    }
    return nullptr;
}

void tell_images(uint32_t reason) {
    for (int m = 0; m < g_image_count; m++)
        for (void* const* f = g_images[m]->tls_callbacks; f && *f; f++)
            reinterpret_cast<MsFn<void, void*, uint32_t, void*>>(*f)(g_images[m]->base, reason, nullptr);
}

void free_tls(Thread* t) {
    for (int m = 0; m < kTlsModules; m++) free(t->tls[m]), t->tls[m] = nullptr;
}

void finish(Thread* t) {
    tell_images(kDetach);
    free_tls(t);
    t->done = true;
    if (t->closed) t->used = false;
}

void* g_back[kThreads][5];
int slot_of(const Thread* t) { return static_cast<int>(t->id - 0x1000) / 4; }

void run_thread() {
    if (g_waiting_count == 0) return;
    Thread* const t = g_waiting[g_first];
    g_first = (g_first + 1) % kThreads;
    g_waiting_count--;
    if (!thread_enter(t)) return;
    if (!__builtin_setjmp(g_back[slot_of(t)])) {
        tell_images(kAttach);
        t->exit_code = t->start(t->arg);
    }
    finish(thread_now());
}

bool starting(const Thread* t) {
    return t && t != g_threads[0] && t->used && !t->done && !module_has_script(reinterpret_cast<const void*>(t->start));
}
bool skip_wait(const Thread* me, bool yielded) {
    if (g_skipped >= kSkipMost || g_waiting_count > 0 || !starting(me)) return false;
    const uint32_t now = clock_ms(), mine = me->until - now;
    if (static_cast<int32_t>(mine) <= 0) return false;
    for (const Thread* t : g_threads) {
        if (t == me || !starting(t)) continue;
        if (!yielded || !t->waits || (t->limited && static_cast<int32_t>(t->until - me->until) < 0)) return false;
    }
    if (!yielded && g_skips >= kSkipsAFrame) return false;
    g_skips = yielded ? 1 : g_skips + 1;
    g_skipped += mine;
    return true;
}

Thread* g_visitor;
uint8_t* g_visit_stack;
constexpr size_t kVisitStack = 512 * 1024;
struct Visit { void (*work)(void*); void* user; bool done; void *back, *stack; } g_visit;
bool visiting() { return g_visitor && g_now == g_visitor; }
[[noreturn]] void visit_ends(bool done) {
    g_visit.done = done;
    vp_fiber_switch(&g_visit.stack, g_visit.back);
    __builtin_trap();
}
[[noreturn]] void visit_body() {
    g_visit.work(g_visit.user);
    visit_ends(true);
}
void visit(void*) {
    if (!g_visitor && (g_visitor = make_thread())) g_visitor->done = true;
    if (!g_visit_stack) g_visit_stack = static_cast<uint8_t*>(malloc(kVisitStack));
    uint64_t before = 0;
    if (!g_visitor || !g_visit_stack || !g_sysarch || g_sysarch(130, &before)) return;
    Thread* const had = g_now;
    const uint64_t entered = g_entered;
    if (thread_enter(g_visitor)) {
        constexpr int kSaved = 6;
        uint64_t* sp = reinterpret_cast<uint64_t*>((reinterpret_cast<uint64_t>(g_visit_stack) + kVisitStack) & ~uint64_t{15});
        *--sp = 0, *--sp = reinterpret_cast<uint64_t>(&visit_body);
        for (int i = 0; i < kSaved; i++) *--sp = 0;
        vp_fiber_switch(&g_visit.back, sp);
        g_sysarch(131, &before);
    }
    g_now = had, g_entered = entered;
}

uint32_t real_ms() { return static_cast<uint32_t>(real_us() / 1000); }

}

uint32_t clock_ms() { return host_ms() + g_skipped; }
uint32_t clock_skipped_ms() { return g_skipped; }
uint64_t clock_fine_us() {
    static FrameClock clock;
    return clock.now(uint64_t{host_ms()} * 1000, g_entered, real_us()) + uint64_t{g_skipped} * 1000;
}

void threads_install(Sysarch sysarch) { g_sysarch = sysarch; }

Thread* thread_game() {
    if (!g_threads[0]) make_thread();
    return g_threads[0];
}
Thread* thread_now() { return g_now ? g_now : thread_game(); }

bool threads_add_image(const Image* image) {
    if (!image->tls_index) return true;
    if (g_image_count == kTlsModules) return false;
    *image->tls_index = static_cast<uint32_t>(g_image_count);
    g_images[g_image_count++] = image;
    for (Thread* t : g_threads)
        if (t && t->used && !give_tls(t, g_image_count - 1)) return false;
    return true;
}

bool thread_enter(Thread* t) {
    if (!t || !set_gs(&t->teb)) return false;
    g_now = t;
    g_entered = real_us();
    return true;
}

Thread* thread_create(MsFn<uint32_t, void*> start, void* arg) {
    if (g_waiting_count == kThreads) return nullptr;
    thread_game();
    Thread* const t = make_thread();
    if (!t) return nullptr;
    t->start = start;
    t->arg = arg;
    g_waiting[(g_first + g_waiting_count++) % kThreads] = t;
    if (host_start_script(&run_thread, true)) return t;
    g_waiting_count--;
    free_tls(t);
    t->used = false;
    return nullptr;
}

void thread_exit(uint32_t code) {
    Thread* const me = thread_now();
    if (me == thread_game())
        for (;;) thread_yield(0);
    me->exit_code = code;
    __builtin_longjmp(g_back[slot_of(me)], 1);
}

uint32_t thread_turn_us() {
    const bool in_charge = window_in_charge();
    const uint32_t turn = g_turn.us(in_charge, input_waiting());
    if (!in_charge || !g_painter) return turn;
    g_share.frame(host_ms(), real_us());
    return g_share.us(turn, thread_now() == g_painter);
}
void thread_paints() { g_painter = thread_now(); }
void thread_breathe() {
    if (visiting() || thread_now() == thread_game() || real_us() - g_entered <= thread_turn_us()) return;
    const uint64_t from = g_entered;
    const bool in_charge = window_in_charge();
    if (thread_yield(0) && !in_charge) g_turn.frame(g_entered - from);
}

static bool back_from(Thread* me, bool waited) {
    pc_script_frame();
    pc_world_frame();
    pc_places_frame();
    pc_tuning_frame();
    pc_weather_frame();
    pc_menu_frame();
    pc_pose_frame();
    pc_tick_frame();
    vicehook_frame();
    return thread_enter(me) && waited;
}
static void tell_share(const BridgeTurn& t, uint64_t us) {
    constexpr uint64_t kWindow = 10000000;
    constexpr int kMost = 12, kPart = 4;
    static uint64_t since, mine, natives, calls, slowest, slowest_id;
    static int told;
    const uint64_t now = real_us();
    const auto part = [&](uint64_t ticks) { return t.since ? static_cast<uint64_t>(static_cast<double>(us) * static_cast<double>(ticks) / static_cast<double>(t.since)) : 0; };
    mine += us, natives += part(t.ticks), calls += t.calls;
    if (part(t.slow_ticks) > slowest) slowest = part(t.slow_ticks), slowest_id = t.slow_id;
    if (since && now - since < kWindow) return;
    if (since && told < kMost && mine * kPart > now - since)
        told++, logf("[pe] los mods ocupan el %u %% del tiempo: suyo %u ms por segundo, natives %u ms (%u por segundo); el mas caro de una vez, %016llx, %u us", static_cast<uint32_t>(mine * 100 / (now - since)),
                     static_cast<uint32_t>((mine > natives ? mine - natives : 0) * 1000 / (now - since)), static_cast<uint32_t>(natives * 1000 / (now - since)),
                     static_cast<uint32_t>(calls * 1000000 / (now - since)), static_cast<unsigned long long>(slowest_id), static_cast<uint32_t>(slowest));
    since = now, mine = natives = calls = slowest = slowest_id = 0;
}
static void tell_turns() {
    constexpr uint32_t kEach = 600;
    constexpr int kMost = 6;
    static ClockStats was;
    static int told;
    const ClockStats now = clock_stats();
    if (told == kMost || now.turns - was.turns < kEach) return;
    told++, logf("[pe] turnos de los mods: %u fotogramas; en %u faltaba su guion y lo ha suplido otro, y %u se han perdido", now.turns - was.turns + now.missed - was.missed, now.stood - was.stood, now.missed - was.missed);
    was = now;
}
static void tell_long_turn() {
    constexpr uint64_t kLong = 500000;
    static int told;
    const BridgeTurn t = bridge_turn();
    const uint64_t us = real_us() - g_entered;
    tell_share(t, us);
    tell_turns();
    if (us < kLong || !t.since || told == 20) return;
    told++;
    const auto ms = [&](uint64_t ticks) { return static_cast<uint32_t>(static_cast<double>(us) * static_cast<double>(ticks) / static_cast<double>(t.since) / 1000); };
    logf("[pe] el mod ha parado el juego %u ms: %u natives, %u ms; el que mas, %016llx, %u veces, %u ms", static_cast<uint32_t>(us / 1000), t.calls, ms(t.ticks),
         static_cast<unsigned long long>(t.slow_id), t.slow_calls, ms(t.slow_ticks));
    logf("[pe] fuera de los natives: textos %u ms (%u veces), preguntas de memoria %u ms (%u), fallos atendidos %u ms (%u); lo mas sin un native, %u ms, entre %016llx y %016llx",
         ms(t.cost[kCostText].ticks), t.cost[kCostText].calls, ms(t.cost[kCostQuery].ticks), t.cost[kCostQuery].calls, ms(t.cost[kCostFault].ticks), t.cost[kCostFault].calls,
         ms(t.gap_ticks), static_cast<unsigned long long>(t.gap_from), static_cast<unsigned long long>(t.gap_to));
}
bool thread_yield(uint32_t ms) {
    if (visiting()) visit_ends(false);
    Thread* const me = thread_now();
    tell_long_turn();
    if (me != g_painter && me != thread_game()) g_share.frame(host_ms(), real_us()), g_share.worked(real_us() - g_entered);
    return back_from(me, host_wait(ms));
}

bool thread_visit(uint32_t wait_ms, void (*work)(void*), void* user) {
    struct Ask { void (*work)(void*); void* user; bool done; } ask = {work, user, false};
    const auto go = [](void* p) {
        Ask& a = *static_cast<Ask*>(p);
        g_visit = {a.work, a.user, false, nullptr, nullptr};
        visit(nullptr);
        a.done = g_visit.done;
    };
    return host_borrow_turn(&real_ms, wait_ms, go, &ask) && ask.done;
}

bool thread_wait(bool (*ready)(void*), void* user, uint32_t ms) {
    Thread* const me = thread_now();
    const uint32_t from = clock_ms();
    bool yielded = false;
    for (;;) {
        if (ready(user)) return true;
        if (ms != kForever && clock_ms() - from >= ms) return false;
        me->waits = true, me->limited = ms != kForever, me->until = from + ms;
        const bool skipped = me->limited && skip_wait(me, yielded);
        const bool waited = skipped || thread_yield(0);
        me->waits = false;
        if (!waited) return false;
        yielded = !skipped;
    }
}

bool thread_pause(bool (*ready)(void*), void* user, uint32_t ms) {
    Thread* const me = thread_now();
    if (ready(user)) return true;
    if (visiting()) visit_ends(false);
    const uint64_t used = real_us() - g_entered;
    if (me != thread_game() && used < thread_turn_us() / 2 && me->nap.paid(ms)) {
        back_from(me, host_wait_turn());
        g_entered -= used;
        return ready(user);
    }
    const uint32_t from = clock_ms();
    const bool came = thread_wait(ready, user, ms);
    me->nap.slept(ms, clock_ms() - from);
    return came;
}

}
}
