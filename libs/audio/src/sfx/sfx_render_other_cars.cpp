// 3D opponent and traffic vehicle audio mixing (slot assignment, engines, LOD2 tyres, whoosh).
#include "sfx/sfx_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace audio {
namespace {

int lod2_group_from_tire_id(SfxSoundId tid) {
  switch (tid) {
    case SfxSoundId::kTireRollOffRoad:
    case SfxSoundId::kTireSkidOffRoad:
    case SfxSoundId::kRallyTireRollGravel:
    case SfxSoundId::kRallyTireSkidGravel:
    case SfxSoundId::kRallyTireRollDirt:
    case SfxSoundId::kRallyTireSkidDirt:
    case SfxSoundId::kRallyTireRollMud:
    case SfxSoundId::kRallyTireSkidMud:
      return 1;
    case SfxSoundId::kTireRollGrass:
    case SfxSoundId::kTireSkidGrass:
      return 2;
    case SfxSoundId::kTireRollBrick:
    case SfxSoundId::kTireSkidBrick:
      return 3;
    case SfxSoundId::kTireRollTrackway:
    case SfxSoundId::kTireSkidTrackway:
      return 4;
    default:
      return 0;
  }
}

void compute_other_car_pan(const SfxEngine& eng, Vec3f lp, Vec3f lright, Vec3f ep, float& pl, float& pr) {
  if (!eng.fm3_51_pan()) {
    compute_stereo_pan(lp, lright, ep, pl, pr);
    return;
  }
  // Retail FM3 FMOD Ex runs FMOD_SPEAKERMODE_5POINT1 (FL=-30 deg, C=0 deg, FR=+30 deg; sin(30 deg)=0.5).
  // Flanking cars at |azimuth| >= 30 deg project cleanly to FL/FR without 2.0 +-90 deg opposite-channel bleed.
  const Vec3f clp = clamp_audio_position(lp);
  const Vec3f cep = clamp_audio_position(ep);
  const float dx = cep.x - clp.x, dy = cep.y - clp.y, dz = cep.z - clp.z;
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (dist < 1e-3f) {
    pl = pr = 0.70710678f;
    return;
  }
  const float dot_r = (dx * lright.x + dy * lright.y + dz * lright.z) / dist;
  const float pan = std::clamp(dot_r * 2.0f, -1.0f, 1.0f);
  const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
  pl = std::cos(angle);
  pr = std::sin(angle);
}

}  // namespace

