// FH1 9x22 mixer snapshot matrix (AudioMixerSnapshots.xml), DynamicsData
// triggers, GlobalDSPConfig.xml slewed car-bus parametric EQ, and
// AudioEngineConfig.xml master RMS compressor / saturator profiles.
// Spec: SPEC-AUDIO-EVENTS Part 3.
#pragma once

#include <array>
#include <atomic>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "audio/mixer.h"

namespace audio {

enum class Category : int {
  kFocusCar = 0,
  kOppCar,
  kTransmission,
  kSuperCharger,
  kTurbo,
  kEngineDamage,
  kBackfire,
  kSuspension,
  kCarWind,
  kTire,
  kCollision,
  kAmbientStatic,
  kAmbientDynamic,
  kGameMusic,
  kHomespaceAmbientDynamic,
  kHomespaceMusic,
  kMenuMusic,
  kGameUI,
  kVO,
  kSatNav,
  kDJModifier,
  kRallyCoDriver,
};
inline constexpr int kCategories = 22;
inline constexpr int kMaxAuthCategories = 32;

const char* category_name(Category c);
bool category_from_name(std::string_view name, Category& out);
Bus category_to_bus(Category c);

enum class SnapshotGroup : int {
  kGameplay = 0,
  kLocation,
  kSpeed,
  kImpact,
  kSpeedZones,
  kVO,
  kReverb,
  kRadio,
  kSatNav,
  kRallyCoDriver,
};
inline constexpr int kSnapshotGroups = 10;

const char* snapshot_group_name(SnapshotGroup g);
bool snapshot_group_from_name(std::string_view name, SnapshotGroup& out);

struct DynamicsData {
  float crash_threshold_mph = 50.0f;
  float crash_drop_mph = 10.0f;
  float top_speed_threshold = 0.70f;
  float music_hp_fadein = 3.0f;
  float music_hp_fadeout = 33.0f;
  float music_hp_cutoff = 200.0f;
};

struct SnapshotEntry {
  bool active = false;
  float dest_volume = 1.0f;
  float fade_time = 0.0f;
  float return_time = 0.0f;
  float return_fade_time = 0.0f;
};

struct MixSnapshotDef {
  std::string name;
  SnapshotGroup group = SnapshotGroup::kGameplay;
  std::array<SnapshotEntry, kCategories> categories{};
};

// 9-group x 22-category linear gain matrix with per-cell fade/hold/return
// ramps, priority overrides, transient Gameplay save/restore, and
// DynamicsData auto-triggers (SPEC-AUDIO-EVENTS Part 3).
class SnapshotMatrix {
 public:
  SnapshotMatrix();

  bool parse(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr,
            const std::filesystem::path& state_root = {});

  int snapshot_count() const { return int(defs_.size()); }
  int category_count() const { return category_count_; }
  const DynamicsData& dynamics() const { return dynamics_; }

  // Activates a snapshot by name (case-insensitive); applies override rules.
  bool activate(std::string_view name);
  // Restores the last non-transient Gameplay snapshot (e.g. exiting Paused/Rewind/Loading).
  void restore_gameplay();
  std::string_view active_name(SnapshotGroup g) const;

  // Rally stage radio routing: attenuates GameMusic cleanly during Rally stages
  // while keeping RallyCoDriver clear (1.0).
  void set_radio_rally_mode(bool on, float fade_s = 0.20f);
  bool radio_rally_mode() const { return radio_rally_mode_; }
  bool has_rally_codriver_group() const { return has_rally_codriver_group_; }
  // Drives SnapshotGroup::kRallyCoDriver (v4 RallyCoDriverPlaying /
  // RallyCoDriverNotPlaying, or gentle synthesized 0.75 car / 0.60 music ducking).
  void set_codriver_playing(bool playing);
  bool codriver_playing() const { return codriver_playing_; }

  // Automatic CrashData and TopSpeedData triggers.
  void update_dynamics(double dt, float focus_speed_mph, float car_top_speed_mph = 140.0f);
  void reset_dynamics();
  bool crash_latched() const { return crash_latched_; }

