// Clean-room C ABI for guest-authoritative UI4 fixed-function & overlay command stream (Wave P2-0 / Render ABI v27).
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHIFT_UI4_STREAM_ABI_VERSION 1u

// Texture identity token resolved by host hook from guest CTexture* / RTT / movie / map handle.
typedef struct ShiftUi4TextureRef {
  uint64_t stable_id;  // Guest CTexture* / RTT key (0 = unbound/fallback).
  uint8_t
      kind;  // 0=none, 1=xds_vfs, 2=rtt_presentation, 3=rtt_livery, 4=rtt_thumbnail, 5=movie_yuv, 6=map_rt, 7=raw_rgba, 8=rtt_digital_gauge
  uint8_t is_srgb;  // 1 = hardware sRGB fetch.
  uint16_t width;
  uint16_t height;
  uint16_t reserved;
  const char* vfs_path;  // Optional canonical VFS path for kind=1 (xds).
} ShiftUi4TextureRef;

typedef struct ShiftUi4FixedFuncMaterial {
  float ambient[4];  // Linearized RGBA (or raw sRGB when is_linear_input == 0).
  float diffuse[4];
  float emissive[4];
  float specular[4];
  float specular_power;  // Material specular power.
  float opacity;         // Material opacity multiplier.
  float blur_step[2];    // Nonzero enables 3-tap directional blur.
  uint8_t specular_enabled;
  uint8_t is_linear_input;  // Mirrors guest linear-material bypass flag.
  uint8_t reserved[2];
} ShiftUi4FixedFuncMaterial;

typedef struct ShiftUi4FixedFuncLight {
  float position[4];
  float neg_dir_is_dir[4];  // .w = 1 for directional light.
  float ambient[4];
  float diffuse[4];
  float specular[4];
  float attenuation[4];
  float spot_flags[4];
} ShiftUi4FixedFuncLight;

typedef struct ShiftUi4TexStageState {
  ShiftUi4TextureRef tex;
  float uv_transform[16];  // Row-major 4x4 texture UV transform.
  float color_stage[4];    // 4-float color combiner weights.
  float alpha_stage[4];    // 4-float alpha combiner weights.
  float saturation;        // BT.709-2 luma desaturation factor.
  uint8_t addr_u;          // 0=WRAP, 1=MIRROR, 2=CLAMP, 3=BORDER.
  uint8_t addr_v;
  uint8_t filter_min;
  uint8_t filter_mag;
  uint32_t border_argb;
} ShiftUi4TexStageState;

typedef struct ShiftUi4RenderState {
  uint8_t alpha_blend_enable;
  uint8_t src_blend;
  uint8_t dst_blend;
  uint8_t blend_op;
  uint8_t alpha_test_enable;
  uint8_t alpha_func;
  uint8_t alpha_ref;
  uint8_t cull_mode;
  uint8_t z_enable;
  uint8_t z_write_enable;
  uint8_t z_func;
  uint8_t scissor_enable;
  uint8_t stencil_enable;
  uint8_t stencil_func;
  uint8_t stencil_ref;
  uint8_t stencil_pass;
  int32_t scissor_rect[4];  // x, y, w, h
  float viewport[6];        // x, y, w, h, min_z, max_z
} ShiftUi4RenderState;

typedef struct ShiftUi4TextEffects {
  uint8_t shadow_enabled;
  uint8_t outline_enabled;
  uint8_t bevel_enabled;
  uint8_t wordwrap;
  uint32_t shadow_argb;
  uint32_t outline_argb;
  float shadow_offset[2];
  float outline_thickness;
  float bevel_offset[2];
  float bevel_strength;
} ShiftUi4TextEffects;

typedef enum ShiftUi4CmdOpcode {
  SHIFT_UI4_CMD_BEGIN_PASS = 1,
  SHIFT_UI4_CMD_END_PASS = 2,
  SHIFT_UI4_CMD_DRAW_FF_MESH = 3,
  SHIFT_UI4_CMD_DRAW_TEXT = 4,
  SHIFT_UI4_CMD_DRAW_OVERLAY = 5,
  SHIFT_UI4_CMD_CUSTOM_MAP = 6,
  SHIFT_UI4_CMD_CUSTOM_MOVIE = 7,
  SHIFT_UI4_CMD_CUSTOM_PRESENT = 8,
  SHIFT_UI4_CMD_UPLOAD_RGBA_TEX = 9,
  SHIFT_UI4_OP_UPLOAD_RGBA_TEX = 9,
  SHIFT_UI4_CMD_CLEAR_DEPTH = 10,
  SHIFT_UI4_OP_CLEAR_DEPTH = 10,
  SHIFT_UI4_CMD_MAP_PASS_BEGIN = 11,
  SHIFT_UI4_OP_MAP_PASS_BEGIN = 11,
  SHIFT_UI4_CMD_MAP_DRAW = 12,
  SHIFT_UI4_OP_MAP_DRAW = 12,
  SHIFT_UI4_CMD_MAP_PASS_END = 13,
  SHIFT_UI4_OP_MAP_PASS_END = 13,
} ShiftUi4CmdOpcode;

typedef struct ShiftUi4FixedFuncCommandStream {
  uint32_t abi_version;  // SHIFT_UI4_STREAM_ABI_VERSION (1).
  uint32_t frame_index;
  uint32_t canvas_width;    // Authored UI canvas width (1280).
  uint32_t canvas_height;   // Authored UI canvas height (720).
  uint8_t projection_mode;  // 0 = exact 1280x720 D3D9 half-pixel (oracle), 1 = native swapchain 4K/ultrawide.
  uint8_t reserved[3];
  uint32_t command_count;
  const uint8_t* command_bytes;  // Packed length-prefixed ShiftUi4CmdOpcode records.
  uint32_t command_bytes_size;
} ShiftUi4FixedFuncCommandStream;

#ifdef __cplusplus
}
#endif