void SfxEngineOps::assign_other_car_slots(SfxEngine& eng, const VehicleAudioState& st, const Vec3f& lp,
                                          std::array<uint32_t, VehicleAudioState::kMaxOtherCars>& eff_ids,
                                          std::array<float, VehicleAudioState::kMaxOtherCars>& car_dists,
                                          std::array<int, VehicleAudioState::kMaxOtherCars>& slot_car) {
  constexpr int kMaxSlots = VehicleAudioState::kMaxOtherCars;
  std::array<int, kMaxSlots> matched_slot{};
  matched_slot.fill(-1);
  slot_car.fill(-1);
  for (int c = 0; c < kMaxSlots; ++c) {
    const auto& car = st.other_cars[size_t(c)];
    if (!car.active) continue;
    eff_ids[size_t(c)] = (car.car_id != 0u) ? car.car_id : (0xF0000000u | uint32_t(c));
    const Vec3f cp = clamp_audio_position(car.pos);
    car_dists[size_t(c)] = std::hypot(cp.x - lp.x, cp.y - lp.y, cp.z - lp.z);
  }
  for (int c = 0; c < kMaxSlots; ++c) {
    if (eff_ids[size_t(c)] == 0u) continue;
    for (int v = 0; v < kMaxSlots; ++v) {
      if (slot_car[size_t(v)] >= 0 || eng.other_slots_[size_t(v)].bound_car_id != eff_ids[size_t(c)]) continue;
      matched_slot[size_t(c)] = v;
      slot_car[size_t(v)] = c;
      eng.other_slots_[size_t(v)].fading_out = false;
      eng.other_slots_[size_t(v)].fade_out_rem_s = 0.0f;
      eng.other_slots_[size_t(v)].last_dist_m = car_dists[size_t(c)];
      break;
    }
  }
  for (int c = 0; c < kMaxSlots; ++c) {
    if (eff_ids[size_t(c)] == 0u || matched_slot[size_t(c)] >= 0) continue;
    for (int v = 0; v < kMaxSlots; ++v) {
      auto& sl = eng.other_slots_[size_t(v)];
      if (sl.bound_car_id != 0u || sl.fading_out || slot_car[size_t(v)] >= 0) continue;
      const double wcd = sl.whoosh_cooldown_s;
      sl = {};
      sl.whoosh_cooldown_s = wcd;
      sl.bound_car_id = eff_ids[size_t(c)];
      sl.active = true;
      sl.last_dist_m = car_dists[size_t(c)];
      matched_slot[size_t(c)] = v;
      slot_car[size_t(v)] = c;
      break;
    }
  }
  constexpr float kVoiceHysteresisM = 6.0f;
  for (int c = 0; c < kMaxSlots; ++c) {
    if (eff_ids[size_t(c)] == 0u || matched_slot[size_t(c)] >= 0) continue;
    int far_v = -1;
    float far_d = car_dists[size_t(c)] + kVoiceHysteresisM;
    for (int v = 0; v < kMaxSlots; ++v) {
      if (slot_car[size_t(v)] >= 0 && eng.other_slots_[size_t(v)].last_dist_m > far_d) {
        far_d = eng.other_slots_[size_t(v)].last_dist_m;
        far_v = v;
      }
    }
    if (far_v >= 0) {
      slot_car[size_t(far_v)] = -1;
      eng.other_slots_[size_t(far_v)].fading_out = true;
      eng.other_slots_[size_t(far_v)].fade_out_rem_s = 0.025f;
    }
  }
}

void SfxEngineOps::fade_inactive_other_slot(SfxEngine& eng, const SfxRenderCtx& ctx, OtherCarSlot& sl,
                                            float* other_bus) {
  if (sl.bound_car_id == 0u) return;
  if (!sl.fading_out) {
    sl.fading_out = true;
    sl.fade_out_rem_s = 0.025f;
  }
  const float saved_smooth = eng.smooth_;
  eng.smooth_ = float(1.0 - std::exp(-1.0 / (0.0045 * double(eng.rate_))));
  if (sl.lo_voice.gain > 1e-4f) {
    eng.mix_loop(sl.lo_voice, sl.last_lo_id, 0.0f, sl.lo_voice.pitch, sl.lo_voice.left, sl.lo_voice.right, other_bus,
                 ctx.frames);
  } else {
    sl.lo_voice.gain = 0.0f;
  }
  if (sl.last_hi_id != SfxSoundId::kCount && sl.hi_voice.gain > 1e-4f) {
    eng.mix_loop(sl.hi_voice, sl.last_hi_id, 0.0f, sl.hi_voice.pitch, sl.hi_voice.left, sl.hi_voice.right, other_bus,
                 ctx.frames);
  } else {
    sl.hi_voice.gain = 0.0f;
  }
  if (sl.tire_xfade.cur.gain > 1e-4f || sl.tire_xfade.old.gain > 1e-4f) {
    eng.mix_loop_crossfade(sl.tire_xfade, sl.last_tire_id, 0.0f, sl.tire_xfade.cur.pitch, sl.tire_xfade.cur.left,
                           sl.tire_xfade.cur.right, other_bus, ctx.frames);
  } else {
    sl.tire_xfade.cur.gain = 0.0f;
    sl.tire_xfade.old.gain = 0.0f;
  }
  const int l2_fade_grp = lod2_group_from_tire_id(sl.last_tire_id);
  for (int i = 0; i < 4; ++i) {
    auto& rv = sl.lod2_roll_voices[size_t(i)];
    if (rv.gain > 1e-4f) {
      const int s = eng.tyre_lod2_defs_[size_t(l2_fade_grp)][0].slot[size_t(i)];
      eng.mix_loop_pcm(rv, s >= 0 ? eng.event_samples_[size_t(s)] : nullptr, 0.0f, rv.pitch, rv.left, rv.right,
                       other_bus, ctx.frames);
    } else {
      rv.gain = 0.0f;
    }
    auto& sv = sl.lod2_skid_voices[size_t(i)];
    if (sv.gain > 1e-4f) {
      const int s = eng.tyre_lod2_defs_[size_t(l2_fade_grp)][1].slot[size_t(i)];
      eng.mix_loop_pcm(sv, s >= 0 ? eng.event_samples_[size_t(s)] : nullptr, 0.0f, sv.pitch, sv.left, sv.right,
                       other_bus, ctx.frames);
    } else {
      sv.gain = 0.0f;
    }
  }
  if (EnginePlayer* ep = eng.other_engine_for(sl.bound_car_id); ep && sl.eng_gain > 1e-5f) {
    eng.mix_other_engine(sl, *ep, 0.0f, sl.eng_left, sl.eng_right, other_bus, ctx.frames, sl.eng_dist_drive);
  } else {
    sl.eng_gain *= std::exp(-float(ctx.dt) / 0.0045f);
    if (sl.eng_gain < 1e-5f) sl.eng_gain = 0.0f;
  }
  eng.smooth_ = saved_smooth;
  sl.fade_out_rem_s -= float(ctx.dt);
  if (sl.fade_out_rem_s <= 0.0f) {
    const double wcd = sl.whoosh_cooldown_s;
    sl = {};
    sl.whoosh_cooldown_s = wcd;
  }
}

