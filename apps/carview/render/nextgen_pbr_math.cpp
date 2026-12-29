#include "render/nextgen_pbr_math.h"

#include <algorithm>
#include <cmath>

namespace carview::modern {

float hable_unnorm(float x, const HableParams& p) {
  const float xc = std::max(x, 0.0f);
  const float num = xc * (p.a * xc + p.c * p.b) + p.d * p.e;
  const float den = xc * (p.a * xc + p.b) + p.d * p.f;
  return (den > 1e-7f) ? (num / den - p.e / std::max(p.f, 1e-6f)) : 0.0f;
}

float hable_norm(float x, const HableParams& p) {
  const float w = std::max(hable_unnorm(std::max(p.white, 0.1f), p), 1e-5f);
  return std::clamp(hable_unnorm(x, p) / w, 0.0f, 1.0f);
}

float hable_inverse_analytical(float y, const HableParams& p) {
  const float yc = std::clamp(y, 0.0f, 0.9999f);
  const float w = std::max(hable_unnorm(std::max(p.white, 0.1f), p), 1e-5f);
  const float e_over_f = p.e / std::max(p.f, 1e-6f);
  const float u = std::min(yc * w + e_over_f, 0.9995f);
  const float aq = p.a * (1.0f - u);
  const float bq = p.b * (p.c - u);
  const float cq = p.d * (p.e - u * p.f);
  if (std::fabs(aq) < 1e-6f) {
    return (std::fabs(bq) > 1e-7f) ? std::max(-cq / bq, 0.0f) : 0.0f;
  }
  const float disc = std::max(bq * bq - 4.0f * aq * cq, 0.0f);
  return std::max((-bq + std::sqrt(disc)) / (2.0f * aq), 0.0f);
}

void resolve_tonemap_msaa_4x(const float samples[4][3], const HableParams& p, float exposure, float out_rgb[3]) {
  const float exp_safe = std::max(exposure, 1e-4f);
  float acc[3] = {0.0f, 0.0f, 0.0f};
  for (int i = 0; i < 4; ++i) {
    for (int c = 0; c < 3; ++c) {
      const float v = std::isfinite(samples[i][c]) ? std::clamp(samples[i][c], 0.0f, 64.0f) : 0.0f;
      acc[c] += hable_norm(v * exp_safe, p);
    }
  }
  for (int c = 0; c < 3; ++c) {
    out_rgb[c] = hable_inverse_analytical(acc[c] * 0.25f, p) / exp_safe;
  }
}

void apply_xb1_hue_cap(const float rgb[3], float cap, float out_rgb[3]) {
  const float r = std::max(rgb[0], 0.0f);
  const float g = std::max(rgb[1], 0.0f);
  const float b = std::max(rgb[2], 0.0f);
  const float peak = std::max(r, std::max(g, b));
  const float s = std::min(peak, std::max(cap, 0.0f)) / std::max(peak, 0.001f);
  out_rgb[0] = r * s;
  out_rgb[1] = g * s;
  out_rgb[2] = b * s;
}

void eval_xb1_dual_band_bloom_extract(const float rgb[3], float exp_scale, const Xb1BloomParams& bp, float out_rgb[3]) {
  const float ex = std::max(exp_scale, 0.0f);
  float ch[3] = {std::max(rgb[0], 0.0f) * ex, std::max(rgb[1], 0.0f) * ex, std::max(rgb[2], 0.0f) * ex};
  float sm_in[3] = {std::max(ch[0] - bp.small_cutoff, 0.0f), std::max(ch[1] - bp.small_cutoff, 0.0f),
                    std::max(ch[2] - bp.small_cutoff, 0.0f)};
  float lg_in[3] = {std::max(ch[0] - bp.large_cutoff, 0.0f), std::max(ch[1] - bp.large_cutoff, 0.0f),
                    std::max(ch[2] - bp.large_cutoff, 0.0f)};
  float sm_cap[3]{};
  float lg_cap[3]{};
  apply_xb1_hue_cap(sm_in, bp.small_cap, sm_cap);
  apply_xb1_hue_cap(lg_in, bp.large_cap, lg_cap);
  for (int c = 0; c < 3; ++c) {
    out_rgb[c] = std::clamp(sm_cap[c] * bp.small_scale + lg_cap[c] * (bp.large_scale * 0.25f), 0.0f, 16.0f);
  }
}

void clamp_shadowed_ibl_luma(const float rgb[3], float shadow_vis, float max_in_shadow, float out_rgb[3]) {
  const float r = std::max(rgb[0], 0.0f);
  const float g = std::max(rgb[1], 0.0f);
  const float b = std::max(rgb[2], 0.0f);
  const float luma = r * 0.2125f + g * 0.7154f + b * 0.0721f + 0.0001f;
  const float inv_l = std::clamp(1.0f / luma, 0.0f, 1.0f);
  const float s = std::clamp(shadow_vis, 0.0f, 1.0f);
  const float m = std::max(max_in_shadow, 0.0f);
  out_rgb[0] = (r * inv_l * m) * (1.0f - s) + r * s;
  out_rgb[1] = (g * inv_l * m) * (1.0f - s) + g * s;
  out_rgb[2] = (b * inv_l * m) * (1.0f - s) + b * s;
}

float eval_lagarde_ibl_fresnel(float f0, float gloss, float ndotv) {
  const float omv = 1.0f - std::clamp(ndotv, 0.0f, 1.0f);
  const float omv2 = omv * omv;
  const float omv5 = omv2 * omv2 * omv;
  const float max_f = std::max(f0, 0.75f * std::clamp(gloss, 0.0f, 1.0f));
  return f0 + (max_f - f0) * omv5;
}

float eval_grad_specular_aa(float gloss, float max_grad_len, float k_grad) {
  const float atten = 1.0f - std::clamp(std::max(max_grad_len, 0.0f) * std::max(k_grad, 0.0f), 0.0f, 1.0f);
  return std::clamp(gloss, 0.0f, 1.0f) * atten;
}

float eval_clearcoat_transmission(float coat_mask, float f_coat) {
  return std::clamp(1.0f - std::clamp(coat_mask, 0.0f, 1.0f) * std::clamp(f_coat, 0.0f, 1.0f), 0.0f, 1.0f);
}

}  // namespace carview::modern
