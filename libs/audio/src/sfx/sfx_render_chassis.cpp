// Wind, 4-corner tyre roll/skid + SurfaceChanges + suspension, glass, scrape, rewind, aero, and hub ambience.
#include "sfx/sfx_internal.h"

#include "audio/tire_spatial.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "shift/core/string_utils.h"

namespace audio {
namespace {

uint8_t resolve_wheel_surface_group(const SfxEngine& eng, const TiresConfig& tires_cfg, const WheelAudio& wh,
                                    uint8_t max_groups) {
  if (wh.surface_group > 0u && wh.surface_group < max_groups) return wh.surface_group;
  if (tires_cfg.surface_index_from_physics_xml && wh.surface_index > 0) {
    if (const auto* ts = tires_cfg.find_surface_by_index(wh.surface_index)) {
      return eng.map_surface_group(ts->physics_surface);
    }
    const std::string_view pname = tires_cfg.physics_surface_name_by_index(wh.surface_index);
    if (!pname.empty()) return eng.map_surface_group(pname);
  }
  return wh.surface_group < max_groups ? wh.surface_group : uint8_t(1u);
}

}  // namespace

SfxSoundId SfxEngineOps::roll_for_surface(const SfxEngine& eng, bool rally_mode, uint8_t sgrp) {
  if (rally_mode) {
    switch (sgrp) {
      case 1:
        return eng.resolve_fallback(
            SfxSoundId::kRallyTireRollGravel,
            eng.resolve_fallback(SfxSoundId::kRallyTireRollDirt,
                                 eng.resolve_fallback(SfxSoundId::kTireRollOffRoad, SfxSoundId::kTireRollOnRoad)));
      case 5:
        return eng.resolve_fallback(
            SfxSoundId::kRallyTireRollMud,
            eng.resolve_fallback(SfxSoundId::kRallyTireRollDirt,
                                 eng.resolve_fallback(SfxSoundId::kTireRollOffRoad, SfxSoundId::kTireRollOnRoad)));
      case 0:
        return eng.resolve_fallback(SfxSoundId::kRallyTireRollTarmac, SfxSoundId::kTireRollOnRoad);
      default:
        break;
    }
  }
  switch (sgrp) {
    case 1:
      return eng.resolve_fallback(SfxSoundId::kTireRollOffRoad, SfxSoundId::kTireRollOnRoad);
    case 2:
      return eng.resolve_fallback(SfxSoundId::kTireRollGrass, SfxSoundId::kTireRollOnRoad);
    case 3:
      return eng.resolve_fallback(SfxSoundId::kTireRollBrick, SfxSoundId::kTireRollOnRoad);
    case 4:
      return eng.resolve_fallback(SfxSoundId::kTireRollTrackway, SfxSoundId::kTireRollOnRoad);
    case 5:
      if (eng.tires_cfg_.surface_index_from_physics_xml) return SfxSoundId::kTireRollOnRoad;
      return eng.resolve_fallback(SfxSoundId::kRallyTireRollMud,
                                  eng.resolve_fallback(SfxSoundId::kTireRollOffRoad, SfxSoundId::kTireRollOnRoad));
    default:
      return SfxSoundId::kTireRollOnRoad;
  }
}

SfxSoundId SfxEngineOps::skid_for_surface(const SfxEngine& eng, bool rally_mode, uint8_t sgrp) {
  if (rally_mode) {
    switch (sgrp) {
      case 1:
        return eng.resolve_fallback(
            SfxSoundId::kRallyTireSkidGravel,
            eng.resolve_fallback(SfxSoundId::kRallyTireSkidDirt,
                                 eng.resolve_fallback(SfxSoundId::kTireSkidOffRoad, SfxSoundId::kTireSkidOnRoad)));
      case 5:
        return eng.resolve_fallback(
            SfxSoundId::kRallyTireSkidMud,
            eng.resolve_fallback(SfxSoundId::kRallyTireSkidDirt,
                                 eng.resolve_fallback(SfxSoundId::kTireSkidOffRoad, SfxSoundId::kTireSkidOnRoad)));
      case 0:
        return eng.resolve_fallback(SfxSoundId::kRallyTireSkidTarmac, SfxSoundId::kTireSkidOnRoad);
      default:
        break;
    }
  }
  switch (sgrp) {
    case 1:
      return eng.resolve_fallback(SfxSoundId::kTireSkidOffRoad, SfxSoundId::kTireSkidOnRoad);
    case 2:
      return eng.resolve_fallback(SfxSoundId::kTireSkidGrass, SfxSoundId::kTireSkidOnRoad);
    case 3:
      return eng.resolve_fallback(SfxSoundId::kTireSkidBrick, SfxSoundId::kTireSkidOnRoad);
    case 4:
      return eng.resolve_fallback(SfxSoundId::kTireSkidTrackway, SfxSoundId::kTireSkidOnRoad);
    case 5:
      if (eng.tires_cfg_.surface_index_from_physics_xml) return SfxSoundId::kTireSkidOnRoad;
      return eng.resolve_fallback(SfxSoundId::kRallyTireSkidMud,
                                  eng.resolve_fallback(SfxSoundId::kTireSkidOffRoad, SfxSoundId::kTireSkidOnRoad));
    default:
      return SfxSoundId::kTireSkidOnRoad;
  }
}

void SfxEngineOps::render_wind(SfxEngine& eng, const SfxRenderCtx& ctx) {
  const auto& st = ctx.st;
  const float boost_target = ctx.sim_live ? std::max(sfx_safe_clamp(st.boost_car_wind, 0.0f, 1.0f, 0.0f),
                                                     std::clamp((st.speed_mph - 180.0f) / 60.0f, 0.0f, 1.0f))
                                          : 0.0f;
  eng.boost_wind_smooth_ += (boost_target - eng.boost_wind_smooth_) * std::clamp(float(ctx.dt) * 6.0f, 0.0f, 1.0f);
  const float music_target = st.music_active ? 1.0f : 0.0f;
  eng.music_active_smooth_ += (music_target - eng.music_active_smooth_) * std::clamp(float(ctx.dt) * 4.0f, 0.0f, 1.0f);

  float* const wind_bus_ptr = ctx.buses[int(Bus::kWind)];
  const float top_speed_pct =
      (ctx.sim_live && st.top_speed_mph > 1.0f) ? std::clamp(st.speed_mph / st.top_speed_mph, 0.0f, 1.0f) : 0.0f;
  if (eng.wind_event_.ok) {
    std::array<float, int(EvParam::kCount)> in{};
    in[int(EvParam::kSpeed)] = ctx.sim_live ? std::max(0.0f, st.speed_mph) : 0.0f;
    in[int(EvParam::kTopSpeedPercent)] = top_speed_pct;
    in[int(EvParam::kMusicActive)] = eng.music_active_smooth_;
    in[int(EvParam::kBoostCarWindAudio)] = eng.boost_wind_smooth_;
    if (eng.wind_event_.hp_env >= 0 && !eng.wind_event_.ev.layers.empty() &&
        size_t(eng.wind_event_.hp_env) < eng.wind_event_.ev.layers.front().envelopes.size()) {
      const auto& hp_e = eng.wind_event_.ev.layers.front().envelopes[size_t(eng.wind_event_.hp_env)];
      const float hp_x =
          hp_e.param_index < eng.wind_event_.ev.params.size()
              ? fev_normalize(eng.wind_event_.ev.params[hp_e.param_index],
                              (int(hp_e.param_index) == eng.wind_event_.param[int(EvParam::kTopSpeedPercent)])
                                  ? top_speed_pct
                                  : in[int(EvParam::kSpeed)])
              : top_speed_pct;
      eng.last_wind_hpf_hz_ = std::clamp(fev_map_dsp_param(hp_e.eval(hp_x), 10.0f, 22000.0f, hp_e.mapping_flags), 10.0f,
                                         0.45f * float(eng.rate_));
    } else {
      eng.last_wind_hpf_hz_ = SfxEngine::wind_hpf_cutoff_hz(top_speed_pct);
    }
    float extra_wind = ctx.cam_ac.wind_scale;
    if (eng.wind_event_.param[int(EvParam::kBoostCarWindAudio)] < 0)
      extra_wind *= (1.0f + 0.30f * eng.boost_wind_smooth_);
    if (eng.wind_event_.param[int(EvParam::kMusicActive)] < 0) extra_wind *= (1.0f - 0.18f * eng.music_active_smooth_);
    if (wind_bus_ptr) {
      eng.mix_event(eng.wind_event_, in, ctx.sim_live ? (ctx.view_wind * extra_wind) : 0.0f, 1.0f, 0.707f, 0.707f,
                    wind_bus_ptr, ctx.frames);
    }
    return;
  }

  const float fc = std::clamp(SfxEngine::wind_hpf_cutoff_hz(top_speed_pct), 10.0f, 0.45f * float(eng.rate_));
  eng.last_wind_hpf_hz_ = fc;
  if (!wind_bus_ptr) return;
  const float sp = ctx.sim_live ? std::clamp((st.speed_mph - 12.0f) / 180.0f, 0.0f, 1.0f) : 0.0f;
  const float gain = ctx.sim_live ? (0.45f * std::pow(sp, 1.35f) * (1.0f - 0.25f * eng.music_active_smooth_) *
                                     (1.0f + 0.35f * eng.boost_wind_smooth_) * ctx.view_wind * ctx.cam_ac.wind_scale)
                                  : 0.0f;
  const float pitch = 0.75f + 0.55f * std::clamp(st.speed_mph / 200.0f, 0.0f, 1.0f) + 0.12f * eng.boost_wind_smooth_;
  if (gain <= 1e-5f && eng.wind_voice_.gain <= 1e-5f) {
    eng.wind_hp_z_.fill(0.0f);
    return;
  }
  constexpr float kTwoPi = 6.283185307f;
  const float w0 = kTwoPi * fc / float(eng.rate_);
  const float alpha = std::sin(w0) * 0.5f;
  const float cw = std::cos(w0);
  const float a0 = 1.0f + alpha;
  const float b0 = (1.0f + cw) * 0.5f / a0;
  const float b1 = -(1.0f + cw) / a0;
  const float b2 = b0;
  const float a1 = -2.0f * cw / a0;
  const float a2 = (1.0f - alpha) / a0;
  const int chunk_max = int(eng.event_scratch_.size() / 2);
  for (int done = 0; done < ctx.frames;) {
    const int c = std::min(chunk_max, ctx.frames - done);
    float* tmp = eng.event_scratch_.data();
    std::fill(tmp, tmp + 2 * c, 0.0f);
    eng.mix_loop(eng.wind_voice_, SfxSoundId::kWind, gain, pitch, 0.707f, 0.707f, tmp, c);
    for (int ch = 0; ch < 2; ++ch) {
      float* z = eng.wind_hp_z_.data() + 4 * ch;
      for (int k = 0; k < c; ++k) {
        const float x = tmp[2 * k + ch];
        const float y = b0 * x + b1 * z[0] + b2 * z[1] - a1 * z[2] - a2 * z[3];
        z[1] = z[0];
        z[0] = x;
        z[3] = z[2];
        z[2] = std::isfinite(y) ? y : 0.0f;
        wind_bus_ptr[2 * (done + k) + ch] += z[2];
      }
    }
    done += c;
  }
}

void SfxEngineOps::render_wheel_surface_change(SfxEngine& eng, const SfxRenderCtx& ctx, int w, float pl, float pr,
                                               float axle_scale) {
  const auto& st = ctx.st;
  const auto& wh = st.wheels[size_t(w)];
  const int16_t cur_sidx = wh.surface_index;
  const uint8_t eff_grp = resolve_wheel_surface_group(eng, eng.tires_cfg_, wh, uint8_t(SfxEngine::kTyreGroups));
  const int16_t prev_sidx = eng.prev_wheel_surface_idx_[size_t(w)];
  const std::string_view cur_sname = sfx_fixed_cstr(wh.surface_name, sizeof(wh.surface_name));
  const std::string_view prev_sname =
      sfx_fixed_cstr(eng.prev_wheel_surface_name_[size_t(w)].data(), eng.prev_wheel_surface_name_[size_t(w)].size());
  const bool sname_ch = !cur_sname.empty() && !prev_sname.empty() && !shift::core::iequals_ascii(cur_sname, prev_sname);
  const bool sidx_ch = (cur_sidx >= 0 && prev_sidx >= 0 && cur_sidx != prev_sidx);
  const bool sgrp_ch = (eff_grp != eng.prev_wheel_surface_[size_t(w)]);

  if (ctx.sim_live && (sname_ch || sidx_ch || sgrp_ch) && st.speed_mph > 5.0f &&
      (eng.time_s_ - eng.wheel_surface_change_cooldown_s_[size_t(w)]) >= 0.060) {
    eng.wheel_surface_change_cooldown_s_[size_t(w)] = eng.time_s_;
    const float base_g = 0.35f * std::clamp(st.speed_mph / 106.0f, 0.1f, 1.0f) * ctx.view_tyre * axle_scale;
    const float pj = 0.95f + 0.10f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
    SurfaceChangeSpecView spec{};
    if (sname_ch) spec = eng.tires_cfg_.surface_change_spec_view(prev_sname, cur_sname);
    if (spec.event.empty() && sidx_ch) spec = eng.tires_cfg_.surface_change_spec_view_by_index(prev_sidx, cur_sidx);
    if (!spec.event.empty()) {
      if (!shift::core::iequals_ascii(spec.event, "silent") && !shift::core::iequals_ascii(spec.event, "none")) {
        SfxSoundId sc_id = SfxSoundId::kSurfaceHardToHard;
        if (shift::core::icontains_ascii(spec.event, "leaves_on") ||
            shift::core::icontains_ascii(spec.event, "leaveson")) {
          sc_id = eng.resolve_fallback(SfxSoundId::kSurfaceLeavesOn, SfxSoundId::kSurfaceDirtToHard);
        } else if (shift::core::icontains_ascii(spec.event, "leaves_off") ||
                   shift::core::icontains_ascii(spec.event, "leavesoff")) {
          sc_id = eng.resolve_fallback(SfxSoundId::kSurfaceLeavesOff, SfxSoundId::kSurfaceDirtToHard);
        } else if (shift::core::icontains_ascii(spec.event, "dirt") ||
                   shift::core::icontains_ascii(spec.event, "gravel") ||
                   shift::core::icontains_ascii(spec.event, "grass")) {
          sc_id = SfxSoundId::kSurfaceDirtToHard;
        }
        const float out_p = (std::fabs(spec.pitch - 1.0f) < 1e-4f) ? std::clamp(spec.pitch * pj, 0.5f, 2.0f)
                                                                   : std::clamp(spec.pitch, 0.5f, 2.0f);
        eng.spawn_one_shot(sc_id, Bus::kTyres, base_g * std::clamp(spec.gain, 0.05f, 2.5f), pl, pr, out_p);
      }
    } else {
      const bool cur_leaves = (sidx_ch && cur_sidx >= 51 && cur_sidx <= 55);
      const bool prev_leaves = (sidx_ch && prev_sidx >= 51 && prev_sidx <= 55);
      SfxSoundId sc_id = SfxSoundId::kSurfaceHardToHard;
      if (cur_leaves && !prev_leaves) {
        sc_id = eng.resolve_fallback(SfxSoundId::kSurfaceLeavesOn, SfxSoundId::kSurfaceDirtToHard);
      } else if (prev_leaves && !cur_leaves) {
        sc_id = eng.resolve_fallback(SfxSoundId::kSurfaceLeavesOff, SfxSoundId::kSurfaceDirtToHard);
      } else if (eff_grp == 1 || eff_grp == 2 || eng.prev_wheel_surface_[size_t(w)] == 1 ||
                 eng.prev_wheel_surface_[size_t(w)] == 2) {
        sc_id = SfxSoundId::kSurfaceDirtToHard;
      }
      eng.spawn_one_shot(sc_id, Bus::kTyres, base_g, pl, pr, pj);
    }
  }
  eng.prev_wheel_surface_[size_t(w)] = eff_grp;
  if (cur_sidx >= 0) eng.prev_wheel_surface_idx_[size_t(w)] = cur_sidx;
  if (!cur_sname.empty()) {
    std::memcpy(eng.prev_wheel_surface_name_[size_t(w)].data(), wh.surface_name,
                eng.prev_wheel_surface_name_[size_t(w)].size());
    eng.prev_wheel_surface_name_[size_t(w)].back() = '\0';
  }
}

void SfxEngineOps::render_wheel_suspension(SfxEngine& eng, const SfxRenderCtx& ctx, int w, float pl, float pr,
                                           int& crest_touchdowns, float& max_crest_air) {
  if (!ctx.sim_live) return;
  const auto& st = ctx.st;
  const auto& wh = st.wheels[size_t(w)];
  const Bus susp_bus = ctx.buses[int(Bus::kSuspension)] ? Bus::kSuspension : Bus::kEngine;
  const float sv_scale = sfx_safe_clamp(st.susp_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_susp;
  const float susp_vel = std::fabs(sfx_safe_clamp(st.wheel_susp_vel[w], -50.0f, 50.0f, 0.0f));
  const float pen_m = sfx_safe_clamp(wh.bottom_out_force, 0.0f, 1.0f, 0.0f);
  if (pen_m > 0.0f && (eng.time_s_ - eng.susp_cooldown_s_[size_t(w)]) > 0.25) {
    eng.susp_cooldown_s_[size_t(w)] = eng.time_s_;
    eng.last_suspension_force_param_ = pen_m;
    const int started =
        eng.susp_event_ok_ ? eng.start_impact_event(eng.susp_event_, pen_m, 0.0f, pl, pr, SfxSoundId::kSuspensionBottom,
                                                    nullptr, 0, false, st.speed_mph, -1.0f, -1.0f, susp_bus, sv_scale)
                           : 0;
    if (started == 0) {
      eng.spawn_one_shot(SfxSoundId::kSuspensionBottom, susp_bus,
                         0.6f * std::clamp(pen_m / 0.07f, 0.2f, 1.0f) * sv_scale, pl, pr);
    }
  } else if (susp_vel > 1.2f && (eng.time_s_ - eng.susp_cooldown_s_[size_t(w)]) > 0.14) {
    eng.susp_cooldown_s_[size_t(w)] = eng.time_s_;
    const float vel_norm = std::clamp((susp_vel - 1.2f) / 4.5f, 0.15f, 0.85f);
    const int started = eng.susp_event_ok_ ? eng.start_impact_event(eng.susp_event_, vel_norm * 0.035f, 0.0f, pl, pr,
                                                                    SfxSoundId::kSuspensionBottom, nullptr, 0, false,
                                                                    st.speed_mph, -1.0f, -1.0f, susp_bus, sv_scale)
                                           : 0;
    if (started == 0) {
      eng.spawn_one_shot(SfxSoundId::kSuspensionBottom, susp_bus, 0.40f * vel_norm * sv_scale, pl, pr,
                         0.96f + 0.20f * (1.0f - vel_norm));
    }
  }
  if (wh.load < 0.05f && st.speed_mph > 15.0f) {
    eng.wheel_air_s_[size_t(w)] = std::min(5.0f, eng.wheel_air_s_[size_t(w)] + float(ctx.dt));
  } else if (wh.load >= 0.15f) {
    if (eng.wheel_air_s_[size_t(w)] >= 0.09f) {
      ++crest_touchdowns;
      max_crest_air = std::max(max_crest_air, eng.wheel_air_s_[size_t(w)]);
    }
    eng.wheel_air_s_[size_t(w)] = 0.0f;
  }
}

void SfxEngineOps::render_wheel_tyres(SfxEngine& eng, const SfxRenderCtx& ctx, int w, float pl, float pr,
                                      float axle_scale, float tire_temp, bool tyre_events_loaded, float* tyre_bus,
                                      bool wheel_active) {
  const auto& st = ctx.st;
  const auto& wh = st.wheels[size_t(w)];
  const int16_t cur_sidx = wh.surface_index;
  const uint8_t eff_grp = resolve_wheel_surface_group(eng, eng.tires_cfg_, wh, uint8_t(SfxEngine::kTyreGroups));
  const bool grounded = wheel_active && wh.load > 1e-4f;
  if (tyre_events_loaded && !st.rally_mode) {
    static constexpr int16_t kGroupIndex[SfxEngine::kTyreGroups] = {0, 11, 15, 2, 0, 0};
    const int grp = int(eff_grp);
    std::array<float, int(EvParam::kCount)> in{};
    in[int(EvParam::kSlipAngle)] = (ctx.sim_live && grounded) ? std::fabs(wh.slip_angle) : 0.0f;
    in[int(EvParam::kSlipRatio)] = (ctx.sim_live && grounded) ? wh.slip_ratio : 0.0f;
    in[int(EvParam::kSurfaceIndex)] = float(cur_sidx >= 0 ? cur_sidx : kGroupIndex[grp]);
    const float lock_rpm = grounded ? std::max(0.0f, st.speed_mph) * 14.0f : 0.0f;
    in[int(EvParam::kTireRpm)] = ctx.sim_live ? std::max(std::fabs(wh.wheel_rpm), lock_rpm) : 0.0f;
    in[int(EvParam::kLoad)] = (ctx.sim_live && grounded) ? std::max(0.0f, wh.load) : 0.0f;
    in[int(EvParam::kCombinedSlip)] = (ctx.sim_live && grounded) ? wh.slip_combined : 0.0f;
    in[int(EvParam::kSpeed)] = ctx.sim_live ? std::max(0.0f, st.speed_mph) : 0.0f;
    in[int(EvParam::kTireVelocity)] = ctx.sim_live ? (std::max(0.0f, st.speed_mph) * 0.44704f) : 0.0f;
    // Retail Tires.fev TireTemperature parameter is in degrees Fahrenheit (150..300 F).
    in[int(EvParam::kTireTemperature)] = 150.0f + 150.0f * tire_temp;
    float cam_dist = st.cockpit_view ? 1.2f : 4.5f;
    if (st.has_focus_car_pos) {
      const float dx = st.listener_pos.x - st.focus_car_pos.x;
      const float dy = st.listener_pos.y - st.focus_car_pos.y;
      const float dz = st.listener_pos.z - st.focus_car_pos.z;
      const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (d > 0.1f) cam_dist = d;
    }
    for (int g = 0; g < SfxEngine::kTyreGroups; ++g) {
      const bool fm3_unified = !eng.tyre_events_[size_t(g)][size_t(w)][1].ok;
      const float tyre_lv = fm3_unified ? kFm3TyreEventLevel : kSfxTyreEventLevel;
      float dist_atten = 1.0f;
      if (fm3_unified) {
        const auto& fev = eng.tyre_events_[size_t(g)][size_t(w)][0].ev;
        if (fev.is_3d() && fev.min_distance > 0.0f) {
          // Retail FM3 Tires.fev LOD1 events are 3D (min_distance = 3.0 m) scaled by AudioEngineConfig.xml
          // listenerRolloffScalarFocusCar="0.45" (Follow cam 4.5 m * 0.45 = 2.025 m < 3.0 m -> unity 1.0).
          const float axle_off = st.cockpit_view ? 0.0f : ((w < 2) ? 1.15f : -1.15f);
          const float scaled_dist = std::max(0.5f, cam_dist + axle_off) * eng.listener_rolloff_scalar_focus();
          dist_atten = std::clamp(fev.min_distance / std::max(fev.min_distance, scaled_dist), 0.1f, 1.0f);
        }
      }
      for (int k = 0; k < 2; ++k) {
        const float offroad_trim = (g == 1 && k == 1) ? kSfxOffRoadSkidScale : 1.0f;
        const float tyre_gain = (ctx.sim_live && grounded && g == grp)
                                    ? (ctx.view_tyre * axle_scale * tyre_lv * offroad_trim * dist_atten)
                                    : 0.0f;
        eng.mix_event(eng.tyre_events_[size_t(g)][size_t(w)][size_t(k)], in, tyre_gain, 1.0f, pl, pr, tyre_bus,
                      ctx.frames);
      }
    }
    return;
  }

  float sidx_gain = 1.0f;
  float sidx_pitch = 1.0f;
  if (cur_sidx >= 0) {
    if (cur_sidx >= 51 && cur_sidx <= 55) {
      sidx_gain = 0.85f;
      sidx_pitch = 1.12f + 0.02f * float(cur_sidx - 51);
    } else {
      const int bucket = cur_sidx % 7;
      sidx_gain = 0.90f + 0.04f * float(bucket);
      sidx_pitch = 0.92f + 0.03f * float(bucket);
    }
  }
  const float load_f = (ctx.sim_live && wheel_active) ? std::clamp(wh.load, 0.0f, 1.4f) : 0.0f;
  const float wheel_linear_mph = ctx.sim_live ? (std::fabs(wh.wheel_rpm) * 0.065f) : 0.0f;
  const float w_speed_mph = ctx.sim_live ? std::max(st.speed_mph, wheel_linear_mph) : 0.0f;
  const float roll_g =
      ctx.sim_live
          ? (0.12f * std::clamp(w_speed_mph / 90.0f, 0.0f, 1.0f) * load_f * ctx.view_tyre * axle_scale * sidx_gain)
          : 0.0f;
  const float roll_p = (0.65f + 0.75f * std::clamp(w_speed_mph / 130.0f, 0.0f, 1.0f) + 0.015f * float(w)) * sidx_pitch;
  eng.mix_loop_crossfade(eng.tire_roll_xfade_[size_t(w)], roll_for_surface(eng, st.rally_mode, eff_grp), roll_g, roll_p,
                         pl, pr, tyre_bus, ctx.frames);

  const float slip_long = ctx.sim_live ? sfx_safe_clamp(std::fabs(wh.slip_ratio), 0.0f, 4.0f, 0.0f) : 0.0f;
  const float slip_lat = ctx.sim_live ? sfx_safe_clamp(std::fabs(wh.slip_angle), 0.0f, 4.0f, 0.0f) : 0.0f;
  const float eff_slip =
      ctx.sim_live ? std::max(sfx_safe_clamp(wh.slip_combined, 0.0f, 4.0f, 0.0f), std::hypot(slip_long, slip_lat))
                   : 0.0f;
  const bool loose = (eff_grp == 1 || eff_grp == 2 || (eff_grp == 5 && !eng.tires_cfg_.surface_index_from_physics_xml));
  const float scrub_t = std::clamp((eff_slip - (loose ? 0.08f : 0.10f)) / 0.34f, 0.0f, 1.0f);
  const float scrub_env = scrub_t * scrub_t * (3.0f - 2.0f * scrub_t);
  const float screech_t = std::clamp((eff_slip - 0.32f) / 0.78f, 0.0f, 1.0f);
  const float skid_g =
      ctx.sim_live
          ? ((0.09f * scrub_env + 0.21f * screech_t) * std::clamp(w_speed_mph / 3.5f, 0.0f, 1.0f) *
             std::clamp((load_f - 0.03f) / 0.12f, 0.0f, 1.0f) *
             std::clamp(std::sqrt(std::max(0.0f, load_f)), 0.0f, 1.25f) *
             ((wheel_linear_mph > st.speed_mph + 3.0f && eff_slip > 0.30f) ? 1.15f : 1.0f) * (loose ? 0.88f : 1.0f) *
             (loose ? 1.0f : (0.90f + 0.20f * tire_temp)) * ctx.view_tyre * axle_scale * sidx_gain)
          : 0.0f;
  const float skid_p = ((loose ? 0.72f : 0.78f) + 0.22f * scrub_env + (loose ? 0.18f : 0.26f) * screech_t +
                        0.08f * std::clamp(w_speed_mph / 120.0f, 0.0f, 1.0f) + 0.012f * float(w)) *
                       sidx_pitch * (loose ? 1.0f : (0.96f + 0.08f * tire_temp));
  eng.mix_loop_crossfade(eng.tire_skid_xfade_[size_t(w)], skid_for_surface(eng, st.rally_mode, eff_grp), skid_g, skid_p,
                         pl, pr, tyre_bus, ctx.frames);
}

void SfxEngineOps::render_tyres_and_suspension(SfxEngine& eng, const SfxRenderCtx& ctx) {
  const auto& st = ctx.st;
  float* tyre_bus = ctx.buses[int(Bus::kTyres)];
  bool tyre_events_loaded = false;
  for (const auto& g : eng.tyre_events_) tyre_events_loaded = tyre_events_loaded || g[0][0].ok;
  const float tire_temp = sfx_safe_clamp(st.tire_temp_norm, 0.0f, 1.0f, 0.5f);
  int crest_touchdowns = 0;
  float max_crest_air = 0.0f;

  // All 4 grounded focus-car wheels stay active (AudioEngineConfig.xml maxTire="2" is a per-car pack budget).
  for (int w = 0; w < 4; ++w) {
    float pl = ctx.cam_ac.pan_l[w];
    float pr = ctx.cam_ac.pan_r[w];
    rotate_wheel_stereo_pan(w, pl, pr, st.tire_cam_rel_right, st.tire_cam_rel_fwd, pl, pr);
    const float axle_scale = (w < 2) ? ctx.cam_ac.front_tyre : ctx.cam_ac.rear_tyre;
    render_wheel_surface_change(eng, ctx, w, pl, pr, axle_scale);
    render_wheel_suspension(eng, ctx, w, pl, pr, crest_touchdowns, max_crest_air);
    if (tyre_bus) render_wheel_tyres(eng, ctx, w, pl, pr, axle_scale, tire_temp, tyre_events_loaded, tyre_bus, true);
  }

  if (ctx.sim_live && crest_touchdowns >= 2 && (eng.time_s_ - eng.last_landing_s_) > 0.18) {
    eng.last_landing_s_ = eng.time_s_;
    const Bus susp_bus = ctx.buses[int(Bus::kSuspension)] ? Bus::kSuspension : Bus::kEngine;
    const float susp_scale = sfx_safe_clamp(st.susp_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_susp;
    const SfxSoundId hop_id = eng.resolve_fallback(SfxSoundId::kCarLandingLight, SfxSoundId::kSuspensionBottom);
    const float hop_pitch = 0.96f + 0.10f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
    eng.spawn_one_shot(hop_id, susp_bus, 0.52f * std::clamp(max_crest_air / 0.45f, 0.20f, 0.85f) * susp_scale, 0.707f,
                       0.707f, hop_pitch);
  }
}

void SfxEngineOps::render_env_and_misc(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr) {
  const auto& st = ctx.st;
  auto bus_or = [&](Bus preferred, Bus fallback) -> float* {
    return ctx.buses[int(preferred)] ? ctx.buses[int(preferred)] : ctx.buses[int(fallback)];
  };
  auto bus_id_or = [&](Bus preferred, Bus fallback) -> Bus { return ctx.buses[int(preferred)] ? preferred : fallback; };

  if (ctx.sim_live && std::fabs(st.active_aero_deploy - eng.prev_active_aero_) > 0.25f &&
      (eng.time_s_ - eng.aero_cooldown_s_) > 0.6) {
    eng.aero_cooldown_s_ = eng.time_s_;
    const float ag = 0.36f * std::clamp(st.speed_mph / 110.0f, 0.35f, 1.0f) * ctx.view_wind;
    const float ap = st.active_aero_deploy > eng.prev_active_aero_ ? 1.05f : 0.88f;
    eng.spawn_one_shot(SfxSoundId::kActiveAero, bus_id_or(Bus::kWind, Bus::kEngine), ag, 0.707f, 0.707f, ap);
    eng.prev_active_aero_ = st.active_aero_deploy;
  }

  if (float* refl_bus = bus_or(Bus::kAmbience, Bus::kWind)) {
    const float prox_l = sfx_safe_clamp(st.wall_prox_left, 0.0f, 1.0f, 0.0f);
    const float prox_r = sfx_safe_clamp(st.wall_prox_right, 0.0f, 1.0f, 0.0f);
    const float prox = std::max({prox_l, prox_r, sfx_safe_clamp(st.reflection_proximity, 0.0f, 1.0f, 0.0f)});
    float refl_l = 0.70710678f;
    float refl_r = 0.70710678f;
    if (prox_l > 1e-4f || prox_r > 1e-4f) {
      const float pan = std::clamp((prox_r - prox_l) / std::max(0.05f, prox_l + prox_r), -1.0f, 1.0f);
      const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
      refl_l = std::cos(angle);
      refl_r = std::sin(angle);
    }
    const bool refl_on = ctx.sim_live && prox > 0.05f && st.speed_mph > 15.0f;
    if (eng.event_loop_ready(eng.reflection_event_)) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kSpeed)] = std::max(0.0f, st.speed_mph);
      in[int(EvParam::kNormRpm)] = std::clamp(norm_rpm, 0.0f, 1.0f);
      in[int(EvParam::kEngineRpm)] = std::max(0.0f, st.rpm);
      in[int(EvParam::kThrottle)] = cur_thr;
      in[int(EvParam::kReflectionProx)] = prox;
      eng.mix_event(eng.reflection_event_, in, refl_on ? (prox * ctx.view_refl) : 0.0f, 1.0f, refl_l, refl_r, refl_bus,
                    ctx.frames);
    } else {
      const float rpm_mod = (st.rpm > 100.0f) ? (0.55f + 0.45f * std::clamp(norm_rpm, 0.0f, 1.0f)) : 1.0f;
      const float refl_g = refl_on ? 0.26f * prox * std::clamp((st.speed_mph - 15.0f) / 95.0f, 0.0f, 1.0f) *
                                         (0.45f + 0.55f * cur_thr) * rpm_mod * ctx.view_refl
                                   : 0.0f;
      const float refl_p =
          0.70f + 0.35f * std::clamp(st.speed_mph / 120.0f, 0.0f, 1.1f) + 0.25f * std::clamp(norm_rpm, 0.0f, 1.1f);
      eng.mix_loop(eng.reflection_voice_, SfxSoundId::kRoadsideReflection, refl_g, refl_p, refl_l, refl_r, refl_bus,
                   ctx.frames);
    }
  }