void SfxEngineOps::render_other_car_engine(SfxEngine& eng, const SfxRenderCtx& ctx, OtherCarSlot& sl,
                                           const OtherCarAudio& car, uint32_t eff_id, float dist, float atten,
                                           float doppler, float pl, float pr, float crowd_scale, float* other_bus) {
  static constexpr SfxSoundId kOppLoBanks[4] = {SfxSoundId::kOtherCarLoop, SfxSoundId::kOtherCarLoop1,
                                                SfxSoundId::kOtherCarLoop2, SfxSoundId::kOtherCarLoop3};
  static constexpr SfxSoundId kOppHiBanks[4] = {SfxSoundId::kOtherCarLoopHi, SfxSoundId::kOtherCarLoop1Hi,
                                                SfxSoundId::kOtherCarLoop2Hi, SfxSoundId::kOtherCarLoop3Hi};
  const float p_scale = sfx_safe_clamp(car.pitch_scale, 0.70f, 1.40f, 1.0f);
  EnginePlayer* own = eng.other_engine_for(eff_id);
  const bool fm3 = eng.fm3_51_pan();
  const bool owned_mode = eng.other_engines_owned_.load(std::memory_order_acquire);
  if (own || (owned_mode && !fm3 && car.archetype != 5)) {
    if (own) {
      EnginePlayer::Update u;
      u.rpm = car.rpm;
      u.throttle = car.throttle >= 0.0f ? std::clamp(double(car.throttle), 0.0, 1.0) : 0.5;
      u.pos_torque = u.throttle;
      u.neg_torque = (1.0 - u.throttle) * std::clamp(double(car.speed_mph) / 60.0, 0.0, 1.0);
      u.view = View::kDefault;
      u.distance_m = double(dist);
      u.muted = !ctx.sim_live;
      own->pitch_scale = std::clamp(double(doppler), 0.5, 2.0);
      own->set(u);
      const float dd =
          (!car.is_traffic && car.archetype != 5 && car.archetype != 6)
              ? std::clamp(0.08f + 0.16f * float(u.throttle) * std::clamp(car.rpm / 6500.0f, 0.0f, 1.0f), 0.0f, 0.24f)
              : 0.0f;
      sl.eng_dist_drive = dd;
      // Retail FM3 mixes opponents directly via gameOpponentEngine=0.60 and CMT <Default> (no 0.52x or 1/sqrt(N) crush).
      const float opp_gain = fm3 ? (atten * ctx.view_other) : (0.52f * atten * ctx.view_other * crowd_scale);
      eng.mix_other_engine(sl, *own, ctx.sim_live ? opp_gain : 0.0f, pl, pr, other_bus, ctx.frames, dd);
    } else {
      sl.eng_gain *= std::exp(-float(ctx.dt) / 0.005f);
      if (sl.eng_gain < 1e-5f) sl.eng_gain = 0.0f;
    }
    if (sl.lo_voice.gain > 1e-4f) {
      eng.mix_loop(sl.lo_voice, sl.last_lo_id, 0.0f, sl.lo_voice.pitch, pl, pr, other_bus, ctx.frames);
    }
    if (sl.last_hi_id != SfxSoundId::kCount && sl.hi_voice.gain > 1e-4f) {
      eng.mix_loop(sl.hi_voice, sl.last_hi_id, 0.0f, sl.hi_voice.pitch, pl, pr, other_bus, ctx.frames);
    }
    return;
  }

  sl.eng_gain *= std::exp(-float(ctx.dt) / 0.005f);
  if (sl.eng_gain < 1e-5f) sl.eng_gain = 0.0f;
  SfxSoundId lo_id = SfxSoundId::kOtherCarLoop;
  SfxSoundId hi_id = SfxSoundId::kCount;
  if (car.is_traffic || car.archetype == 6) {
    lo_id = eng.resolve_fallback(SfxSoundId::kTrafficCarLoop, SfxSoundId::kOtherCarLoop);
    hi_id = SfxSoundId::kTrafficCarLoopHi;
  } else if (car.archetype == 5) {
    lo_id = eng.resolve_fallback(SfxSoundId::kElectricMotor, SfxSoundId::kOtherCarLoop);
    hi_id = SfxSoundId::kElectricMotorHigh;
  } else if (car.archetype == 4) {
    lo_id = eng.resolve_fallback(SfxSoundId::kOtherCarLoop4, SfxSoundId::kOtherCarLoop);
    hi_id = SfxSoundId::kOtherCarLoop4Hi;
  } else {
    const uint8_t bi = (car.archetype >= 1 && car.archetype <= 3) ? car.archetype : uint8_t(car.variant & 3u);
    lo_id = eng.resolve_fallback(kOppLoBanks[bi], SfxSoundId::kOtherCarLoop);
    hi_id = kOppHiBanks[bi];
  }
  const bool has_hi = (hi_id != SfxSoundId::kCount && hi_id != lo_id && size_t(hi_id) < eng.samples_.size() &&
                       eng.samples_[size_t(hi_id)] && !eng.samples_[size_t(hi_id)]->empty());
  const SfxSoundId prev_hi = sl.last_hi_id;
  sl.last_lo_id = lo_id;
  if (has_hi) sl.last_hi_id = hi_id;
  const float base_gain =
      ctx.sim_live ? (fm3 ? (0.85f * atten * ctx.view_other) : (0.55f * atten * ctx.view_other * crowd_scale)) : 0.0f;
  auto seed_phase = [&](SfxEngine::LoopVoice& v, SfxSoundId sid, uint32_t seed) {
    if (!eng.fm3_51_pan() || v.phase > 1e-6 || v.gain > 1e-6f) return;
    const size_t idx = size_t(sid);
    if (idx < eng.samples_.size() && eng.samples_[idx] && eng.samples_[idx]->frame_count() > 64u) {
      v.phase = double((seed * 2654435761u) % uint32_t(eng.samples_[idx]->frame_count()));
    }
  };
  seed_phase(sl.lo_voice, lo_id, eff_id ^ 0x13579BDFu);
  if (has_hi) {
    seed_phase(sl.hi_voice, hi_id, eff_id ^ 0x2468ACE0u);
    const float xf_lo = (car.is_traffic || car.archetype == 6) ? 2200.0f : 2800.0f;
    const float xf_span = (car.is_traffic || car.archetype == 6) ? 1800.0f : 2400.0f;
    const float u = std::clamp((car.rpm - xf_lo) / xf_span, 0.0f, 1.0f);
    eng.mix_loop(sl.lo_voice, lo_id, base_gain * std::cos(u * 1.5707963f),
                 std::clamp((car.rpm / 2600.0f) * p_scale, 0.40f, 2.4f) * doppler, pl, pr, other_bus, ctx.frames);
    eng.mix_loop(sl.hi_voice, hi_id, base_gain * std::sin(u * 1.5707963f),
                 std::clamp((car.rpm / 5400.0f) * p_scale, 0.45f, 2.4f) * doppler, pl, pr, other_bus, ctx.frames);
  } else {
    eng.mix_loop(sl.lo_voice, lo_id, base_gain, std::clamp((car.rpm / 3000.0f) * p_scale, 0.40f, 2.8f) * doppler, pl,
                 pr, other_bus, ctx.frames);
    if (sl.hi_voice.gain > 1e-4f && prev_hi != SfxSoundId::kCount) {
      eng.mix_loop(sl.hi_voice, prev_hi, 0.0f, sl.hi_voice.pitch, pl, pr, other_bus, ctx.frames);
    } else {
      sl.hi_voice.gain = 0.0f;
      sl.last_hi_id = SfxSoundId::kCount;
    }
  }
}

