#include "signals.h"

#include <string.h>

#include "except.h"
#include "thread.h"
#include "win.h"
#include "../../host/core/turn_meter.h"

extern "C" {
__attribute__((visibility("hidden"))) void vp_pe_probe(const vp::pe::FaultRegs* in, vp::pe::FaultRegs* out, uint64_t* sp);
__attribute__((visibility("hidden"))) extern const uint8_t vp_pe_probe_fault[], vp_pe_probe_back[];
}

namespace vp {
namespace pe {
namespace {

constexpr int kIll = 4, kFpe = 8, kBus = 10, kSegv = 11;
constexpr int kSignals[] = {kIll, kFpe, kBus, kSegv};
constexpr int kSignalCount = sizeof kSignals / sizeof kSignals[0];
constexpr int kRestart = 0x2, kNoDefer = 0x10, kSigInfo = 0x40;
constexpr uint32_t kContextMax = 0x800;
constexpr uint32_t kSpAfterRip = 24;
constexpr uint32_t kErrorBeforeRip = 8;
constexpr uint64_t kProbeAddress = 0x10;
constexpr int kRegs = 16;

struct SigInfo { int32_t signo, error, code, pid, uid, status; uint64_t address; };
struct Layout { uint32_t reg[kRegs], rip, xmm[kRegs]; bool address; };

enum class State { Off, Asking, Answered, On };
State g_state;
Layout g_at;
SigActionFn g_sigaction;
SigAction g_before[kSignalCount];
FaultRegs g_in, g_want, g_out;
uint64_t g_sp;
void* g_escape[5];

uint64_t load(const uint8_t* p) {
    uint64_t v;
    memcpy(&v, p, sizeof v);
    return v;
}
void store(uint8_t* p, uint64_t v) { memcpy(p, &v, sizeof v); }

uint32_t find(const uint8_t* context, uint64_t v) {
    for (uint32_t at = 8; at < kContextMax; at += 8)
        if (load(context + at) == v) return at;
    return 0;
}

bool learn(const SigInfo* info, const uint8_t* context) {
    Layout l{};
    l.rip = find(context, reinterpret_cast<uint64_t>(vp_pe_probe_fault));
    if (!l.rip || load(context + l.rip + kSpAfterRip) != g_sp) return false;
    for (int i = 0; i < kRegs; i++) {
        l.reg[i] = i == kRsp ? l.rip + kSpAfterRip : find(context, g_in.reg[i]);
        l.xmm[i] = find(context, g_in.xmm[i].low);
        if (!l.reg[i] || !l.xmm[i] || load(context + l.xmm[i] + 8) != g_in.xmm[i].high) return false;
    }
    l.address = info->address == kProbeAddress;
    g_at = l;
    return true;
}

FaultRegs read(const uint8_t* context) {
    FaultRegs r;
    for (int i = 0; i < kRegs; i++) r.reg[i] = load(context + g_at.reg[i]), memcpy(&r.xmm[i], context + g_at.xmm[i], sizeof r.xmm[i]);
    r.rip = load(context + g_at.rip);
    return r;
}
void write(uint8_t* context, const FaultRegs& r) {
    for (int i = 0; i < kRegs; i++) store(context + g_at.reg[i], r.reg[i]), memcpy(context + g_at.xmm[i], &r.xmm[i], sizeof r.xmm[i]);
    store(context + g_at.rip, r.rip);
}

uint32_t code_of(int sig) { return sig == kIll ? kIllegal : sig == kFpe ? kDivideByZero : kAccessViolation; }

constexpr uint64_t kGameReach = 160ull << 20, kLayerMost = 64ull << 20, kLowest = 0x400000;
constexpr uint32_t kReadNoteUs = 1500000;
constexpr uint32_t kMostTurns = 40000000;
constexpr int kMostNotes = 4, kStackWords = 160, kPerLine = 8, kMostLines = 3;
uint64_t g_game, g_layer;

const char* whose(uint64_t v) { return v - g_layer < kLayerMost ? "capa" : v >= kLowest && v + kGameReach - g_game < 2 * kGameReach ? "juego" : nullptr; }
uint64_t from_start(uint64_t v) { return v - g_layer < kLayerMost ? v - g_layer : v; }
void note(int sig, const SigInfo* info, const FaultRegs& r) {
    const char* const who = whose(r.rip);
    logf("[cierre] senal %d en %s %#llx, direccion %#llx", sig, who ? who : "otro sitio", static_cast<unsigned long long>(from_start(r.rip)), static_cast<unsigned long long>(info->address));
    for (int i = 0; i < kRegs; i += 4)
        logf("[cierre] r%d-%d: %#llx %#llx %#llx %#llx", i, i + 3, static_cast<unsigned long long>(r.reg[i]), static_cast<unsigned long long>(r.reg[i + 1]), static_cast<unsigned long long>(r.reg[i + 2]),
             static_cast<unsigned long long>(r.reg[i + 3]));
    const uint64_t sp = r.reg[kRsp];
    if (sp < kLowest || sp >> 47 || sp & 7) return;
    char line[256];
    int n = 0, words = 0, lines = 0;
    for (int i = 0; i < kStackWords && lines < kMostLines; i++) {
        const uint64_t v = load(reinterpret_cast<const uint8_t*>(sp + static_cast<uint64_t>(i) * 8));
        const char* const of = whose(v);
        if (of) n += snprintf(line + n, sizeof line - static_cast<size_t>(n), " %c%llx", of[0], static_cast<unsigned long long>(from_start(v))), words++;
        if (words == kPerLine || (words && i == kStackWords - 1)) logf("[cierre] pila:%s", line), n = words = 0, lines++;
    }
}
void leave_note(int sig, const SigInfo* info, const uint8_t* context, bool last) {
    static int notes;
    if (g_state != State::On) return;
    if (__atomic_fetch_add(&notes, 1, __ATOMIC_ACQ_REL) < kMostNotes) note(sig, info, read(context));
    const uint64_t from = real_us();
    for (uint32_t i = 0; last && i < kMostTurns && real_us() - from < kReadNoteUs; i++) __builtin_ia32_pause();
}

void pass_on(int sig, SigInfo* info, uint8_t* context) {
    int i = 0;
    while (kSignals[i] != sig) i++;
    const bool other = reinterpret_cast<uint64_t>(g_before[i].handler) > 1 && g_before[i].flags & kSigInfo;
    leave_note(sig, info, context, !other);
    if (other)
        return reinterpret_cast<void (*)(int, SigInfo*, uint8_t*)>(g_before[i].handler)(sig, info, context);
    g_sigaction(sig, &g_before[i], nullptr);
}

void on_signal(int sig, SigInfo* info, uint8_t* context) {
    if (g_state == State::Asking) {
        if (!learn(info, context)) __builtin_longjmp(g_escape, 1);
        g_state = State::Answered;
        g_want.reg[kRsp] = g_sp;
        g_want.rip = reinterpret_cast<uint64_t>(vp_pe_probe_back);
        return write(context, g_want);
    }
    if (g_state == State::Answered) __builtin_longjmp(g_escape, 1);
    if (g_state != State::On) return pass_on(sig, info, context);
    FaultRegs r = read(context);
    const bool writing = load(context + g_at.rip - kErrorBeforeRip) & 2;
    bool handled;
    {
        const Timed timed(kCostFault);
        handled = fault_handle(code_of(sig), g_at.address ? info->address : 0, writing, &r);
    }
    if (handled) return write(context, r);
    pass_on(sig, info, context);
}

FaultRegs marks(uint64_t seed) {
    FaultRegs r{};
    for (uint64_t i = 0; i < kRegs; i++) r.reg[i] = seed + i, r.xmm[i] = {seed + 0x100 + i, seed + 0x200 + i};
    return r;
}

bool came_back() {
    for (int i = 0; i < kRegs; i++)
        if ((i != kRsp && g_out.reg[i] != g_want.reg[i]) || memcmp(&g_out.xmm[i], &g_want.xmm[i], sizeof g_out.xmm[i])) return false;
    return true;
}

__attribute__((noinline)) bool probe() {
    g_in = marks(0x5650a1a1c3c30000), g_want = marks(0x5650b2b2d4d40000);
    g_state = State::Asking;
    if (__builtin_setjmp(g_escape)) return false;
    vp_pe_probe(&g_in, &g_out, &g_sp);
    return g_state == State::Answered && came_back();
}

}

bool signals_install(SigActionFn fn, uint64_t game, uint64_t layer) {
    g_game = game, g_layer = layer;
    if (!fn) return logf("[pe] sin sigaction: un fallo de memoria del mod cerrara el juego"), false;
    g_sigaction = fn;
    const SigAction ours = {reinterpret_cast<void*>(&on_signal), kSigInfo | kNoDefer | kRestart, {}};
    int done = 0;
    while (done < kSignalCount && fn(kSignals[done], &ours, &g_before[done]) == 0) done++;
    if (done == kSignalCount && probe()) {
        g_state = State::On;
        logf("[pe] fallos de memoria: atendidos (rip en +%#x, xmm en +%#x%s)", g_at.rip, g_at.xmm[0], g_at.address ? "" : ", sin direccion");
        return true;
    }
    logf("[pe] fallos de memoria: %s; se quedan como estaban", done < kSignalCount ? "no se dejan apuntar" : g_state == State::Asking ? "no reconozco los registros" : "no se vuelve bien");
    g_state = State::Off;
    while (done-- > 0) fn(kSignals[done], &g_before[done], nullptr);
    return false;
}

}
}
