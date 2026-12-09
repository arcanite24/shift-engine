// Unified real-time Forza Horizon 2 (4D530AA4) audio engine backed by Shift's
// shared libs/audio stack (AudioEngine, EnginePlayer + 5.1 Focus DSP, SfxEngine
// FEV1/FSB4 banks, AudioMixerSnapshots.xml SnapshotMatrix, GlobalDSPConfig.xml
// Rewind EQ, and Anthem Southern Europe reverb/quad ambience).
//
// Used identically by both the live SDL3 audio callback and deterministic
// headless/FTUE captures via the lock-free PCM tap so P6 parity scores the
// exact stereo PCM sent to the speakers.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "audio/audio_engine.h"
#include "audio/bake.h"
#include "audio/world_acoustics.h"
#include "drive/vehicle.h"
#include "games/fh2/fh2_profile_export.h"

namespace shift::games::fh2 {

enum class Fh2FreeroamStinger : uint8_t {
  kNone = 0,
  kBoardSmash = 1,
  kSpeedTrapFlash = 2,
  kSpeedTrapPb = 3,
  kPerkUnlock = 4,
  kFastTravel = 5,
  kRewindTapeStart = 6,
  kSpeedZoneEnter = 7,
  kH2hStart = 8,
  kH2hVictory = 9,
  kH2hDefeat = 10,
};

// Gameplay snapshot states mapped directly to AudioMixerSnapshots.xml.
enum class Fh2AudioSnapshotMode : uint8_t {
  kFreeRoam = 0,
  kRace,
  kUiExterior,
  kUiInterior,
  kLoading,
  kPaused,
  kRewind,
  kVideo,
};

// Biome quad ambience beds decoded from AMB_Quads_Stream.fsb.
enum class Fh2AmbienceBiome : uint8_t {
  kTown = 0,
  kFestival,
  kSeashore,
  kWorkshopFestival,
  kCount,
};

const char* fh2_snapshot_name(Fh2AudioSnapshotMode mode) noexcept;
float fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode mode) noexcept;
float fh2_snapshot_game_music_gain(Fh2AudioSnapshotMode mode) noexcept;
float fh2_quad_ambience_speed_atten(float speed_mph) noexcept;
bool fh2_stinger_to_ui_cue(Fh2FreeroamStinger kind, audio::UiCue& out_cue) noexcept;

class Fh2LiveAudioEngine {
 public:
  static constexpr int kSampleRate = 48000;
  static constexpr double kEngineMaster = 0.60;
  static constexpr int kPrerollFrames = 1440;  // ~30.0 ms @ 48 kHz
  static constexpr float kQuadAmbienceMixGain = 0.055f;

  Fh2LiveAudioEngine();
  ~Fh2LiveAudioEngine();

  Fh2LiveAudioEngine(const Fh2LiveAudioEngine&) = delete;
  Fh2LiveAudioEngine& operator=(const Fh2LiveAudioEngine&) = delete;

  // Initializes the full FH2 retail audio stack for `car_media`.
  // Set `wait_for_sfx_decode = true` for deterministic headless captures.
  bool open(const std::filesystem::path& disc_root, const std::filesystem::path& cache_dir,
            const std::string& car_media, const Fh2ActiveCarUpgrades& upgrades, double idle_rpm, double redline_rpm,
            const drive::Vec3& spawn_pos, bool wait_for_sfx_decode, std::string* note = nullptr);

  // Hot-swaps the active engine sound bank when switching cars in gameplay/garage.
  bool swap_car(const std::string& car_media, const Fh2ActiveCarUpgrades& upgrades, double idle_rpm, double redline_rpm,
                std::string* note = nullptr);

  // Main-thread lock-free telemetry push from full drive::Vehicle.
  void push_vehicle(const drive::Vehicle& vehicle);

  void set_muted(bool muted) { muted_.store(muted, std::memory_order_release); }
  bool muted() const { return muted_.load(std::memory_order_acquire); }
  bool active() const { return active_.load(std::memory_order_acquire); }
  std::string active_car_media() const { return active_car_media_; }

