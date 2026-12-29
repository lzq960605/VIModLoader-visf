#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

struct SigAction {
    void* handler;
    int32_t flags;
    uint32_t mask[4];
};
using SigActionFn = int (*)(int sig, const SigAction* now, SigAction* before);

bool signals_install(SigActionFn fn, uint64_t game, uint64_t layer);

}
}
