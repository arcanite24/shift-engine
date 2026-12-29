// Shared title-agnostic real-time ForzaTech FMOD session audio engine backed by
// libs/audio (AudioEngine, EnginePlayer + 5.1 Focus DSP, SfxEngine FEV1/FSB4,
// native Radio + RadioPlayer DJ/idents, VoPlayer, SatNavVoPlayer, SnapshotMatrix,
// GlobalDSPConfig, and WorldAcoustics) over either VirtualFileSystem or a disc root.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "audio/audio_engine.h"
#include "audio/audio_title_descriptor.h"
#include "audio/bake.h"
#include "audio/snapshot_routing.h"
#include "audio/vfs_audio_bridge.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace audio {
class MultiTitleMusicDirector;

struct SessionWheelFrame {
  float slip_ratio = 0.0f;
  float slip_angle = 0.0f;
  float slip_combined = 0.0f;
  float wheel_rpm = 0.0f;
  float load = 0.0f;
  float bottom_out_force = 0.0f;
  float susp_vel = 0.0f;
  uint8_t surface_group = 0;
  int16_t surface_index = 0;
  char surface_name[32] = {};
};

struct SessionVehicleFrame {
  std::array<float, 3> position{};
  std::array<float, 3> velocity{};
  std::array<float, 3> right{1.0f, 0.0f, 0.0f};
  std::array<float, 3> forward{0.0f, 0.0f, 1.0f};
  double rpm = 850.0;
  double idle_rpm = 850.0;
  double redline_rpm = 7500.0;
  double throttle = 0.0;
  double shaped_throttle = 0.0;
  double engine_torque = 0.0;
  double full_torque = 0.0;
  double closed_torque = 0.0;
  double speed_mps = 0.0;
  double gear_ratio = 0.0;
  double clutch = 1.0;
  int gear = 1;
  bool shifting = false;
  bool manual_clutch_assist = false;
  bool has_turbo = false;
  bool has_supercharger = false;
  float turbo_psi = 0.0f;
  float turbo_norm_rpm = 0.0f;
  bool bov_open = false;
  float supercharger_norm_rpm = 0.0f;
  bool sc_is_centrifugal = false;
  float top_speed_mph = 215.0f;
  uint8_t camera_view = 0;  // 0=Follow, 1=Cockpit, 2=Hood, 3=Bumper
  bool in_race = false;
  bool is_electric = false;
  float engine_damage = 0.0f;
  float drivetrain_damage = 0.0f;
  float active_aero_deploy = 0.0f;
  std::array<float, 3> camera_position{};
  std::array<float, 3> camera_right{1.0f, 0.0f, 0.0f};
  std::array<float, 3> camera_forward{0.0f, 0.0f, 1.0f};
  bool has_camera_pose = false;
  std::array<SessionWheelFrame, 4> wheels{};
};

class FmodSessionEngine {
 public:
  static constexpr int kSampleRate = 48000;
  static constexpr double kEngineMaster = 0.60;
  // Matches AudioHost::kEngineMaster calibrated for FH1 BS.1770-4 5.1 loudness parity.
  static constexpr double kFh1EngineMaster = 1.20;
  static constexpr int kPrerollFrames = 1440;  // ~30.0 ms @ 48 kHz
  static constexpr float kQuadAmbienceMixGain = 0.055f;

  FmodSessionEngine();
  ~FmodSessionEngine();
  FmodSessionEngine(const FmodSessionEngine&) = delete;
  FmodSessionEngine& operator=(const FmodSessionEngine&) = delete;

  bool open(const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& disc_root,
            const std::filesystem::path& cache_dir, const AudioTitleDescriptor& desc, const std::string& car_media,
            const CarAudioUpgrades& upgrades, double idle_rpm, double redline_rpm,
            const std::array<float, 3>& spawn_pos, bool wait_for_sfx_decode, std::string* note = nullptr);

