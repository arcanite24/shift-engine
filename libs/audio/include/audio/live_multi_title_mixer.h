// Real-time, lock-free, zero-RT-allocation multi-title audio mixer for
// FH2, FM3, FH1, and FM4 (FH2-17, FH2-18, FM3-23, FM3-24).
//
// Zero SDL / Vulkan / game-module dependencies inside libs/audio.
// Main thread updates telemetry, volume, mute, pre-decoded stereo music PCM
// buffers, VO ducking envelopes, and transient impulses without blocking the
// real-time audio callback.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "audio/multi_title_audio.h"
#include "audio/rt.h"
#include "audio/snapshots.h"

namespace audio {

// POD real-time driving telemetry snapshot pushed from the simulation thread.
struct LiveAudioTelemetry {
  double rpm = 900.0;
  double redline_rpm = 7500.0;
  double throttle = 0.0;
  double brake = 0.0;
  double speed_mps = 0.0;
  double slip_mag = 0.0;
  double collision_impulse = 0.0;
  int gear = 1;
  uint8_t surface = 0;  // 0=asphalt, 1=dirt/gravel, 2=grass, 3=curb/cobble, 4=metal/bridge, 5=mud
  bool handbrake = false;
  float active_aero = 0.0f;
  float offroad_surface_01 = 0.0f;    // [0..1] gravel/dirt/vineyard surface intensity
  float traffic_passby_01 = 0.0f;     // [0..1] nearby oncoming/passing traffic whoosh intensity
  float traffic_doppler_shift = 0.0f; // [-1..+1] approaching (+) -> receding (-) pitch shift
};

static_assert(std::is_trivially_copyable_v<LiveAudioTelemetry>,
              "LiveAudioTelemetry must remain trivially copyable for lock-free handoff");

struct EngineSampleLoop {
  std::vector<float> mono_pcm;
  int sample_rate = 48000;
  float nominal_rpm = 3000.0f;
  uint32_t loop_start = 0;
  uint32_t loop_end = 0;  // 0 => mono_pcm.size()
  bool is_on_load = true; // true = accel/load/exhaust, false = decel/coast/off-load
};

struct EngineSampleBank {
  std::string bank_name;
  std::vector<EngineSampleLoop> on_load_loops;   // sorted ascending by nominal_rpm
  std::vector<EngineSampleLoop> off_load_loops;  // sorted ascending by nominal_rpm (optional; falls back to on_load)
  std::vector<float> gearshift_pcm;
  int gearshift_rate = 48000;
  std::vector<float> turbo_blowoff_pcm;
  int turbo_blowoff_rate = 48000;
  std::vector<float> tyre_screech_pcm;
  int tyre_screech_rate = 48000;
};

struct LiveMixerStats {
  uint64_t frames_rendered = 0;
  float peak_abs = 0.0f;
  float rms = 0.0f;
  bool music_playing = false;
  bool using_real_engine_samples = false;
};

// Decodes an in-memory MP3 buffer into interleaved stereo float32 PCM (`[-1, 1]`).
bool decode_mp3_stereo_interleaved(std::span<const uint8_t> mp3_bytes,
                                   std::vector<float>& stereo_out,
                                   int& out_rate,
                                   std::string* error = nullptr);

// Parsed entry from an FH2 FMOD Designer .lst manifest (`radio_music.lst` / `radio_vo_en.lst`).
// `fsb_subsound_index` preserves the exact 0-based 1:1 subsound index inside the paired .fsb bank.
struct Fh2RadioLstEntry {
  int fsb_subsound_index = -1;
  std::string station;
  std::string artist;
  std::string title;
  std::string raw_path;
  bool is_stinger = false;
};

// Parses FH2 `radio_music.lst`, skipping Blank entries while tracking exact 0-based FSB subsound
// indices, mapping station tokens (`r1`..`r6`, `autoshow`, `prerace`, `paintshop`, etc.), and
// formatting clean human-readable `artist` + `title` strings from camelCase/underscore filenames.
std::vector<Fh2RadioLstEntry> parse_fh2_radio_music_lst(std::string_view lst_text);

// Parses FH2 `radio_vo_en.lst` for DJ station ident stingers and Ben/Ashley VO cues.
std::vector<Fh2RadioLstEntry> parse_fh2_radio_vo_lst(std::string_view lst_text);

// Drives a temporary LiveMultiTitleMixer configured with `profile`, optional
// `engine_bank`, and optional pre-decoded stereo `music_pcm`, writing a stereo
// 16-bit PCM WAV file and optionally populating `out_stats`.
bool render_wav_capture(const std::filesystem::path& wav_path,
                        const AudioTitleProfile& profile,
                        std::span<const LiveAudioTelemetry> frames,
                        double frame_dt_s,
                        std::shared_ptr<const EngineSampleBank> engine_bank = nullptr,
                        std::shared_ptr<const std::vector<float>> music_pcm = nullptr,
                        int music_rate = 48000,
                        int sample_rate = 48000,
                        MultiTitleAudioStats* out_stats = nullptr,
                        std::string* error = nullptr);

class LiveMultiTitleMixer {
 public:
  static constexpr uint32_t kFevVersionFm3 = 0x3700u;
  static constexpr uint32_t kFevVersionFh2 = 0x4000u;
  static constexpr float kMasterPeakLimit = 0.98f;
  static constexpr float kVoDuckGainLinear = 0.39810717f;  // -8.0 dB

