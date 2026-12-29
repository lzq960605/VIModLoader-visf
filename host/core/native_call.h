#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {

enum class Status : int {
    Ok = 0,
    NullHandler,
    NoLockOps,
    TooManyArgs,
    NullArgs,
    NullRet,
    Nested,
};

const char* status_name(Status s);

constexpr size_t kMaxArgs = 16;
constexpr uint32_t kCtxSlot = 2;

struct NativeCtx {
    uint64_t* args;
    uint64_t* ret;
    uint32_t argc;
    uint32_t slot;
};
static_assert(offsetof(NativeCtx, args) == 0x00, "ctx.args");
static_assert(offsetof(NativeCtx, ret) == 0x08, "ctx.ret");
static_assert(offsetof(NativeCtx, argc) == 0x10, "ctx.argc");
static_assert(offsetof(NativeCtx, slot) == 0x14, "ctx.slot");
static_assert(sizeof(NativeCtx) == 0x18, "ctx = 0x18 bytes");

struct LockOps {
    uint64_t take_va;
    uint64_t release_va;
};

void set_lock_ops(const LockOps& ops);
LockOps lock_ops();

struct CallResult {
    Status status;
    uint64_t rax;
};

CallResult call(uint64_t handler_va, uint64_t lock_va, const uint64_t* args, size_t argc,
                uint64_t* ret);

bool in_call();
bool is_own_ctx(const void* ctx);

}

extern "C" {
uint64_t vp_native_call_raw(uint64_t handler, void* ctx, uint64_t lock, uint64_t take,
                            uint64_t release);
uint64_t vp_invoke_aligned(uint64_t fn, void* arg);
}
