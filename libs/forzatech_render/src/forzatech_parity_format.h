// Pure C++20 helpers for deterministic runtime parity manifest JSON & depth linearization.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "forzatech_parity_dump.h"

namespace shift::forzatech_render {

inline std::string escape_json_str(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 4u);
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    if (static_cast<unsigned char>(c) >= 0x20u) out.push_back(c);
  }
  return out;
}

inline void append_num(std::string& out, double v) {
  char buf[48];
  const double safe = std::isfinite(v) ? v : 0.0;
  std::snprintf(buf, sizeof(buf), "%.6g", safe);
  out += buf;
}

inline void append_vec(std::string& out, const float* v, size_t n) {
  out.push_back('[');
  for (size_t i = 0; i < n; ++i) {
    if (i > 0u) out += ", ";
    append_num(out, double(v[i]));
  }
  out.push_back(']');
}

inline void append_vec_d(std::string& out, const double* v, size_t n) {
  out.push_back('[');
  for (size_t i = 0; i < n; ++i) {
    if (i > 0u) out += ", ";
    append_num(out, v[i]);
  }
  out.push_back(']');
}

inline float linearize_depth_meters(float raw_depth, float near_plane, float far_plane, bool reverse_z) {
  const float n = std::max(near_plane, 1e-4f);
  const float f = std::max(far_plane, n + 1.0f);
  const float z = std::clamp(raw_depth, 0.0f, 1.0f);
  if (reverse_z) {
    if (z <= 1e-7f) return f;
    const float denom = n + z * (f - n);
    return (denom > 1e-7f) ? std::min(f, (n * f) / denom) : f;
  }
  if (z >= 1.0f - 1e-7f) return f;
  const float denom = f - z * (f - n);
  return (denom > 1e-7f) ? std::min(f, (n * f) / denom) : f;
}

inline void linearize_depth_buffer(std::span<const float> raw, float near_plane, float far_plane, bool reverse_z,
                                   std::vector<float>& out_meters) {
  out_meters.resize(raw.size());
  for (size_t i = 0; i < raw.size(); ++i) {
    out_meters[i] = linearize_depth_meters(raw[i], near_plane, far_plane, reverse_z);
  }
}

inline bool any_nextgen_tier_active(const ParityManifestInput& in) {
  return in.nextgen_feature_mask != 0u || in.nextgen_weather_quality != 0u || in.nextgen_atmosphere_quality != 0u ||
         in.nextgen_cloud_shadows != 0u || in.nextgen_pbr_ibl_quality != 0u || in.nextgen_foliage_quality != 0u ||
         in.nextgen_hdr_aa_mode != 0u || in.nextgen_bloom_grading_mode != 0u || in.nextgen_headlight_shadows != 0u ||
         in.nextgen_water_quality != 0u || in.nextgen_wetness_override >= 0.0f;
}

inline bool is_strict_retail_clean(const ParityManifestInput& in, std::vector<std::string>& violations) {
  violations.clear();
  if (in.vrs_active) violations.emplace_back("vrs_active=true");
  if (in.ssao_active) violations.emplace_back("ssao_active=true");
  if (in.ssr_active) violations.emplace_back("ssr_active=true");
  if (in.contact_shadows) violations.emplace_back("contact_shadows=true");
  if (in.vol_fog) violations.emplace_back("volumetric_fog=true");
  if (in.hex_tiling) violations.emplace_back("hex_tiling=true");
  if (in.rt_mode != 0u) violations.emplace_back("rt_mode!=0");
  if (in.nextgen_feature_mask != 0u) violations.emplace_back("nextgen_feature_mask!=0");
  if (in.nextgen_weather_quality != 0u) violations.emplace_back("nextgen_weather_quality!=0");
  if (in.nextgen_atmosphere_quality != 0u) violations.emplace_back("nextgen_atmosphere_quality!=0");
  if (in.nextgen_cloud_shadows != 0u) violations.emplace_back("nextgen_cloud_shadows!=0");
  if (in.nextgen_pbr_ibl_quality != 0u) violations.emplace_back("nextgen_pbr_ibl_quality!=0");
  if (in.nextgen_foliage_quality != 0u) violations.emplace_back("nextgen_foliage_quality!=0");
  if (in.nextgen_hdr_aa_mode != 0u) violations.emplace_back("nextgen_hdr_aa_mode!=0");
  if (in.nextgen_bloom_grading_mode != 0u) violations.emplace_back("nextgen_bloom_grading_mode!=0");
  if (in.nextgen_headlight_shadows != 0u) violations.emplace_back("nextgen_headlight_shadows!=0");
  if (in.nextgen_water_quality != 0u) violations.emplace_back("nextgen_water_quality!=0");
  if (in.nextgen_wetness_override >= 0.0f) violations.emplace_back("nextgen_wetness_override>=0");
  return violations.empty();
}