  LiveMultiTitleMixer();
  ~LiveMultiTitleMixer();

  LiveMultiTitleMixer(const LiveMultiTitleMixer&) = delete;
  LiveMultiTitleMixer& operator=(const LiveMultiTitleMixer&) = delete;

  // Configures per-title acoustic calibration and output sample rate.
  // Safe to call before starting audio or live while rendering.
  void configure(const AudioTitleProfile& profile, int sample_rate = 48000);
  // Load once before the device starts. Keep UI/music separate from the frozen driving bed.
  void configure_pause_mix(const MixSnapshotDef* paused) {
    vehicle_pause_.configure(paused, Category::kFocusCar, 0.0f);
    effects_pause_.configure(paused, Category::kTire, 0.0f);
    music_pause_.configure(paused, Category::kGameMusic, 1.0f);
    set_gameplay_paused(false);
  }
  void set_gameplay_paused(bool paused) { gameplay_paused_.store(paused, std::memory_order_relaxed); }
  void set_fev_version(uint32_t fev_version);
  uint32_t fev_version() const;
  int sample_rate() const;

  // Lock-free telemetry handoff safe from main thread while RT callback runs.
  void set_telemetry(const LiveAudioTelemetry& tel);

  void set_master_volume(float vol);
  float master_volume() const;
  void set_music_volume(float vol);
  float music_volume() const;
  void set_engine_volume(float vol) {
    const bool finite = (vol == vol) && ((vol - vol) == 0.0f);
    const float v = finite ? (vol < 0.0f ? 0.0f : (vol > 2.0f ? 2.0f : vol)) : 1.0f;
    engine_volume_.store(v, std::memory_order_relaxed);
  }
  float engine_volume() const { return engine_volume_.load(std::memory_order_relaxed); }
  void set_sfx_volume(float vol) {
    const bool finite = (vol == vol) && ((vol - vol) == 0.0f);
    const float v = finite ? (vol < 0.0f ? 0.0f : (vol > 2.0f ? 2.0f : vol)) : 1.0f;
    sfx_volume_.store(v, std::memory_order_relaxed);
  }
  float sfx_volume() const { return sfx_volume_.load(std::memory_order_relaxed); }
  void set_muted(bool muted);
  bool muted() const;

  // Atomically swaps the active pre-decoded stereo float32 music buffer using
  // a hazard-pinned slot table (zero allocations and zero mutex blocking on RT).
  void set_music_pcm(std::shared_ptr<const std::vector<float>> interleaved_stereo,
                     int src_rate,
                     std::string title,
                     std::string station);

  // Atomically swaps the active real per-car engine sample bank using a
  // hazard-pinned slot table (zero allocations and zero mutex blocking on RT).
  void set_engine_sample_bank(std::shared_ptr<const EngineSampleBank> bank);
  bool using_real_engine_samples() const;
  std::string active_engine_bank_name() const;

