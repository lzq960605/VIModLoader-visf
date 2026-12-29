#include "except.h"

#include <string.h>

#include "pc_absent.h"
#include "pc_natives.h"
#include "pcimage.h"
#include "vectored.h"
#include "win.h"

extern "C" {
#define VP_LOCAL __attribute__((visibility("hidden")))
VP_LOCAL void vp_pe_capture();
VP_LOCAL void vp_pe_throw();
VP_LOCAL void vp_pe_raise();
VP_LOCAL void vp_pe_memcpy();
VP_LOCAL void vp_pe_memmove();
VP_LOCAL void vp_pe_memset();
VP_LOCAL extern const uint8_t vp_pe_copy_begin[], vp_pe_copy_end[];
[[noreturn]] VP_LOCAL void vp_pe_resume(const vp::pe::Context* c);
VP_LOCAL uint64_t vp_pe_call_catch(uint64_t fn, uint64_t a, uint64_t b, const void* bridge);
VP_LOCAL extern const uint8_t vp_pe_catch_back[];
}

namespace vp {
namespace pe {
namespace {

constexpr uint32_t kUnwinding = 2, kTargetUnwind = 0x20, kCppCode = 0xe06d7363u, kConsolidate = 0x80000029u;
constexpr uint8_t kHasHandler = 3, kChained = 4;
constexpr int kMaxFrames = 256;

struct Record {
    uint32_t code, flags;
    Record* next;
    uint64_t address;
    uint32_t count, pad;
    uint64_t info[15];
};
struct Dispatcher {
    uint64_t pc, image;
    const FunctionRow* function;
    uint64_t frame, target;
    Context* context;
    void* handler;
    const void* data;
    void* history;
    uint32_t scope, fill;
};
using Handler = MsFn<int, Record*, uint64_t, Context*, Dispatcher*>;

struct Bridge {
    Context at;
    bool exact;
    int state;
    Record record;
};

struct Landing {
    bool found, resume_here;
    uint64_t frame, ip;
    uint64_t catch_at, establisher;
    int state;
    void* back[5];
    bool theirs;
    uint64_t value;
    Context* context;
    bool exact;
    const Bridge* via;
    Landing* outer;
};
Landing* g_landing;
int g_nested;
void land(uint64_t frame, uint64_t ip, uint64_t catch_at, uint64_t establisher, int state) {
    Landing& l = *g_landing;
    l.found = true, l.frame = frame, l.ip = ip, l.catch_at = catch_at, l.establisher = establisher, l.state = state;
}

const FunctionRow* function_at(const Image& m, uint64_t pc) {
    const uint32_t at = static_cast<uint32_t>(pc - reinterpret_cast<uint64_t>(m.base));
    uint32_t lo = 0, hi = m.function_count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (m.functions[mid].end <= at) lo = mid + 1;
        else hi = mid;
    }
    return lo < m.function_count && m.functions[lo].begin <= at ? &m.functions[lo] : nullptr;
}
const Image* image_at(uint64_t pc) {
    const Module* const m = module_at(reinterpret_cast<const void*>(pc));
    return m ? m->image : nullptr;
}
uint64_t word_at(uint64_t p) { return *reinterpret_cast<const uint64_t*>(p); }

struct Unwound { uint64_t frame; void* handler; const void* data; };

Unwound unwind(const Image& m, uint64_t pc, const FunctionRow* f, Context* c) {
    Unwound out{};
    const uint8_t* const base = m.base;
    uint32_t offset = static_cast<uint32_t>(pc - reinterpret_cast<uint64_t>(base)) - f->begin;
    bool first = true;
    for (;;) {
        const uint8_t* const info = base + f->unwind;
        const uint8_t flags = info[0] >> 3, count = info[2], frame_reg = info[3] & 15, frame_at = info[3] >> 4;
        const uint16_t* const codes = reinterpret_cast<const uint16_t*>(info + 4);
        if (first) {
            bool ready = offset >= info[1];
            for (int i = 0; i < count && !ready; i++) ready = (codes[i] >> 8 & 15) == 3 && offset >= (codes[i] & 0xff);
            out.frame = frame_reg && ready ? c->reg[frame_reg] - 16ull * frame_at : c->reg[kRsp];
        }
        for (int i = 0; i < count;) {
            const uint8_t at = codes[i] & 0xff, op = codes[i] >> 8 & 15, arg = codes[i] >> 12;
            const bool done = at <= offset;
            const uint16_t* const more = codes + i + 1;
            const uint32_t far = op == 5 || op == 9 || (op == 1 && arg) ? more[0] | uint32_t{more[1]} << 16 : 0;
            uint64_t& rsp = c->reg[kRsp];
            i++;
            switch (op) {
                case 0: if (done) c->reg[arg] = word_at(rsp), rsp += 8; break;
                case 1: if (done) rsp += arg ? far : 8u * more[0]; i += arg ? 2 : 1; break;
                case 2: if (done) rsp += 8u * arg + 8; break;
                case 3: if (done) rsp = c->reg[frame_reg] - 16ull * frame_at; break;
                case 4: if (done) c->reg[arg] = word_at(out.frame + 8u * more[0]); i += 1; break;
                case 5: if (done) c->reg[arg] = word_at(out.frame + far); i += 2; break;
                case 8: if (done) memcpy(&c->xmm[arg], reinterpret_cast<const void*>(out.frame + 16u * more[0]), 16); i += 1; break;
                case 9: if (done) memcpy(&c->xmm[arg], reinterpret_cast<const void*>(out.frame + far), 16); i += 2; break;
                case 10: if (done) rsp = word_at(rsp + (arg ? 8 : 0) + 24); break;
                default: break;
            }
        }
        const uint8_t* const tail = info + 4 + 2 * ((count + 1) & ~1);
        if (flags & kChained) {
            f = reinterpret_cast<const FunctionRow*>(tail);
            offset = ~0u, first = false;
            continue;
        }
        if (flags & kHasHandler && static_cast<uint32_t>(pc - reinterpret_cast<uint64_t>(base)) - f->begin >= info[1]) {
            uint32_t at;
            memcpy(&at, tail, 4);
            out.handler = m.base + at;
            out.data = tail + 4;
        }
        break;
    }
    c->rip = word_at(c->reg[kRsp]);
    c->reg[kRsp] += 8;
    return out;
}

bool step(Context* c, uint64_t pc, Unwound* u, const Image** m, const FunctionRow** f) {
    *m = image_at(pc);
    if (!*m) return false;
    *f = function_at(**m, pc);
    if (*f) return *u = unwind(**m, pc, *f, c), true;
    *u = Unwound{c->reg[kRsp], nullptr, nullptr};
    c->rip = word_at(c->reg[kRsp]);
    c->reg[kRsp] += 8;
    return true;
}

const Bridge* cross(Context* now, bool* exact) {
    if (now->rip != reinterpret_cast<uint64_t>(vp_pe_catch_back)) return nullptr;
    const Bridge* const b = reinterpret_cast<const Bridge*>(word_at(now->reg[kRsp] + 32));
    return *now = b->at, *exact = b->exact, b;
}

bool walk(Record* r, const Context& from, bool exact, Landing* stop, Bridge* landed) {
    Context now = from;
    const Bridge* via = nullptr;
    for (int i = 0; i < kMaxFrames; i++) {
        const bool here = exact;
        const uint64_t pc = exact ? now.rip : now.rip - 1;
        exact = false;
        Context caller = now;
        Unwound u;
        const Image* m;
        const FunctionRow* f;
        if (!step(&caller, pc, &u, &m, &f)) return false;
        const bool last = stop && u.frame == stop->frame;
        if (u.handler) {
            Dispatcher d{pc, reinterpret_cast<uint64_t>(m->base), f, u.frame, stop ? stop->ip : 0, &now, u.handler, u.data, nullptr, 0, 0};
            r->flags = stop ? (kUnwinding | (last ? kTargetUnwind : 0)) : 0;
            g_landing->via = via;
            reinterpret_cast<Handler>(u.handler)(r, u.frame, &now, &d);
            if (!stop && g_landing->found) return true;
        }
        if (last) return landed->at = now, landed->exact = here, true;
        now = caller;
        via = cross(&now, &exact);
    }
    return false;
}

bool finish(Landing* l, Record* r) {
    Bridge b{};
    if (!walk(r, *l->context, l->exact, l, &b)) return false;
    b.state = l->state, b.record = *r;
    g_landing = l->outer, g_nested--;
    uint64_t ip = l->ip;
    if (l->theirs && r->code == kConsolidate)
        ip = vp_pe_call_catch(r->info[0], reinterpret_cast<uint64_t>(r), 0, &b);
    else if (l->catch_at)
        ip = vp_pe_call_catch(l->catch_at, l->establisher, l->establisher, &b);
    *l->context = b.at;
    l->context->rip = ip;
    l->context->reg[kRax] = l->theirs ? l->value : r->code;
    return true;
}

bool dispatch(Record* r, Context* c) {
    if (g_nested >= 3) return false;
    Landing landing{};
    landing.context = c, landing.exact = r->code != kCppCode, landing.outer = g_landing;
    g_nested++, g_landing = &landing;
    if (const int back = __builtin_setjmp(landing.back)) {
        (void)back;
        return true;
    }
    if (walk(r, *c, landing.exact, nullptr, nullptr)) {
        if (!landing.resume_here) { if (finish(&landing, r)) return true; }
        else return g_landing = landing.outer, g_nested--, true;
    }
    return g_landing = landing.outer, g_nested--, false;
}

struct Scope { uint32_t begin, end, handler, target; };
VP_MS int c_specific_handler(Record* r, uint64_t frame, Context* c, Dispatcher* d) {
    constexpr int kSearch = 1;
    constexpr uint32_t kAlways = 1;
    const uint32_t count = *static_cast<const uint32_t*>(d->data), pc = static_cast<uint32_t>(d->pc - d->image);
    const Scope* const scopes = reinterpret_cast<const Scope*>(static_cast<const uint32_t*>(d->data) + 1);
    for (; d->scope < count; d->scope++) {
        const Scope& s = scopes[d->scope];
        if (pc < s.begin || pc >= s.end) continue;
        if (r->flags & kUnwinding) {
            if ((r->flags & kTargetUnwind) && s.target && d->image + s.target == d->target) break;
            if (!s.target) reinterpret_cast<MsFn<void, int, uint64_t>>(d->image + s.handler)(1, frame);
            continue;
        }
        if (!s.target) continue;
        struct { Record* r; Context* c; } both{r, c};
        const int answer = s.handler == kAlways ? 1 : reinterpret_cast<MsFn<int, void*, uint64_t>>(d->image + s.handler)(&both, frame);
        if (answer < 0) return g_landing->found = g_landing->resume_here = true, 0;
        if (answer > 0) return land(frame, d->image + s.target, 0, 0, 0), kSearch;
    }
    return kSearch;
}

struct FuncInfo { uint32_t magic, states, unwind_map, tries, try_map, ips, ip_map, help, types, flags; };
struct UnwindRow { int32_t to; uint32_t action; };
struct TryRow { int32_t low, high, catch_high; uint32_t catches, catch_map; };
struct CatchRow { uint32_t adjectives, type, object, handler, frame; };
struct IpRow { uint32_t ip; int32_t state; };
template <class T> const T* rva(const Dispatcher* d, uint32_t at) { return reinterpret_cast<const T*>(d->image + at); }

int state_at(const Dispatcher* d, const FuncInfo& f) {
    const uint32_t pc = static_cast<uint32_t>(d->pc - d->image);
    const IpRow* const rows = rva<IpRow>(d, f.ip_map);
    int state = -1;
    for (uint32_t i = 0; i < f.ips && rows[i].ip <= pc; i++) state = rows[i].state;
    return state;
}

bool catches(const Record* r, const Dispatcher* d, const CatchRow& c) {
    if (c.type == 0) return true;
    constexpr size_t kName = 16;
    const char* const want = rva<char>(d, c.type + kName);
    const uint64_t base = r->info[3];
    const uint32_t* const thrown = reinterpret_cast<const uint32_t*>(r->info[2]);
    const uint32_t* const list = reinterpret_cast<const uint32_t*>(base + thrown[3]);
    for (uint32_t i = 0; i < list[0]; i++) {
        const uint32_t* const type = reinterpret_cast<const uint32_t*>(base + list[1 + i]);
        if (!strcmp(want, reinterpret_cast<const char*>(base + type[1] + kName))) return true;
    }
    return false;
}

void give_object(const Record* r, const CatchRow& c, uint64_t frame) {
    constexpr uint32_t kByReference = 8;
    if (!c.object) return;
    void* const slot = reinterpret_cast<void*>(frame + c.object);
    if (c.adjectives & kByReference || c.type == 0) {
        memcpy(slot, &r->info[1], 8);
        return;
    }
    const uint64_t base = r->info[3];
    const uint32_t* const list = reinterpret_cast<const uint32_t*>(base + reinterpret_cast<const uint32_t*>(r->info[2])[3]);
    const uint32_t* const type = reinterpret_cast<const uint32_t*>(base + list[1]);
    memcpy(slot, reinterpret_cast<const void*>(r->info[1]), type[5]);
}

struct Funclet { const TryRow* of; uint64_t frame; };
Funclet funclet_at(const Dispatcher* d, const FuncInfo& f, uint64_t frame) {
    const TryRow* const tries = rva<TryRow>(d, f.try_map);
    for (uint32_t t = 0; t < f.tries; t++) {
        const CatchRow* const rows = rva<CatchRow>(d, tries[t].catch_map);
        for (uint32_t i = 0; i < tries[t].catches; i++)
            if (rows[i].handler == d->function->begin) return {&tries[t], word_at(frame + rows[i].frame)};
    }
    return {nullptr, frame};
}

void unwind_states(const Dispatcher* d, const FuncInfo& f, uint64_t frame, int from, int to) {
    const UnwindRow* const rows = rva<UnwindRow>(d, f.unwind_map);
    for (int s = from; s > to && s >= 0 && s < static_cast<int>(f.states);) {
        const UnwindRow row = rows[s];
        if (row.action) reinterpret_cast<MsFn<void, uint64_t, uint64_t>>(d->image + row.action)(frame, frame);
        s = row.to;
    }
}

VP_MS int cxx_frame_handler(Record* r, uint64_t frame, Context*, Dispatcher* d) {
    constexpr int kSearch = 1;
    const FuncInfo& f = *rva<FuncInfo>(d, *static_cast<const uint32_t*>(d->data));
    if (r->code != kCppCode) return kSearch;
    const Funclet in = funclet_at(d, f, frame);
    const int floor = in.of ? in.of->high : -1;
    const int state = g_landing->via ? g_landing->via->state : state_at(d, f);
    if (r->flags & kUnwinding) {
        unwind_states(d, f, in.frame, state, r->flags & kTargetUnwind ? g_landing->state : floor);
        return kSearch;
    }
    const TryRow* const tries = rva<TryRow>(d, f.try_map);
    for (uint32_t t = 0; t < f.tries; t++) {
        if (tries[t].low <= floor || state < tries[t].low || state > tries[t].high) continue;
        const CatchRow* const rows = rva<CatchRow>(d, tries[t].catch_map);
        for (uint32_t i = 0; i < tries[t].catches; i++) {
            if (!catches(r, d, rows[i])) continue;
            give_object(r, rows[i], in.frame);
            land(frame, 0, d->image + rows[i].handler, in.frame, tries[t].low - 1);
            return kSearch;
        }
    }
    return kSearch;
}

[[noreturn]] void give_up(const Record& r) {
    const Module* const m = module_at(reinterpret_cast<const void*>(r.address));
    logf("[pe] excepcion %#x que nadie atiende, en %s+%#llx", r.code, m ? m->name : "?",
         static_cast<unsigned long long>(m ? r.address - reinterpret_cast<uint64_t>(m->base) : r.address));
    __builtin_trap();
}

const FunctionRow* RtlLookupFunctionEntry(uint64_t pc, uint64_t* base, void*) {
    const Image* const m = image_at(pc);
    if (!m) return nullptr;
    *base = reinterpret_cast<uint64_t>(m->base);
    return function_at(*m, pc);
}
void* RtlVirtualUnwind(uint32_t, uint64_t, uint64_t pc, const FunctionRow* f, Context* c, const void** data, uint64_t* frame, void*) {
    const Image* const m = image_at(pc);
    if (!m || !f) return c->rip = 0, nullptr;
    const Unwound u = unwind(*m, pc, f, c);
    *data = u.data;
    *frame = u.frame;
    return u.handler;
}
void RtlUnwindEx(uint64_t frame, uint64_t ip, Record* r, uint64_t value, Context*, void*) {
    if (!g_landing || g_landing->found || !r) {
        logf("[pe] RtlUnwindEx fuera de una excepcion");
        __builtin_trap();
    }
    Landing* const l = g_landing;
    l->found = l->theirs = true;
    l->frame = frame, l->ip = ip, l->value = value;
    if (!finish(l, r)) give_up(*r);
    __builtin_longjmp(l->back, 1);
}
void RtlUnwind(uint64_t frame, uint64_t ip, Record* r, uint64_t value) { RtlUnwindEx(frame, ip, r, value, nullptr, nullptr); }
int UnhandledExceptionFilter(void* both) {
    give_up(**static_cast<Record**>(both));
}

const Row kRows[] = {
    {"RtlCaptureContext", reinterpret_cast<void*>(&vp_pe_capture)}, VP_ROW(RtlLookupFunctionEntry), VP_ROW(RtlVirtualUnwind),
    VP_ROW(RtlUnwindEx), VP_ROW(RtlUnwind),
    VP_ROW(UnhandledExceptionFilter), {"__C_specific_handler", reinterpret_cast<void*>(&c_specific_handler)},
    {"__CxxFrameHandler3", reinterpret_cast<void*>(&cxx_frame_handler)}, {"_CxxThrowException", reinterpret_cast<void*>(&vp_pe_throw)},
    {"RaiseException", reinterpret_cast<void*>(&vp_pe_raise)}, {"memcpy", reinterpret_cast<void*>(&vp_pe_memcpy)},
    {"memmove", reinterpret_cast<void*>(&vp_pe_memmove)}, {"memset", reinterpret_cast<void*>(&vp_pe_memset)},
};
const Table kTable = table_of(kRows);

void rethrown(Record* r, const Context& from) {
    Context now = from;
    bool exact = false;
    for (int i = 0; i < kMaxFrames; i++) {
        Unwound u;
        const Image* m;
        const FunctionRow* f;
        if (!step(&now, now.rip - !exact, &u, &m, &f)) return;
        exact = false;
        if (const Bridge* const b = cross(&now, &exact)) return void(memcpy(r->info, b->record.info, sizeof r->info));
    }
}
[[noreturn]] void raise(Record* r, Context* c) {
    if (!vectored_ask(r, c) && !dispatch(r, c)) give_up(*r);
    vp_pe_resume(c);
}

}

const Table* except_table() { return &kTable; }

static bool to_native(FaultRegs* r) {
    uint64_t id;
    if (!pc_holds(r->rip) || !pc_native_at(static_cast<uint32_t>(r->rip - pc_base()), &id)) return false;
    r->reg[kRdx] = id;
    r->rip = pc_native_gate();
    return true;
}

static void give_back(const Context& c, FaultRegs* r) {
    memcpy(r->reg, c.reg, sizeof c.reg);
    memcpy(r->xmm, c.xmm, sizeof c.xmm);
    r->rip = c.rip;
}

bool fault_handle(uint32_t code, uint64_t address, bool writing, FaultRegs* r) {
    if (to_native(r) || (code == kAccessViolation && !writing && !pc_holds(r->rip) && pc_absent_read(address))) return true;
    Context c{};
    memcpy(c.reg, r->reg, sizeof c.reg);
    memcpy(c.xmm, r->xmm, sizeof c.xmm);
    c.rip = r->rip;
    const uint8_t* const at = reinterpret_cast<const uint8_t*>(c.rip);
    const bool copying = at >= vp_pe_copy_begin && at < vp_pe_copy_end;
    Record rec{code, 0, nullptr, c.rip, code == kAccessViolation ? 2u : 0u, 0, {writing, address}};
    if ((copying || pc_holds(c.rip) || image_at(c.rip)) && vectored_ask(&rec, &c)) return give_back(c, r), true;
    if (copying) {
        c.reg[kRdi] = c.reg[kR9];
        c.reg[kRsi] = c.reg[kR10];
        c.rip = word_at(c.reg[kRsp]);
        c.reg[kRsp] += 8;
        c.rip -= 1;
    }
    if (pc_holds(c.rip)) {
        logf("[pe] el mod llama a una funcion del juego de PC: +%#llx", static_cast<unsigned long long>(c.rip - pc_base()));
        c.rip = word_at(c.reg[kRsp]) - 1;
        c.reg[kRsp] += 8;
    }
    if (!image_at(c.rip)) return false;
    rec.address = c.rip;
    if (!dispatch(&rec, &c)) return false;
    return give_back(c, r), true;
}

}
}

extern "C" VP_LOCAL void vp_pe_on_throw(uint64_t object, uint64_t info, uint64_t, uint64_t, vp::pe::Context* c) {
    using namespace vp::pe;
    const Module* const m = module_at(reinterpret_cast<const void*>(info));
    Record r{kCppCode, 1, nullptr, c->rip, 4, 0, {0x19930520, object, info, m ? reinterpret_cast<uint64_t>(m->base) : 0}};
    if (!info) rethrown(&r, *c);
    if (!r.info[2]) give_up(r);
    raise(&r, c);
}
extern "C" VP_LOCAL void vp_pe_on_raise(uint64_t code, uint64_t flags, uint64_t count, const uint64_t* info, vp::pe::Context* c) {
    using namespace vp::pe;
    Record r{static_cast<uint32_t>(code), static_cast<uint32_t>(flags), nullptr, c->rip, static_cast<uint32_t>(count), 0, {}};
    for (uint64_t i = 0; info && i < count && i < 15; i++) r.info[i] = info[i];
    raise(&r, c);
}
