// Pure unchanged-frame cache key builder for ForzaTechHud (Vulkan-free).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "shift/forzatech_render_api.h"

namespace shift::forzatech_render {

struct HudFnv64 {
  uint64_t h = 14695981039346656037ull;

  void mix_bytes(const void* data, size_t n) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0u; i < n; ++i) {
      h ^= uint64_t(p[i]);
      h *= 1099511628211ull;
    }
  }
  template <typename T>
  void mix(const T& v) {
    mix_bytes(&v, sizeof(T));
  }
  void mix_cstr(const char* s, size_t cap) {
    if (!s) return;
    size_t len = 0u;
    while (len < cap && s[len] != '\0') ++len;
    mix(uint32_t(len));
    if (len > 0u) mix_bytes(s, len);
  }
};

struct HudBuildCacheKey {
  bool valid = false;
  uint64_t hash = 0u;
};

inline void hash_hud_telemetry(HudFnv64& k, const ShiftDrivingHudState& h) {
  k.mix(h.enabled);
  k.mix(h.metric_units);
  k.mix(h.in_race);
  k.mix(h.circuit);
  k.mix(h.digital_gauge);
  k.mix(h.wrong_way);
  k.mix(h.countdown_digit);
  k.mix(h.radio_popup_visible);
  k.mix(h.speed_mps);
  k.mix(h.rpm);
  k.mix(h.redline_rpm);
  k.mix(h.max_rpm);
  k.mix(h.gear);
  k.mix(h.abs_enabled);
  k.mix(h.abs_active);
  k.mix(h.tcs_enabled);
  k.mix(h.tcs_active);
  k.mix(h.stm_enabled);
  k.mix(h.stm_active);
  k.mix(h.show_minimap);
  k.mix(h.player_x);
  k.mix(h.player_z);
  k.mix(h.player_heading_rad);
  k.mix(h.place);
  k.mix(h.total_cars);
  k.mix(h.lap);
  k.mix(h.total_laps);
  k.mix(h.progress_01);
  k.mix(h.countdown_progress_01);
  k.mix(h.race_time_s);
  k.mix(h.current_lap_s);
  k.mix(h.last_lap_s);
  k.mix(h.best_lap_s);
  k.mix(h.skill_active);
  k.mix(h.skill_banked);
  k.mix(h.skill_failed);
  k.mix(h.has_gps_dest);
  k.mix(h.skill_points);
  k.mix(h.skill_mult);
  k.mix(h.skill_timer_01);
  k.mix_cstr(h.skill_label, sizeof(h.skill_label));
  k.mix_cstr(h.skill_label_2, sizeof(h.skill_label_2));
  k.mix(h.popularity_rank);
  k.mix(h.popularity_progress_01);
  k.mix(h.radio_station_id);
  k.mix(h.sponsor_active);
  k.mix(h.prompt_has_world_pos);
  k.mix(h.radio_off);
  k.mix(h.radio_popup_alpha);
  k.mix_cstr(h.radio_track, sizeof(h.radio_track));
  k.mix_cstr(h.radio_artist, sizeof(h.radio_artist));
  k.mix_cstr(h.sponsor_name, sizeof(h.sponsor_name));
  k.mix_cstr(h.sponsor_desc, sizeof(h.sponsor_desc));
  k.mix(h.sponsor_progress);
  k.mix(h.sponsor_target);
  k.mix(h.gps_dest_x);
  k.mix(h.gps_dest_z);
  k.mix(h.prompt_world_pos);
  k.mix_cstr(h.prompt_title, sizeof(h.prompt_title));
  k.mix_cstr(h.prompt_action, sizeof(h.prompt_action));
  k.mix(h.notify_active);
  k.mix(h.notify_kind);
  k.mix(h.notify_icon);
  k.mix(h.notify_seq);
  k.mix(h.notify_arg0);
  k.mix(h.notify_arg1);
  k.mix(h.notify_age_s);
  k.mix(h.notify_life_s);
  k.mix_cstr(h.notify_title, sizeof(h.notify_title));
  k.mix_cstr(h.notify_message, sizeof(h.notify_message));
  k.mix_cstr(h.notify_tag, sizeof(h.notify_tag));
  k.mix(h.speed_trap_active);
  k.mix(h.speed_trap_pb);
  k.mix(h.autosave_active);
  k.mix(h.instruction_active);
  k.mix(h.instruction_bottom);
  k.mix(h.popularity_visible);
  k.mix(h.speed_trap_kmh);
  k.mix(h.speed_trap_flash_alpha);
  k.mix_cstr(h.speed_trap_name, sizeof(h.speed_trap_name));
  k.mix_cstr(h.instruction_text, sizeof(h.instruction_text));
  k.mix(h.prompt_icon_id);
  k.mix(h.prompt_has_ring);
  k.mix(h.prompt_locked);
  k.mix(h.prompt_ring_rgba);
  k.mix(h.prompt_raw_icon_type);
  k.mix(h.skill_banked_total);
  k.mix(h.pop_bank_seq);
  k.mix(h.skill_lost_seq);
  k.mix(h.pop_rank_up_seq);
  k.mix(h.pop_prev_rank);
  k.mix(h.popularity_points);
  k.mix(h.popularity_next_pts);
  k.mix(h.skill_prev_pts);
  k.mix_cstr(h.skill_prev_label, sizeof(h.skill_prev_label));
  k.mix(h.skill_is_combo);
  k.mix(h.skill_has_prev);
  k.mix(h.popularity_unlock_active);
  k.mix(h.popularity_unlock_show);
  k.mix_cstr(h.popularity_unlock_title, sizeof(h.popularity_unlock_title));
  k.mix_cstr(h.popularity_unlock_action, sizeof(h.popularity_unlock_action));
  k.mix(h.skill_hud_disabled);
}