  // Attaches a pre-decoded stereo radio music PCM buffer for live mixing (lock-free handoff).
  void set_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate);
  void set_master_gain(float gain);
  float master_gain() const { return master_gain_.load(std::memory_order_relaxed); }
  void set_engine_gain(float gain);
  float engine_gain() const { return engine_gain_.load(std::memory_order_relaxed); }
  void set_sfx_gain(float gain);
  float sfx_gain() const { return sfx_gain_.load(std::memory_order_relaxed); }
  void set_music_gain(float gain);
  float music_gain() const { return music_gain_.load(std::memory_order_relaxed); }
  void set_music_duck_gain(float duck_gain) {
    music_duck_gain_.store(std::clamp(duck_gain, 0.0f, 1.0f), std::memory_order_release);
  }

  // Real AudioMixerSnapshots.xml state switching + GlobalDSPConfig.xml Rewind EQ.
  void set_snapshot_mode(Fh2AudioSnapshotMode mode);
  Fh2AudioSnapshotMode snapshot_mode() const {
    return static_cast<Fh2AudioSnapshotMode>(snapshot_mode_.load(std::memory_order_acquire));
  }
  void set_biome_hint(Fh2AmbienceBiome biome) {
    if (static_cast<size_t>(biome) < kBiomeCount) biome_.store(static_cast<uint8_t>(biome), std::memory_order_release);
  }
  Fh2AmbienceBiome biome_hint() const { return static_cast<Fh2AmbienceBiome>(biome_.load(std::memory_order_acquire)); }
  void set_rewinding(bool active) { rewinding_.store(active, std::memory_order_release); }
  void set_race_audio_state(int mode, int countdown_stage);

  // Real retail FMOD .fev/.fsb UI cues via SfxEngine / UiAudioCatalog.
  void trigger_ui(audio::UiCue cue);
  void play_ui_event(std::string_view play_name, std::string_view scene = {}, float gain = 1.0f);
  void trigger_freeroam_stinger(Fh2FreeroamStinger kind);
  uint32_t ui_trigger_count() const { return ui_trigger_count_.load(std::memory_order_acquire); }
  audio::UiCue last_ui_cue() const { return static_cast<audio::UiCue>(last_ui_cue_.load(std::memory_order_acquire)); }
  void set_fmv_audio(audio::AudioEngine::FmvAudioFn fn, void* ctx) { engine_.set_fmv_audio(fn, ctx); }

  // Pre-allocates a lock-free PCM tap buffer so render_stereo_block records live speaker output.
  void enable_pcm_tap(const std::filesystem::path& wav_path, double max_seconds = 60.0, bool include_preroll = false);
  bool pcm_tap_enabled() const { return tap_enabled_.load(std::memory_order_acquire); }
  size_t pcm_tap_frames_recorded() const { return tap_write_frames_.load(std::memory_order_acquire); }
  bool flush_pcm_tap(std::string* summary = nullptr);

  // Real-time, zero-allocation stereo float32 block renderer called directly by
  // SDL3's audio callback and by deterministic headless/FTUE loops.
  void render_stereo_block(float* out_interleaved, size_t frames);

  void shutdown();

  // Direct read-only access to the underlying AudioEngine for unit tests.
  const audio::AudioEngine& audio_engine() const { return engine_; }
  audio::AudioEngine& audio_engine() { return engine_; }

 private:
  struct MusicSlot {
    std::shared_ptr<const std::vector<float>> owner;
    const float* data = nullptr;
    size_t frames = 0;
    int src_rate = kSampleRate;
  };
  static constexpr size_t kMusicSlots = 8u;
  static constexpr size_t kBiomeCount = static_cast<size_t>(Fh2AmbienceBiome::kCount);

  void load_anthem_acoustics(const std::filesystem::path& disc_root, const std::filesystem::path& cache_dir,
                             const drive::Vec3& spawn_pos);
  bool load_engine_player(const std::string& car_media, const Fh2ActiveCarUpgrades& upgrades, double idle_rpm,
                          double redline_rpm, std::string* note);
  audio::EnginePlayer::Update build_engine_update(const drive::Vehicle& v) const;
  audio::VehicleAudioState build_vehicle_state(const drive::Vehicle& v, const audio::EnginePlayer::Update& u) const;
  void install_music_pcm_locked(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate);
  void mix_quad_ambience(float* out_interleaved, size_t frames);
  void mix_radio_music(float* out_interleaved, size_t frames);
  void record_tap_frames(const float* stereo, size_t frames);

  audio::AudioEngine engine_{kSampleRate};
  audio::WorldAcousticsData acoustics_{};
  std::shared_ptr<const audio::UiAudioCatalog> ui_catalog_;
  std::filesystem::path disc_root_;
  std::filesystem::path cache_dir_;
  std::shared_ptr<audio::BakedSound> baked_;
  Fh2ActiveCarUpgrades upgrades_{};
  audio::EnginePlayer* engine_ptr_ = nullptr;

  std::mutex control_mu_;
  std::string active_car_media_;
  int prev_gear_ = 1;
  std::atomic<bool> active_{false};
  std::atomic<bool> muted_{false};
  std::atomic<float> last_speed_mph_{0.0f};
  std::atomic<float> master_gain_{1.0f};
  std::atomic<float> engine_gain_{1.0f};
  std::atomic<float> sfx_gain_{1.0f};
  std::atomic<float> music_gain_{0.0f};
  std::atomic<float> music_duck_gain_{1.0f};

  std::atomic<uint8_t> snapshot_mode_{static_cast<uint8_t>(Fh2AudioSnapshotMode::kFreeRoam)};
  Fh2AudioSnapshotMode last_snapshot_mode_ = Fh2AudioSnapshotMode::kFreeRoam;
  std::atomic<uint8_t> biome_{static_cast<uint8_t>(Fh2AmbienceBiome::kTown)};
  std::atomic<bool> rewinding_{false};
  int last_countdown_stage_ = 0;
  std::atomic<uint32_t> ui_trigger_count_{0u};
  std::atomic<uint8_t> last_ui_cue_{static_cast<uint8_t>(audio::UiCue::kAccept)};

  std::array<std::vector<float>, kBiomeCount> quad_amb_beds_{};
  size_t quad_amb_cursor_ = 0u;
  float quad_amb_gain_smooth_ = 0.0f;
  std::array<float, 2> quad_hpf_x_{0.0f, 0.0f}, quad_hpf_y_{0.0f, 0.0f};

  std::array<MusicSlot, kMusicSlots> music_slots_{};
  std::atomic<int> active_music_slot_{-1};
  int next_music_slot_ = 0;
  int rt_music_slot_ = -1;
  double rt_music_cursor_ = 0.0;

  std::filesystem::path tap_wav_path_;
  std::vector<float> tap_pcm_;
  size_t tap_capacity_frames_ = 0u;
  std::atomic<size_t> tap_write_frames_{0u};
  std::atomic<bool> tap_enabled_{false};
  bool tap_trim_preroll_ = false;
};

bool write_fh2_pcm16_stereo_wav(const std::filesystem::path& path, int rate, const float* stereo, size_t frames);

}  // namespace shift::games::fh2