  const uint8_t newly_broken = st.glass_broken_mask & static_cast<uint8_t>(~eng.prev_glass_broken_mask_);
  if (ctx.sim_live && newly_broken != 0u) {
    static constexpr SfxSoundId kGlassIds[5] = {SfxSoundId::kGlassShatter, SfxSoundId::kGlassSideWindow,
                                                SfxSoundId::kGlassRearWindow, SfxSoundId::kGlassTaillight,
                                                SfxSoundId::kGlassLexan};
    for (int bit = 0; bit < 5; ++bit) {
      if ((newly_broken & (1u << bit)) == 0u) continue;
      const SfxSoundId gid = eng.resolve_fallback(kGlassIds[bit], SfxSoundId::kGlassShatter);
      const float gp = 0.94f + 0.12f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
      eng.spawn_one_shot(gid, Bus::kCollision, 0.30f * ctx.view_amb, 0.707f, 0.707f, gp);
    }
  }
  eng.prev_glass_broken_mask_ = st.glass_broken_mask;

  if (float* col_bus = bus_or(Bus::kCollision, Bus::kAmbience)) {
    const int sc_slot = std::clamp(int(st.scrape_surface_hint), 0, 4);
    SfxSoundId scrape_id = SfxSoundId::kScrapeLoop;
    if (sc_slot == 2)
      scrape_id = eng.resolve_fallback(SfxSoundId::kScrapeDirt, SfxSoundId::kScrapeLoop);
    else if (sc_slot == 3)
      scrape_id = eng.resolve_fallback(SfxSoundId::kScrapeMetal, SfxSoundId::kScrapeLoop);
    else if (sc_slot == 4)
      scrape_id = eng.resolve_fallback(SfxSoundId::kScrapeWood, SfxSoundId::kScrapeLoop);
    const bool scraping_now = ctx.sim_live && st.scraping;
    const int active_fev_slot = eng.event_loop_ready(eng.scrape_events_[size_t(sc_slot)])
                                    ? sc_slot
                                    : (eng.event_loop_ready(eng.scrape_events_[0]) ? 0 : -1);
    if (active_fev_slot >= 0) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kScrapeIntensity)] = scraping_now ? std::max(0.0f, st.speed_mph) : 0.0f;
      in[int(EvParam::kSpeed)] = scraping_now ? std::max(0.0f, st.speed_mph) : 0.0f;
      const float fev_sc_g = scraping_now ? std::clamp(st.scrape_intensity, 0.15f, 1.0f) : 0.0f;
      for (int i = 0; i < 5; ++i) {
        if (eng.scrape_events_[size_t(i)].ok) {
          eng.mix_event(eng.scrape_events_[size_t(i)], in, i == active_fev_slot ? fev_sc_g : 0.0f, 1.0f, 0.707f, 0.707f,
                        col_bus, ctx.frames);
        }
      }
    } else {
      const float sc_g = scraping_now ? std::clamp(st.scrape_intensity, 0.15f, 1.0f) * 0.20f * ctx.view_amb : 0.0f;
      const float sc_p = 0.75f + 0.45f * std::clamp(st.speed_mph / 80.0f, 0.0f, 1.0f);
      eng.mix_loop_crossfade(eng.scrape_xfade_, scrape_id, sc_g, sc_p, 0.707f, 0.707f, col_bus, ctx.frames);
    }
  }
  render_scrape_and_hub(eng, ctx);
}