  // Advances all 9x22 cell fades and hold/return timers by `dt` seconds.
  void advance(double dt);

  // Final clamped product across all 9 groups for category `c`.
  float gain(Category c) const;
  // Same as gain(c), skipping snapshot group `skip` (e.g. allowing MenuMusic
  // map ambience to stay audible under the Paused gameplay snapshot while still
  // honoring VO/SatNav ducking groups).
  float gain_excluding_group(Category c, SnapshotGroup skip) const;
  // Representative gain for an 8-bus mixer bus.
  float bus_gain(Bus b) const;
  // Distinct static vs dynamic world ambience gains (AUD-29).
  float ambient_static_gain() const { return gain(Category::kAmbientStatic); }
  float ambient_dynamic_gain() const { return gain(Category::kAmbientDynamic); }

  // Direct lookup for tests/inspection.
  int find(std::string_view name) const;
  const MixSnapshotDef* def(int idx) const {
    return idx >= 0 && size_t(idx) < defs_.size() ? &defs_[size_t(idx)] : nullptr;
  }

  // Lock-free guest-authoritative category gain override (up to kMaxAuthCategories = 32; FH1 uses 22).
  void set_auth_category_gains(const float* gains, size_t count);
  void clear_auth_category_gains();
  bool auth_mix_active() const { return auth_mix_.active.load(std::memory_order_acquire); }
  size_t auth_category_count() const { return size_t(auth_mix_.count.load(std::memory_order_acquire)); }
  float auth_category_gain(size_t ci) const {
    return (ci < size_t(kMaxAuthCategories)) ? auth_mix_.gains[ci].load(std::memory_order_relaxed) : 1.0f;
  }

 private:
  struct AuthMixMirror {
    std::atomic<bool> active{false};
    std::atomic<uint32_t> count{uint32_t(kCategories)};
    std::array<std::atomic<float>, kMaxAuthCategories> gains{};
    AuthMixMirror() {
      for (auto& g : gains) g.store(1.0f, std::memory_order_relaxed);
    }
    AuthMixMirror(const AuthMixMirror& o) {
      active.store(o.active.load(std::memory_order_relaxed), std::memory_order_relaxed);
      count.store(o.count.load(std::memory_order_relaxed), std::memory_order_relaxed);
      for (size_t i = 0; i < size_t(kMaxAuthCategories); ++i) {
        gains[i].store(o.gains[i].load(std::memory_order_relaxed), std::memory_order_relaxed);
      }
    }
    AuthMixMirror& operator=(const AuthMixMirror& o) {
      if (this != &o) {
        active.store(o.active.load(std::memory_order_relaxed), std::memory_order_relaxed);
        count.store(o.count.load(std::memory_order_relaxed), std::memory_order_relaxed);
        for (size_t i = 0; i < size_t(kMaxAuthCategories); ++i) {
          gains[i].store(o.gains[i].load(std::memory_order_relaxed), std::memory_order_relaxed);
        }
      }
      return *this;
    }
  };
  AuthMixMirror auth_mix_{};
  enum class Phase : uint8_t { kIdle, kFadeIn, kHold, kReturnFade };
  struct Cell {
    float current = 1.0f;
    float start = 1.0f;
    float target = 1.0f;
    float elapsed = 0.0f;
    float duration = 0.0f;
    float hold_time = 0.0f;
    float return_fade = 0.0f;
    Phase phase = Phase::kIdle;
  };

  void apply_def(int idx);
  static bool is_transient_gameplay(std::string_view name);

  std::vector<MixSnapshotDef> defs_;
  int category_count_ = 21;
  DynamicsData dynamics_{};
  std::array<std::array<Cell, kCategories>, kSnapshotGroups> cells_{};
  std::array<int, kSnapshotGroups> active_idx_{};
  int saved_gameplay_idx_ = -1;