  // Smoothly ducks music by -8 dB for `duration_sec` and exposes `active_subtitle()` for HUD.
  void trigger_vo_duck(float duration_sec, std::string subtitle);
  std::string active_subtitle() const;
  std::string current_music_title() const;
  std::string current_music_station() const;

  // Lock-free one-shot transient triggers.
  void trigger_gearshift_pop();
  void trigger_collision_thud(float strength);

  // Real-time zero-allocation, zero-mutex stereo float32 render callback.
  void render_interleaved_f32(float* out_stereo, size_t frames);

  LiveMixerStats stats() const;

 private:
  // Only the callback advances these ramps. User gain settings survive pause and resume.
  struct PauseGain {
    float target, fade_in = 0.0f, fade_out = 0.0f;
    float gain = 1.0f;
    void configure(const MixSnapshotDef* paused, Category category, float fallback) {
      const auto entry = paused ? paused->categories[static_cast<size_t>(category)] : SnapshotEntry{};
      target = entry.active ? entry.dest_volume : fallback;
      fade_in = entry.fade_time;
      fade_out = entry.return_fade_time;
      gain = 1.0f;
    }
    float advance(bool paused, float dt) {
      const float end = paused ? target : 1.0f;
      const float duration = paused ? fade_in : fade_out;
      if (gain == end || duration <= 0.0f) return gain = end;
      const float step = dt * (1.0f - target) / duration;
      gain += paused ? -step : step;
      if (gain < target || gain > 1.0f) gain = end;
      return gain;
    }
  };
  PauseGain vehicle_pause_{0.0f}, effects_pause_{0.0f}, music_pause_{1.0f};
  std::atomic<bool> gameplay_paused_{false};

  struct ProfileParams {
    int sample_rate = 48000;
    uint32_t fev_version = kFevVersionFh2;
    float engine_intake_gain = 1.0f;
    float engine_exhaust_gain = 1.0f;
    float gearbox_whine_gain = 0.15f;
    float tyre_screech_threshold = 0.22f;
    float tyre_screech_gain = 0.65f;
    float curb_rumble_gain = 0.70f;
    float cockpit_reverb_wet = 0.18f;
    float pit_lane_ambience_gain = 0.0f;
    bool uses_loose_xma_music = false;
  };

  struct MusicSlot {
    std::shared_ptr<const std::vector<float>> owner;  // main-thread ownership only
    const float* data = nullptr;
    size_t frames = 0;
    int src_rate = 48000;
    uint64_t generation = 0;
  };

  struct EngineBankSlot {
    std::shared_ptr<const EngineSampleBank> owner;  // main-thread ownership only
    const EngineSampleBank* bank = nullptr;
    uint64_t generation = 0;
  };

  static constexpr int kMusicSlots = 8;
  static constexpr int kEngineBankSlots = 8;

  // Lock-free parameter handoff (main -> RT).
  TripleBuffer<ProfileParams> profile_buf_;
  TripleBuffer<LiveAudioTelemetry> telemetry_buf_;
  std::atomic<int> configured_sample_rate_{48000};
  std::atomic<uint32_t> configured_fev_version_{kFevVersionFh2};
  std::atomic<float> master_volume_{1.0f};
  std::atomic<float> music_volume_{0.42f};
  std::atomic<float> engine_volume_{1.0f};
  std::atomic<float> sfx_volume_{1.0f};
  std::atomic<bool> muted_{false};

  // Hazard-pinned lock-free music slot table.
  std::array<MusicSlot, kMusicSlots> music_slots_{};
  std::atomic<int> active_music_slot_{-1};
  std::atomic<int> rt_pinned_slot_{-1};
  uint64_t music_gen_counter_ = 0;
  std::mutex music_writer_mu_;  // main-thread writer serialization only (NEVER touched on RT)

  // Hazard-pinned lock-free real engine sample bank slot table.
  std::array<EngineBankSlot, kEngineBankSlots> engine_bank_slots_{};
  std::atomic<int> active_engine_bank_slot_{-1};
  std::atomic<int> rt_pinned_engine_slot_{-1};
  uint64_t engine_bank_gen_counter_ = 0;
  std::mutex engine_bank_writer_mu_;  // main-thread writer serialization only (NEVER touched on RT)

