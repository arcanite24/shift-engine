// Plays a car's engine loops with full Slice 2 harmonic DSP: per audio
// update the loops of each group are chosen, faded and pitched for the
// engine rpm (engine_sound.h), then filtered through resonant 2nd-order
// Lowpass, PEQ (with audio_rpm_idle_gain_reset on ExhaustL), LoadPEQ
// (PosLoad/NegLoad interpolated by throttle), and Expander (per-tailpipe
// burst coupled to exhaust burbles/backfires), plus one-shot IntakeChuff.
// Spec: SPEC-ENGINE-SOUND "Engine loops", "Harmonic and engine-tuning DSP
// stages", "Mix basics", "Rates and timing".
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/engine_focus_dsp.h"
#include "audio/engine_sound.h"

namespace audio {

struct PcmSample {
  std::vector<float> data;   // mono, -1..1; loops over its whole length
  std::vector<int16_t> s16;  // optional compacted 16-bit PCM (halves RAM on mobile)
  int rate = 0;

  bool empty() const { return data.empty() && s16.empty(); }
  size_t frame_count() const { return !data.empty() ? data.size() : s16.size(); }
  float sample_at(size_t i) const {
    return !data.empty() ? data[i] : (float(s16[i]) * (1.0f / 32768.0f));
  }
  size_t byte_size() const { return data.size() * sizeof(float) + s16.size() * sizeof(int16_t); }
  void compact_to_s16() {
    if (data.empty()) return;
    s16.resize(data.size());
    for (size_t i = 0; i < data.size(); ++i) {
      const float v = std::clamp(data[i], -1.0f, 1.0f);
      s16[i] = static_cast<int16_t>(std::lrint(v * 32767.0f));
    }
    std::vector<float>().swap(data);
  }
};

class EnginePlayer {
 public:
  struct Update {
    double rpm = 0;         // physics rpm
    double throttle = 0;
    double pos_torque = 0;
    double neg_torque = 0;
    View view = View::kFollow;
    double distance_m = 0;  // listener distance (m) for non-focus positional Lowpass rolloff
    bool muted = false;     // smoothly ramp all engine/exhaust groups to 0 (paused/menu UI)
    // Optional listener position in car-local frame (+x right, +y up, +z rear)
    // for Chassis directional cones and Pan3d blend (defaults preserve all callers).
    bool has_listener_local = false;
    std::array<double, 3> listener_local{0.0, 0.0, 0.0};
    // Optional camera-relative stereo azimuth pan [-1..1] for detached 3D views (e.g. FM3 3-2-1
    // <Default> Pan3d=1.0), overriding car-local dx/dlen when the camera rotates around the car.
    bool has_listener_pan_x = false;
    double listener_pan_x = 0.0;
    // Optional drivetrain_spring inputs (SPEC-ENGINE-SOUND): torque delta
    // clamped [-30, 30], clutch disengagement [0..1], active gear ratio, and dt.
    double drivetrain_torque_delta = 0.0;
    double clutch = 0.0;
    double gear_ratio = 1.0;
    double drivetrain_dt = 1.0 / 30.0;
  };

  // `pcm[g][i]`: group g's loop i (null: silent). `idle` and `redline`:
  // the physics rpm range of the rpm map. `intake_chuff`: optional one-shot PCM.
  EnginePlayer(const EngineSound& sound, std::vector<std::vector<const PcmSample*>> pcm, int out_rate, double idle,
               double redline, const PcmSample* intake_chuff = nullptr);

  // Optional lifetime pin (e.g. shared_ptr<const BakedSound>) kept alive until
  // this EnginePlayer is destroyed after audio-thread retirement.
  void attach_owner(std::shared_ptr<const void> owner) { owner_ = std::move(owner); }
  void set_intake_chuff(const PcmSample* chuff) { chuff_pcm_ = chuff; }
  void set(const Update& u);
  // Triggers the Expander envelope on group `group` (or on all Exhaust groups
  // when `group < 0`), called when an exhaust burble or backfire pops.
  void trigger_expander(int group = -1);
  // Starts the ShiftVolumeScalar envelope (upshift or downshift): a factor
  // on the focus Trash bands' output gain in dB that falls back to 1 (Q322).
  void trigger_shift_boost(bool upshift);
  // Advances Expander & shift-boost timers by `dt` seconds (also advanced
  // automatically by render()).
  void advance_dsp(double dt);

  // Mixes `frames` stereo frames (interleaved L, R) into `out` (overwrites).
  void render(float* out, int frames);