  // DynamicsData state.
  bool have_prev_speed_ = false;
  float prev_speed_mph_ = 0.0f;
  double crash_dt_accum_ = 0.0;
  bool crash_latched_ = false;
  bool crash_saw_slow_ = false;
  double crash_calm_accum_ = 0.0;
  bool in_top_speed_ = false;

  // Radio Rally Mode state (attenuates GameMusic while preserving RallyCoDriver).
  bool radio_rally_mode_ = false;
  bool has_rally_codriver_group_ = false;
  bool codriver_playing_ = false;
  float radio_rally_gain_ = 1.0f;
  float radio_rally_start_ = 1.0f;
  float radio_rally_target_ = 1.0f;
  float radio_rally_elapsed_ = 0.0f;
  float radio_rally_duration_ = 0.0f;
};

// GlobalDSPConfig.xml: car-bus peaking EQ for Rewind, 3-2-1 countdown, and
// Cockpit (all 4 cockpit bands bypassed on disc).
struct GlobalDspBand {
  bool bypass = true;
  float gain = 1.0f;
  float bandwidth = 1.0f;  // octaves
  float center = 1000.0f;  // Hz
};

struct GlobalDspConfig {
  GlobalDspBand rewind{};
  GlobalDspBand countdown{};
  float countdown_start_s = 6.5f;
  float countdown_end_s = 9.5f;
  std::array<GlobalDspBand, 4> cockpit{};

  bool parse(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr,
            const std::filesystem::path& state_root = {});
};

// Slewed stereo peaking EQ on AllCarsEmissionGroup (SPEC-AUDIO-EVENTS:
// Center 44,000 Hz/s, Bandwidth 10 oct/s, Gain 6.0 /s).
class CarBusEq {
 public:
  void prepare(int rate);
  void set_target(const GlobalDspBand& band);
  void process(float* stereo, int frames);
  float center() const { return center_; }
  float bandwidth() const { return bandwidth_; }
  float gain() const { return gain_; }
  bool bypassed() const { return bypass_ && std::abs(gain_ - 1.0f) < 1e-4f; }

 private:
  void update_coeffs();
  int rate_ = 48000;
  bool bypass_ = true;
  float target_center_ = 1000.0f, target_bw_ = 1.0f, target_gain_ = 1.0f;
  float center_ = 1000.0f, bandwidth_ = 1.0f, gain_ = 1.0f;
  // Biquad coefficients & stereo DF-II transposed state.
  float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f, a1_ = 0.0f, a2_ = 0.0f;
  float z1_[2]{}, z2_[2]{};
};

// Master RMS compressor & soft saturator parameters from AudioEngineConfig.xml.
struct MasterDspConfig {
  bool compressor_bypass = false;
  float compressor_level = 1.0f;
  float compressor_threshold = 0.1f;
  float compressor_attack = 0.05f;
  float compressor_release = 0.5f;
  float compressor_ratio = 0.25f;
  float compressor_gain_makeup = 1.0f;

  bool compressor_bypass_tv = false;
  float compressor_level_tv = 1.0f;
  float compressor_threshold_tv = 0.1f;
  float compressor_attack_tv = 0.05f;
  float compressor_release_tv = 0.5f;
  float compressor_ratio_tv = 0.15f;
  float compressor_gain_makeup_tv = 1.0f;

  bool saturator_bypass = false;
  float saturator_level = 0.95f;
  float saturator_saturation = 0.90f;
  float saturator_gain = 1.0f;
  float backfire_reverb_wet_send_mb = -60.0f;  // AudioEngineConfig.xml backfireReverbWetSendOverride (mB)
  int max_exhaust_r = -1;                      // AudioEngineConfig.xml maxExhaustR (-1 = unset, 0 = disabled in FH1)
  int max_tire = 4;                            // AudioEngineConfig.xml maxTire (FM3=2, FH1/FH2=4)
  float rolloff_vol_pct1 = 0.35f;              // customRolloffVolumePercentage1 (FM3=0.60, FH1/FH2=0.35)
  float rolloff_vol_pct2 = 0.10f;              // customRolloffVolumePercentage2 (FM3=0.35, FH1/FH2=0.10)
  float rolloff_vol_pct3 = 0.05f;              // customRolloffVolumePercentage3 (FM3=0.25, FH1/FH2=0.05)
  float listener_rolloff_scalar_focus = 1.0f;  // listenerRolloffScalarFocusCar (FM3=0.45, FH1/FH2=1.0)
  float listener_rolloff_scalar_non_focus = 1.0f;  // listenerRolloffScalarNonFocusCar (FM3=0.45, FH1/FH2=1.0)