void SfxEngineOps::render_other_car_tyres_and_whoosh(SfxEngine& eng, const SfxRenderCtx& ctx, OtherCarSlot& sl,
                                                     const OtherCarAudio& car, float rx, float ry, float rz, float dist,
                                                     float doppler, float pl, float pr, float* other_bus) {
  const auto& st = ctx.st;
  const float tire_atten = std::clamp(1.0f - dist / 65.0f, 0.0f, 1.0f) *
                           ((dist <= 50.0f) ? 1.0f : std::clamp((65.0f - dist) / 15.0f, 0.0f, 1.0f));
  const float roll_amt = std::clamp((car.speed_mph - 12.0f) / 90.0f, 0.0f, 1.0f);
  // Retail Tires.fev LOD2/*/Skid CombinedSlip spans 0..5 with silence below 1.0 (norm 0.2).
  const float slip_combined = sfx_safe_clamp(car.slip, 0.0f, 5.0f, 0.0f);
  const float slip_amt = std::clamp(slip_combined, 0.0f, 1.0f);
  const bool skidding = slip_combined > 0.35f;
  const SfxSoundId t_sid = skidding ? skid_for_surface(eng, st.rally_mode, car.surface_group)
                                    : roll_for_surface(eng, st.rally_mode, car.surface_group);
  sl.last_tire_id = t_sid;
  const float t_pitch = std::clamp((0.72f + 0.55f * roll_amt) * doppler, 0.45f, 2.1f);
  const int l2_grp = car.surface_group < SfxEngine::kTyreGroups ? int(car.surface_group) : 1;
  const bool use_lod2 = !st.rally_mode && (eng.tyre_lod2_ready(eng.tyre_lod2_defs_[size_t(l2_grp)][0]) ||
                                           eng.tyre_lod2_ready(eng.tyre_lod2_defs_[size_t(l2_grp)][1]));
  if (use_lod2) {
    std::array<float, int(EvParam::kCount)> l2_in{};
    l2_in[int(EvParam::kSpeed)] = ctx.sim_live ? std::max(0.0f, car.speed_mph) : 0.0f;
    l2_in[int(EvParam::kCombinedSlip)] = ctx.sim_live ? slip_combined : 0.0f;
    l2_in[int(EvParam::kSlipAngle)] = ctx.sim_live ? slip_combined : 0.0f;
    l2_in[int(EvParam::kSlipRatio)] = ctx.sim_live ? slip_combined * 0.6f : 0.0f;
    l2_in[int(EvParam::kTireRpm)] = ctx.sim_live ? (car.speed_mph * 14.0f) : 0.0f;
    l2_in[int(EvParam::kLoad)] = 0.5f;
    l2_in[int(EvParam::kTireTemperature)] = 0.5f;
    const float l2_g =
        (ctx.sim_live && dist < 65.0f && car.speed_mph > 4.0f) ? (tire_atten * ctx.view_other * 0.45f) : 0.0f;
    if (eng.tyre_lod2_ready(eng.tyre_lod2_defs_[size_t(l2_grp)][0])) {
      eng.mix_tyre_lod2(eng.tyre_lod2_defs_[size_t(l2_grp)][0], sl.lod2_roll_voices, l2_in, l2_g, doppler, pl, pr,
                        other_bus, ctx.frames);
    }
    if (eng.tyre_lod2_ready(eng.tyre_lod2_defs_[size_t(l2_grp)][1])) {
      eng.mix_tyre_lod2(eng.tyre_lod2_defs_[size_t(l2_grp)][1], sl.lod2_skid_voices, l2_in, l2_g, doppler, pl, pr,
                        other_bus, ctx.frames);
    }
    if (sl.tire_xfade.cur.gain > 1e-4f || sl.tire_xfade.old.gain > 1e-4f) {
      eng.mix_loop_crossfade(sl.tire_xfade, t_sid, 0.0f, t_pitch, pl, pr, other_bus, ctx.frames);
    }
  } else {
    const float t_gain = (ctx.sim_live && dist < 65.0f && car.speed_mph > 12.0f)
                             ? ((skidding ? (0.30f * slip_amt) : (0.16f * roll_amt)) * tire_atten * ctx.view_other)
                             : 0.0f;
    eng.mix_loop_crossfade(sl.tire_xfade, t_sid, t_gain, t_pitch, pl, pr, other_bus, ctx.frames);
  }

  const float rvx = car.vel.x - st.listener_vel.x, rvy = car.vel.y - st.listener_vel.y,
              rvz = car.vel.z - st.listener_vel.z;
  const float rel_sq = rvx * rvx + rvy * rvy + rvz * rvz;
  const float rel_speed = std::sqrt(rel_sq);
  const float rdot0 = rx * rvx + ry * rvy + rz * rvz;
  const float rdot1 =
      (rx + rvx * float(ctx.dt)) * rvx + (ry + rvy * float(ctx.dt)) * rvy + (rz + rvz * float(ctx.dt)) * rvz;
  const float t_cpa = (rel_sq > 1e-4f) ? (-rdot0 / rel_sq) : 10.0f;
  const bool crossed_cpa = (sl.has_prev_radial && sl.prev_radial_dot < 0.0f && rdot0 >= 0.0f) ||
                           (rdot0 < 0.0f && rdot1 >= 0.0f) ||
                           (!sl.has_prev_radial && rdot0 < 0.0f && t_cpa >= 0.0f && t_cpa <= 0.08f && dist < 10.0f);
  sl.has_prev_radial = true;
  sl.prev_radial_dot = rdot0;
  if (ctx.sim_live && crossed_cpa && dist < 12.0f && rel_speed > 20.0f && (eng.time_s_ - sl.whoosh_cooldown_s) > 1.5) {
    sl.whoosh_cooldown_s = eng.time_s_;
    const float wg = 0.55f * std::clamp(rel_speed / 50.0f, 0.3f, 1.0f) * std::clamp(1.0f - dist / 12.0f, 0.2f, 1.0f) *
                     ctx.view_other;
    float pre_l = pl, pre_r = pr, post_l = pl, post_r = pr;
    compute_stereo_pan(st.listener_pos, st.listener_right,
                       Vec3f{car.pos.x - rvx * 0.12f, car.pos.y - rvy * 0.12f, car.pos.z - rvz * 0.12f}, pre_l, pre_r);
    compute_stereo_pan(st.listener_pos, st.listener_right,
                       Vec3f{car.pos.x + rvx * 0.25f, car.pos.y + rvy * 0.25f, car.pos.z + rvz * 0.25f}, post_l,
                       post_r);
    if (auto* wos = eng.spawn_one_shot(SfxSoundId::kWhoosh3d, Bus::kOtherCars, wg, pre_l, pre_r,
                                       std::clamp(doppler, 0.75f, 1.35f))) {
      wos->pan_sweep = true;
      wos->pan_start_l = pre_l;
      wos->pan_start_r = pre_r;
      wos->pan_end_l = post_l;
      wos->pan_end_r = post_r;
      wos->pan_elapsed_frames = 0;
      wos->pan_dur_frames = std::max(1, int(0.35 * double(eng.rate_)));
    }
  }
}