inline void append_nextgen_xb1_audit_json(std::string& out, const ParityManifestInput& in) {
  if (!any_nextgen_tier_active(in)) return;
  out += "  \"nextgen_xb1_audit\": {\n";
  out += "    \"feature_mask\": " + std::to_string(in.nextgen_feature_mask) + ",\n";
  out += "    \"msaa\": " + std::to_string(in.msaa) + ",\n";
  out += "    \"weather_quality\": " + std::to_string(unsigned(in.nextgen_weather_quality)) + ",\n";
  out += "    \"weather_preset\": " + std::to_string(unsigned(in.nextgen_weather_preset)) + ",\n";
  out += "    \"wetness_override\": ";
  append_num(out, double(in.nextgen_wetness_override));
  out += ",\n    \"weather_state\": ";
  append_vec(out, in.nextgen_weather_state, 4u);
  out += ",\n    \"weather_state2\": ";
  append_vec(out, in.nextgen_weather_state2, 4u);
  out += ",\n    \"atmosphere_quality\": " + std::to_string(unsigned(in.nextgen_atmosphere_quality)) + ",\n";
  out += "    \"cloud_shadows\": " + std::to_string(unsigned(in.nextgen_cloud_shadows)) + ",\n";
  out += "    \"pbr_ibl_quality\": " + std::to_string(unsigned(in.nextgen_pbr_ibl_quality)) + ",\n";
  out += "    \"foliage_quality\": " + std::to_string(unsigned(in.nextgen_foliage_quality)) + ",\n";
  out += "    \"hdr_aa_mode\": " + std::to_string(unsigned(in.nextgen_hdr_aa_mode)) + ",\n";
  out += "    \"bloom_grading_mode\": " + std::to_string(unsigned(in.nextgen_bloom_grading_mode)) + ",\n";
  out += "    \"headlight_shadows\": " + std::to_string(unsigned(in.nextgen_headlight_shadows)) + ",\n";
  out += "    \"water_quality\": " + std::to_string(unsigned(in.nextgen_water_quality)) + "\n";
  out += "  },\n";
}