  float backfire_reverb_wet_send_linear() const;
  bool parse(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr,
            const std::filesystem::path& state_root = {});
};

// Exact FH1 12-block (256-sample) RMS compressor (with LFE channel bypass)
// and soft saturator (SPEC-AUDIO-EVENTS Part 3).
float master_saturate(float x, float level, float saturation, float gain);

// Speaker/playback output profile governing the master RMS compressor curve
// derived from AudioEngineConfig.xml.
enum class PlaybackSystem : uint8_t {
  kHomeTheater = 0,       // AudioEngineConfig.xml normal profile (ratio 0.25)
  kTv = 1,                // AudioEngineConfig.xml TV profile (ratio 0.15)
  kHeadphones = 2,        // Near-field gentle dynamics (wider threshold, gentler ratio)
  kCarAudio = 3,          // Cabin-tuned dynamics (tighter threshold, slight makeup)
  kFullDynamicRange = 4,  // Compressor bypassed (soft saturator/limiter only)
};

class MasterRmsStage {
 public:
  static constexpr int kBlockSize = 256;
  static constexpr int kRmsBlocks = 12;

  void prepare(int rate);
  void set_config(const MasterDspConfig& cfg);
  const MasterDspConfig& config() const { return cfg_; }
  void set_playback_system(PlaybackSystem mode);
  PlaybackSystem playback_system() const { return playback_system_; }
  void set_tv_profile(bool tv) {
    set_playback_system(tv ? PlaybackSystem::kTv : PlaybackSystem::kHomeTheater);
  }
  void set_full_dynamic_range(bool on) { full_range_ = on; }
  bool full_dynamic_range() const { return full_range_ || playback_system_ == PlaybackSystem::kFullDynamicRange; }

  // Processes interleaved stereo (`channels = 2`) or 5.1 (`channels = 6`,
  // where channel index 3 is LFE and passes the compressor untouched).
  // When `lfe_mono` is non-null in stereo mode, uncompressed mono LFE samples
  // bypass the RMS detector/compressor and are folded into L/R immediately
  // before the single master saturator stage.
  void process(float* io, int frames, int channels = 2, const float* lfe_mono = nullptr);
  float current_gain() const { return target_gain_; }
  float gain_reduction_db() const;
  float peak() const { return peak_; }

 private:
  // BS.775 stereo-downmix RMS beat stabilizer state (stabilizes constructive /
  // destructive multi-loop crossfade and multi-bus phase beats on 2-ch output).
  struct StereoBeatState {
    bool primed = false;
    double env_fast = 0.0;
    double env_slow = 0.0;
    double gain = 1.0;
  };
  void process_block(float* io, int n, int channels, const float* lfe_mono);
  void stabilize_stereo_downmix(float* stereo, int frames);

  MasterDspConfig cfg_{};
  int rate_ = 48000;
  PlaybackSystem playback_system_ = PlaybackSystem::kHomeTheater;
  bool full_range_ = false;
  std::array<float, kRmsBlocks> rms_ring_{};
  int rms_pos_ = 0;
  StereoBeatState beat_{};
  double rms_accum_sq_ = 0.0;
  int rms_accum_samples_ = 0;
  int rms_accum_frames_ = 0;
  float prev_gain_ = 1.0f;
  float target_gain_ = 1.0f;
  float peak_ = 0.0f;
};

}  // namespace audio