void SfxEngineOps::render_scrape_and_hub(SfxEngine& eng, const SfxRenderCtx& ctx) {
  const auto& st = ctx.st;
  if (float* ui_bus = ctx.buses[int(Bus::kUi)]) {
    if (st.rewinding) {
      eng.rewind_elapsed_s_ += ctx.dt;
      const float rw_spd = (st.rewind_speed > 0.01f) ? sfx_safe_clamp(st.rewind_speed, 0.25f, 3.0f, 1.0f) : 1.0f;
      const float rw_prog = (st.rewind_progress > 0.0f) ? sfx_safe_clamp(st.rewind_progress, 0.0f, 1.0f, 0.0f)
                                                        : std::clamp(float(eng.rewind_elapsed_s_ / 3.0), 0.0f, 1.0f);
      const float spin_env = std::clamp(float(eng.rewind_elapsed_s_ / 0.12), 0.35f, 1.0f);
      const float rw_g =
          0.55f * std::clamp(0.45f + 0.55f * rw_spd, 0.35f, 1.15f) * (0.85f + 0.20f * rw_prog) * spin_env;
      const float rw_p =
          std::clamp((0.72f + 0.32f * rw_spd) * (0.94f + 0.18f * rw_prog) * (0.85f + 0.15f * spin_env), 0.50f, 2.0f);
      eng.mix_loop(eng.rewind_voice_, SfxSoundId::kRewindLoop, rw_g, rw_p, 0.707f, 0.707f, ui_bus, ctx.frames);
    } else {
      eng.rewind_elapsed_s_ = 0.0;
      eng.mix_loop(eng.rewind_voice_, SfxSoundId::kRewindLoop, 0.0f, eng.rewind_voice_.pitch, 0.707f, 0.707f, ui_bus,
                   ctx.frames);
    }
  }

  float* hub_bus = ctx.buses[int(Bus::kHomespaceAmbience)] ? ctx.buses[int(Bus::kHomespaceAmbience)]
                                                           : ctx.buses[int(Bus::kAmbience)];
  if (hub_bus) {
    SfxSoundId hub_id = SfxSoundId::kHubAmbAutoshow;
    float hub_g = 0.0f;
    if (st.hub_ambience == 1)
      hub_g = 0.24f;
    else if (st.hub_ambience == 2) {
      hub_id = SfxSoundId::kHubAmbPaintshop;
      hub_g = 0.24f;
    } else if (st.hub_ambience == 3) {
      hub_id = SfxSoundId::kHubAmbWorkshop;
      hub_g = 0.24f;
    }
    eng.mix_loop_crossfade(eng.hub_amb_xfade_, hub_id, hub_g, 1.0f, 0.707f, 0.707f, hub_bus, ctx.frames);
  }
}

}  // namespace audio
