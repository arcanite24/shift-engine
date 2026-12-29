#include "render/nextgen_atmo_math.h"

#include <algorithm>
#include <cmath>

namespace carview::modern {
namespace {

constexpr float kPi = 3.14159265359f;

float dot3(const float a[3], const float b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

float smoothstep_f(float e0, float e1, float x) {
  const float t = std::clamp((x - e0) / std::max(e1 - e0, 1e-6f), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float hash21_f(float x, float y) {
  float p3x = std::fmod(std::fabs(x * 0.1031f), 1.0f);
  float p3y = std::fmod(std::fabs(y * 0.1031f), 1.0f);
  float p3z = p3x;
  const float d = p3x * (p3y + 33.33f) + p3y * (p3z + 33.33f) + p3z * (p3x + 33.33f);
  p3x += d;
  p3y += d;
  p3z += d;
  const float v = (p3x + p3y) * p3z;
  return v - std::floor(v);
}

float value_noise_2d(float x, float y) {
  const float ix = std::floor(x);
  const float iy = std::floor(y);
  const float fx = x - ix;
  const float fy = y - iy;
  const float ux = fx * fx * (3.0f - 2.0f * fx);
  const float uy = fy * fy * (3.0f - 2.0f * fy);
  const float a = hash21_f(ix, iy);
  const float b = hash21_f(ix + 1.0f, iy);
  const float c = hash21_f(ix, iy + 1.0f);
  const float d = hash21_f(ix + 1.0f, iy + 1.0f);
  const float ab = a + (b - a) * ux;
  const float cd = c + (d - c) * ux;
  return ab + (cd - ab) * uy;
}

}  // namespace

void eval_xb1_rayleigh_mie_sky(const float view_dir[3], const float sun_dir[3], const Xb1AtmosphereParams& p,
                               int atmo_tier, bool is_cubemap, float sky_alpha, float out_rgb[3]) {
  out_rgb[0] = out_rgb[1] = out_rgb[2] = 0.0f;
  if (atmo_tier <= 0) return;

  const float vy = std::max(view_dir[1], 0.015f);
  const float sy = sun_dir[1];
  const float cos_t = std::clamp(dot3(view_dir, sun_dir), -1.0f, 1.0f);

  const float day_w = smoothstep_f(-0.10f, 0.16f, sy);
  const float airmass_v = 1.0f / (vy + 0.15f * std::pow(vy * 90.0f + 3.885f, -1.253f));
  const float airmass_s = 1.0f / (std::max(sy, 0.02f) + 0.15f);
  const float opt_depth = std::min(airmass_v * 0.42f + airmass_s * 0.18f, 14.0f);

  const float phase_r = (3.0f / (16.0f * kPi)) * (1.0f + cos_t * cos_t);
  const float g = std::clamp(p.mie_phase_g, -0.95f, 0.95f);
  const float g2 = g * g;
  const float phase_m = ((1.0f - g2) / (4.0f * kPi)) / std::pow(std::max(1.0f + g2 - 2.0f * g * cos_t, 1e-3f), 1.5f);

  const float beta_m = p.mie_scatter * 0.045f;
  const float trans_m = std::exp(-beta_m * p.mie_extinction * opt_depth);
  for (int c = 0; c < 3; ++c) {
    const float beta_r = p.rayleigh_rgb[c] * p.rayleigh_scatter * 0.042f;
    const float trans_r = std::exp(-beta_r * p.rayleigh_extinction * opt_depth);
    const float in_r = beta_r * phase_r * airmass_v * trans_r;
    const float in_m = beta_m * phase_m * std::min(airmass_v, 6.0f) * trans_m;
    out_rgb[c] = std::max((in_r + in_m) * p.sun_intensity * day_w, 0.0f);
  }

  if (atmo_tier >= 2) {
    // Night Airglow gradient + Moon Mie Halo faded in daylight by exact max(0.8 - sky_alpha, 0) * 1.25.
    const float night_w = 1.0f - smoothstep_f(-0.14f, 0.10f, sy);
    const float day_fade = std::clamp(std::max(0.8f - std::clamp(sky_alpha, 0.0f, 1.0f), 0.0f) * 1.25f, 0.0f, 1.0f);
    const float horiz = std::pow(1.0f - std::clamp(vy, 0.0f, 1.0f), 2.4f);
    const float airglow[3] = {
        (0.010f + 0.018f * horiz) * night_w,
        (0.018f + 0.036f * horiz) * night_w,
        (0.036f + 0.048f * horiz) * night_w,
    };
    const float moon_dir[3] = {-sun_dir[0], std::max(-sun_dir[1], 0.12f), -sun_dir[2]};
    const float mlen = std::sqrt(dot3(moon_dir, moon_dir));
    const float mn[3] = {moon_dir[0] / mlen, moon_dir[1] / mlen, moon_dir[2] / mlen};
    const float cos_m = std::clamp(dot3(view_dir, mn), -1.0f, 1.0f);
    const float moon_mie = ((1.0f - g2) / (4.0f * kPi)) / std::pow(std::max(1.0f + g2 - 2.0f * g * cos_m, 1e-3f), 1.5f);
    const float halo = std::min(moon_mie * 0.06f, 0.45f) * night_w * day_fade;
    out_rgb[0] += airglow[0] + halo * 0.78f;
    out_rgb[1] += airglow[1] + halo * 0.86f;
    out_rgb[2] += airglow[2] + halo * 1.00f;
  }

  if (is_cubemap) {
    // FH2 XB1 Cubemap Glow Clamp prevents extreme Mie spikes from aliasing env_prefilter.frag.
    const float peak = std::max(out_rgb[0], std::max(out_rgb[1], out_rgb[2]));
    const float s = 1.0f / (1.0f + peak * 0.25f);
    for (int c = 0; c < 3; ++c) out_rgb[c] *= s;
  }
}

void eval_xb1_post_storm_rainbow(const float view_dir[3], const float sun_dir[3], float rainbow_intensity,
                                 float out_rgb[3]) {
  out_rgb[0] = out_rgb[1] = out_rgb[2] = 0.0f;
  const float inten = std::clamp(rainbow_intensity, 0.0f, 1.0f);
  if (inten <= 0.001f || view_dir[1] <= 0.0f) return;

  // Anti-solar angle: primary rainbow spans ~40.2..42.4 deg around -sun_dir.
  const float cos_anti = std::clamp(-dot3(view_dir, sun_dir), -1.0f, 1.0f);
  const float ang_deg = std::acos(cos_anti) * (180.0f / kPi);
  const float u = (ang_deg - 40.0f) / 2.6f;  // 0 = inner violet (40 deg), 1 = outer red (42.6 deg)
  if (u <= 0.0f || u >= 1.0f) return;

  const float env = std::sin(u * kPi);
  const float horiz_fade = smoothstep_f(0.0f, 0.09f, view_dir[1]);
  const float r = std::clamp(1.0f - std::fabs(u - 0.82f) * 3.2f, 0.0f, 1.0f);
  const float g = std::clamp(1.0f - std::fabs(u - 0.50f) * 3.0f, 0.0f, 1.0f);
  const float b = std::clamp(1.0f - std::fabs(u - 0.20f) * 3.2f, 0.0f, 1.0f);
  const float gain = inten * env * horiz_fade * 0.42f;
  out_rgb[0] = r * gain;
  out_rgb[1] = g * gain;
  out_rgb[2] = b * gain;
}

float eval_xb1_cloud_shadow(float world_x, float world_z, float eye_dist_m, float time_sec, float wind_x, float wind_z,
                            float cloud_intensity, bool dual_layer) {
  const float ci = std::clamp(cloud_intensity, 0.0f, 1.0f);
  if (ci <= 0.001f) return 1.0f;
  const float wlen = std::sqrt(wind_x * wind_x + wind_z * wind_z);
  const float dx = (wlen > 1e-4f) ? (wind_x / wlen) : 0.8f;
  const float dz = (wlen > 1e-4f) ? (wind_z / wlen) : 0.6f;
  const float s1x = world_x * 0.0028f + dx * time_sec * 0.018f;
  const float s1z = world_z * 0.0028f + dz * time_sec * 0.018f;
  float cov = value_noise_2d(s1x, s1z);
  if (dual_layer) {
    const float s2x = world_x * 0.0061f + dx * time_sec * 0.031f + 17.3f;
    const float s2z = world_z * 0.0061f + dz * time_sec * 0.031f - 9.1f;
    cov = cov * 0.65f + value_noise_2d(s2x, s2z) * 0.35f;
  }
  const float mask = smoothstep_f(0.46f, 0.78f, cov);
  // Verified AtCameraIntensity -> FullIntensityDistance smooth ramp (0.35 -> 1.0 over 120m).
  const float dist_w = 0.35f + 0.65f * smoothstep_f(8.0f, 120.0f, std::max(eye_dist_m, 0.0f));
  return std::clamp(1.0f - mask * ci * dist_w, 0.25f, 1.0f);
}

void eval_xb1_water_depth_absorption(float depth_01, float out_rgb[3]) {
  const float d = std::clamp(depth_01, 0.0f, 1.0f) * 6.0f;
  out_rgb[0] = std::exp(-d * 0.45f);
  out_rgb[1] = std::exp(-d * 0.14f);
  out_rgb[2] = std::exp(-d * 0.06f);
}

void eval_xb1_foliage_backlit_sss(const float albedo[3], const float normal[3], const float sun_dir[3],
                                  const float sun_col[3], float shadow_vis, float s_trans, float out_rgb[3]) {
  out_rgb[0] = out_rgb[1] = out_rgb[2] = 0.0f;
  const float tr = std::max(s_trans, 0.0f);
  if (tr <= 1e-5f) return;
  constexpr float kF0 = 0.04f;
  constexpr float kHl = 0.5f;
  const float back_ndl = -dot3(normal, sun_dir);
  const float wrap_back = std::clamp(back_ndl * (1.0f - 0.5f * kHl) + 0.5f * kHl, 0.0f, 1.0f);
  const float gain = (1.0f - kF0) * tr * wrap_back * std::clamp(shadow_vis, 0.0f, 1.0f);
  for (int c = 0; c < 3; ++c) {
    const float a = std::clamp(albedo[c], 0.0f, 1.0f);
    out_rgb[c] = a * (1.0f - a) * gain * std::max(sun_col[c], 0.0f);
  }
}

void eval_xb1_wind_trunk_bend(const float rel_pos[3], const float wind_dir[3], float time_sec, float phase,
                              float wind_intensity, float kh, float out_pos[3]) {
  out_pos[0] = rel_pos[0];
  out_pos[1] = rel_pos[1];
  out_pos[2] = rel_pos[2];
  const float y = rel_pos[1];
  if (y <= 0.0f || wind_intensity <= 1e-5f) return;

  // Exact 4 irrational harmonics from tree_foliage_animated_alphacoverage_hiq VS: (1.975, 0.793, 0.375, 0.193).
  constexpr float kFreq[4] = {1.975f, 0.793f, 0.375f, 0.193f};
  float w[4]{};
  for (int i = 0; i < 4; ++i) {
    const float t = time_sec * kFreq[i] + phase;
    const float fr = t - std::floor(t);
    const float s = std::fabs(2.0f * fr - 1.0f);
    w[i] = s * s * (3.0f - 2.0f * s);
  }
  const float sig = ((w[2] + 0.5f * w[3]) / 1.5f) * 2.0f - 1.0f;
  const float h_lin = y * std::max(kh, 0.01f) + 1.0f;
  const float h2 = h_lin * h_lin;
  const float bend = std::min(h2 * h2 - h2, 4.0f);  // exact 0 at y = 0!
  const float disp = sig * bend * 0.06f * std::clamp(wind_intensity, 0.0f, 2.0f);

  const float bx = rel_pos[0] + wind_dir[0] * disp;
  const float by = rel_pos[1] + wind_dir[1] * disp;
  const float bz = rel_pos[2] + wind_dir[2] * disp;
  const float orig_len = std::sqrt(dot3(rel_pos, rel_pos));
  const float bent_len = std::sqrt(bx * bx + by * by + bz * bz);
  if (orig_len > 1e-5f && bent_len > 1e-5f) {
    const float sc = orig_len / bent_len;
    out_pos[0] = bx * sc;
    out_pos[1] = by * sc;
    out_pos[2] = bz * sc;
  }
}

}  // namespace carview::modern
