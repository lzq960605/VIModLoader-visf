// Names and ids: GTA VI NativeDB (CC BY 4.0). See THIRD-PARTY.md.
#pragma once
#include <stdint.h>
typedef struct { uint64_t id; uint64_t va; const char* name; } vp_nat;
static const vp_nat vp_natives[] = {
  { 0x6471f11ff69d8a77ull, 0x6fdcf50ull, "PLAYER_PED_ID" },
  { 0x92e8f3c3ea28a89full, 0x6ec7fe0ull, "GET_ENTITY_MAX_HEALTH" },
  { 0x742054ea53d89812ull, 0x6ec3f70ull, "SET_ENTITY_HEALTH" },
};
static const int vp_native_count = 3;
