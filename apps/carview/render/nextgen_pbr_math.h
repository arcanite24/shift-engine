// FH2 Xbox One (Durango ForzaTech) clean-room PBR, HDR MSAA resolve, and bloom reference math.
// Pure C++ (zero Vulkan/SDL) mirroring msaa_tonemap_resolve.frag, bloom_down.frag, and world_pbr_xb1.glsl.
#pragma once

namespace carview::modern {

struct HableParams {
  float a = 0.22f;
  float b = 0.30f;
  float c = 0.10f;
  float d = 0.20f;
  float e = 0.01f;
  float f = 0.30f;
  float white = 11.0f;
};

struct Xb1BloomParams {
  float small_cutoff = 0.9f;
  float small_cap = 1.0f;
  float small_scale = 0.6f;
  float large_cutoff = 4.0f;
  float large_cap = 4.0f;
  float large_scale = 1.7f;
};

// Unnormalized and white-normalized Hable filmic response.
float hable_unnorm(float x, const HableParams& p);
float hable_norm(float x, const HableParams& p);

// Exact analytical quadratic inverse of white-normalized Hable filmic curve.
float hable_inverse_analytical(float y, const HableParams& p);

// Perceptual Tonemap-Aware 4x HDR MSAA resolve:
//   expose -> Hable tonemap per subsample -> average -> analytical inverse Hable -> unexpose.
void resolve_tonemap_msaa_4x(const float samples[4][3], const HableParams& p, float exposure, float out_rgb[3]);

// Hue-preserving peak-channel luminance cap: rgb * min(max3(rgb), cap) / max(max3(rgb), 0.001).
void apply_xb1_hue_cap(const float rgb[3], float cap, float out_rgb[3]);

// Dual-band hue-capped bloom prefilter (small band >= 0.9 capped at 1.0, large band >= 4.0 capped at 4.0).
void eval_xb1_dual_band_bloom_extract(const float rgb[3], float exp_scale, const Xb1BloomParams& bp, float out_rgb[3]);

// Shadowed specular IBL anti-glow clamp preserving Rec.709 hue:
//   luma = dot(rgb, (0.2125, 0.7154, 0.0721)) + 1e-4
//   out  = mix(rgb * clamp(1 / luma, 0, 1) * max_in_shadow, rgb, shadow_vis)
void clamp_shadowed_ibl_luma(const float rgb[3], float shadow_vis, float max_in_shadow, float out_rgb[3]);

// Lagarde roughness-attenuated IBL Fresnel: f0 + (max(f0, 0.75 * gloss) - f0) * (1 - NdotV)^5.
float eval_lagarde_ibl_fresnel(float f0, float gloss, float ndotv);

// Screen-space normal-gradient Specular AA: gloss * (1 - clamp(max_grad_len * k_grad, 0, 1)).
float eval_grad_specular_aa(float gloss, float max_grad_len, float k_grad = 1.0f);

// Energy-conserving dual-lobe clearcoat transmission: clamp(1 - coat_mask * f_coat, 0, 1).
float eval_clearcoat_transmission(float coat_mask, float f_coat);

}  // namespace carview::modern
