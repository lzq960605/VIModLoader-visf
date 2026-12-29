#pragma once
#include "abi.h"
#include "image.h"
#include "vise_abi.h"

namespace vp {
namespace pe {

void* vicehook_row(const char* name);
template <class R, class... A> MsFn<R, A...> vicehook_fn(const char* name) { return reinterpret_cast<MsFn<R, A...>>(vicehook_row(name)); }

const Table* vise_core_table();
void vise_add(const Image* image, const char* name);
void vise_start();

uint64_t vise_own_id(vise_str_view_t name);
struct ViseOwn { uint64_t id; const char* name; vise_status_t (*fn)(vise_native_ctx_v1*); };
bool vise_own_call(uint64_t id, vise_native_ctx_v1* c, vise_status_t* out);

extern const ViseOwn kPoseOwn[];
extern const int kPoseOwnCount;
const vise_anim_pose_api_v1* vise_pose_table();

const vise_draw_api_v1* vise_draw_begin();
const vise_luau_ui_bridge_v1* vise_luau_bridge();

}
}
