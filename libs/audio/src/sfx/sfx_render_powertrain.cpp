// Powertrain auxiliary SFX: transmission, shifts, turbo/BOV, supercharger, EngineLFE, ExhNoise, EV, Damage, backfire/burble.
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace audio {
namespace {

int pick_shift_slot(const std::array<int16_t, 6>& slots, int cnt, const std::vector<PcmSample*>& ev_samples,
                    std::mt19937& rng, int& last_var) {
  if (cnt <= 0) return -1;
  int avail[6];
  int nav = 0;
  for (int i = 0; i < cnt && i < 6; ++i) {
    const int s = slots[size_t(i)];
    if (s >= 0 && s < SfxEngine::kMaxEventSamples && ev_samples[size_t(s)] && !ev_samples[size_t(s)]->empty()) {
      avail[nav++] = s;
    }
  }
  if (nav == 0) return -1;
  if (nav == 1) {
    last_var = avail[0];
    return avail[0];
  }
  int pick = avail[std::uniform_int_distribution<int>(0, nav - 1)(rng)];
  if (pick == last_var) pick = avail[(std::uniform_int_distribution<int>(1, nav - 1)(rng)) % nav];
  last_var = pick;
  return pick;
}

SfxSoundId pick_pool_norepeat(const SfxSoundId (&pool)[12], SfxSoundId fallback,
                              const std::array<PcmSample*, int(SfxSoundId::kCount)>& samples, std::mt19937& rng,
                              SfxSoundId& last_used) {
  SfxSoundId avail[12];
  int navail = 0;
  for (SfxSoundId bid : pool) {
    const auto* s = samples[size_t(bid)];
    if (s && !s->empty()) avail[navail++] = bid;
  }
  if (navail == 0) return fallback;
  if (navail == 1) {
    last_used = avail[0];
    return avail[0];
  }
  SfxSoundId non_rep[12];
  int nr = 0;
  for (int i = 0; i < navail; ++i) {
    if (avail[i] != last_used) non_rep[nr++] = avail[i];
  }
  const SfxSoundId chosen = (nr > 0) ? non_rep[std::uniform_int_distribution<int>(0, nr - 1)(rng)]
                                     : avail[std::uniform_int_distribution<int>(0, navail - 1)(rng)];
  last_used = chosen;
  return chosen;
}

}  // namespace

void SfxEngineOps::render_transmission(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr,
                                       bool shift_rising) {
  const auto& st = ctx.st;
  float* trans_bus =
      ctx.buses[int(Bus::kTransmission)] ? ctx.buses[int(Bus::kTransmission)] : ctx.buses[int(Bus::kEngine)];
  if (!trans_bus) return;

  const int tlv = std::clamp(st.trans_level, 0, 3);
  static constexpr SfxSoundId kTransTiers[4] = {SfxSoundId::kTransWhine, SfxSoundId::kTransWhineL1,
                                                SfxSoundId::kTransWhineL2, SfxSoundId::kTransWhineL3};
  static constexpr SfxSoundId kShiftStartTiers[4] = {SfxSoundId::kShiftStart, SfxSoundId::kShiftStartL1,
                                                     SfxSoundId::kShiftStartL2, SfxSoundId::kShiftStartL3};
  static constexpr SfxSoundId kShiftDoneTiers[4] = {SfxSoundId::kShiftComplete, SfxSoundId::kShiftCompleteL1,
                                                    SfxSoundId::kShiftCompleteL2, SfxSoundId::kShiftCompleteL3};
  const float tv_scale = sfx_safe_clamp(st.trans_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_trans;
  const float sv_scale = sfx_safe_clamp(st.shift_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_trans;
  const bool in_reverse = (st.gear < 0);
  const float clutch_engage =
      (st.gear == 0) ? 0.0f : std::clamp(1.0f - sfx_safe_clamp(st.clutch_pos, 0.0f, 1.0f, 0.0f), 0.0f, 1.0f);
  float avg_wrpm = 0.0f;
  int spin_w = 0;
  for (const auto& wh : st.wheels) {
    if (const float aw = std::fabs(wh.wheel_rpm); aw > 1.0f) {
      avg_wrpm += aw;
      ++spin_w;
    }
  }
  if (spin_w > 0) avg_wrpm /= float(spin_w);
  const float wheel_mps = std::max(std::max(0.0f, st.speed_mph) * 0.44704f, avg_wrpm * 0.03456f);
  float eff_ratio = sfx_safe_clamp(st.gear_ratio, 0.0f, 30.0f, 0.0f);
  if (eff_ratio <= 0.1f) {
    if (in_reverse) {
      eff_ratio = 3.40f * 3.70f;
    } else if (st.gear >= 1) {
      static constexpr float kDefaultGears[8] = {3.30f, 2.13f, 1.55f, 1.21f, 1.00f, 0.82f, 0.68f, 0.58f};
      eff_ratio = kDefaultGears[std::clamp(st.gear - 1, 0, 7)] * 3.70f;
    }
  }
  const float shaft_rpm = (wheel_mps / (2.0f * 3.14159265f * 0.33f)) * 60.0f * eff_ratio;
  const float shaft_norm = std::clamp(shaft_rpm / std::max(2500.0f, st.redline_rpm), 0.0f, 1.35f);
  const float speed_gate = std::clamp(wheel_mps / 1.5f, 0.0f, 1.0f);
  const float torque_load = std::clamp(std::max(sfx_safe_clamp(st.engine_load, 0.0f, 1.0f, 0.0f), cur_thr), 0.0f, 1.0f);
  if (eng.event_loop_ready(eng.trans_events_[size_t(tlv)])) {
    std::array<float, int(EvParam::kCount)> in{};
    in[int(EvParam::kNormRpm)] = std::clamp(shaft_norm, 0.0f, 1.0f);
    in[int(EvParam::kEngineRpm)] = shaft_rpm;
    in[int(EvParam::kSpeed)] = std::max(0.0f, st.speed_mph);
    in[int(EvParam::kLoad)] = torque_load;
    in[int(EvParam::kThrottle)] = cur_thr;
    in[int(EvParam::kGear)] = float(st.gear);
    in[int(EvParam::kClutch)] = sfx_safe_clamp(st.clutch_pos, 0.0f, 1.0f, 0.0f);
    const float fev_g = ctx.sim_live ? (tv_scale * clutch_engage * speed_gate) : 0.0f;
    for (int i = 0; i < 4; ++i) {
      if (eng.trans_events_[size_t(i)].ok) {
        eng.mix_event(eng.trans_events_[size_t(i)], in, i == tlv ? fev_g : 0.0f, 1.0f, 0.707f, 0.707f, trans_bus,
                      ctx.frames);
      }
    }
  } else {
    const float tier_base = in_reverse ? std::max(0.14f, 0.08f + 0.05f * float(tlv)) : (0.05f + 0.065f * float(tlv));
    const float load_mod = in_reverse ? (0.65f + 0.35f * torque_load) : (0.55f + 0.45f * torque_load);
    const float trans_g =
        ctx.sim_live
            ? (tier_base * tv_scale * std::clamp(shaft_norm, 0.15f, 1.0f) * clutch_engage * speed_gate * load_mod)
            : 0.0f;
    const float trans_p =
        in_reverse ? (0.85f + 1.45f * std::clamp(wheel_mps / 18.0f, 0.0f, 1.2f)) : (0.50f + 1.25f * shaft_norm);
    eng.mix_loop_crossfade(eng.trans_xfade_, eng.resolve_fallback(kTransTiers[tlv], SfxSoundId::kTransWhine), trans_g,
                           trans_p, 0.707f, 0.707f, trans_bus, ctx.frames);
  }

  const Bus tbus = ctx.buses[int(Bus::kTransmission)] ? Bus::kTransmission : Bus::kEngine;
  const float shift_rpm_load = 0.78f + 0.32f * std::clamp(norm_rpm, 0.0f, 1.0f) * (0.60f + 0.40f * torque_load);
  const float shift_jitter = 0.97f + 0.06f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
  if (shift_rising) {
    const float dir_pitch = (st.gear >= eng.prev_gear_) ? 1.04f : 0.95f;
    const int ss_ev = pick_shift_slot(eng.shift_start_slots_[size_t(tlv)], eng.shift_start_counts_[size_t(tlv)],
                                      eng.event_samples_, eng.rng_, eng.last_shift_start_var_);
    eng.spawn_one_shot(eng.resolve_fallback(kShiftStartTiers[tlv], SfxSoundId::kShiftStart), tbus,
                       0.35f * sv_scale * shift_rpm_load, 0.707f, 0.707f, dir_pitch * shift_jitter, -1, ss_ev);
    if (st.gear != eng.prev_gear_) {
      if (ctx.focus_engine) ctx.focus_engine->trigger_shift_boost(st.gear > eng.prev_gear_);
      eng.shift_boost_pending_ = false;
    } else {
      eng.shift_boost_pending_ = true;
    }
  } else if (ctx.sim_live && eng.shift_boost_pending_ && st.gear != eng.prev_gear_) {
    if (ctx.focus_engine) ctx.focus_engine->trigger_shift_boost(st.gear > eng.prev_gear_);
    eng.shift_boost_pending_ = false;
  }
  if (ctx.sim_live && !st.shifting && eng.prev_shifting_) {
    const bool upshift = (st.gear >= eng.prev_gear_);
    if (eng.shift_boost_pending_) {
      if (ctx.focus_engine) ctx.focus_engine->trigger_shift_boost(upshift);
      eng.shift_boost_pending_ = false;
    }
    if (st.gear != 0) {
      const int sc_ev = pick_shift_slot(eng.shift_done_slots_[size_t(tlv)], eng.shift_done_counts_[size_t(tlv)],
                                        eng.event_samples_, eng.rng_, eng.last_shift_done_var_);
      eng.spawn_one_shot(eng.resolve_fallback(kShiftDoneTiers[tlv], SfxSoundId::kShiftComplete), tbus,
                         0.30f * sv_scale * shift_rpm_load, 0.707f, 0.707f, (upshift ? 1.03f : 0.94f) * shift_jitter,
                         -1, sc_ev);
    }
  }
  if (ctx.sim_live) {
    eng.prev_shifting_ = st.shifting;
    if (!st.shifting) eng.prev_gear_ = st.gear;
  }
}

void SfxEngineOps::render_turbo_and_sc(SfxEngine& eng, const SfxRenderCtx& ctx, float cur_thr, bool rev_limiter_cut) {
  const auto& st = ctx.st;
  if (float* turbo_bus = ctx.buses[int(Bus::kTurbo)] ? ctx.buses[int(Bus::kTurbo)] : ctx.buses[int(Bus::kEngine)]) {
    const bool turbo_active = ctx.sim_live && (st.forced_induction == 1 && st.turbo_level >= 1);
    const int tblv = turbo_active ? (std::clamp(st.turbo_level, 1, 3) - 1) : 0;
    static constexpr SfxSoundId kTurboTiers[3] = {SfxSoundId::kTurboSpool, SfxSoundId::kTurboSpoolL2,
                                                  SfxSoundId::kTurboSpoolL3};
    const float tb_scale = sfx_safe_clamp(st.turbo_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_turbo;
    if (eng.event_loop_ready(eng.turbo_events_[size_t(tblv)])) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kTurboNormRpm)] = std::clamp(st.turbo_norm_rpm, 0.0f, 1.2f);
      in[int(EvParam::kNormRpm)] = std::clamp(st.turbo_norm_rpm, 0.0f, 1.2f);
      in[int(EvParam::kTurboPsi)] = std::max(0.0f, st.turbo_psi);
      in[int(EvParam::kThrottle)] = cur_thr;
      for (int i = 0; i < 3; ++i) {
        if (eng.turbo_events_[size_t(i)].ok) {
          eng.mix_event(eng.turbo_events_[size_t(i)], in, (turbo_active && i == tblv) ? tb_scale : 0.0f, 1.0f, 0.707f,
                        0.707f, turbo_bus, ctx.frames);
        }
      }
    } else {
      const float tg = turbo_active ? 0.35f * tb_scale * std::clamp(st.turbo_norm_rpm, 0.0f, 1.0f) : 0.0f;
      const float tp = 0.60f + 0.95f * std::clamp(st.turbo_norm_rpm, 0.0f, 1.2f);
      eng.mix_loop_crossfade(eng.turbo_xfade_, eng.resolve_fallback(kTurboTiers[tblv], SfxSoundId::kTurboSpool), tg, tp,
                             0.707f, 0.707f, turbo_bus, ctx.frames);
    }
    if (turbo_active && st.bov_open && !eng.prev_bov_open_ && !rev_limiter_cut &&
        (eng.time_s_ - eng.last_bov_s_) >= 0.150) {
      if (const BovVariant v = select_bov_variant(st.turbo_psi); v != BovVariant::kNone) {
        eng.last_bov_s_ = eng.time_s_;
        const bool hi = (v == BovVariant::kHi);
        const int blvl = std::clamp(st.blowoff_level[size_t(tblv)], 1, 3);
        const int bch = std::clamp(st.blowoff_choice[size_t(tblv)], 1, 5);
        const SfxSoundId picked =
            eng.resolve_fallback(turbo_bov_sound_id(blvl, bch, hi),
                                 eng.resolve_fallback(turbo_bov_sound_id(blvl, 1, hi),
                                                      hi ? SfxSoundId::kTurboBovHi : SfxSoundId::kTurboBovLo));
        const float bov_pitch =
            std::clamp(0.96f + 0.08f * std::clamp((st.turbo_psi - 4.5f) / 19.5f, 0.0f, 1.0f), 0.94f, 1.06f);
        const Bus bov_bus = ctx.buses[int(Bus::kTurbo)] ? Bus::kTurbo : Bus::kEngine;
        eng.spawn_one_shot(picked, bov_bus, (hi ? 0.55f : 0.45f) * tb_scale, 0.707f, 0.707f, bov_pitch);
      }
    }
    eng.prev_bov_open_ = st.bov_open;
  }

  if (float* sc_bus =
          ctx.buses[int(Bus::kSupercharger)] ? ctx.buses[int(Bus::kSupercharger)] : ctx.buses[int(Bus::kEngine)]) {
    const bool sc_active = ctx.sim_live && (st.forced_induction == 2 && st.sc_level >= 1);
    const int sclv = sc_active ? (std::clamp(st.sc_level, 1, 3) - 1) : 0;
    static constexpr SfxSoundId kRootsTiers[3] = {SfxSoundId::kScWhine, SfxSoundId::kScWhineL2, SfxSoundId::kScWhineL3};
    static constexpr SfxSoundId kCscTiers[3] = {SfxSoundId::kScCscL1, SfxSoundId::kScCscL2, SfxSoundId::kScCscL3};
    const float sc_scale = sfx_safe_clamp(st.sc_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_sc;
    const float sc_rpm = std::clamp(st.supercharger_norm_rpm, 0.0f, 1.3f);
    const float sc_rpm_01 = std::clamp(sc_rpm, 0.0f, 1.0f);
    const float sc_curve = st.sc_is_centrifugal ? (sc_rpm_01 * sc_rpm_01) : sc_rpm_01;
    auto& sc_bank = st.sc_is_centrifugal ? eng.sc_csc_events_ : eng.sc_roots_events_;
    auto& sc_other = st.sc_is_centrifugal ? eng.sc_roots_events_ : eng.sc_csc_events_;
    if (eng.event_loop_ready(sc_bank[size_t(sclv)])) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kScNormRpm)] = sc_curve;
      in[int(EvParam::kNormRpm)] = sc_curve;
      in[int(EvParam::kThrottle)] = cur_thr;
      for (int i = 0; i < 3; ++i) {
        if (sc_bank[size_t(i)].ok) {
          eng.mix_event(sc_bank[size_t(i)], in, (sc_active && i == sclv) ? sc_scale : 0.0f, 1.0f, 0.707f, 0.707f,
                        sc_bus, ctx.frames);
        }
        if (sc_other[size_t(i)].ok) {
          eng.mix_event(sc_other[size_t(i)], in, 0.0f, 1.0f, 0.707f, 0.707f, sc_bus, ctx.frames);
        }
      }
    } else {
      const float sc_g = sc_active ? 0.40f * sc_scale * sc_curve * (0.4f + 0.6f * cur_thr) : 0.0f;
      const float sc_p = st.sc_is_centrifugal ? (0.45f + 1.35f * (sc_rpm * sc_rpm)) : (0.55f + 1.10f * sc_rpm);
      eng.mix_loop_crossfade(
          eng.sc_xfade_,
          eng.resolve_fallback(st.sc_is_centrifugal ? kCscTiers[sclv] : kRootsTiers[sclv], SfxSoundId::kScWhine), sc_g,
          sc_p, 0.707f, 0.707f, sc_bus, ctx.frames);
    }
  }
}