  bool swap_car(const std::string& car_media, const CarAudioUpgrades& upgrades, double idle_rpm, double redline_rpm,
                std::string* note = nullptr);
  bool set_world(std::string_view world_name, std::string_view ribbon_name, const std::array<float, 3>& spawn_pos);
  bool set_other_car_engine(uint32_t car_id, const std::string& car_media, double idle_rpm, double redline_rpm);

  void push_vehicle_frame(const SessionVehicleFrame& frame);
  void push_other_cars(std::span<const OtherCarAudio> cars);
  void push_showcase(const ShowcaseAudioState& showcase);
  void trigger_firework(float dist_m, float pan_lr, float gain = 1.0f);
  void set_live_pa_emitter(bool active, const std::array<float, 3>& pos, float min_dist, float max_dist);
  bool has_live_pa_emitter() const { return live_pa_active_.load(std::memory_order_acquire); }
  double engine_base_master_for_test() const { return engine_base_master(); }
  static std::array<float, 2> compute_non_matrix_tyre_collision_gains(const RetailMixLevels& levels);

  void set_muted(bool muted) { muted_.store(muted, std::memory_order_release); }
  bool muted() const { return muted_.load(std::memory_order_acquire); }
  bool active() const { return active_.load(std::memory_order_acquire); }
  bool has_native_radio() const { return radio_ != nullptr; }
  bool has_soundtrack() const { return soundtrack_track_count() > 0u; }
  size_t soundtrack_track_count() const;
  int fm3_music_layer() const { return fm3_music_layer_; }
  bool has_vo_player() const { return has_vo_; }
  bool has_satnav() const { return has_satnav_; }
  std::string active_car_media() const { return active_car_media_; }

  // Native retail RadioSystem.xml + Radio_Music.fsb + Radio_VO_EN.fsb controls.
  void radio_press(int dir);
  void radio_select(int station, bool user_change = false);
  bool radio_select_track(int station, std::string_view track_key, int track_index, uint32_t position_ms,
                          bool user_change = false);
  void set_radio_off(bool off);
  bool is_radio_off() const;
  void set_radio_dj_enabled(bool on);
  void set_radio_time_of_day(double hour);
  void radio_trigger_immediate(std::string_view gameplay_event);
  void radio_trigger_special(std::string_view gameplay_event);
  void radio_trigger_festival_update(std::string_view gameplay_event);
  std::string now_playing_label() const;
  struct RadioHudInfo {
    int station_idx = -1;
    bool off = true;
    bool is_press = false;
    float popup_alpha = 0.0f;
    std::string station_name;
    std::string track_title;
    std::string track_artist;
  };
  RadioHudInfo radio_hud_info() const;

  // Game VO (DialogueScript_*.xml + VO_*_Stream.fsb) & SatNav (SatNav_*.fev/.fsb).
  void trigger_vo(std::string_view trigger_id, bool interrupt = false, int variant = -1);
  void trigger_satnav(SatNavCue cue);
  void set_satnav_enabled(bool on);
  std::string active_vo_subtitle() const;

