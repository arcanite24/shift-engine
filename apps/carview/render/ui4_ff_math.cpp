// Pure RE-verified math helpers for ShiftFixedFuncUiExecutor (#354 & #363).
#include "render/ui4_ff_math.h"

#include <algorithm>
#include <cmath>

namespace carview {

float ui4_srgb_to_linear(float c) {
  const float x = std::clamp(c, 0.0f, 1.0f);
  return (x <= 0.04045f) ? (x / 12.92f) : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

float ui4_xenos_pwl_to_linear(float c) {
  // Exact Xbox 360 Xenos hardware 4-segment PWL decode (matching ui4_ff.frag & xenos.cpp::PWLGammaToLinear):
  // knots 64/255, 96/255, 192/255; slopes (1,2,4,8)/1024; offsets (0,-64,-256,-1024); + trunc(lin*scale); /1023.
  const float g = std::clamp(c, 0.0f, 1.0f);
  float scale = 1.0f / 1024.0f;
  float offset = 0.0f;
  if (g >= 96.0f / 255.0f) {
    if (g >= 192.0f / 255.0f) {
      scale = 8.0f / 1024.0f;
      offset = -1024.0f;
    } else {
      scale = 4.0f / 1024.0f;
      offset = -256.0f;
    }
  } else if (g >= 64.0f / 255.0f) {
    scale = 2.0f / 1024.0f;
    offset = -64.0f;
  }
  float lin = g * (255.0f * 1024.0f * scale) + offset;
  lin += std::trunc(lin * scale);
  return lin * (1.0f / 1023.0f);
}

ShiftUi4FixedFuncMaterial ui4_prepare_material(const ShiftUi4FixedFuncMaterial& mat, bool gamma2_encode) {
  ShiftUi4FixedFuncMaterial out = mat;
  if (!gamma2_encode || mat.is_linear_input != 0u) return out;
  for (int i = 0; i < 3; ++i) {
    out.ambient[i] = ui4_srgb_to_linear(mat.ambient[i]);
    out.diffuse[i] = ui4_srgb_to_linear(mat.diffuse[i]);
    out.emissive[i] = ui4_srgb_to_linear(mat.emissive[i]);
    out.specular[i] = ui4_srgb_to_linear(mat.specular[i]);
  }
  return out;
}

std::array<float, 4> ui4_color_stage_constants(uint32_t d3d_texop) {
  // Exact verified TU4/FH2/FM3 .data table (#354):
  // 4:MOD=(1,1,0,0), 5:MOD2X=(1,2,0,0), 6:MOD4X=(1,4,0,0), 7:ADD=(0,1,1,0),
  // 8:ADDSIGN=(0,1,1,-0.5), 9:ADDSIGN2X=(0,2,1,-0.5), 10:SUB=(0,1,-1,0), default=(0,1,0,0).
  switch (d3d_texop) {
    case 4u:
      return {1.0f, 1.0f, 0.0f, 0.0f};
    case 5u:
      return {1.0f, 2.0f, 0.0f, 0.0f};
    case 6u:
      return {1.0f, 4.0f, 0.0f, 0.0f};
    case 7u:
      return {0.0f, 1.0f, 1.0f, 0.0f};
    case 8u:
      return {0.0f, 1.0f, 1.0f, -0.5f};
    case 9u:
      return {0.0f, 2.0f, 1.0f, -0.5f};
    case 10u:
      return {0.0f, 1.0f, -1.0f, 0.0f};
    default:
      return {0.0f, 1.0f, 0.0f, 0.0f};
  }
}

std::array<float, 4> ui4_alpha_stage_constants(uint32_t d3d_texop, uint32_t arg2) {
  // Exact verified TU4/FH2/FM3 alpha table (#354): 4..6=(1,{1,2,4},0,0); arg2==3 -> (1,0,1,0).
  if (arg2 == 3u && d3d_texop >= 4u && d3d_texop <= 6u) return {1.0f, 0.0f, 1.0f, 0.0f};
  switch (d3d_texop) {
    case 4u:
      return {1.0f, 1.0f, 0.0f, 0.0f};
    case 5u:
      return {1.0f, 2.0f, 0.0f, 0.0f};
    case 6u:
      return {1.0f, 4.0f, 0.0f, 0.0f};
    default:
      return {0.0f, 0.0f, 0.0f, 0.0f};
  }
}

void ui4_apply_big_pane01_crop(float u0, float& in_out_x, float& in_out_u) {
  const float scale = std::max(0.0f, 1.0f - std::fabs(u0));
  in_out_x = in_out_x * scale - 50.0f * u0;
  in_out_u = in_out_u * scale + std::max(0.0f, u0);
}

std::array<float, 16> ui4_build_ortho_projection(float l, float r, float t, float b, float zn, float zf,
                                                 uint8_t projection_mode, uint32_t canvas_w, uint32_t canvas_h,
                                                 uint32_t target_w, uint32_t target_h) {
  const float dx = (std::fabs(r - l) > 1e-5f) ? (r - l) : 1280.0f;
  const float dy = (std::fabs(b - t) > 1e-5f) ? (b - t) : 720.0f;
  const float dz = (std::fabs(zf - zn) > 1e-5f) ? (zf - zn) : 1.0f;

  // Aspect-preserving horizontal scale in native mode (1) for ultrawide/4K targets; exact 1:1 in oracle mode (0).
  // Emits D3D9 Y-up NDC (y=t -> +1, y=b -> -1); negative-height Vulkan viewport maps +1 -> top, -1 -> bottom.
  float sx = 2.0f / dx;
  float sy = -2.0f / dy;
  float tx = -(l + r) / dx;
  float ty = (t + b) / dy;

  if (projection_mode == 0u) {
    // Exact D3D9 half-pixel center offset in Y-up NDC (matches live Xenos proj[12]=-1/W, proj[13]=+1/H).
    tx = -(l + r + 1.0f) / dx;
    ty = (t + b + 1.0f) / dy;
    sy = -2.0f / dy;
  } else if (canvas_w > 0u && canvas_h > 0u && target_w > 0u && target_h > 0u) {
    const float src_aspect = float(canvas_w) / float(canvas_h);
    const float dst_aspect = float(target_w) / float(target_h);
    if (dst_aspect > src_aspect + 1e-3f) {
      sx *= (src_aspect / dst_aspect);
      tx *= (src_aspect / dst_aspect);
    } else if (dst_aspect + 1e-3f < src_aspect) {
      sy *= (dst_aspect / src_aspect);
      ty *= (dst_aspect / src_aspect);
    }
  }

  std::array<float, 16> m{};
  m[0] = sx;
  m[5] = sy;
  m[10] = 1.0f / dz;
  m[12] = tx;
  m[13] = ty;
  m[14] = -zn / dz;
  m[15] = 1.0f;
  return m;
}

std::array<float, 16> ui4_apply_d3d9_half_pixel_to_vulkan(const float proj[16], float vp_w, float vp_h) {
  std::array<float, 16> out{};
  for (size_t i = 0; i < 16u; ++i) out[i] = proj[i];
  if (vp_w <= 1.0f || vp_h <= 1.0f) return out;
  // Xbox 360 D3D9 pixel centers sit at (0,0) while Vulkan pixel centers sit at (0.5,0.5).
  // Left-multiplying clip.xy by T(+1/W, -1/H) shifts every vertex +0.5 px right & +0.5 px down in Y-down space,
  // cancelling D3D9's baked (-1/W, +1/H) ortho offset (and preserving perspective w-division).
  const float sx = 1.0f / vp_w;
  const float sy = -1.0f / vp_h;
  for (size_t c = 0; c < 4u; ++c) {
    const float w_row = proj[c * 4u + 3u];
    out[c * 4u + 0u] = proj[c * 4u + 0u] + sx * w_row;
    out[c * 4u + 1u] = proj[c * 4u + 1u] + sy * w_row;
  }
  return out;
}

std::array<float, 4> ui4_scale_viewport_rect(float vx, float vy, float vw, float vh, uint32_t canvas_w,
                                             uint32_t canvas_h, uint32_t target_w, uint32_t target_h, bool is_rtt) {
  const float tw = float(target_w);
  const float th = float(target_h);
  const float cw = (canvas_w > 0u) ? float(canvas_w) : tw;
  const float ch = (canvas_h > 0u) ? float(canvas_h) : th;
  const bool has_vp = (vw > 0.5f && vh > 0.5f);
  if (is_rtt || cw <= 0.5f || ch <= 0.5f || tw <= 0.5f || th <= 0.5f) {
    return has_vp ? std::array<float, 4>{vx, vy, vw, vh} : std::array<float, 4>{0.0f, 0.0f, tw, th};
  }
  const float scale = std::min(tw / cw, th / ch);
  const float ox = 0.5f * (tw - cw * scale);
  const float oy = 0.5f * (th - ch * scale);
  if (!has_vp) return {ox, oy, cw * scale, ch * scale};
  return {ox + vx * scale, oy + vy * scale, vw * scale, vh * scale};
}

std::array<float, 2> ui4_fm3_pixel_snap_ndc(float clip_x, float clip_y, float clip_w, float vp_w, float vp_h) {
  if (std::fabs(clip_w) <= 1e-6f || vp_w <= 0.0f || vp_h <= 0.0f) return {clip_x, clip_y};
  const float nx = clip_x / clip_w;
  const float ny = clip_y / clip_w;
  const float hx = 0.5f * vp_w;
  const float hy = 0.5f * vp_h;
  const float sx = std::floor((nx + 1.0f) * hx + 0.001f) * (2.0f / vp_w) - 1.0f;
  const float sy = (std::floor((ny + 1.0f) * hy + 0.001f) - 1.0f) * (2.0f / vp_h) - 1.0f;
  return {sx * clip_w, sy * clip_w};
}

std::array<float, 16> ui4_mul_mat4(const float a[16], const float b[16]) {
  std::array<float, 16> out{};
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a[k * 4 + r] * b[c * 4 + k];
      out[size_t(c * 4 + r)] = sum;
    }
  }
  return out;
}