  bool neg_raises = true;  // confirmed SPEC-ENGINE-SOUND: braking raises x
  double master = 1;       // overall level
  // The FocusCar category gain of the snapshot matrix (Q337). The original
  // applies it to the focus voices ahead of the chain's shaper: halving it
  // lowers the idle 6 dB and the saturated limiter only about 3 dB. Without a
  // matrix (an engine-only render) it stays at FreeRoam's 0.35.
  double category_gain = kFreeRoamCategoryGain;
  // Set when the caller's mixer multiplies this player's output by the same
  // category gain after it (the live mixer's engine bus): the chain's output
  // then divides it back out, so the gain counts once, before the shaper.
  bool category_applied_after = false;
  double pitch_scale = 1;  // multiplies each loop's rate on the next set() (a 3D car's Doppler shift)
  // A 3D point source (another car, at the Default view): each group plays at
  // unity in both channels and the caller places the sum; the 5.1 speaker mix
  // and the focus-car exhaust shaping (FocusPEQ, Distortion, TrashDSP) are the
  // focus car's alone (SPEC-ENGINE-SOUND, Mix basics and Focus DSP).
  bool positional = false;
  // Non-zero deterministic loop-start seed for positional opponent cars (0 keeps focus/FH1/FH2 phase = 0).
  uint32_t phase_seed = 0;
  // Retail AudioEngineConfig.xml sets maxExhaustR="0"; Basic/Follow already
  // pans ExhaustL across both front channels, so rendering ExhaustR skews R.
  bool skip_exhaust_r = false;
  // When true (FH2 TU2 retail path), runs all focus emission groups through the
  // exact retail FocusCar cat -> 5.1 FocusPEQ/TrashDSP/Compressor -> VolumeCompensate*1.3*0.175
  // chain without FH1-fitted pre-drive/fold/ambient-split workarounds (false keeps FH1 bit-identical).
  bool retail_focus_chain = false;
  // Minimum cutoff floor (Hz) for non-focus distance Lowpass rolloff (SPEC-ENGINE-SOUND).
  double dist_lowpass_min_hz = 1200.0;

  double audio_rpm() const { return audio_rpm_; }
  double drivetrain_osc_rpm() const { return drivetrain_spring_.last_osc_rpm; }
  int voices() const;
  double expander_state(size_t group) const;
  double lowpass_cutoff_hz(size_t group) const;
  double peq_gain(size_t group) const;
  double load_peq_gain(size_t group) const;
  double focus_peq_gain() const { return cur_focus_peq_gain_; }
  double distortion_level() const { return cur_dist_level_; }
  double compressor_gain() const { return focus_dsp_.compressor_gain(); }
  double shift_factor() const { return shift_factor_; }
  double burble_volume() const { return sound_.burble_volume; }
  // The DSPScalar s (DSPMaxScalar x the car descriptor's value, Q322).
  double dsp_scalar() const;
  // The focus engine group's volume after the Trash DSP (1 while it is off).
  double trash_group_gain() const { return cur_trash_group_gain_; }
  // The car descriptor's scalar behind s (Q322, decoded in first30k): the
  // fitted intake, exhaust and camshaft levels over their stock rows' levels,
  // each over 3, weighted 0.165, 0.67 and 0.165, clamped to 0..1. The career
  // MX-5 (intake 3, exhaust 3, camshaft 1 over stock 0) gives 0.89, which the
  // original's captures had fitted as 0.9.
  static double descriptor_dsp_scalar(int intake_up, int exhaust_up, int camshaft_up) {
    const double v = (0.165 * intake_up + 0.67 * exhaust_up + 0.165 * camshaft_up) / 3.0;
    return v < 0 ? 0.0 : v > 1 ? 1.0 : v;
  }
  // The value used when the caller does not know the fitted parts.
  static constexpr double kDescriptorDspScalar = 0.9;
  double descriptor_scalar = kDescriptorDspScalar;
  // Exact <car> TrashDSP bus mix scale: VolumeCompensate * 1.3 * 0.175 (= 0.2275,
  // SPEC-ENGINE-SOUND "TrashDSP 3-band crossover and waveshaper").
  static constexpr double kTrashGroupScale = 1.3 * 0.175;
  // Exact opponent <Distortion> bus mix scale: VolumeCompensate * 1.3.
  static constexpr double kOpponentDistortionMixScale = 1.3;
  // Exact IntakeChuff snap-open throttle-delta threshold (SPEC-ENGINE-SOUND).
  static constexpr double kIntakeChuffThrottleDelta = 0.05;
  // Pure per-sample TrashDSP band waveshaper (effecttype 0=bypass, 1=rational, 2=parabolic).
  static double shape_trash_sample(double x, int effect_type, double in_gain, double overdrive, double mix,
                                   double out_gain);
  // Pure per-sample opponent FMOD Distortion waveshaper y = x*(1+k)/(1+k*|x|).
  static double shape_opponent_distortion(double x, double level);
  // The focus car's level into and out of its DSP chain, against the
  // original's captures (Q322, Q337). Into the chain the voices carry the
  // FocusCar category gain (`category_gain`) times kFocusPreScale: Q322 fitted
  // 0.1 (-20 dB) at FreeRoam's 0.35, so 0.1 / 0.35 per unit of category gain.
  static constexpr double kFreeRoamCategoryGain = 0.35;
  static constexpr double kFocusPreScale = 0.1 / kFreeRoamCategoryGain;
  static constexpr double kFocusPostScale = 2.24;   // +7 dB
  // 5.1 per-channel TrashDSP drive compensation (5 non-LFE speakers divide voice
  // amplitude relative to Q322's stereo operating point) and loudness-preserving
  // BS.775 stereo fold scale.
  static constexpr double kFocus51PreDrive = 2.65;
  static constexpr double kFocus51FoldScale = 0.258;
  static constexpr double kFocus51AmbientDryScale = 0.38;
  bool intake_chuff_active() const { return chuff_active_; }