inline void hash_hud_arrays(HudFnv64& k, const ShiftDrivingHudState& h, const ShiftFrameDesc& frame) {
  bool any_label = false;
  const uint32_t bn = (h.blips && h.blip_count > 0u) ? std::min(h.blip_count, 64u) : 0u;
  k.mix(bn);
  for (uint32_t i = 0u; i < bn; ++i) {
    const auto& b = h.blips[i];
    k.mix(b.world_x);
    k.mix(b.world_z);
    k.mix(b.world_y);
    k.mix(b.color_rgba);
    k.mix(b.kind);
    k.mix(b.poi_icon_id);
    k.mix(b.is_new);
    k.mix(b.is_completed);
    k.mix_cstr(b.label, sizeof(b.label));
    if (i < 32u && b.label[0] != '\0') any_label = true;
  }
  if (any_label) k.mix_bytes(frame.view_proj_d, sizeof(frame.view_proj_d));

  const uint32_t ln = (h.leaderboard && h.leaderboard_count > 0u) ? std::min(h.leaderboard_count, 16u) : 0u;
  k.mix(ln);
  for (uint32_t i = 0u; i < ln; ++i) {
    const auto& row = h.leaderboard[i];
    k.mix(row.place);
    k.mix(row.gap_s);
    k.mix(row.is_player);
    k.mix_cstr(row.name, sizeof(row.name));
  }
  k.mix(h.gps_route_count);
  if (h.gps_route && h.gps_route_count > 0u) {
    const uint32_t gn = h.gps_route_count;
    k.mix(h.gps_route[0].world_x);
    k.mix(h.gps_route[0].world_z);
    k.mix(h.gps_route[gn - 1u].world_x);
    k.mix(h.gps_route[gn - 1u].world_z);
  }
  const uint32_t zn = (h.barn_find_zones && h.barn_find_zone_count > 0u) ? std::min(h.barn_find_zone_count, 9u) : 0u;
  k.mix(zn);
  for (uint32_t i = 0u; i < zn; ++i) {
    const auto& z = h.barn_find_zones[i];
    k.mix(z.world_x);
    k.mix(z.world_z);
    k.mix(z.radius_x_m);
    k.mix(z.radius_z_m);
  }
  const uint32_t cn = (frame.checkpoints && frame.checkpoint_count > 0u) ? std::min(frame.checkpoint_count, 8u) : 0u;
  k.mix(cn);
  for (uint32_t i = 0u; i < cn; ++i) {
    const auto& cp = frame.checkpoints[i];
    k.mix(cp.is_active);
    k.mix(cp.is_finish);
    if (cp.is_active) {
      k.mix(cp.center[0]);
      k.mix(cp.center[2]);
    }
  }
}

inline void hash_circuit_hud_ext(HudFnv64& k, const ShiftCircuitHudExt& ext) {
  k.mix(ext.fuel_fraction);
  k.mix(ext.tyre_wear);
  k.mix(ext.tyre_temp_c);
  k.mix(ext.damage_zones);
  k.mix(ext.clean_lap);
  k.mix(ext.in_pit_lane);
  k.mix(ext.sector_index);
  k.mix(ext.digital_gauge_mode);
  k.mix(ext.lap_split_delta_s);
  k.mix(ext.best_lap_s);
  k.mix(ext.last_lap_s);
  k.mix(ext.rival_gap_s);
  k.mix_cstr(ext.rival_name, sizeof(ext.rival_name));
  k.mix(ext.challenge_score);
  k.mix(ext.challenge_target);
  k.mix(ext.pins_knocked);
  k.mix(ext.pins_total);
  k.mix(ext.challenge_mode);
}

inline uint64_t compute_hud_state_hash(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h,
                                       uint64_t minimap_upload_seq, uint64_t route_gen, float rpm_rate, float abs_flash,
                                       float tcs_flash, float stm_flash) {
  HudFnv64 k{};
  k.mix(target_w);
  k.mix(target_h);
  k.mix(frame.frame_flags);
  k.mix(frame.hud_only_diff_mode);
  k.mix(minimap_upload_seq);
  k.mix(route_gen);
  k.mix(rpm_rate);
  k.mix(abs_flash);
  k.mix(tcs_flash);
  k.mix(stm_flash);
  if (frame.hud) {
    hash_hud_telemetry(k, *frame.hud);
    hash_hud_arrays(k, *frame.hud, frame);
  }
  k.mix(uint8_t(frame.circuit_hud_ext ? 1u : 0u));
  if (frame.circuit_hud_ext) hash_circuit_hud_ext(k, *frame.circuit_hud_ext);
  return k.h;
}

inline bool should_rebuild_hud(const HudBuildCacheKey& prev, uint64_t next_hash, bool force_rebuild) {
  return force_rebuild || !prev.valid || prev.hash != next_hash;
}

}  // namespace shift::forzatech_render
