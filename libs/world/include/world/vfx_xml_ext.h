// Retail effects.zip & FM3 particle XML extensions: <Wind>, <BubbleMotion>,
// <Friction startFrom>, <SpinAxis>, <specular_light_influence>, forceEdgeOnFadeOff,
// facingMatchesVelocity, FM3 Line/MaxLength, 2-stop color ramps, and dual-frame flipbooks.
#pragma once

#include <cstdint>

namespace world {

struct ParticleXmlExt {
  float wind_influence = 0.0f;
  float wind_dir[3] = {1.0f, 0.0f, 0.0f};
  float wind_turbulence = 0.0f;
  bool has_wind_override = false;
  float bubble_amplitude = 0.0f;
  float bubble_frequency = 0.0f;
  float friction_start_from = 0.0f;
  uint8_t spin_axis_mode = 0u;
  float specular_light_influence = 0.0f;  // <specular_light_influence v.x>
  float spec_light_power = 0.0f;          // <specular_light_influence v.y>
  float spec_light_min_dif = 0.0f;        // <specular_light_influence v.z>
  bool has_spec_light_influence = false;
  bool force_edge_on_fade_off = false;
  bool facing_matches_velocity = false;
  bool is_line_particle = false;  // FM3 <ParticleType value="Line">
  float line_max_length = 0.10f;  // FM3 <MaxLength value="...">
  bool has_rgb_mid = false;       // false for FM3 2-stop RGBStart/RGBEnd XMLs
  bool is_fm3_classic = false;    // FM3 Media/Effects/particles.xml fallback
  bool has_custom_uv_rect = false;
  float custom_uv_rect[4] = {0.0f, 0.0f, 1.0f, 1.0f};
};

struct ParticleSpriteExt {
  int frame_index_next = 0;
  float frame_blend = 0.0f;  // Retail saturate(frac(frame_f) * 5.0 - 4.0)
  float spec_scale = 0.0f;   // SpecLightInfluences.x
  float spec_power = 0.0f;   // SpecLightInfluences.y
  float min_diffuse = 0.0f;  // SpecLightInfluences.z
  float custom_uv_rect[4] = {0.0f, 0.0f, 1.0f, 1.0f};
  bool has_custom_uv_rect = false;
  bool force_edge_on_fade_off = false;
  bool facing_matches_velocity = false;
  bool untextured = false;
  bool apply_fog = false;
};

// Evaluates retail animated flipbook frame pair (N, N+1) and smooth crossfade
// weight saturate(frac(frame_f) * 5.0 - 4.0) with rate*count - 1.0 endpoint clamping.
void eval_retail_flipbook_frame(float age_u, float anim_rate, int frames_x, int frames_y, int anim_row, bool row_only,
                                int& out_frame0, int& out_frame1, float& out_blend);

}  // namespace world
