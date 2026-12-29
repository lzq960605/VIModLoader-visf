// Names and ids: GTA VI NativeDB (CC BY 4.0). See THIRD-PARTY.md.
#pragma once
#include <stdint.h>

typedef struct { const char* name; uint64_t id; uint64_t va; } vp_host_nat;
static const vp_host_nat vp_host_natives[] = {
  { "PLAYER_PED_ID", 0x6471f11ff69d8a77ull, 117948880ull },
  { "GET_ENTITY_MAX_HEALTH", 0x92e8f3c3ea28a89full, 116794992ull },
  { "SET_ENTITY_HEALTH", 0x742054ea53d89812ull, 116778640ull },
  { "GET_ENTITY_COORDS", 0x6c660bb25792a0f9ull, 116773600ull },
  { "GET_ENTITY_HEALTH", 0x158c3f087dc97878ull, 116773872ull },
  { "GET_FRAME_COUNT", 0x030eff3e882056a7ull, 117197376ull },
  { "GET_SYSTEM_TIME", 0xe81ca5834180ddabull, 117197424ull },
  { "GET_ID_OF_THIS_THREAD", 0x9410969faaada3cbull, 118241072ull },
  { "IS_THREAD_ACTIVE", 0x27059be8b91651c9ull, 118240544ull },
  { "_GET_ASPECT_RATIO", 0xf9f0fe6c20641ba6ull, 116927200ull },
  { "GET_ACTUAL_SCREEN_RESOLUTION", 0xb7ae79eb148bba50ull, 116940176ull },
  { "SET_SCRIPT_GFX_DRAW_ORDER", 0xe374c7eb303387c6ull, 116932352ull },
  { "SET_TEXT_RENDER_ID", 0xd72a98a81aaf321eull, 118555680ull },
  { "_BUSYSPINNER_SET_TEXT", 0x33bac61b8087328aull, 118554944ull },
  { "REQUEST_STREAMED_TEXTURE_DICT", 0x7564a64b94c1ff5eull, 116817840ull },
  { "DRAW_BINK_MOVIE", 0xc55c0c33d58cec75ull, 116914528ull },
  { "vp_ui_sprite_names", 0x8d4db9b0a2ce7065ull, 116934896ull },
  { "vp_ui_sprite_dict", 0x9f47b86cd5a28148ull, 116913648ull },
  { "vp_ui_sprite_16", 0x7ea9ce4910a25596ull, 116969808ull },
  { "_0x5A802FD298FC7A2C", 0x5a802fd298fc7a2cull, 118850480ull },
  { "IS_CONTROL_PRESSED", 0x6a8da5b50c5de432ull, 117642736ull },
  { "IS_CONTROL_JUST_PRESSED", 0xe224b6d0a7fbe8efull, 117646064ull },
  { "IS_CONTROL_JUST_RELEASED", 0x62c7be19af06bfdaull, 117646608ull },
  { "IS_CONTROL_RELEASED", 0x0c7788229b711c18ull, 117643888ull },
  { "GET_CONTROL_NORMAL", 0xacd84a9c13c36472ull, 117642080ull },
  { "GET_CONTROL_UNBOUND_NORMAL", 0x13adf63aa47b2f63ull, 117647328ull },
  { "GET_CONTROL_VALUE", 0x9792d3d826a18617ull, 117641184ull },
  { "DISABLE_CONTROL_ACTION", 0xf863094301664992ull, 117645600ull },
  { "SET_BLIP_SPRITE", 0xf812ada38b08b2cdull, 118573664ull },
  { "DISABLE_PLAYER_FIRING", 0x2a060376d68f6d60ull, 117956464ull },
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
