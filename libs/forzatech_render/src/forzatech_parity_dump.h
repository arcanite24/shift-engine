// Internal helpers for deterministic runtime parity manifest & depth export.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "shift/forzatech_render_api.h"

struct ShiftRenderContext;

namespace shift::forzatech_render {

struct ParityCarEntry {
  uint64_t stable_id = 0u;
  int32_t car_id = 0;
  float pos[3]{};
  float speed_mps = 0.0f;
  bool asset_loaded = false;
};

struct ParityParticleEmitterEntry {
  std::string effect_name;
  uint32_t particle_count = 0u;
  bool local_space = false;
  double pos[3]{};
};

struct ParityMinimapBlipEntry {
  uint8_t kind = 0u;
  double world_x = 0.0;
  double world_z = 0.0;
  std::string label;
};

struct ParityWorldMarkerEntry {
  uint8_t kind = 0u;
  uint8_t poi_icon_id = 0u;
  bool is_active = false;
  bool is_completed = false;
  uint32_t color_rgba = 0u;
  float stem_height_m = 0.0f;
  double pos[3]{};
};

struct ParityManifestInput {
  std::string world_name;
  std::string device_name;
  uint32_t render_w = 0u;
  uint32_t render_h = 0u;
  uint32_t output_w = 0u;
  uint32_t output_h = 0u;
  uint32_t msaa = 1u;
  uint32_t quality_preset = 4u;
  uint32_t shadow_size = 0u;
  uint32_t shadow_cascades = 0u;
  uint32_t rt_mode = 0u;
  uint32_t tonemapper = 0u;
  float anisotropy = 1.0f;
  bool vrs_active = false;
  bool ssao_active = false;
  bool ssr_active = false;
  bool contact_shadows = false;
  bool vol_fog = false;
  bool hex_tiling = false;
  bool max_lod = false;
  bool reverse_z = true;
  bool showroom_mode = false;
  bool streaming_active = false;
  double view_proj_d[16]{};
  double eye_d[3]{};
  double world_origin[2]{};
  float near_plane = 0.25f;
  float far_plane = 20000.0f;
  float proj00 = 1.0f;
  float proj11 = 1.0f;
  float world_fade[4]{};
  float sun_dir[3]{};
  float sun_color[4]{};
  float sky_color[4]{};
  float ground_color[4]{};
  float amb_color[4]{};
  float fog_color[4]{};
  float fog_scatter[4]{};
  float fog_params[4]{};
  float fog_scatter_range[4]{};
  float emissive_switch[4]{};
  float track_lightmap_params[4]{};
  float sh_l1_r[4]{};
  float sh_l1_g[4]{};
  float sh_l1_b[4]{};
  float adapted_luminance = 0.5f;
  float tod_hours = 12.0f;
  int32_t lut_zone_id = -1;
  uint32_t frame_flags = 0u;
  uint32_t track_id = 0u;
  uint32_t game_mode = 0u;
  uint32_t camera_mode = 0u;
  uint32_t world_chunks = 0u;
  uint32_t resident_draws = 0u;
  uint32_t draws_drawn = 0u;
  uint32_t draws_culled = 0u;
  uint32_t hiz_culled = 0u;
  uint32_t trees_drawn = 0u;
  uint32_t shadow_draws = 0u;
  uint32_t world_triangles = 0u;
  uint32_t world_tex_count = 0u;
  uint32_t upload_queue_pending = 0u;
  uint32_t placeholder_white_draws = 0u;
  uint32_t layer_fallback_draws = 0u;
  uint32_t crowd_spectators = 0u;
  uint32_t reconciled_crowd_spectators = 0u;
  uint32_t visible_crowd_spectators = 0u;
  uint32_t live_particles = 0u;
  uint32_t particle_unresolved_effects = 0u;
  uint32_t particle_rejected_count = 0u;
  uint32_t particle_expired_count = 0u;
  std::vector<std::string> particle_unresolved_names;
  uint32_t skid_segments = 0u;
  uint32_t active_debris = 0u;
  uint32_t broken_props = 0u;
  uint32_t anim_object_count = 0u;
  uint32_t hidden_world_oid_count = 0u;
  uint64_t hidden_world_oids_hash = 0u;
  uint32_t depth_w = 0u;
  uint32_t depth_h = 0u;
  bool depth_dumped = false;
  bool hud_enabled = false;
  uint32_t hud_blip_count = 0u;
  uint32_t wristband_tier = 0u;
  bool post_motion_blur = false;
  bool motion_blur_5tap = false;
  bool has_tod = false;
  uint32_t velocity_blur_mode = 0u;
  uint32_t post_fx_flags = 0u;
  float motion_blur_strength = 0.0f;
  // Next-Gen XB1 (Durango ForzaTech) audit fields (all 0 / Off under Retail Pure).
  uint32_t nextgen_feature_mask = 0u;
  uint8_t nextgen_weather_quality = 0u;
  uint8_t nextgen_weather_preset = 0u;
  uint8_t nextgen_atmosphere_quality = 0u;
  uint8_t nextgen_cloud_shadows = 0u;
  uint8_t nextgen_pbr_ibl_quality = 0u;
  uint8_t nextgen_foliage_quality = 0u;
  uint8_t nextgen_hdr_aa_mode = 0u;
  uint8_t nextgen_bloom_grading_mode = 0u;
  uint8_t nextgen_headlight_shadows = 0u;
  uint8_t nextgen_water_quality = 0u;
  float nextgen_wetness_override = -1.0f;
  float nextgen_weather_state[4]{};   // dampness, wetness, puddles, rain_intensity
  float nextgen_weather_state2[4]{};  // raindrop_thresh, car_beading, cloud_shadow_intensity, wind_intensity
  std::vector<ParityCarEntry> cars;
  std::vector<ParityParticleEmitterEntry> particle_emitters;
  std::vector<ParityMinimapBlipEntry> minimap_ai_blips;
  std::vector<ParityWorldMarkerEntry> world_markers;
};

void capture_parity_frame_meta(ShiftRenderContext& ctx, const ShiftFrameDesc& frame);
bool is_strict_retail_clean(const ParityManifestInput& in, std::vector<std::string>& violations);
float linearize_depth_meters(float raw_depth, float near_plane, float far_plane, bool reverse_z);
void linearize_depth_buffer(std::span<const float> raw, float near_plane, float far_plane, bool reverse_z,
                            std::vector<float>& out_meters);
std::string format_native_manifest_json(const ParityManifestInput& in);

}  // namespace shift::forzatech_render