inline void append_strict_and_camera_json(std::string& out, const ParityManifestInput& in, bool strict_ok,
                                          const std::vector<std::string>& violations) {
  out += "  \"strict_retail_audit\": {\n";
  out += "    \"strict_clean\": " + std::string(strict_ok ? "true" : "false") + ",\n";
  out += "    \"quality_preset\": " + std::to_string(in.quality_preset) + ",\n";
  out += "    \"render_size\": [" + std::to_string(in.render_w) + ", " + std::to_string(in.render_h) + "],\n";
  out += "    \"output_size\": [" + std::to_string(in.output_w) + ", " + std::to_string(in.output_h) + "],\n";
  out += "    \"msaa\": " + std::to_string(in.msaa) + ",\n";
  out += "    \"shadow_size\": " + std::to_string(in.shadow_size) + ",\n";
  out += "    \"shadow_cascades\": " + std::to_string(in.shadow_cascades) + ",\n";
  out += "    \"anisotropy\": ";
  append_num(out, double(in.anisotropy));
  out += ",\n    \"vrs_active\": " + std::string(in.vrs_active ? "true" : "false") + ",\n";
  out += "    \"ssao_active\": " + std::string(in.ssao_active ? "true" : "false") + ",\n";
  out += "    \"ssr_active\": " + std::string(in.ssr_active ? "true" : "false") + ",\n";
  out += "    \"hex_tiling\": " + std::string(in.hex_tiling ? "true" : "false") + ",\n";
  out += "    \"max_lod\": " + std::string(in.max_lod ? "true" : "false") + ",\n";
  out += "    \"rt_mode\": " + std::to_string(in.rt_mode) + ",\n";
  out += "    \"reverse_z\": " + std::string(in.reverse_z ? "true" : "false") + ",\n";
  out += "    \"violations\": [";
  for (size_t i = 0; i < violations.size(); ++i) {
    if (i > 0u) out += ", ";
    out += "\"" + escape_json_str(violations[i]) + "\"";
  }
  out += "],\n    \"world_markers\": [";
  for (size_t i = 0; i < in.world_markers.size(); ++i) {
    const auto& wm = in.world_markers[i];
    if (i > 0u) out += ", ";
    out += "{\"kind\": " + std::to_string(unsigned(wm.kind)) +
           ", \"poi_icon_id\": " + std::to_string(unsigned(wm.poi_icon_id)) +
           ", \"color_rgba\": " + std::to_string(wm.color_rgba) + ", \"stem_height_m\": ";
    append_num(out, double(wm.stem_height_m));
    out += ", \"is_active\": " + std::string(wm.is_active ? "true" : "false") +
           ", \"is_completed\": " + std::string(wm.is_completed ? "true" : "false") + ", \"pos\": ";
    append_vec_d(out, wm.pos, 3u);
    out += "}";
  }
  out += "]\n  },\n";

  out += "  \"camera\": {\n    \"view_proj\": ";
  append_vec_d(out, in.view_proj_d, 16u);
  out += ",\n    \"eye_world\": ";
  append_vec_d(out, in.eye_d, 3u);
  out += ",\n    \"world_origin\": ";
  append_vec_d(out, in.world_origin, 2u);
  out += ",\n    \"near_plane\": ";
  append_num(out, double(in.near_plane));
  out += ",\n    \"far_plane\": ";
  append_num(out, double(in.far_plane));
  out += ",\n    \"proj00\": ";
  append_num(out, double(in.proj00));
  out += ",\n    \"proj11\": ";
  append_num(out, double(in.proj11));
  out += ",\n    \"world_fade\": ";
  append_vec(out, in.world_fade, 4u);
  out += "\n  },\n";
}

inline void append_lighting_json(std::string& out, const ParityManifestInput& in) {
  out += "  \"lighting_and_post\": {\n    \"tod_hours\": ";
  append_num(out, double(in.tod_hours));
  out += ",\n    \"adapted_luminance\": ";
  append_num(out, double(in.adapted_luminance));
  out += ",\n    \"lut_zone_id\": " + std::to_string(in.lut_zone_id) + ",\n";
  out += "    \"tonemapper\": " + std::to_string(in.tonemapper) + ",\n";
  out += "    \"auth_lighting_active\": " + std::string(in.emissive_switch[1] > 0.5f ? "true" : "false") + ",\n";
  out += "    \"sun_dir\": ";
  append_vec(out, in.sun_dir, 3u);
  out += ",\n    \"sun_color\": ";
  append_vec(out, in.sun_color, 4u);
  out += ",\n    \"sky_color\": ";
  append_vec(out, in.sky_color, 4u);
  out += ",\n    \"ground_color\": ";
  append_vec(out, in.ground_color, 4u);
  out += ",\n    \"amb_color\": ";
  append_vec(out, in.amb_color, 4u);
  out += ",\n    \"fog_color\": ";
  append_vec(out, in.fog_color, 4u);
  out += ",\n    \"fog_scatter\": ";
  append_vec(out, in.fog_scatter, 4u);
  out += ",\n    \"fog_params\": ";
  append_vec(out, in.fog_params, 4u);
  out += ",\n    \"fog_scatter_range\": ";
  append_vec(out, in.fog_scatter_range, 4u);
  out += ",\n    \"emissive_switch\": ";
  append_vec(out, in.emissive_switch, 4u);
  out += ",\n    \"track_lightmap_params\": ";
  append_vec(out, in.track_lightmap_params, 4u);
  out += ",\n    \"sh_l1_r\": ";
  append_vec(out, in.sh_l1_r, 4u);
  out += ",\n    \"sh_l1_g\": ";
  append_vec(out, in.sh_l1_g, 4u);
  out += ",\n    \"sh_l1_b\": ";
  append_vec(out, in.sh_l1_b, 4u);
  out += ",\n    \"motion_blur_diag\": {\"post_motion_blur\": " + std::string(in.post_motion_blur ? "true" : "false") +
         ", \"motion_blur_strength\": ";
  append_num(out, double(in.motion_blur_strength));
  out += ", \"velocity_blur_mode\": " + std::to_string(in.velocity_blur_mode) +
         ", \"motion_blur_5tap\": " + std::string(in.motion_blur_5tap ? "true" : "false") +
         ", \"has_tod\": " + std::string(in.has_tod ? "true" : "false") +
         ", \"post_fx_flags\": " + std::to_string(in.post_fx_flags) + "}";
  out += "\n  },\n";
}

