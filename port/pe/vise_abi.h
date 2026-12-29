// Based on VISE (MIT). See THIRD-PARTY.md.
#pragma once
#include "abi.h"
#ifndef _WIN32
#define _WIN32 1
#define VP_NOT_WINDOWS
#endif
#pragma push_macro("__cdecl")
#undef __cdecl
#define __cdecl VP_MS
#include "../../ref/vise/sdk/include/vise.h"
#include "../../ref/vise/plugins/luau/include/vise_luau_bridge.h"
#pragma pop_macro("__cdecl")
#undef VISE_CALL
#define VISE_CALL VP_MS
#ifdef VP_NOT_WINDOWS
#undef _WIN32
#undef VP_NOT_WINDOWS
#endif
