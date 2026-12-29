#include "audio/engine_player.h"

#include <algorithm>
#include <cmath>

#include "audio/xml.h"

namespace audio {
namespace {
constexpr double kPi = 3.14159265358979323846;

double safe_finite(double v, double fallback) { return std::isfinite(v) ? v : fallback; }
double safe_clamp(double v, double lo, double hi, double fallback) {
  if (!std::isfinite(v)) return fallback;
  return std::clamp(v, lo, hi);
}

// Evaluates FMOD-style 3D emitter cone attenuation in car-local coordinates.
double eval_chassis_cone(const ChassisEmitterConfig& c, const std::array<double, 3>& listener_local) {
  if (!c.present || c.outer_volume >= 0.9999 || c.inner_angle_deg >= 359.99) return 1.0;
  const double dx = listener_local[0] - c.pos[0];
  const double dy = listener_local[1] - c.pos[1];
  const double dz = listener_local[2] - c.pos[2];
  const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (len < 1e-6) return 1.0;
  const double dot = std::clamp((dx * c.orientation[0] + dy * c.orientation[1] + dz * c.orientation[2]) / len, -1.0, 1.0);
  const double full_angle_deg = std::acos(dot) * (360.0 / kPi);  // 2 * half_angle
  if (full_angle_deg <= c.inner_angle_deg) return 1.0;
  if (full_angle_deg >= c.outer_angle_deg || c.outer_angle_deg <= c.inner_angle_deg + 1e-4) {
    return std::clamp(c.outer_volume, 0.0, 1.0);
  }
  const double t = (full_angle_deg - c.inner_angle_deg) / (c.outer_angle_deg - c.inner_angle_deg);
  return std::clamp(1.0 + (c.outer_volume - 1.0) * t, 0.0, 1.0);
}

// Retail stereo exhaust banks (ch0 ExhaustL + ch1 ExhaustR) play on a single stereo
// FMOD channel at ExhaustL's view level via 6 setSpeakerLevels calls even when maxExhaustR=0.
double group_view_level(const EngineSound& sound, const Group& group, size_t view, bool skip_exhaust_r) {
  if (!skip_exhaust_r || !iequals(group.name, "ExhaustR") || group.loops.empty() || group.loops[0].channel <= 0) {
    return group.view_level[view];
  }
  for (const auto& og : sound.groups) {
    if (iequals(og.name, "ExhaustL")) return og.view_level[view];
  }
  return group.view_level[view];
}

double initial_voice_phase(bool positional, uint32_t seed, size_t g, size_t i, const PcmSample* pcm) {
  if (!positional || seed == 0u || !pcm || pcm->frame_count() <= 64u) return 0.0;
  const uint32_t h = (seed ^ uint32_t(g * 131u + i * 17u + 1u)) * 2654435761u;
  return double(h % uint32_t(pcm->frame_count()));
}

void apply_focus_group_3d_pan(const Group& group, const EnginePlayer::Update& u, size_t view, bool use_51,
                              double& cone_gain, double& pan_l, double& pan_r,
                              std::array<double, kFocusSurroundChannels>& pan5) {
  const double raw_cone = eval_chassis_cone(group.chassis, u.listener_local);
  const double p3d = std::clamp(group.pan_3d[view], 0.0, 1.0);
  if (p3d <= 1e-4) return;
  cone_gain = (1.0 - p3d) + p3d * raw_cone;
  const double dx = group.chassis.pos[0] - u.listener_local[0];
  const double dy = group.chassis.pos[1] - u.listener_local[1];
  const double dz = group.chassis.pos[2] - u.listener_local[2];
  const double dlen = std::sqrt(dx * dx + dy * dy + dz * dz);
  const double pan_x = u.has_listener_pan_x ? std::clamp(u.listener_pan_x, -1.0, 1.0)
                                            : (dlen > 1e-4 ? std::clamp(dx / dlen, -1.0, 1.0) : 0.0);
  const double theta = (pan_x + 1.0) * (0.25 * kPi);
  const double l3d = std::cos(theta), r3d = std::sin(theta);
  pan_l = (1.0 - p3d) * pan_l + p3d * l3d;
  pan_r = (1.0 - p3d) * pan_r + p3d * r3d;
  double p5_scale = 1.0;
  if (u.has_listener_pan_x && use_51) {
    constexpr double kHalfPow = 0.7071067811865475;
    const double fl_f = pan5[0] + kHalfPow * (pan5[2] + pan5[3]);
    const double fr_f = pan5[1] + kHalfPow * (pan5[2] + pan5[4]);
    p5_scale = std::clamp(std::hypot(fl_f, fr_f), 0.5, 2.5);
  }
  pan5[0] = (1.0 - p3d) * pan5[0] + p3d * l3d * p5_scale;
  pan5[1] = (1.0 - p3d) * pan5[1] + p3d * r3d * p5_scale;
  pan5[2] *= (1.0 - p3d);
  pan5[3] *= (1.0 - p3d);
  pan5[4] *= (1.0 - p3d);
}
}  // namespace

EnginePlayer::EnginePlayer(const EngineSound& sound, std::vector<std::vector<const PcmSample*>> pcm, int out_rate,
                           double idle, double redline, const PcmSample* intake_chuff)
    : sound_(sound),
      pcm_(std::move(pcm)),
      rate_(std::max(1, out_rate)),
      idle_(idle),
      redline_(redline),
      chuff_pcm_(intake_chuff) {
  state_.resize(sound_.groups.size());
  for (size_t g = 0; g < state_.size(); ++g) {
    state_[g].voices.resize(sound_.groups[g].loops.size());
    if (pcm_.size() <= g) pcm_.resize(g + 1);
    pcm_[g].resize(sound_.groups[g].loops.size(), nullptr);
  }
  smooth_ = 1 - std::exp(-1.0 / (0.005 * rate_));
  // Retail CAudioEngine::Update runs at ~30 Hz (~33 ms) with FMOD Ex multi-block
  // DSP parameter ramps: 8 ms attack prevents clicks while keeping shifts, coast
  // lift, and 40 ms rev-limiter cuts tightly aligned.
  gain_smooth_ = 1 - std::exp(-1.0 / (0.008 * rate_));
  // The game multiplies a voice that left its range by 0.2 per audio update
  // (about 30 a second): per output frame, 0.2^(30 / rate).
  fade_ = std::pow(0.2, 30.0 / rate_);
}

int EnginePlayer::voices() const {
  int n = 0;
  for (const auto& s : state_)
    for (const auto& v : s.voices) n += v.active;
  return n;
}

double EnginePlayer::expander_state(size_t group) const {
  return group < state_.size() ? state_[group].exp_state : 0.0;
}

double EnginePlayer::lowpass_cutoff_hz(size_t group) const {
  return group < state_.size() ? state_[group].cur_lp_cutoff : 0.45 * double(rate_);
}

double EnginePlayer::peq_gain(size_t group) const {
  return group < state_.size() ? state_[group].cur_peq_gain : 1.0;
}

double EnginePlayer::load_peq_gain(size_t group) const {
  return group < state_.size() ? state_[group].cur_load_peq_gain : 1.0;
}

void EnginePlayer::trigger_expander(int group) {
  for (size_t g = 0; g < state_.size(); ++g) {
    if (group >= 0 && int(g) != group) continue;
    const Group& grp = sound_.groups[g];
    if (group < 0 && !iequals(grp.name, "ExhaustL") && !iequals(grp.name, "ExhaustR")) continue;
    if (!grp.expander.present) continue;
    state_[g].exp_triggered = true;
    state_[g].exp_elapsed_ms = 0.0;
    state_[g].exp_state = 0.0;
  }
}

void EnginePlayer::trigger_shift_boost(bool upshift) {
  const auto& svs = sound_.shift_volume_scalar;
  if (!svs.present) return;
  // The game's ShiftVolumeScalar (Q322): Up/DownPct is the starting factor on
  // the Trash bands' output gain in dB, falling linearly to 1 over Up/DownTime.
  const double start = upshift ? svs.boost_up_pct : svs.boost_down_pct;
  const double dur = upshift ? svs.boost_up_time_s : svs.boost_down_time_s;
  if (std::fabs(start - 1.0) <= 1e-4 || dur <= 1e-3) return;
  shift_start_ = start;
  shift_dur_s_ = dur;
  shift_elapsed_s_ = 0.0;
  shift_factor_ = start;
}

double EnginePlayer::shape_trash_sample(double x, int effect_type, double in_gain, double overdrive, double mix,
                                        double out_gain) {
  if (effect_type == 0) return x;
  const double od = std::clamp(std::isfinite(overdrive) ? overdrive : 0.0, 0.0, 10.0);
  const double drive = std::pow(10.0, od / 5.0);  // +4 dB per overdrive unit (0..+40 dB)
  const double wet = std::clamp(std::isfinite(mix) ? mix : 0.0, 0.0, 1.0);
  const double u = x * in_gain * drive;
  double shaped = u;
  if (effect_type == 1) {
    // Rational soft-clip: slope 1 at 0, peak 1.2071, asymptote +/-1.
    shaped = u * (1.0 + std::fabs(u)) / (1.0 + u * u);
  } else if (effect_type == 2) {
    // Parabolic clip: small-signal slope 2x (+6 dB), hard clip +/-1 for |u| >= 1.
    const double a = std::min(std::fabs(u), 1.0);
    const double sgn = u < 0.0 ? -1.0 : (u > 0.0 ? 1.0 : 0.0);
    shaped = sgn * (1.0 - (1.0 - a) * (1.0 - a));
  }
  return out_gain * (wet * shaped + (1.0 - wet) * x);
}

double EnginePlayer::shape_opponent_distortion(double x, double level) {
  const double lv = std::clamp(std::isfinite(level) ? level : 0.0, 0.0, 1.0);
  const double k = (lv < 1.0 - 1e-4) ? (2.0 * lv) / (1.0 - lv) : 19994.682;
  return (x * (1.0 + k)) / (1.0 + k * std::fabs(x));
}

double EnginePlayer::dsp_scalar() const {
  const auto& d = sound_.dsp_scalar;
  return d.present ? d.dsp_max_scalar * descriptor_scalar : 0.0;
}

void EnginePlayer::update_expander_state(size_t g, double dt_ms) {
  GroupState& st = state_[g];
  const ExpanderConfig& exp = sound_.groups[g].expander;
  if (!st.exp_triggered || !exp.present) {
    st.exp_state = 0.0;
    return;
  }
  st.exp_elapsed_ms += dt_ms;
  const double att = exp.attack_ms;
  const double hold_end = att + exp.hold_ms;
  const double rel_end = hold_end + exp.release_ms;
  if (st.exp_elapsed_ms < att) {
    st.exp_state = 0.0;
  } else if (st.exp_elapsed_ms < hold_end) {
    st.exp_state = std::max(0.0, st.exp_max_gain);
  } else if (st.exp_elapsed_ms < rel_end) {
    st.exp_state = std::clamp(st.exp_state, 0.0, std::max(0.0, st.exp_max_gain));
  } else {
    st.exp_state = 0.0;
    st.exp_triggered = false;
  }
  st.target_gain = st.base_target_gain * (1.0 + st.exp_state);
}

void EnginePlayer::advance_dsp(double dt) {
  if (!std::isfinite(dt) || dt <= 0.0) return;
  const double clamped_dt = std::min(dt, 10.0);
  dsp_time_s_ += clamped_dt;
  const double dt_ms = clamped_dt * 1000.0;
  for (size_t g = 0; g < state_.size(); ++g) update_expander_state(g, dt_ms);

  // ShiftVolumeScalar envelope.
  if (shift_dur_s_ > 0.0) {
    shift_elapsed_s_ += clamped_dt;
    if (shift_elapsed_s_ >= shift_dur_s_) {
      shift_factor_ = 1.0;
      shift_dur_s_ = 0.0;
    } else {
      shift_factor_ = shift_start_ + (1.0 - shift_start_) * (shift_elapsed_s_ / shift_dur_s_);
    }
  } else {
    shift_factor_ = 1.0;
  }
}

void EnginePlayer::set(const Update& u) {
  double n = 0;
  const double safe_rpm = safe_clamp(u.rpm, 0.0, 32000.0, idle_);
  double eff_rpm = safe_rpm;
  if (sound_.drivetrain_spring.enabled) {
    const double tdelta = safe_finite(u.drivetrain_torque_delta, 0.0);
    const double clutch = safe_clamp(u.clutch, 0.0, 1.0, 0.0);
    if (clutch >= sound_.drivetrain_spring.clutch_engage_point) {
      drivetrain_spring_.reset();
    } else if (std::fabs(tdelta) > 1e-12 || drivetrain_spring_.active()) {
      const double gear = std::fabs(safe_finite(u.gear_ratio, 1.0));
      const double fw_rpm = gear > 1e-4 ? (safe_rpm / gear) : safe_rpm;
      const double osc = drivetrain_spring_.step(sound_.drivetrain_spring, u.drivetrain_dt, tdelta, clutch, fw_rpm,
                                                 positional);
      eff_rpm = safe_clamp(safe_rpm + gear * osc, 0.0, 32000.0, safe_rpm);
    }
  } else {
    drivetrain_spring_.reset();
  }
  const double raw_thr = safe_clamp(u.throttle, 0.0, 1.0, 0.0);
  double thr = raw_thr;
  double pos_t = safe_clamp(u.pos_torque, 0.0, 1.0, 0.0);
  const double raw_neg = safe_finite(u.neg_torque, 0.0);
  double neg_in = raw_neg < 0 ? std::clamp(raw_neg, -1.0, 0.0) : std::clamp(raw_neg, 0.0, 1.0);
  if (!positional) {
    focus_dsp_.smooth_inputs(dsp_time_s_, u.muted, eff_rpm, thr, pos_t, neg_in);
  }
  audio_rpm_ = audio::audio_rpm(eff_rpm, idle_, redline_, sound_.audio_rpm_idle, sound_.audio_rpm_redline, &n);
  if (!std::isfinite(audio_rpm_)) audio_rpm_ = sound_.audio_rpm_idle;
  n = safe_clamp(n, -0.5, 2.0, 0.0);
  SoundInputs in{n, thr, pos_t, neg_in};
  // The loops reach the focus DSP at their own level: `master` is applied
  // after it, so the Trash drive does not move with the output level.
  const double global = safe_clamp(sound_.global_volume.eval(in, neg_raises) * sound_.engine_volume, 0.0, 16.0, 0.0);
  cur_master_ = safe_clamp(master, 0.0, 16.0, 0.0);
  const size_t view = size_t(std::clamp(int(u.view), 0, kViews - 1));
  const double ds = dsp_scalar();
  const DspScalarConfig& dsc = sound_.dsp_scalar;

  // Focus _ET.xml DSP. FocusPEQ, with the DSPScalar offsets on its curves
  // (game clamps: gain 0.05..3, centre 20..22000 Hz, bandwidth 0.2..5).
  if (sound_.focus_peq.active && !positional) {
    const double fg =
        safe_clamp(sound_.focus_peq.gain.eval(in, neg_raises) + dsc.peq_gain_max * ds, 0.05, 3.0, 1.0);
    const double ffc =
        safe_clamp(sound_.focus_peq.center_freq.eval(in, neg_raises) + dsc.peq_freq_max * ds, 20.0, 22000.0, 1000.0);
    const double fbw =
        safe_clamp(sound_.focus_peq.bandwidth.eval(in, neg_raises) + dsc.peq_bandwidth_max * ds, 0.2, 5.0, 1.0);
    cur_focus_peq_gain_ = fg;
    focus_dsp_.configure_peq(true, std::min(ffc, 0.45 * rate_), fbw, fg, rate_);
  } else {
    cur_focus_peq_gain_ = 1.0;
    focus_dsp_.configure_peq(false, 1000.0, 1.0, 1.0, rate_);
  }
  // The FMOD Distortion is the other cars' alternative to Trash; the focus car
  // never runs it (the nodist probe, Q322), while positional opponent cars
  // evaluate _ET.xml <Distortion> when configured (AUD-03).
  if (positional && sound_.distortion.active) {
    const double raw_d =
        sound_.distortion.level.present ? sound_.distortion.level.eval(in, neg_raises) : sound_.distortion.level_scalar;
    cur_dist_level_ = safe_clamp(raw_d, 0.0, 1.0, 0.0);
  } else {
    cur_dist_level_ = 0.0;
  }
  // TrashDSP: 3-band 1st-order bilinear IIR crossover + per-band drive (+4 dB/unit, up to +40 dB).
  if (sound_.trash_dsp.active && !positional) {
    const TrashDspConfig& td = sound_.trash_dsp;
    for (size_t b = 0; b < 3; ++b) {
      const TrashBandConfig& c = td.bands[b];
      double in_db = c.input_gain_db, od = c.overdrive, mix = c.mix * 100.0, out_db = c.output_gain_db;
      if (td.use_curves) {
        if (c.input_gain_curve.present) in_db = c.input_gain_curve.eval(in, neg_raises);
        if (c.overdrive_curve.present) od = c.overdrive_curve.eval(in, neg_raises);
        if (c.mix_curve.present) mix = c.mix_curve.eval(in, neg_raises);
        if (c.output_gain_curve.present) out_db = c.output_gain_curve.eval(in, neg_raises);
      }
      od = safe_clamp(od + dsc.trash_od_max[b] * ds, 0.0, 10.0, 0.0);
      TrashBandParams& bn = trash_now_[b];
      bn.type = c.effect_type;
      bn.in = std::pow(10.0, safe_clamp(in_db, -30.0, 20.0, 0.0) / 20.0);
      bn.drive = std::pow(10.0, od / 5.0);  // +4 dB per overdrive unit (0..+40 dB)
      bn.mix = safe_clamp(mix, 0.0, 100.0, 0.0) * 0.01;
      bn.out_db = safe_clamp(out_db, -40.0, 10.0, 0.0);
    }
    cur_trash_volcomp_ = dsc.present ? safe_clamp(td.volume_compensate + dsc.trash_volcomp_min * ds, 0.0, 1.0, 1.0)
                                     : std::max(0.0, safe_finite(td.volume_compensate, 1.0));
    cur_trash_group_gain_ = cur_trash_volcomp_ * kTrashGroupScale;
    focus_dsp_.configure_trash_crossovers(td.cutoff1_hz, td.cutoff2_hz, rate_);
  } else {
    cur_trash_volcomp_ = 1.0;
    cur_trash_group_gain_ = 1.0;
  }

  if (u.muted) {
    // Smooth 6 ms fade-out on active IntakeChuff instead of hard-cutting (AUD-28).
    if (chuff_active_) chuff_fading_out_ = true;
    for (auto& st : state_) {
      st.exp_max_gain = 0.0;
      st.exp_state = 0.0;
      st.exp_triggered = false;
      st.base_target_gain = 0.0;
      st.target_gain = 0.0;
    }
    return;
  }

  // IntakeChuff one-shot trigger (SPEC-ENGINE-SOUND): snap-open from idle
  // evaluated over a 33 ms sliding throttle history window so high-FPS (120/240 Hz)
  // throttle ramps accumulate reliably instead of failing a 1-frame delta test.
  double min_recent_thr = raw_thr;
  bool have_window_sample = false;
  constexpr double kChuffWindowS = 0.0335;
  for (int i = 0; i < thr_hist_count_; ++i) {
    const int idx = (thr_hist_head_ - 1 - i + kThrottleHistSize) % kThrottleHistSize;
    const auto& entry = thr_hist_[size_t(idx)];
    const double age = dsp_time_s_ - entry.time_s;
    if (i == 0 || (age >= -1e-6 && age <= kChuffWindowS)) {
      min_recent_thr = std::min(min_recent_thr, entry.throttle);
      have_window_sample = true;
    }
  }
  if (raw_thr <= 0.02) chuff_armed_ = true;
  if (chuff_pcm_ && !chuff_pcm_->empty() && have_window_sample && chuff_armed_ && !chuff_active_ &&
      min_recent_thr <= 0.02 && (raw_thr - min_recent_thr) > kIntakeChuffThrottleDelta && n < 0.425) {
    double intake_view = 1.0, pl = 1.0, pr = 1.0;
    for (const auto& g : sound_.groups) {
      if (iequals(g.name, "EngineIntake")) {
        intake_view = g.view_level[view];
        pl = positional ? 1.0 : g.pan_left[view];
        pr = positional ? 1.0 : g.pan_right[view];
        break;
      }
    }
    const double chuff_vol =
        sound_.intake_chuff_volume.present ? sound_.intake_chuff_volume.eval(in, neg_raises) : 0.2;
    chuff_gain_ = chuff_vol * intake_view * sound_.global_volume.eval(in, neg_raises) * master;
    chuff_left_ = pl;
    chuff_right_ = pr;
    chuff_phase_ = 0.0;
    chuff_env_ = 0.0;
    chuff_fading_out_ = false;
    chuff_active_ = chuff_gain_ > 1e-4;
    if (chuff_active_) chuff_armed_ = false;
  }
  thr_hist_[size_t(thr_hist_head_)] = {dsp_time_s_, raw_thr};
  thr_hist_head_ = (thr_hist_head_ + 1) % kThrottleHistSize;
  if (thr_hist_count_ < kThrottleHistSize) ++thr_hist_count_;

  // Non-focus opponent/traffic Lowpass distance attenuation cutoff cap
  // (SPEC-ENGINE-SOUND): min(curve_cutoff, max(min_cutoff, dist_cutoff)).
  const double nyq_cap = 0.45 * double(rate_);
  constexpr double kDistLpStartM = 15.0;
  constexpr double kDistLpEndM = 150.0;
  constexpr double kDistLpMaxHz = 22000.0;
  const double min_cutoff = safe_clamp(dist_lowpass_min_hz, 100.0, nyq_cap, 1200.0);
  double dist_cap = nyq_cap;
  bool has_dist_cap = false;
  if (positional && std::isfinite(u.distance_m) && u.distance_m > kDistLpStartM) {
    const double t = std::clamp((u.distance_m - kDistLpStartM) / (kDistLpEndM - kDistLpStartM), 0.0, 1.0);
    const double dist_cutoff = kDistLpMaxHz * std::pow(min_cutoff / kDistLpMaxHz, t);
    dist_cap = std::max(min_cutoff, dist_cutoff);
    has_dist_cap = dist_cap < nyq_cap - 1.0;
  }

  for (size_t g = 0; g < state_.size(); ++g) {
    const Group& group = sound_.groups[g];
    GroupState& st = state_[g];
    st.exp_max_gain = group.expander.present ? std::max(0.0, group.expander.max_gain.eval(in, neg_raises)) : 0.0;
    double cone_gain = 1.0;
    double pan_l = positional ? 1.0 : group.pan_left[view];
    double pan_r = positional ? 1.0 : group.pan_right[view];
    const bool use_51 = !positional && group.has_pan_51[view];
    std::array<double, kFocusSurroundChannels> pan5 =
        use_51 ? group.pan_51[view] : std::array<double, kFocusSurroundChannels>{pan_l, pan_r, 0.0, 0.0, 0.0};
    if (u.has_listener_local && group.chassis.present) {
      if (positional) {
        cone_gain = eval_chassis_cone(group.chassis, u.listener_local);
      } else {
        apply_focus_group_3d_pan(group, u, view, use_51, cone_gain, pan_l, pan_r, pan5);
      }
    }
    st.base_target_gain =
        group.gain.eval(in, neg_raises) * group_view_level(sound_, group, view, skip_exhaust_r) * global * cone_gain;
    st.target_gain = st.base_target_gain * (1.0 + st.exp_state);
    st.left = pan_l;
    st.right = pan_r;
    st.pan5 = pan5;
    st.has_pan_51 = use_51;
    // FMOD Ex's Lowpass is 24 dB/oct: two prewarped bilinear sections of the
    // 4-pole Butterworth prototype (damping 0.765367 and 1.847759), with each
    // section's damping divided by the resonance (1..10, default 1).
    if (group.lowpass) {
      const double curve_cutoff = safe_clamp(group.lowpass_cutoff.eval(in, neg_raises), 20.0, nyq_cap, nyq_cap);
      const double fc = has_dist_cap ? std::min(curve_cutoff, dist_cap) : curve_cutoff;
      const double res =
          group.lowpass_resonance.present ? safe_clamp(group.lowpass_resonance.eval(in, neg_raises), 1.0, 10.0, 1.0) : 1.0;
      st.cur_lp_cutoff = fc;
      st.lp.set_lowpass(fc, res / 0.765367, rate_);
      st.lp2.set_lowpass(fc, res / 1.847759, rate_);
    } else if (has_dist_cap) {
      const double fc = std::min(nyq_cap, dist_cap);
      st.cur_lp_cutoff = fc;
      st.lp.set_lowpass(fc, 1.0 / 0.765367, rate_);
      st.lp2.set_lowpass(fc, 1.0 / 1.847759, rate_);
    } else {
      st.cur_lp_cutoff = nyq_cap;
      st.lp.set_bypass();
      st.lp2.set_bypass();
    }

    // PEQ with audio_rpm_idle_gain_reset linear blend on ExhaustL.
    if (group.peq.active) {
      double pg = safe_clamp(group.peq.gain.eval(in, neg_raises), 0.05, 3.0, 1.0);
      if (iequals(group.name, "ExhaustL") && group.idle_gain_reset > sound_.audio_rpm_idle + 1.0 &&
          audio_rpm_ < group.idle_gain_reset - 1.0) {
        const double span = (group.idle_gain_reset - 1.0) - sound_.audio_rpm_idle;
        const double t = span > 0 ? std::clamp((audio_rpm_ - sound_.audio_rpm_idle) / span, 0.0, 1.0) : 1.0;
        pg = 1.0 + (pg - 1.0) * t;
      }
      const double fc = group.peq.center_freq.eval(in, neg_raises);
      const double bw = group.peq.bandwidth.eval(in, neg_raises);
      st.cur_peq_gain = pg;
      st.peq.set_peq(fc, bw, pg, rate_);
    } else {
      st.cur_peq_gain = 1.0;
      st.peq.set_bypass();
    }

    // LoadPEQ: interpolate CenterFrequency, Bandwidth, Gain from NegLoad to PosLoad by throttle.
    if (group.load_peq.active) {
      const bool hp = group.load_peq.pos_load.active;
      const bool hn = group.load_peq.neg_load.active;
      const double pos_g = hp ? safe_finite(group.load_peq.pos_load.gain.eval(in, neg_raises), 1.0) : 1.0;
      const double neg_g = hn ? safe_finite(group.load_peq.neg_load.gain.eval(in, neg_raises), 1.0) : 1.0;
      const double pos_fc = hp ? safe_finite(group.load_peq.pos_load.center_freq.eval(in, neg_raises), 400.0) : 400.0;
      const double neg_fc = hn ? safe_finite(group.load_peq.neg_load.center_freq.eval(in, neg_raises), pos_fc) : pos_fc;
      const double pos_bw = hp ? safe_finite(group.load_peq.pos_load.bandwidth.eval(in, neg_raises), 1.0) : 1.0;
      const double neg_bw = hn ? safe_finite(group.load_peq.neg_load.bandwidth.eval(in, neg_raises), pos_bw) : pos_bw;
      const double lg = neg_g + (pos_g - neg_g) * thr;
      const double lfc = neg_fc + (pos_fc - neg_fc) * thr;
      const double lbw = neg_bw + (pos_bw - neg_bw) * thr;
      st.cur_load_peq_gain = lg;
      st.load_peq.set_peq(lfc, lbw, lg, rate_);
    } else {
      st.cur_load_peq_gain = 1.0;
      st.load_peq.set_bypass();
    }

    // Zero-allocation stack crossfade weights on the audio RT thread (AUD-01).
    std::array<double, kMaxLoopsPerGroup> fade{};
    const size_t n_fade = crossfade(group.loops, audio_rpm_, fade.data(), fade.size());
    for (size_t i = 0; i < group.loops.size(); ++i) {
      Voice& v = st.voices[i];
      const PcmSample* pcm = pcm_[g][i];
      const double fg = i < n_fade ? fade[i] : 0.0;
      v.target_gain = pcm ? safe_clamp(fg * group.loops[i].volume, 0.0, 8.0, 0.0) : 0.0;
      if (pcm)
        v.target_step = safe_clamp(std::max(0.0, pitch_ratio(group.loops[i], audio_rpm_)) * pcm->rate / rate_ * pitch_scale, 0.0,
                                  16.0, 1.0);
      if (!v.active && v.target_gain > 0.001) {
        v.active = true;
        v.phase = initial_voice_phase(positional, phase_seed, g, i, pcm);
        v.gain = 0;
        v.step = v.target_step;
      }
    }
  }
}

void EnginePlayer::render(float* out, int frames) {
  if (frames <= 0) return;
  std::fill(out, out + 2 * size_t(frames), 0.0f);
  advance_dsp(double(frames) / double(rate_));

  const bool run_focus_peq = sound_.focus_peq.active && !positional;
  const bool run_trash = sound_.trash_dsp.active && !positional;
  // Every focus car goes through the chain (its level in and out of it is
  // the focus car's, with or without a FocusPEQ or Trash on the tuning).
  const bool run_focus_dsp = !positional;
  // The focus chain carries every emission group (Q322): the loops are summed
  // at their own level, shaped, then set to the group volume and `master`.
  // The FocusCar category gain goes in ahead of the shaper (Q337); a mixer
  // that applies it again after the player has it divided back out here.
  const double cat = std::isfinite(category_gain) ? std::clamp(category_gain, 0.0, 1.0) : kFreeRoamCategoryGain;
  const double cat_out = category_applied_after ? (cat > 1e-4 ? 1.0 / cat : 0.0) : 1.0;
  bool any_51 = false;
  if (run_focus_dsp) {
    for (const auto& st : state_) any_51 = any_51 || st.has_pan_51;
  }
  const double pre_gain =
      run_trash ? (retail_focus_chain ? cat : (kFocusPreScale * cat * (any_51 ? kFocus51PreDrive : 1.0))) : 1.0;
  const double fold_norm = (any_51 && run_trash && !retail_focus_chain) ? kFocus51FoldScale : 1.0;
  const double post_gain =
      run_trash
          ? (cur_master_ * (retail_focus_chain ? 1.0 : kFocusPostScale) * fold_norm * cat_out * cur_trash_group_gain_)
          : (cur_master_ * (category_applied_after ? (cat > 1e-4 ? 1.0 : 0.0) : cat));
  const double band3_out = run_trash ? std::pow(10.0, trash_now_[2].out_db * shift_factor_ / 20.0) : 1.0;
  const double amb_dry_gain =
      cur_master_ * kFocusPostScale * (any_51 ? kFocus51AmbientDryScale : 1.0) * band3_out * cat * cat_out;
  const double gain_dn_smooth = 1.0 - std::exp(-1.0 / (0.014 * double(rate_)));

  // 256-frame stack chunks: the focus car's groups feed 5.1 non-LFE channels
  // through FocusPEQ, TrashDSP and Compressor before BS.775 stereo fold;
  // positional opponent cars go straight to stereo output.
  constexpr int kChunk = 256;
  float scoped_buf[kChunk * kFocusSurroundChannels];
  for (int off = 0; off < frames; off += kChunk) {
    const int n_chunk = std::min(kChunk, frames - off);
    float* out_chunk = out + 2 * size_t(off);
    if (run_focus_dsp) std::fill(scoped_buf, scoped_buf + kFocusSurroundChannels * size_t(n_chunk), 0.0f);
    for (size_t g = 0; g < state_.size(); ++g) {
      const bool is_exh_r = iequals(sound_.groups[g].name, "ExhaustR");
      const bool stereo_exh_r = is_exh_r && !sound_.groups[g].loops.empty() && sound_.groups[g].loops[0].channel > 0;
      if (skip_exhaust_r && is_exh_r && !stereo_exh_r) continue;
      GroupState& st = state_[g];
      // Route mechanical EngineAmbient post-TrashDSP on FH1 5.1 focus cars; retail_focus_chain
      // routes all 4 emission groups through <car> FocusPEQ/TrashDSP matching retail TU2 FMOD.
      const bool amb_split = !retail_focus_chain && run_focus_dsp && run_trash && any_51 &&
                             iequals(sound_.groups[g].name, "EngineAmbient");
      const double group_post = amb_split ? amb_dry_gain : (run_focus_dsp ? pre_gain : cur_master_);
      const double g_sm = smooth_;
      for (int f = 0; f < n_chunk; ++f) {
        double sum = 0;
        for (size_t i = 0; i < st.voices.size(); ++i) {
          Voice& v = st.voices[i];
          if (!v.active) continue;
          const PcmSample* pcm = pcm_[g][i];
          const size_t n = pcm ? pcm->data.size() : 0;
          if (n == 0) {
            v.active = false;
            continue;
          }
          if (v.target_gain > 0) {
            v.gain += (v.target_gain - v.gain) * ((v.target_gain >= v.gain) ? gain_smooth_ : gain_dn_smooth);
          } else if ((v.gain *= fade_) < 0.001) {
            v.active = false;
            continue;
          }
          v.step += (v.target_step - v.step) * smooth_;
          if (!std::isfinite(v.step) || v.step < 0.0) v.step = 0.0;
          if (!std::isfinite(v.phase) || v.phase < 0.0) v.phase = 0.0;
          const size_t k = size_t(v.phase);
          const double t = v.phase - double(k);
          // 4-point Catmull-Rom cubic interpolation matching FMOD Ex's default cubic
          // resampler (eliminating linear interpolation's ~6 dB sinc^2 droop at 16 kHz).
          const double y0 = double(pcm->data[(k + n - 1) % n]);
          const double y1 = double(pcm->data[k % n]);
          const double y2 = double(pcm->data[(k + 1) % n]);
          const double y3 = double(pcm->data[(k + 2) % n]);
          const double c0 = y1;
          const double c1 = 0.5 * (y2 - y0);
          const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
          const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
          const double sample = ((c3 * t + c2) * t + c1) * t + c0;
          if (std::isfinite(sample) && std::isfinite(v.gain)) sum += v.gain * sample;
          v.phase += v.step;
          if (v.phase >= double(n)) v.phase = std::fmod(v.phase, double(n));
        }
        const double gain_sm =
            (st.target_gain <= 1e-6) ? smooth_ : ((st.target_gain >= st.gain) ? gain_smooth_ : gain_dn_smooth);
        st.gain += (st.target_gain - st.gain) * gain_sm;
        if (!std::isfinite(st.gain)) st.gain = 0.0;
        double s = st.peq.tick(sum, g_sm);
        s = st.load_peq.tick(s, g_sm);
        s = st.lp.tick(s, g_sm);
        s = st.lp2.tick(s, g_sm);
        const double s_raw = s * st.gain;
        const double s_out = s_raw * group_post;
        if (!std::isfinite(s_out)) continue;
        if (run_focus_dsp && !amb_split) {
          float* dst5 = scoped_buf + size_t(f) * kFocusSurroundChannels;
          if (any_51) {
            for (size_t c = 0; c < kFocusSurroundChannels; ++c) dst5[c] += float(s_out * st.pan5[c]);
          } else {
            dst5[0] += float(s_out * st.left);
            dst5[1] += float(s_out * st.right);
          }
        } else {
          out_chunk[2 * f] += float(s_out * st.left);
          out_chunk[2 * f + 1] += float(s_out * st.right);
        }
      }
    }

    if (run_focus_dsp) {
      focus_dsp_.process_chunk(scoped_buf, n_chunk, run_focus_peq, run_trash, trash_now_, shift_factor_, post_gain,
                               sound_.compressor, smooth_, rate_, any_51, out_chunk);
    } else if (sound_.distortion.active && cur_dist_level_ > 1e-4) {
      // Opponent/positional _ET.xml <Distortion>: y = x*(1+k)/(1+k*|x|)
      // followed by unclamped DSPConnection::setMix(VolumeCompensate * 1.3).
      const double lv = std::clamp(cur_dist_level_, 0.0, 1.0);
      const double k = (lv < 1.0 - 1e-4) ? (2.0 * lv) / (1.0 - lv) : 19994.682;
      const double mix_gain = sound_.distortion.volume_compensate * kOpponentDistortionMixScale;
      for (int f = 0; f < n_chunk; ++f) {
        for (int c = 0; c < 2; ++c) {
          const double x = double(out_chunk[2 * f + c]);
          const double y = ((1.0 + k) * x) / (1.0 + k * std::fabs(x)) * mix_gain;
          if (std::isfinite(y)) out_chunk[2 * f + c] = float(y);
        }
      }
    }
  }

  // Mix one-shot IntakeChuff if active (uncolored by exhaust Distortion/TrashDSP),
  // with smooth 5-6 ms start/mute/tail envelope ramps (AUD-28).
  if (chuff_active_ && chuff_pcm_ && !chuff_pcm_->empty()) {
    const double step = double(std::max(1, chuff_pcm_->rate)) / double(rate_);
    const size_t n = chuff_pcm_->frame_count();
    const double ramp_up = 1.0 / std::max(1.0, 0.005 * double(rate_));
    const double ramp_dn = 1.0 / std::max(1.0, 0.006 * double(rate_));
    const double tail_samples = std::min(double(n) * 0.25, 0.005 * double(std::max(1, chuff_pcm_->rate)));
    for (int f = 0; f < frames; ++f) {
      const size_t k = size_t(chuff_phase_);
      if (k >= n) {
        chuff_active_ = false;
        chuff_fading_out_ = false;
        chuff_env_ = 0.0;
        break;
      }
      if (chuff_fading_out_) {
        chuff_env_ = std::max(0.0, chuff_env_ - ramp_dn);
        if (chuff_env_ <= 1e-5) {
          chuff_active_ = false;
          chuff_fading_out_ = false;
          chuff_env_ = 0.0;
          break;
        }
      } else {
        chuff_env_ = std::min(1.0, chuff_env_ + ramp_up);
      }
      double tail_env = 1.0;
      const double rem_src = double(n) - chuff_phase_;
      if (tail_samples > 1.0 && rem_src < tail_samples) {
        tail_env = std::clamp(rem_src / tail_samples, 0.0, 1.0);
      }
      const double t = chuff_phase_ - double(k);
      const float a = chuff_pcm_->sample_at(k);
      const float b = (k + 1 < n) ? chuff_pcm_->sample_at(k + 1) : 0.0f;
      const double s = (a + (b - a) * t) * chuff_gain_ * chuff_env_ * tail_env;
      out[2 * f] += float(s * chuff_left_);
      out[2 * f + 1] += float(s * chuff_right_);
      chuff_phase_ += step;
    }
  }
}

}  // namespace audio
