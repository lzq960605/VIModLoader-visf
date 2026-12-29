// Names and ids: GTA VI NativeDB (CC BY 4.0). See THIRD-PARTY.md.
#pragma once
#include <stdint.h>

typedef struct { const char* name; uint64_t id; uint64_t va; } vp_host_nat;
static const vp_host_nat vp_host_natives[] = {
  { "PLAYER_PED_ID", 0x6471f11ff69d8a77ull, 0x6fdcf50ull },
  { "GET_ENTITY_MAX_HEALTH", 0x92e8f3c3ea28a89full, 0x6ec7fe0ull },
  { "SET_ENTITY_HEALTH", 0x742054ea53d89812ull, 0x6ec3f70ull },
  { "GET_ENTITY_COORDS", 0x6c660bb25792a0f9ull, 0x6ec2bc0ull },
  { "GET_ENTITY_HEALTH", 0x158c3f087dc97878ull, 0x6ec2cd0ull },
  { "GET_FRAME_COUNT", 0x030eff3e882056a7ull, 0x6f2a680ull },
  { "GET_SYSTEM_TIME", 0xe81ca5834180ddabull, 0x6f2a6b0ull },
  { "GET_ID_OF_THIS_THREAD", 0x9410969faaada3cbull, 0x7022210ull },
  { "IS_THREAD_ACTIVE", 0x27059be8b91651c9ull, 0x7022170ull },
  { "_GET_ASPECT_RATIO", 0xf9f0fe6c20641ba6ull, 0x6ee8350ull },
  { "GET_ACTUAL_SCREEN_RESOLUTION", 0xb7ae79eb148bba50ull, 0x6eeb5d0ull },
  { "SET_SCRIPT_GFX_DRAW_ORDER", 0xe374c7eb303387c6ull, 0x6ee9770ull },
  { "SET_TEXT_RENDER_ID", 0xd72a98a81aaf321eull, 0x706e8e0ull },
  { "_BUSYSPINNER_SET_TEXT", 0x33bac61b8087328aull, 0x706e4e0ull },
  { "REQUEST_STREAMED_TEXTURE_DICT", 0x7564a64b94c1ff5eull, 0x6ecdc50ull },
  { "DRAW_BINK_MOVIE", 0xc55c0c33d58cec75ull, 0x6ee51e0ull },
  { "vp_ui_sprite_names", 0x8d4db9b0a2ce7065ull, 0x6eea130ull },
  { "vp_ui_sprite_dict", 0x9f47b86cd5a28148ull, 0x6ee4e70ull },
  { "vp_ui_sprite_16", 0x7ea9ce4910a25596ull, 0x6ef2eb0ull },
  { "_0x5A802FD298FC7A2C", 0x5a802fd298fc7a2cull, 0x70b7880ull },
  { "IS_CONTROL_PRESSED", 0x6a8da5b50c5de432ull, 0x6f92500ull },
  { "IS_CONTROL_JUST_PRESSED", 0xe224b6d0a7fbe8efull, 0x6f93200ull },
  { "IS_CONTROL_JUST_RELEASED", 0x62c7be19af06bfdaull, 0x6f93420ull },
  { "IS_CONTROL_RELEASED", 0x0c7788229b711c18ull, 0x6f92980ull },
  { "GET_CONTROL_NORMAL", 0xacd84a9c13c36472ull, 0x6f92270ull },
  { "GET_CONTROL_UNBOUND_NORMAL", 0x13adf63aa47b2f63ull, 0x6f936f0ull },
  { "GET_CONTROL_VALUE", 0x9792d3d826a18617ull, 0x6f91ef0ull },
  { "DISABLE_CONTROL_ACTION", 0xf863094301664992ull, 0x6f93030ull },
  { "SET_BLIP_SPRITE", 0xf812ada38b08b2cdull, 0x7073230ull },
  { "DISABLE_PLAYER_FIRING", 0x2a060376d68f6d60ull, 0x6fdecf0ull },
};
static const int vp_host_native_count = 30;

static inline const vp_host_nat* vp_host_native_by_name(const char* n) {
  for (int i = 0; i < vp_host_native_count; i++)
    if (__builtin_strcmp(vp_host_natives[i].name, n) == 0) return &vp_host_natives[i];
  return 0;
}

static inline uint64_t vp_host_native_va(uint64_t id) {
  for (int i = 0; i < vp_host_native_count; i++)
    if (vp_host_natives[i].id == id) return vp_host_natives[i].va;
  return 0;
}