  // External loose-track music (titles without RadioSystem.xml) & direct Radio VO subsound.
  void set_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate);
  void set_soundtrack_director(std::unique_ptr<MultiTitleMusicDirector> dir);
  bool play_radio_vo_subsound(uint32_t subsound_idx, float gain = 0.90f);
  void stop_radio_vo();

  void set_master_gain(float gain);
  float master_gain() const { return master_gain_.load(std::memory_order_relaxed); }
  void set_engine_gain(float gain);
  float engine_gain() const { return engine_gain_.load(std::memory_order_relaxed); }
  void set_mix_bus_gain(Bus bus, float gain);
  void set_music_gain(float gain);
  float music_gain() const { return music_gain_.load(std::memory_order_relaxed); }
  void set_snapshot_mode(AudioSnapshotMode mode);
  void set_full_dynamic_range(bool on);
  void set_homespace_mode(int mode);
  AudioSnapshotMode snapshot_mode() const {
    return static_cast<AudioSnapshotMode>(snapshot_mode_.load(std::memory_order_acquire));
  }
  void set_biome_hint(AmbienceBiome biome) {
    if (static_cast<size_t>(biome) < kBiomeCount) biome_.store(static_cast<uint8_t>(biome), std::memory_order_release);
  }
  AmbienceBiome biome_hint() const { return static_cast<AmbienceBiome>(biome_.load(std::memory_order_acquire)); }
  void set_rewinding(bool active) { rewinding_.store(active, std::memory_order_release); }
  void set_race_audio_state(int mode, int countdown_stage, UiRaceKind kind = UiRaceKind::kFestival,
                            double sequence_s = -1.0);
  void trigger_ui(UiCue cue);
  void play_ui_event(std::string_view play_name, std::string_view scene = {}, float gain = 1.0f);
  void trigger_freeroam_stinger(FreeroamStinger kind);
  uint32_t ui_trigger_count() const { return ui_trigger_count_.load(std::memory_order_acquire); }
  UiCue last_ui_cue() const { return static_cast<UiCue>(last_ui_cue_.load(std::memory_order_acquire)); }
  void set_fmv_audio(AudioEngine::FmvAudioFn fn, void* ctx) { engine_.set_fmv_audio(fn, ctx); }

  void enable_pcm_tap(const std::filesystem::path& wav_path, double max_seconds = 60.0, bool include_preroll = false);
  bool pcm_tap_enabled() const { return tap_enabled_.load(std::memory_order_acquire); }
  size_t pcm_tap_frames_recorded() const { return tap_write_frames_.load(std::memory_order_acquire); }
  bool flush_pcm_tap(std::string* summary = nullptr);
  void render_stereo_block(float* out_interleaved, size_t frames);
  void shutdown();

  void set_ambience_state(float in_race, float pre_race, float cockpit, float excitement) {
    last_pre_race_ambience_ = pre_race;
    last_crowd_excitement_ = excitement;
    engine_.set_ambience_state(in_race, pre_race, cockpit, excitement);
  }
  const AudioEngine& audio_engine() const { return engine_; }
  AudioEngine& audio_engine() { return engine_; }
  const WorldAcousticsData& acoustics() const { return acoustics_; }
  const AudioTitleDescriptor& descriptor() const { return desc_; }
  CarAudioUpgrades resolve_car_upgrades(std::string_view car_media, const CarAudioUpgrades& requested) const;
  size_t stock_audio_level_count() const { return stock_audio_levels_.size(); }

 private:
  struct StockAudioLevelEntry {
    std::string media;
    int intake_level = 0;
    int exhaust_level = 0;
    int cam_level = 0;
  };
  struct RadioPcm {
    std::shared_ptr<const std::vector<float>> samples;
    int rate = kSampleRate;
    double cursor = 0.0;
  };
  static constexpr size_t kBiomeCount = static_cast<size_t>(AmbienceBiome::kCount);

  void init_native_radio_and_vo(bool wait_for_sfx_decode);
  void apply_initial_mix_bus_gains();
  bool load_radio_with_lst_fallback(std::string_view lang);
  void init_fh2_location_radio_emitters(RadioPlayer& rp) const;
  bool load_fm3_soundtrack(std::string_view world_name);
  void load_fm3_ribbon_acoustics();
  void load_stock_audio_levels();
  void load_world_acoustics(const std::filesystem::path& root, const std::filesystem::path& cache_dir,
                            const std::array<float, 3>& spawn_pos);
  bool load_engine_player(const std::string& car_media, const CarAudioUpgrades& upgrades, double idle_rpm,
                          double redline_rpm, std::string* note);
  EnginePlayer::Update build_engine_update(const SessionVehicleFrame& f) const;
  VehicleAudioState build_vehicle_state(const SessionVehicleFrame& f, const EnginePlayer::Update& u) const;
  void flush_pending_telemetry_locked();
  bool mix_quad_ambience(float* out_interleaved, size_t frames);
  bool mix_radio_music(float* out_interleaved, size_t frames);
  bool mix_soundtrack_music(float* out_interleaved, size_t frames);
  bool mix_radio_vo(float* out_interleaved, size_t frames);
  void record_tap_frames(const float* stereo, size_t frames);
  std::string format_station_display_name(std::string_view raw_name) const;
  double engine_base_master() const {
    return (desc_.game_id == "fh1" || desc_.game_id == "fh2") ? kFh1EngineMaster : kEngineMaster;
  }

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  ShowcaseAudioState showcase_{};
  std::unique_ptr<ScopedVfsAudioMount> vfs_mount_;
  AudioTitleDescriptor desc_{};
  RadioData radio_data_;
  std::unique_ptr<Radio> radio_;
  RadioPlayer* radio_player_ptr_ = nullptr;
  std::atomic<bool> live_pa_active_{false};
  std::unique_ptr<MultiTitleMusicDirector> soundtrack_;
  int fm3_music_layer_ = 0;
  int off_station_idx_ = -1;
  int last_music_station_ = 0;
  bool has_vo_ = false;
  bool has_satnav_ = false;
  bool last_radio_dj_ = true;
  bool last_satnav_enabled_ = true;
  bool last_radio_off_ = false;

  mutable AudioEngine engine_{kSampleRate};
  WorldAcousticsData acoustics_{};
  std::shared_ptr<const UiAudioCatalog> ui_catalog_;
  std::filesystem::path root_, disc_root_, cache_dir_;
  std::shared_ptr<BakedSound> baked_;
  CarAudioUpgrades upgrades_{};
  std::vector<StockAudioLevelEntry> stock_audio_levels_;
  EnginePlayer* engine_ptr_ = nullptr;
  mutable std::mutex control_mu_, render_mu_, telemetry_mu_;
  SessionVehicleFrame pending_vehicle_{};
  AcousticsSample pending_acoustics_{};
  std::array<OtherCarAudio, VehicleAudioState::kMaxOtherCars> pending_other_cars_{};
  ShowcaseAudioState pending_showcase_{};
  std::atomic<bool> pending_vehicle_dirty_{false}, pending_other_cars_dirty_{false}, pending_showcase_dirty_{false};
  std::string active_car_media_;
  int prev_gear_ = 1, last_race_mode_ = 0, last_countdown_stage_ = 0, homespace_mode_ = 0;
  float last_pre_race_ambience_ = 0.0f, last_crowd_excitement_ = 0.25f;
  std::chrono::steady_clock::time_point countdown_started_{};
  std::atomic<bool> active_{false}, muted_{false}, rewinding_{false};
  std::atomic<float> last_speed_mph_{0.0f}, master_gain_{1.0f}, engine_gain_{1.0f}, music_gain_{0.0f};
  std::atomic<uint8_t> snapshot_mode_{static_cast<uint8_t>(AudioSnapshotMode::kFreeRoam)};
  AudioSnapshotMode last_snapshot_mode_ = AudioSnapshotMode::kFreeRoam;
  std::atomic<uint8_t> biome_{static_cast<uint8_t>(AmbienceBiome::kTown)};
  std::atomic<uint32_t> ui_trigger_count_{0u};
  std::atomic<uint8_t> last_ui_cue_{static_cast<uint8_t>(UiCue::kAccept)};
  std::array<std::vector<float>, kBiomeCount> quad_amb_beds_{};
  std::array<OtherCarAudio, VehicleAudioState::kMaxOtherCars> other_cars_{};
  size_t quad_amb_cursor_ = 0u;
  float quad_amb_gain_smooth_ = 0.0f;
  RetailMixLevels mix_levels_;
  float radio_duck_ = 1.0f;
  RadioPcm music_, radio_vo_;
  bool radio_vo_playing_ = false;
  float vo_gain_ = 0.90f;
  std::filesystem::path tap_wav_path_;
  std::vector<float> tap_pcm_;
  size_t tap_capacity_frames_ = 0u;
  std::atomic<size_t> tap_write_frames_{0u};
  std::atomic<bool> tap_enabled_{false};
  bool tap_trim_preroll_ = false;
};

}  // namespace audio
