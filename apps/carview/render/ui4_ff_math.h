// Pure RE-verified math helpers for ShiftFixedFuncUiExecutor (#354 & #363).
// Covers IEC 61966-2-1 sRGB decode, D3D9 color/alpha stage combiner tables, BigPane01 crop,
// D3D9 half-pixel ortho & dual projection modes, FM3 VS pixel-snapping, and Loop-Blinn AA coverage.
#pragma once

#include <array>
#include <cstdint>

#include "shift/forzatech_ui4_stream_api.h"

namespace carview {

// Exact IEC 61966-2-1 sRGB -> linear channel decode (SetMaterial path; bypassed on FM3 or is_linear_input != 0).
float ui4_srgb_to_linear(float c);

// Exact Xbox 360 Xenos 4-segment PWL sRGB -> linear decode (knots 0.25 / 0.375 / 0.75; TextureSign::kGamma & CR1Font).
float ui4_xenos_pwl_to_linear(float c);

// Applies IEC 61966-2-1 sRGB -> linear to material RGB when gamma2_encode && !mat.is_linear_input (alpha untouched).
ShiftUi4FixedFuncMaterial ui4_prepare_material(const ShiftUi4FixedFuncMaterial& mat, bool gamma2_encode);

// Exact D3D9 texture color stage combiner float4 constants (#354 table: MOD/MOD2X/MOD4X/ADD/ADDSIGN/ADDSIGN2X/SUB).
std::array<float, 4> ui4_color_stage_constants(uint32_t d3d_texop);

// Exact D3D9 texture alpha stage combiner float4 constants (#354 table; arg2==3 overrides .y=0,.z=1).
std::array<float, 4> ui4_alpha_stage_constants(uint32_t d3d_texop, uint32_t arg2 = 0u);

// Exact BigPane01 local X scale (1 - |u0|), shift (-50 * u0), and U-coordinate crop (#354).
void ui4_apply_big_pane01_crop(float u0, float& in_out_x, float& in_out_u);

// Exact D3D9 ortho half-pixel projection (#354: M[3][0]=-(l+r+1)/(r-l), M[3][1]=-(t+b-1)/(t-b)).
// projection_mode == 0: exact 1280x720 D3D9 half-pixel (oracle); mode == 1: native aspect-preserving scaling.
std::array<float, 16> ui4_build_ortho_projection(float l, float r, float t, float b, float zn, float zf,
                                                 uint8_t projection_mode, uint32_t canvas_w, uint32_t canvas_h,
                                                 uint32_t target_w, uint32_t target_h);

// Cancels Xbox 360 D3D9 integer pixel-center offset (-1/W, +1/H) for Vulkan (0.5, 0.5) pixel centers.
std::array<float, 16> ui4_apply_d3d9_half_pixel_to_vulkan(const float proj[16], float vp_w, float vp_h);

// Scales a guest canvas-space viewport rect (vx, vy, vw, vh) into a target render surface (target_w x target_h)
// using aspect-preserving uniform scale with centered pillarbox/letterbox (exact 1.0x for 1280x720 & RTTs, 3.0x for 4K).
std::array<float, 4> ui4_scale_viewport_rect(float vx, float vy, float vw, float vh, uint32_t canvas_w,
                                             uint32_t canvas_h, uint32_t target_w, uint32_t target_h, bool is_rtt);

// Exact FM3 VS viewportSize pixel-snapping (#363): snaps clip.xy to half-pixel centers.
std::array<float, 2> ui4_fm3_pixel_snap_ndc(float clip_x, float clip_y, float clip_w, float vp_w, float vp_h);

// Multiplies two column-major 4x4 matrices (a * b).
std::array<float, 16> ui4_mul_mat4(const float a[16], const float b[16]);

// Decodes 0xAARRGGBB packed D3DCOLOR into normalized (r, g, b, a) floats.
std::array<float, 4> ui4_unpack_argb(uint32_t argb);

// CPU reference Loop-Blinn AA coverage: clamp(0.5 - g / |grad(g)|, 0, 1) with zero-gradient select guard (#363).
float ui4_loop_blinn_coverage(float u, float v, float dudx, float dudy, float dvdx, float dvdy, float sign);

// CPU reference Fixed-Function single-stage PS evaluator (matches ui4_ff.frag for unit & negative-control tests).
std::array<float, 4> ui4_eval_ff_pixel_ref(const std::array<float, 4>& vtx_col0, const std::array<float, 3>& vtx_col1,
                                           const std::array<float, 4>& tex_rgba, float saturation,
                                           const std::array<float, 4>& color_stage,
                                           const std::array<float, 4>& alpha_stage, float mat_opacity,
                                           bool gamma2_encode);

// CPU reference COverlayRenderer PS evaluator (matches ui4_overlay.frag, linear lerp, no sqrt encode).
std::array<float, 4> ui4_eval_overlay_pixel_ref(const std::array<float, 4>& vtx_rgba,
                                                const std::array<float, 4>& tex_rgba,
                                                const std::array<float, 4>& diffuse_rgba, float diffuse_w, float tex_w,
                                                const std::array<float, 4>& ambient_rgba, float override_tex_a,
                                                float override_tex_a_w, float global_alpha);

}  // namespace carview