inline void append_entities_and_draws_json(std::string& out, const ParityManifestInput& in) {
  out += "  \"entities\": {\n";
  out += "    \"track_id\": " + std::to_string(in.track_id) + ",\n";
  out += "    \"game_mode\": " + std::to_string(in.game_mode) + ",\n";
  out += "    \"camera_mode\": " + std::to_string(in.camera_mode) + ",\n";
  out += "    \"frame_flags\": " + std::to_string(in.frame_flags) + ",\n";
  out += "    \"showroom_mode\": " + std::string(in.showroom_mode ? "true" : "false") + ",\n";
  out += "    \"world_chunks\": " + std::to_string(in.world_chunks) + ",\n";
  out += "    \"crowd_spectators\": " + std::to_string(in.crowd_spectators) + ",\n";
  out += "    \"reconciled_crowd_spectators\": " + std::to_string(in.reconciled_crowd_spectators) + ",\n";
  out += "    \"visible_crowd_spectators\": " + std::to_string(in.visible_crowd_spectators) + ",\n";
  out += "    \"live_particles\": " + std::to_string(in.live_particles) + ",\n";
  out += "    \"skid_segments\": " + std::to_string(in.skid_segments) + ",\n";
  out += "    \"active_debris\": " + std::to_string(in.active_debris) + ",\n";
  out += "    \"broken_props\": " + std::to_string(in.broken_props) + ",\n";
  out += "    \"anim_object_count\": " + std::to_string(in.anim_object_count) + ",\n";
  out += "    \"hidden_world_oid_count\": " + std::to_string(in.hidden_world_oid_count) + ",\n";
  out += "    \"hidden_world_oids_hash\": " + std::to_string(in.hidden_world_oids_hash) + ",\n";
  out += "    \"hud_enabled\": " + std::string(in.hud_enabled ? "true" : "false") + ",\n";
  out += "    \"wristband_tier\": " + std::to_string(in.wristband_tier) + ",\n";
  out += "    \"cars\": [";
  for (size_t i = 0; i < in.cars.size(); ++i) {
    const auto& c = in.cars[i];
    if (i > 0u) out += ", ";
    out +=
        "{\"stable_id\": " + std::to_string(c.stable_id) + ", \"car_id\": " + std::to_string(c.car_id) + ", \"pos\": ";
    append_vec(out, c.pos, 3u);
    out += ", \"speed_mps\": ";
    append_num(out, double(c.speed_mps));
    out += ", \"asset_loaded\": " + std::string(c.asset_loaded ? "true" : "false") + "}";
  }
  out += "],\n    \"particle_emitters\": [";
  for (size_t i = 0; i < in.particle_emitters.size(); ++i) {
    const auto& em = in.particle_emitters[i];
    if (i > 0u) out += ", ";
    out += "{\"id\": " + std::to_string(i) + ", \"effect_name\": \"" + escape_json_str(em.effect_name) +
           "\", \"particle_count\": " + std::to_string(em.particle_count) +
           ", \"local_space\": " + std::string(em.local_space ? "true" : "false") + ", \"pos\": ";
    append_vec_d(out, em.pos, 3u);
    out += "}";
  }
  out += "],\n    \"world_markers\": [";
  for (size_t i = 0; i < in.world_markers.size(); ++i) {
    const auto& wm = in.world_markers[i];
    if (i > 0u) out += ", ";
    out += "{\"kind\": " + std::to_string(unsigned(wm.kind)) +
           ", \"poi_icon_id\": " + std::to_string(unsigned(wm.poi_icon_id)) +
           ", \"color_rgba\": " + std::to_string(wm.color_rgba) + ", \"stem_height_m\": ";
    append_num(out, double(wm.stem_height_m));
    out += ", \"is_active\": " + std::string(wm.is_active ? "true" : "false") +
           ", \"is_completed\": " + std::string(wm.is_completed ? "true" : "false") + ", \"pos\": ";
    append_vec_d(out, wm.pos, 3u);
    out += "}";
  }
  out += "]\n  },\n";

  out += "  \"hud\": {\n";
  out += "    \"enabled\": " + std::string(in.hud_enabled ? "true" : "false") + ",\n";
  out += "    \"blip_count\": " + std::to_string(in.hud_blip_count) + ",\n";
  out += "    \"minimap_ai_blips\": [";
  for (size_t i = 0; i < in.minimap_ai_blips.size(); ++i) {
    const auto& bl = in.minimap_ai_blips[i];
    if (i > 0u) out += ", ";
    out += "{\"kind\": " + std::to_string(unsigned(bl.kind)) + ", \"world_x\": ";
    append_num(out, bl.world_x);
    out += ", \"world_z\": ";
    append_num(out, bl.world_z);
    out += ", \"label\": \"" + escape_json_str(bl.label) + "\"}";
  }
  out += "]\n  },\n";

  out += "  \"draws_summary\": {\n";
  out += "    \"resident_draws\": " + std::to_string(in.resident_draws) + ",\n";
  out += "    \"draws_drawn\": " + std::to_string(in.draws_drawn) + ",\n";
  out += "    \"draws_culled\": " + std::to_string(in.draws_culled) + ",\n";
  out += "    \"hiz_culled\": " + std::to_string(in.hiz_culled) + ",\n";
  out += "    \"trees_drawn\": " + std::to_string(in.trees_drawn) + ",\n";
  out += "    \"shadow_draws\": " + std::to_string(in.shadow_draws) + ",\n";
  out += "    \"world_triangles\": " + std::to_string(in.world_triangles) + ",\n";
  out += "    \"world_tex_count\": " + std::to_string(in.world_tex_count) + "\n";
  out += "  },\n";

  out += "  \"fallbacks\": {\n";
  out += "    \"placeholder_white_draws\": " + std::to_string(in.placeholder_white_draws) + ",\n";
  out += "    \"layer_fallback_draws\": " + std::to_string(in.layer_fallback_draws) + ",\n";
  out += "    \"upload_queue_pending\": " + std::to_string(in.upload_queue_pending) + ",\n";
  out += "    \"particle_unresolved_effects\": " + std::to_string(in.particle_unresolved_effects) + ",\n";
  out += "    \"particle_rejected_count\": " + std::to_string(in.particle_rejected_count) + ",\n";
  out += "    \"particle_expired_count\": " + std::to_string(in.particle_expired_count) + ",\n";
  out += "    \"particle_unresolved_names\": [";
  for (size_t i = 0; i < in.particle_unresolved_names.size(); ++i) {
    if (i > 0u) out += ", ";
    out += "\"" + escape_json_str(in.particle_unresolved_names[i]) + "\"";
  }
  out += "],\n";
  out += "    \"streaming_active\": " + std::string(in.streaming_active ? "true" : "false") + "\n";
  out += "  },\n";

  out += "  \"buffers\": {\n";
  out += "    \"depth_dumped\": " + std::string(in.depth_dumped ? "true" : "false") + ",\n";
  out += "    \"depth_width\": " + std::to_string(in.depth_w) + ",\n";
  out += "    \"depth_height\": " + std::to_string(in.depth_h) + ",\n";
  out += "    \"depth_file\": \"" + std::string(in.depth_dumped ? "native_depth.f32" : "") + "\"\n";
  out += "  }\n";
}

inline std::string format_native_manifest_json(const ParityManifestInput& in) {
  std::vector<std::string> violations;
  const bool strict_ok = is_strict_retail_clean(in, violations);
  std::string out;
  out.reserve(4096u);
  out += "{\n";
  out += "  \"schema\": \"pinyon-shift.native-frame-manifest.v1\",\n";
  out += "  \"abi_version\": " + std::to_string(SHIFT_FORZATECH_RENDER_ABI_VERSION) + ",\n";
  out += "  \"world_name\": \"" + escape_json_str(in.world_name) + "\",\n";
  out += "  \"device_name\": \"" + escape_json_str(in.device_name) + "\",\n";
  append_strict_and_camera_json(out, in, strict_ok, violations);
  append_nextgen_xb1_audit_json(out, in);
  append_lighting_json(out, in);
  append_entities_and_draws_json(out, in);
  out += "}\n";
  return out;
}

}  // namespace shift::forzatech_render