void SfxEngineOps::render_other_cars(SfxEngine& eng, const SfxRenderCtx& ctx) {
  float* other_bus = ctx.buses[int(Bus::kOtherCars)];
  if (!other_bus) return;
  const auto& st = ctx.st;
  const Vec3f lp = clamp_audio_position(st.listener_pos);
  constexpr int kMaxSlots = VehicleAudioState::kMaxOtherCars;
  std::array<uint32_t, kMaxSlots> eff_ids{};
  std::array<float, kMaxSlots> car_dists{};
  std::array<int, kMaxSlots> slot_car{};
  assign_other_car_slots(eng, st, lp, eff_ids, car_dists, slot_car);

  float crowd_w = 0.0f;
  for (int v = 0; v < kMaxSlots; ++v) {
    if (const int c = slot_car[size_t(v)]; c >= 0) {
      const auto& cc = st.other_cars[size_t(c)];
      const RolloffConfig& crc = (cc.is_traffic || cc.archetype == 6) ? eng.traffic_rolloff_ : eng.car_rolloff_;
      crowd_w +=
          crc.chassis_exhaust_l.eval(car_dists[size_t(c)], sfx_safe_clamp(cc.fov_rolloff_scale, 0.25f, 4.0f, 1.0f));
    }
  }
  const float crowd_scale = 1.0f / std::sqrt(std::max(1.0f, crowd_w));

  for (int v = 0; v < kMaxSlots; ++v) {
    auto& sl = eng.other_slots_[size_t(v)];
    const int c = slot_car[size_t(v)];
    if (c < 0) {
      fade_inactive_other_slot(eng, ctx, sl, other_bus);
      continue;
    }
    const auto& car = st.other_cars[size_t(c)];
    const Vec3f cp = clamp_audio_position(car.pos);
    const float rx = cp.x - lp.x, ry = cp.y - lp.y, rz = cp.z - lp.z;
    const float dist = car_dists[size_t(c)];
    const RolloffConfig& rc = (car.is_traffic || car.archetype == 6) ? eng.traffic_rolloff_ : eng.car_rolloff_;
    const float fov_scale = sfx_safe_clamp(car.fov_rolloff_scale, 0.25f, 4.0f, 1.0f);
    float atten = rc.chassis_exhaust_l.eval(dist, fov_scale);
    const float v_mag = std::hypot(car.vel.x, car.vel.y, car.vel.z);
    if (dist > 0.25f && v_mag > 1.0f) {
      const float cos_front =
          std::clamp(-(rx * car.vel.x + ry * car.vel.y + rz * car.vel.z) / (dist * v_mag), -1.0f, 1.0f);
      const float intake_w = 0.5f * (cos_front + 1.0f);
      atten = atten * (1.0f - intake_w) + rc.chassis_intake.eval(dist, fov_scale) * intake_w;
    }
    const float doppler = compute_doppler_pitch(st.listener_pos, st.listener_vel, car.pos, car.vel, 1.0f);
    float pl = 0.707f, pr = 0.707f;
    compute_other_car_pan(eng, st.listener_pos, st.listener_right, car.pos, pl, pr);
    render_other_car_engine(eng, ctx, sl, car, eff_ids[size_t(c)], dist, atten, doppler, pl, pr, crowd_scale,
                            other_bus);
    render_other_car_tyres_and_whoosh(eng, ctx, sl, car, rx, ry, rz, dist, doppler, pl, pr, other_bus);
  }
}

}  // namespace audio