void SfxEngineOps::render_lfe_and_exh(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr) {
  const auto& st = ctx.st;
  if (ctx.lfe_out != nullptr || ctx.buses[int(Bus::kEngine)] != nullptr) {
    int lfe_tier = 0;
    SfxSoundId lfe_id = SfxSoundId::kEngineLfeLoop;
    if (st.num_cylinders >= 12) {
      lfe_id = eng.resolve_fallback(SfxSoundId::kEngineLfe12, lfe_id);
      lfe_tier = 5;
    } else if (st.num_cylinders >= 10) {
      lfe_id = eng.resolve_fallback(SfxSoundId::kEngineLfe10, lfe_id);
      lfe_tier = 4;
    } else if (st.num_cylinders >= 8) {
      lfe_id = eng.resolve_fallback(SfxSoundId::kEngineLfe8, lfe_id);
      lfe_tier = 3;
    } else if (st.num_cylinders >= 6) {
      lfe_id = eng.resolve_fallback(SfxSoundId::kEngineLfe6, lfe_id);
      lfe_tier = 2;
    } else if (st.num_cylinders >= 4) {
      lfe_id = eng.resolve_fallback(SfxSoundId::kEngineLfe4, lfe_id);
      lfe_tier = 1;
    }
    const float lfe_g = (!ctx.sim_live || st.is_electric) ? 0.0f
                                                          : 0.22f * eng.engine_lfe_level_ * ctx.view_lfe *
                                                                std::clamp(0.25f + 0.75f * cur_thr, 0.0f, 1.0f) *
                                                                std::clamp(0.35f + 0.65f * norm_rpm, 0.0f, 1.0f);
    const float lfe_p = std::clamp(
        std::pow(2.0f, std::log2(std::clamp(std::max(300.0f, st.rpm) / 4000.0f, 0.075f, 4.0f)) * 0.80f), 0.35f, 2.4f);
    if (ctx.lfe_out != nullptr) {
      eng.mix_loop_mono_crossfade(eng.lfe_xfade_, lfe_id, lfe_g, lfe_p, ctx.lfe_out, ctx.frames);
    } else if (eng.event_loop_ready(eng.engine_lfe_events_[size_t(lfe_tier)])) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kNormRpm)] = std::clamp(norm_rpm, 0.0f, 1.0f);
      in[int(EvParam::kEngineRpm)] = std::max(0.0f, st.rpm);
      in[int(EvParam::kThrottle)] = cur_thr;
      // Apply stereo LFE fold-down factor (0.22x) matching fallback path so EngineLFE.fev
      // does not over-drive 31.5 Hz sub-bass when no dedicated .1 LFE bus is present.
      const float fev_g = (!ctx.sim_live || st.is_electric) ? 0.0f : (0.22f * eng.engine_lfe_level_ * ctx.view_lfe);
      for (int i = 0; i < 6; ++i) {
        if (eng.engine_lfe_events_[size_t(i)].ok) {
          eng.mix_event(eng.engine_lfe_events_[size_t(i)], in, i == lfe_tier ? fev_g : 0.0f, 1.0f, 0.707f, 0.707f,
                        ctx.buses[int(Bus::kEngine)], ctx.frames);
        }
      }
      eng.lfe_xfade_.cur.pitch = lfe_p;
    } else {
      eng.mix_loop_crossfade(eng.lfe_xfade_, lfe_id, lfe_g, lfe_p, 0.707f, 0.707f, ctx.buses[int(Bus::kEngine)],
                             ctx.frames);
    }
  }

  if (float* eng_bus = ctx.buses[int(Bus::kEngine)]) {
    const float exh_scale =
        sfx_safe_clamp(st.exh_noise_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_exh_noise * ctx.cam_ac.exh_prox;
    if (eng.event_loop_ready(eng.exh_noise_event_)) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kNormRpm)] = std::clamp(norm_rpm, 0.0f, 1.0f);
      in[int(EvParam::kEngineRpm)] = std::max(0.0f, st.rpm);
      in[int(EvParam::kThrottle)] = cur_thr;
      in[int(EvParam::kLoad)] = sfx_safe_clamp(st.engine_load, 0.0f, 1.0f, 0.0f);
      eng.mix_event(eng.exh_noise_event_, in, (!ctx.sim_live || st.is_electric) ? 0.0f : exh_scale, 1.0f, 0.707f,
                    0.707f, eng_bus, ctx.frames);
    } else {
      const float exh_rpm = std::clamp((norm_rpm - 0.25f) / 0.75f, 0.0f, 1.0f);
      const float exh_g = (!ctx.sim_live || st.is_electric)
                              ? 0.0f
                              : 0.22f * exh_scale * std::pow(exh_rpm, 1.35f) * (0.35f + 0.65f * cur_thr);
      eng.mix_loop(eng.exh_noise_voice_, SfxSoundId::kExhNoise, exh_g, 0.72f + 0.85f * std::clamp(norm_rpm, 0.0f, 1.2f),
                   0.707f, 0.707f, eng_bus, ctx.frames);
    }
  }
}