  // VO ducking & subtitles.
  std::atomic<uint32_t> vo_duck_seq_{0};
  std::atomic<float> vo_duck_duration_sec_{0.0f};
  std::atomic<bool> vo_duck_active_{false};
  mutable std::mutex meta_mu_;  // main-thread metadata only (NEVER touched on RT)
  std::string vo_subtitle_;
  std::string music_title_;
  std::string music_station_;
  std::string active_engine_bank_name_;

  // Transient triggers (main -> RT).
  std::atomic<uint32_t> gearshift_pop_seq_{0};
  std::atomic<uint32_t> collision_seq_{0};
  std::atomic<float> collision_pending_strength_{0.0f};

  // Published RT telemetry stats (RT -> main).
  std::atomic<uint64_t> stat_frames_rendered_{0};
  std::atomic<float> stat_peak_abs_{0.0f};
  std::atomic<float> stat_rms_{0.0f};
  std::atomic<bool> stat_music_playing_{false};
  std::atomic<bool> stat_using_real_engine_samples_{false};

  // RT-thread-only DSP state (never touched outside render_interleaved_f32).
  ProfileParams rt_profile_{};
  LiveAudioTelemetry rt_tel_{};
  double smooth_rpm_ = 900.0;
  double smooth_throttle_ = 0.0;
  double smooth_speed_ = 0.0;
  double smooth_slip_ = 0.0;
  float smooth_aero_ = 0.0f;
  float smooth_offroad_ = 0.0f;
  float smooth_traffic_passby_ = 0.0f;
  float smooth_traffic_doppler_ = 0.0f;
  float smooth_engine_on_ = 1.0f;
  int prev_gear_ = 1;
  double prev_collision_impulse_ = 0.0;
  double prev_raw_throttle_ = 0.0;

  double phase_eng_ = 0.0;
  double phase_intake_ = 0.0;
  double phase_whine_ = 0.0;
  double phase_limiter_ = 0.0;
  double phase_tyre_ = 0.0;
  double phase_curb_ = 0.0;
  double phase_aero_ = 0.0;
  double phase_thud_ = 0.0;
  double phase_gravel_ = 0.0;
  double phase_traffic_ = 0.0;

  float exhaust_lp_ = 0.0f;
  float coast_lp_ = 0.0f;
  float tyre_bp_y1_ = 0.0f;
  float tyre_bp_y2_ = 0.0f;
  float wind_lp1_ = 0.0f;
  float wind_lp2_ = 0.0f;
  float pop_lp_ = 0.0f;
  float thud_lp_ = 0.0f;
  float gravel_lp_l_ = 0.0f;
  float gravel_lp_r_ = 0.0f;
  float gravel_hi_l_ = 0.0f;
  float gravel_hi_r_ = 0.0f;
  float pebble_l_ = 0.0f;
  float pebble_r_ = 0.0f;
  float chassis_lp_ = 0.0f;
  float traffic_bp_y1_ = 0.0f;
  float traffic_bp_y2_ = 0.0f;
  float reverb_l_ = 0.0f;
  float reverb_r_ = 0.0f;

  float pop_env_ = 0.0f;
  float thud_env_ = 0.0f;
  float thud_strength_ = 0.0f;
  float current_duck_ = 1.0f;
  uint64_t vo_duck_remaining_samples_ = 0;

  uint32_t rt_vo_duck_seq_ = 0;
  uint32_t rt_pop_seq_ = 0;
  uint32_t rt_collision_seq_ = 0;
  uint64_t rt_music_gen_ = 0;
  double music_cursor_ = 0.0;

  // RT-thread-only real engine sample bank playback state.
  uint64_t rt_engine_bank_gen_ = 0;
  double on_phase_[2] = {0.0, 0.0};
  int on_loop_idx_[2] = {-1, -1};
  double off_phase_[2] = {0.0, 0.0};
  int off_loop_idx_[2] = {-1, -1};
  bool gearshift_sample_active_ = false;
  double gearshift_sample_cursor_ = 0.0;
  bool turbo_sample_active_ = false;
  double turbo_sample_cursor_ = 0.0;
  double tyre_sample_cursor_ = 0.0;

  uint32_t rng_state_ = 0x2468ACE1u;
};

}  // namespace audio
