#include "console_host.h"

#include "addresses_gen.h"
#include "native_bridge.h"
#include "native_call.h"

namespace vp {

bool console_init() {
    bridge_set_lock_of(nullptr);
#if defined(VP_LOCK_TAKE) && defined(VP_LOCK_RELEASE)
    set_lock_ops({VP_LOCK_TAKE, VP_LOCK_RELEASE});
    return true;
#else
    return false;
#endif
}

}