void SfxEngineOps::render_ev_and_damage(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr) {
  const auto& st = ctx.st;
  if (float* eng_bus = ctx.buses[int(Bus::kEngine)]) {
    const float ev_scale = sfx_safe_clamp(st.ev_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_ev;
    const float ev_speed = ctx.sim_live ? std::max(0.0f, st.speed_mph) : 0.0f;
    const float ev_gate = std::clamp((ev_speed - 0.5f) / 2.5f, 0.0f, 1.0f);
    const float ev_drive = std::clamp(std::max(ev_speed / 95.0f, norm_rpm * ev_gate), 0.0f, 1.25f);
    const float raw_load = std::isfinite(st.engine_load) ? st.engine_load : 0.0f;
    const float regen =
        (ev_speed > 2.0f && cur_thr < 0.08f)
            ? std::clamp(std::max(std::fabs(raw_load), std::clamp(ev_speed / 45.0f, 0.0f, 0.75f)), 0.0f, 1.0f)
            : std::clamp(-raw_load, 0.0f, 1.0f);
    const float ev_effort = std::clamp(std::max(cur_thr, regen * 0.80f), 0.0f, 1.0f);
    if (eng.event_loop_ready(eng.electric_event_)) {
      std::array<float, int(EvParam::kCount)> in{};
      in[int(EvParam::kSpeed)] = ev_speed;
      in[int(EvParam::kNormRpm)] = std::clamp(ev_drive, 0.0f, 1.0f);
      in[int(EvParam::kEngineRpm)] = std::max(0.0f, st.rpm) * ev_gate;
      in[int(EvParam::kThrottle)] = ev_effort;
      in[int(EvParam::kLoad)] = ev_effort;
      eng.mix_event(eng.electric_event_, in, (ctx.sim_live && st.is_electric) ? (ev_scale * ev_gate) : 0.0f, 1.0f,
                    0.707f, 0.707f, eng_bus, ctx.frames);
    } else {
      const bool ev_on = ctx.sim_live && st.is_electric && ev_gate > 1e-4f;
      const float ev_load = (0.28f + 0.72f * ev_effort) * ev_gate;
      const float rp = (regen > cur_thr + 0.15f) ? 0.94f : 1.0f;
      const SfxSoundId mid_id = eng.resolve_fallback(SfxSoundId::kElectricMotorMid, SfxSoundId::kElectricMotor);
      const SfxSoundId hi_id = eng.resolve_fallback(SfxSoundId::kElectricMotorHigh, SfxSoundId::kElectricMotor);
      eng.mix_loop(eng.electric_voice_, SfxSoundId::kElectricMotor,
                   ev_on ? (0.28f * ev_scale * ev_load * std::clamp(0.22f + 0.78f * ev_drive, 0.0f, 1.0f)) : 0.0f,
                   (0.55f + 1.35f * ev_drive) * rp, 0.707f, 0.707f, eng_bus, ctx.frames);
      eng.mix_loop(eng.electric_mid_voice_, mid_id,
                   ev_on ? (0.20f * ev_scale * ev_load * std::clamp((ev_drive - 0.12f) / 0.75f, 0.0f, 1.0f)) : 0.0f,
                   (0.78f + 1.65f * ev_drive) * rp * (mid_id == SfxSoundId::kElectricMotor ? 1.50f : 1.0f), 0.707f,
                   0.707f, eng_bus, ctx.frames);
      eng.mix_loop(eng.electric_high_voice_, hi_id,
                   ev_on ? (0.16f * ev_scale * ev_load * std::clamp((ev_drive - 0.25f) / 0.80f, 0.0f, 1.0f)) : 0.0f,
                   (1.05f + 1.95f * ev_drive) * rp * (hi_id == SfxSoundId::kElectricMotor ? 2.25f : 1.0f), 0.707f,
                   0.707f, eng_bus, ctx.frames);
    }
  }

  float* dmg_bus =
      ctx.buses[int(Bus::kEngineDamage)] ? ctx.buses[int(Bus::kEngineDamage)] : ctx.buses[int(Bus::kEngine)];
  if (!dmg_bus) return;
  if (eng.damage_event_ok_) {
    std::array<float, 8> raw{};
    raw.fill(std::numeric_limits<float>::quiet_NaN());
    auto put = [&](int idx, float v) {
      if (idx >= 0 && size_t(idx) < raw.size()) raw[size_t(idx)] = v;
    };
    const bool running = ctx.sim_live && !st.is_electric && st.rpm > 200.0f;
    put(eng.damage_param_damage_, running ? st.engine_damage : 0.0f);
    put(eng.damage_param_rpm_, std::clamp(norm_rpm, 0.0f, 1.0f));
    put(eng.damage_param_throttle_, std::clamp(cur_thr, 0.0f, 1.0f));
    std::array<FevInstanceLevel, SfxEngine::kDamageInstances> lv{};
    const int n = evaluate_fev_event(eng.damage_event_, raw.data(), raw.size(), lv.data(), SfxEngine::kDamageInstances);
    SfxEngine::LoopVoice* voices[SfxEngine::kDamageInstances] = {&eng.damage_voice_, &eng.damage_fast_voice_};
    for (int i = 0; i < SfxEngine::kDamageInstances; ++i) {
      const SfxSoundId id = eng.damage_sound_ids_[size_t(i)];
      if (id != SfxSoundId::kCount) {
        eng.mix_loop(*voices[i], id, (i < n ? lv[size_t(i)].gain : 0.0f) * ctx.view_damage, 1.0f, 0.707f, 0.707f,
                     dmg_bus, ctx.frames);
      }
    }
  } else if (eng.procedural_mode_) {
    const float dmg = std::clamp(std::max(st.engine_damage, st.drivetrain_damage * 0.7f), 0.0f, 1.0f);
    const bool dmg_on = ctx.sim_live && (!st.is_electric && dmg > 0.02f && st.rpm > 200.0f);
    const float dmg_g =
        dmg_on ? (0.48f * dmg * ctx.view_damage * (0.35f + 0.65f * std::clamp(norm_rpm, 0.0f, 1.0f))) : 0.0f;
    const PcmSample* dmg_pcm = eng.samples_[size_t(SfxSoundId::kEngineDamageLoop)];
    if (dmg_pcm && !dmg_pcm->empty()) {
      eng.mix_loop(eng.damage_voice_, SfxSoundId::kEngineDamageLoop, dmg_g,
                   0.65f + 0.90f * std::clamp(norm_rpm, 0.0f, 1.2f), 0.707f, 0.707f, dmg_bus, ctx.frames);
    } else if (dmg_on || eng.damage_voice_.gain > 1e-4f) {
      constexpr double kTwoPi = 6.283185307179586;
      const double crank_hz = std::clamp(double(st.rpm) / 60.0 * 0.5, 8.0, 140.0);
      const double inv_rate = 1.0 / double(eng.rate_);
      for (int f = 0; f < ctx.frames; ++f) {
        eng.damage_voice_.gain += (dmg_g - eng.damage_voice_.gain) * eng.smooth_;
        eng.damage_synth_phase_ += kTwoPi * crank_hz * inv_rate;
        if (eng.damage_synth_phase_ > kTwoPi) eng.damage_synth_phase_ -= kTwoPi;
        eng.damage_synth_rng_ ^= eng.damage_synth_rng_ << 13;
        eng.damage_synth_rng_ ^= eng.damage_synth_rng_ >> 17;
        eng.damage_synth_rng_ ^= eng.damage_synth_rng_ << 5;
        const float noise = float(int32_t(eng.damage_synth_rng_)) * (1.0f / 2147483648.0f);
        eng.damage_synth_lp_ += (noise - eng.damage_synth_lp_) * 0.22f;
        const float knock = std::pow(std::max(0.0f, std::sin(float(eng.damage_synth_phase_))), 6.0f);
        const float sig = (0.65f * knock * std::sin(float(eng.damage_synth_phase_ * 7.0)) +
                           0.35f * (noise - eng.damage_synth_lp_) * (0.4f + 0.6f * knock)) *
                          eng.damage_voice_.gain;
        dmg_bus[2 * f] += sig * 0.707f;
        dmg_bus[2 * f + 1] += sig * 0.707f;
      }
    }
  }
}

void SfxEngineOps::render_powertrain(SfxEngine& eng, const SfxRenderCtx& ctx, float& norm_rpm_out, float& cur_thr_out,
                                     bool& shift_rising_out, bool& hard_liftoff_out, bool& rev_limiter_cut_out) {
  const auto& st = ctx.st;
  const float rpm_span = std::max(500.0f, st.redline_rpm - st.idle_rpm);
  const float norm_rpm = std::clamp((st.rpm - st.idle_rpm) / rpm_span, 0.0f, 1.2f);
  const bool shift_rising = ctx.sim_live && st.shifting && !eng.prev_shifting_;
  const float cur_thr = ctx.sim_live ? sfx_safe_clamp(st.throttle, 0.0f, 1.0f, 0.0f) : 0.0f;

  float max_recent_thr = cur_thr;
  constexpr double kLiftoffWindowS = 0.0335;
  for (int i = 0; i < eng.thr_hist_count_; ++i) {
    const int idx = (eng.thr_hist_head_ - 1 - i + SfxEngine::kThrottleHistSize) % SfxEngine::kThrottleHistSize;
    const auto& entry = eng.thr_hist_[size_t(idx)];
    const double age = ctx.prev_time_s - entry.time_s;
    if (i == 0 || (age >= -1e-6 && age <= kLiftoffWindowS)) max_recent_thr = std::max(max_recent_thr, entry.throttle);
  }
  const bool thr_low = (cur_thr < 0.08f);
  if (thr_low && !eng.prev_thr_low_) {
    eng.low_thr_start_s_ = eng.time_s_;
  } else if (!thr_low && eng.prev_thr_low_) {
    if (norm_rpm >= 0.95f && cur_thr > 0.45f && (eng.time_s_ - eng.low_thr_start_s_) < 0.075) {
      eng.rev_limiter_until_s_ = eng.time_s_ + 0.16;
    }
  }
  eng.prev_thr_low_ = thr_low;
  const bool rev_limiter_cut = (norm_rpm >= 0.96f && eng.time_s_ < eng.rev_limiter_until_s_);
  if (cur_thr > 0.35f && !rev_limiter_cut) eng.liftoff_armed_ = true;
  const bool hard_liftoff = ctx.sim_live && eng.liftoff_armed_ && !rev_limiter_cut &&
                            (max_recent_thr > 0.55f && cur_thr < 0.08f && (max_recent_thr - cur_thr) > 0.25f);
  if (hard_liftoff) eng.liftoff_armed_ = false;
  eng.thr_hist_[size_t(eng.thr_hist_head_)] = {eng.time_s_, cur_thr};
  eng.thr_hist_head_ = (eng.thr_hist_head_ + 1) % SfxEngine::kThrottleHistSize;
  if (eng.thr_hist_count_ < SfxEngine::kThrottleHistSize) ++eng.thr_hist_count_;

  norm_rpm_out = norm_rpm;
  cur_thr_out = cur_thr;
  shift_rising_out = shift_rising;
  hard_liftoff_out = hard_liftoff;
  rev_limiter_cut_out = rev_limiter_cut;

  render_transmission(eng, ctx, norm_rpm, cur_thr, shift_rising);
  render_turbo_and_sc(eng, ctx, cur_thr, rev_limiter_cut);
  render_lfe_and_exh(eng, ctx, norm_rpm, cur_thr);
  render_ev_and_damage(eng, ctx, norm_rpm, cur_thr);
}

void SfxEngineOps::render_backfire_and_burble(SfxEngine& eng, const SfxRenderCtx& ctx, float norm_rpm, float cur_thr,
                                              bool shift_rising, bool hard_liftoff, bool rev_limiter_cut) {
  const auto& st = ctx.st;
  const bool have_bus = ctx.buses[int(Bus::kBackfire)] || ctx.buses[int(Bus::kEngine)] || ctx.lfe_out != nullptr;
  if (!ctx.sim_live || !have_bus || st.is_electric) return;

  const int bf_lv = std::clamp(st.backfire_level, 0, 3);
  const Bus bbus = ctx.buses[int(Bus::kBackfire)] ? Bus::kBackfire : Bus::kEngine;
  static constexpr SfxSoundId kBackfirePool[12] = {
      SfxSoundId::kBackfirePop,  SfxSoundId::kBackfirePop1, SfxSoundId::kBackfirePop2,  SfxSoundId::kBackfirePop3,
      SfxSoundId::kBackfirePop4, SfxSoundId::kBackfirePop5, SfxSoundId::kBackfirePop6,  SfxSoundId::kBackfirePop7,
      SfxSoundId::kBackfirePop8, SfxSoundId::kBackfirePop9, SfxSoundId::kBackfirePop10, SfxSoundId::kBackfirePop11};
  static constexpr SfxSoundId kBurblePool[12] = {
      SfxSoundId::kBurblePop0, SfxSoundId::kBurblePop1, SfxSoundId::kBurblePop2,  SfxSoundId::kBurblePop3,
      SfxSoundId::kBurblePop4, SfxSoundId::kBurblePop5, SfxSoundId::kBurblePop6,  SfxSoundId::kBurblePop7,
      SfxSoundId::kBurblePop8, SfxSoundId::kBurblePop9, SfxSoundId::kBurblePop10, SfxSoundId::kBurblePop11};
  const float bf_scale =
      sfx_safe_clamp(st.backfire_vol_scale, 0.0f, 2.5f, 1.0f) * ctx.view_backfire * ctx.cam_ac.exh_prox;
  const float raw_bu = (st.burble_vol_scale > 0.0f) ? st.burble_vol_scale : (bf_lv > 0 ? st.backfire_vol_scale : 0.0f);
  const float bu_scale = sfx_safe_clamp(raw_bu, 0.0f, 2.5f, 0.0f) * ctx.view_burble * ctx.cam_ac.exh_prox;

  auto next_pan = [&](float& tl, float& tr) {
    eng.tailpipe_side_ = !eng.tailpipe_side_;
    tl = eng.tailpipe_side_ ? 0.78f : 0.62f;
    tr = eng.tailpipe_side_ ? 0.62f : 0.78f;
  };
  constexpr double kBackfireCooldownS = 0.135;

  if (bf_lv > 0) {
    const auto& lv = eng.backfire_cfg_.levels[size_t(bf_lv)];
    if (((shift_rising && norm_rpm >= 0.42f) || (hard_liftoff && norm_rpm >= 0.48f)) &&
        (eng.time_s_ - eng.last_backfire_s_) >= kBackfireCooldownS) {
      eng.last_backfire_s_ = eng.time_s_;
      const SfxSoundId pop_id =
          pick_pool_norepeat(kBackfirePool, SfxSoundId::kBackfirePop, eng.samples_, eng.rng_, eng.last_backfire_id_);
      const float bg = 0.68f * bf_scale * float(lv.volume.present ? lv.volume.eval({norm_rpm, 0, 0, 1}) : 0.8);
      const float bp = 0.90f + 0.18f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
      float tl = 0.707f, tr = 0.707f;
      next_pan(tl, tr);
      eng.spawn_one_shot(pop_id, bbus, bg, tl, tr, bp);
      eng.spawn_one_shot(SfxSoundId::kBackfireLfe, bbus, bg * 0.70f, 0.707f, 0.707f);
      eng.backfire_count_.fetch_add(1, std::memory_order_relaxed);
      if (ctx.focus_engine) ctx.focus_engine->trigger_expander();
    }
    if (cur_thr < 0.05f && !rev_limiter_cut && norm_rpm >= float(lv.min_norm_rpm) &&
        norm_rpm <= float(lv.max_norm_rpm) && lv.max_time_ms > 0.0) {
      eng.backfire_timer_ms_ -= ctx.dt * 1000.0;
      if (eng.backfire_timer_ms_ <= 0.0) {
        const double lo_ms = std::max(120.0, lv.min_time_ms);
        eng.backfire_timer_ms_ =
            std::uniform_real_distribution<double>(lo_ms, std::max(lo_ms + 20.0, lv.max_time_ms))(eng.rng_);
        if (std::uniform_real_distribution<double>(0.0, 100.0)(eng.rng_) >= lv.silence_weighting &&
            (eng.time_s_ - eng.last_backfire_s_) >= kBackfireCooldownS) {
          eng.last_backfire_s_ = eng.time_s_;
          const SfxSoundId pop_id = pick_pool_norepeat(kBackfirePool, SfxSoundId::kBackfirePop, eng.samples_, eng.rng_,
                                                       eng.last_backfire_id_);
          const float bg = 0.60f * bf_scale * float(lv.volume.present ? lv.volume.eval({norm_rpm, 0, 0, 1}) : 0.7);
          const float bp = 0.92f + 0.16f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
          float tl = 0.707f, tr = 0.707f;
          next_pan(tl, tr);
          eng.spawn_one_shot(pop_id, bbus, bg, tl, tr, bp);
          eng.spawn_one_shot(SfxSoundId::kBackfireLfe, bbus, bg * 0.65f, 0.707f, 0.707f);
          eng.backfire_count_.fetch_add(1, std::memory_order_relaxed);
          if (ctx.focus_engine) ctx.focus_engine->trigger_expander();
        }
      }
    }
  }

  if (cur_thr < 0.05f && !rev_limiter_cut && bu_scale > 1e-4f && st.burble_max_time_ms > 0.0f) {
    const float bu_min = std::clamp(st.burble_min_norm_rpm, 0.05f, 0.95f);
    const float bu_max = std::clamp(st.burble_max_norm_rpm, bu_min + 0.05f, 1.25f);
    if (norm_rpm >= bu_min && norm_rpm <= bu_max) {
      eng.burble_timer_ms_ -= ctx.dt * 1000.0;
      if (eng.burble_timer_ms_ <= 0.0) {
        const double min_ms = std::max(40.0, double(st.burble_min_time_ms));
        eng.burble_timer_ms_ = std::uniform_real_distribution<double>(
            min_ms, std::max(min_ms + 15.0, double(st.burble_max_time_ms)))(eng.rng_);
        if (std::uniform_real_distribution<double>(0.0, 100.0)(eng.rng_) >= double(st.burble_silence_weight)) {
          const SfxSoundId fb_id = pick_pool_norepeat(kBackfirePool, SfxSoundId::kBackfirePop, eng.samples_, eng.rng_,
                                                      eng.last_backfire_id_);
          const SfxSoundId bu_id = pick_pool_norepeat(kBurblePool, fb_id, eng.samples_, eng.rng_, eng.last_burble_id_);
          const auto& vol_lv = eng.backfire_cfg_.levels[size_t(bf_lv)];
          const float vc = (bf_lv > 0 && vol_lv.volume.present) ? float(vol_lv.volume.eval({norm_rpm, 0, 0, 1})) : 1.0f;
          const float bug = 0.36f * bu_scale * std::clamp(norm_rpm, 0.25f, 1.0f) * std::clamp(vc, 0.25f, 1.5f);
          const float bup = 0.96f + 0.22f * float(std::uniform_real_distribution<double>(0.0, 1.0)(eng.rng_));
          float tl = 0.707f, tr = 0.707f;
          next_pan(tl, tr);
          eng.spawn_one_shot(bu_id, bbus, bug, tl, tr, bup);
          eng.burble_count_.fetch_add(1, std::memory_order_relaxed);
          if (ctx.focus_engine) ctx.focus_engine->trigger_expander();
        }
      }
    }
  }
}

}  // namespace audio
