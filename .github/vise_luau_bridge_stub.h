#pragma once
#include <stddef.h>
// Build-time compatibility shim: VISE pinned by dependencies.sh does not ship this header.
// VIModLoader only needs the type for its aggregate UI bridge; VISE Luau UI is not used by VISF test.
struct vise_luau_ui_bridge_v1 {
    size_t size;
    template <class... T> constexpr vise_luau_ui_bridge_v1(size_t s, T&&...) : size(s) {}
};