 private:
  struct Voice {
    bool active = false;
    double phase = 0, gain = 0, step = 0;
    double target_gain = 0, target_step = 0;
  };
  struct GroupState {
    std::vector<Voice> voices;
    double gain = 0, target_gain = 0;
    double base_target_gain = 0;
    double left = 1, right = 1;
    std::array<double, kFocusSurroundChannels> pan5{1.0, 1.0, 0.0, 0.0, 0.0};
    bool has_pan_51 = false;
    FocusBiquad lp, lp2, peq, load_peq;
    double cur_lp_cutoff = 20000.0;
    double cur_peq_gain = 1.0, cur_load_peq_gain = 1.0;
    // Expander state (ms).
    bool exp_triggered = false;
    double exp_elapsed_ms = 0;
    double exp_max_gain = 0;
    double exp_state = 0;
  };
  void update_expander_state(size_t g, double dt_ms);

  const EngineSound& sound_;
  std::vector<std::vector<const PcmSample*>> pcm_;
  std::vector<GroupState> state_;
  int rate_;
  double idle_, redline_;
  double audio_rpm_ = 0;
  double smooth_, gain_smooth_, fade_;

  // IntakeChuff one-shot state (33 ms sliding throttle history window).
  const PcmSample* chuff_pcm_ = nullptr;
  bool chuff_active_ = false;
  bool chuff_armed_ = true;
  bool chuff_fading_out_ = false;
  double chuff_phase_ = 0;
  double chuff_gain_ = 0;
  double chuff_env_ = 0.0;
  double chuff_left_ = 1, chuff_right_ = 1;
  struct ThrottleHistEntry {
    double time_s = 0.0;
    double throttle = 0.0;
  };
  static constexpr int kThrottleHistSize = 16;
  std::array<ThrottleHistEntry, kThrottleHistSize> thr_hist_{};
  int thr_hist_head_ = 0;
  int thr_hist_count_ = 0;
  double dsp_time_s_ = 0.0;

  // ShiftVolumeScalar envelope: the factor goes linearly from its start back to 1.
  double shift_factor_ = 1.0;
  double shift_start_ = 1.0;
  double shift_elapsed_s_ = 0.0;
  double shift_dur_s_ = 0.0;

  // Focus _ET.xml DSP state (5.1 FocusPEQ, TrashDSP, safety Compressor) + opponent Distortion.
  EngineFocusDsp focus_dsp_{};
  double cur_focus_peq_gain_ = 1.0;
  double cur_dist_level_ = 0.0;
  std::array<TrashBandParams, 3> trash_now_{};
  double cur_trash_volcomp_ = 1.0;
  double cur_trash_group_gain_ = 1.0;
  double cur_master_ = 1.0;
  DrivetrainSpring drivetrain_spring_{};

  // Optional pinned owner (e.g. BakedSound) released on main thread after audio-thread retirement.
  std::shared_ptr<const void> owner_;
};

}  // namespace audio