std::array<float, 4> ui4_unpack_argb(uint32_t argb) {
  const float a = float((argb >> 24u) & 0xFFu) / 255.0f;
  const float r = float((argb >> 16u) & 0xFFu) / 255.0f;
  const float g = float((argb >> 8u) & 0xFFu) / 255.0f;
  const float b = float(argb & 0xFFu) / 255.0f;
  return {r, g, b, a};
}

float ui4_loop_blinn_coverage(float u, float v, float dudx, float dudy, float dvdx, float dvdy, float sign) {
  const float g = sign * (u * u - v);
  const float dgdx = sign * (2.0f * u * dudx - dvdx);
  const float dgdy = sign * (2.0f * u * dudy - dvdy);
  const float grad_len = std::sqrt(dgdx * dgdx + dgdy * dgdy);
  if (grad_len <= 1e-6f) return (g <= 0.0f) ? 1.0f : 0.0f;
  return std::clamp(0.5f - g / grad_len, 0.0f, 1.0f);
}

std::array<float, 4> ui4_eval_ff_pixel_ref(const std::array<float, 4>& vtx_col0, const std::array<float, 3>& vtx_col1,
                                           const std::array<float, 4>& tex_rgba, float saturation,
                                           const std::array<float, 4>& cs, const std::array<float, 4>& as,
                                           float mat_opacity, bool gamma2_encode) {
  const float luma = tex_rgba[0] * 0.2125f + tex_rgba[1] * 0.7154f + tex_rgba[2] * 0.0721f;
  std::array<float, 3> t{};
  for (int i = 0; i < 3; ++i) t[size_t(i)] = luma + (tex_rgba[size_t(i)] - luma) * saturation;

  std::array<float, 3> cur_rgb{};
  for (int i = 0; i < 3; ++i) {
    cur_rgb[size_t(i)] =
        (vtx_col0[size_t(i)] * (1.0f + cs[0] * (t[size_t(i)] - 1.0f)) + t[size_t(i)] * cs[2] + cs[3]) * cs[1];
  }
  const float cur_a =
      vtx_col0[3] + as[0] * (vtx_col0[3] * (as[1] * tex_rgba[3] - 1.0f) + (mat_opacity * tex_rgba[3]) * as[2]);

  std::array<float, 4> out{};
  for (int i = 0; i < 3; ++i) {
    const float lit = cur_rgb[size_t(i)] + vtx_col1[size_t(i)];
    out[size_t(i)] = gamma2_encode ? std::sqrt(std::fabs(lit)) : lit;
  }
  out[3] = cur_a;
  return out;
}

std::array<float, 4> ui4_eval_overlay_pixel_ref(const std::array<float, 4>& vtx_rgba,
                                                const std::array<float, 4>& tex_rgba,
                                                const std::array<float, 4>& diffuse_rgba, float diffuse_w, float tex_w,
                                                const std::array<float, 4>& ambient_rgba, float override_tex_a,
                                                float override_tex_a_w, float global_alpha) {
  std::array<float, 4> out{};
  for (int i = 0; i < 3; ++i) {
    const float base = vtx_rgba[size_t(i)] + (diffuse_rgba[size_t(i)] - vtx_rgba[size_t(i)]) * diffuse_w;
    out[size_t(i)] = base + (tex_rgba[size_t(i)] - base) * tex_w + ambient_rgba[size_t(i)];
  }
  const float tex_a = tex_rgba[3] + (override_tex_a - tex_rgba[3]) * override_tex_a_w;
  out[3] = (vtx_rgba[3] + (tex_a - vtx_rgba[3]) * tex_w + ambient_rgba[3]) * global_alpha;
  return out;
}

}  // namespace carview
