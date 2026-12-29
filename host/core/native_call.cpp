#include "native_call.h"

namespace vp {

namespace {
LockOps g_lock_ops{0, 0};
bool g_in_call = false;
const void* g_own_ctx = nullptr;

Status validate(uint64_t handler_va, uint64_t lock_va, const uint64_t* args, size_t argc,
                const uint64_t* ret) {
    if (g_in_call) return Status::Nested;
    if (handler_va == 0) return Status::NullHandler;
    const bool has_ops = g_lock_ops.take_va != 0 && g_lock_ops.release_va != 0;
    if (lock_va != 0 && !has_ops) return Status::NoLockOps;
    if (argc > kMaxArgs) return Status::TooManyArgs;
    if (argc > 0 && args == nullptr) return Status::NullArgs;
    if (ret == nullptr) return Status::NullRet;
    return Status::Ok;
}
}

const char* status_name(Status s) {
    switch (s) {
    case Status::Ok: return "ok";
    case Status::NullHandler: return "null-handler";
    case Status::NoLockOps: return "no-lock-ops";
    case Status::TooManyArgs: return "too-many-args";
    case Status::NullArgs: return "null-args";
    case Status::NullRet: return "null-ret";
    case Status::Nested: return "nested";
    }
    return "?";
}

void set_lock_ops(const LockOps& ops) { g_lock_ops = ops; }
LockOps lock_ops() { return g_lock_ops; }
bool in_call() { return g_in_call; }
bool is_own_ctx(const void* ctx) { return ctx && __atomic_load_n(&g_own_ctx, __ATOMIC_ACQUIRE) == ctx; }

CallResult call(uint64_t handler_va, uint64_t lock_va, const uint64_t* args, size_t argc,
                uint64_t* ret) {
    const Status st = validate(handler_va, lock_va, args, argc, ret);
    if (st != Status::Ok) return {st, 0};

    uint64_t cells[kMaxArgs] = {};
    for (size_t i = 0; i < argc; i++) cells[i] = args[i];

    NativeCtx ctx{};
    ctx.args = cells;
    ctx.ret = ret;
    ctx.argc = static_cast<uint32_t>(argc);
    ctx.slot = kCtxSlot;

    g_in_call = true;
    __atomic_store_n(&g_own_ctx, static_cast<const void*>(&ctx), __ATOMIC_RELEASE);
    const uint64_t rax = lock_va == 0
                             ? vp_invoke_aligned(handler_va, &ctx)
                             : vp_native_call_raw(handler_va, &ctx, lock_va, g_lock_ops.take_va,
                                                  g_lock_ops.release_va);
    __atomic_store_n(&g_own_ctx, static_cast<const void*>(nullptr), __ATOMIC_RELEASE);
    g_in_call = false;
    return {Status::Ok, rax};
}

}
