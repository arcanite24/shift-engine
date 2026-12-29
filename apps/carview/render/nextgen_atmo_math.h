// FH2 Xbox One (Durango ForzaTech) clean-room physical atmosphere, cloud shadow,
// 4-octave water depth absorption, and post-storm anti-solar rainbow reference math.
// Pure C++ (zero Vulkan/SDL) mirroring sky.frag, world_pbr_xb1.glsl, and world_water_family.glsl.
#pragma once

namespace carview::modern {

struct Xb1AtmosphereParams {
  float sun_intensity = 5.0f;
  float rayleigh_scatter = 0.55f;
  float rayleigh_rgb[3] = {1.00f, 2.36f, 4.07f};
  float rayleigh_extinction = 1.00f;
  float mie_scatter = 0.21f;
  float mie_phase_g = 0.76f;
  float mie_extinction = 1.10f;
};

// Evaluates physical Rayleigh + Henyey-Greenstein Mie sky radiance (plus optional Night Airglow,
// Moon Mie Halo, and Cubemap Glow Clamp when is_cubemap == true).
void eval_xb1_rayleigh_mie_sky(const float view_dir[3], const float sun_dir[3], const Xb1AtmosphereParams& p,
                               int atmo_tier, bool is_cubemap, float sky_alpha, float out_rgb[3]);

// Evaluates procedural post-storm anti-solar primary rainbow centered at ~42 degrees from -sun_dir.
void eval_xb1_post_storm_rainbow(const float view_dir[3], const float sun_dir[3], float rainbow_intensity,
                                 float out_rgb[3]);

// Evaluates scrolling world-XZ single/dual-layer projected cloud shadow visibility in [1 - intensity, 1.0].
float eval_xb1_cloud_shadow(float world_x, float world_z, float eye_dist_m, float time_sec, float wind_x, float wind_z,
                            float cloud_intensity, bool dual_layer);

// Evaluates 1D Beer-Lambert water depth absorption tint (shallow turquoise -> deep marine blue).
void eval_xb1_water_depth_absorption(float depth_01, float out_rgb[3]);

// FH2 XB1 foliage Half-Lambert backlit SSS transmission (Misc.VegetationTranslucency = 0.20):
//   albedo * (1 - albedo) * (1 - F0) * s_trans * sat(dot(-N, L)*(1 - 0.5*hl) + 0.5*hl) * sun_col * shadow.
void eval_xb1_foliage_backlit_sss(const float albedo[3], const float normal[3], const float sun_dir[3],
                                  const float sun_col[3], float shadow_vis, float s_trans, float out_rgb[3]);

// FH2 XB1 length-preserving 4-harmonic (1.975, 0.793, 0.375, 0.193) quartic trunk bend:
//   h = (max(y, 0) * kh + 1)^2; bend = h^2 - h (exact 0 at root y=0);
//   displaces along wind_dir and renormalizes length to |orig|.
void eval_xb1_wind_trunk_bend(const float rel_pos[3], const float wind_dir[3], float time_sec, float phase,
                              float wind_intensity, float kh, float out_pos[3]);

}  // namespace carview::modern
