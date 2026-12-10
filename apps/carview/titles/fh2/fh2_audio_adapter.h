// FH2 live audio engine adapter binding Fh2LiveAudioEngine into VfsAudioHost's
// callback and deterministic headless/FTUE WAV tap.
#pragma once

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "audio/live_multi_title_mixer.h"
#include "drive/vehicle.h"
#include "games/fh2/fh2_live_audio_engine.h"

namespace shift::catalog {
class IRacingCatalog;
}

namespace carview {

struct AudioConfig;
class VfsAudioHost;

class Fh2LiveAudioAdapter {
 public:
  Fh2LiveAudioAdapter() = default;
  ~Fh2LiveAudioAdapter();

  Fh2LiveAudioAdapter(const Fh2LiveAudioAdapter&) = delete;
  Fh2LiveAudioAdapter& operator=(const Fh2LiveAudioAdapter&) = delete;

  bool attach_fh2(VfsAudioHost* host, const std::filesystem::path& disc_root, const std::filesystem::path& cache_dir,
                  const std::string& car_media, const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades,
                  double idle_rpm, double redline_rpm, const drive::Vec3& spawn_pos, bool wait_for_sfx_decode,
                  std::string* note = nullptr);
  void attach_tap_only(VfsAudioHost* host, const std::filesystem::path& wav_path, double max_seconds = 60.0);
  void enable_pcm_tap(const std::filesystem::path& wav_path, double max_seconds = 60.0, bool include_preroll = false);
  bool flush_pcm_tap(std::string* summary = nullptr);
  bool swap_car(const std::string& car_media, const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades, double idle_rpm,
                double redline_rpm, std::string* note = nullptr);
  void push_vehicle(const drive::Vehicle& vehicle, bool muted = false, bool /*vo_ducking*/ = false) {
    if (engine_ && engine_->active()) engine_->set_muted(muted), engine_->push_vehicle(vehicle);
  }
  void sync_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate);
  bool play_radio_vo_subsound(uint32_t subsound_idx, float gain = 0.90f);
  void set_music_gain(float gain);
  void apply_audio_config(const AudioConfig& cfg, bool host_muted = false);
  void set_snapshot_mode(shift::games::fh2::Fh2AudioSnapshotMode mode);
  void trigger_ui(audio::UiCue cue);
  void set_biome_hint(shift::games::fh2::Fh2AmbienceBiome biome);
  void trigger_freeroam_stinger(shift::games::fh2::Fh2FreeroamStinger kind);
  void step_offline_frames(size_t frames);
  void sync_rewind_tape_cue(int rewind_mode, uint32_t rewind_step_seq);

  bool fh2_active() const { return engine_ && engine_->active(); }
  shift::games::fh2::Fh2LiveAudioEngine* engine() { return engine_.get(); }
  void detach();

 private:
  static bool external_render_trampoline(void* ctx, float* out_stereo, size_t frames);
  static void pcm_tap_trampoline(void* ctx, const float* stereo, size_t frames);

  VfsAudioHost* host_ = nullptr;
  std::unique_ptr<shift::games::fh2::Fh2LiveAudioEngine> engine_;
  std::filesystem::path generic_tap_path_;
  std::vector<float> generic_tap_pcm_;
  size_t generic_tap_cap_frames_ = 0u;
  std::atomic<size_t> generic_tap_frames_{0u};
  std::atomic<bool> generic_tap_enabled_{false};
  std::vector<float> offline_scratch_;
  bool radio_dj_enabled_ = true;
  int last_rewind_mode_ = 0;
  uint32_t last_rewind_step_seq_ = 0u;
};

struct Fh2AudioFrameMixParams {
  shift::games::fh2::Fh2AudioSnapshotMode snapshot_mode = shift::games::fh2::Fh2AudioSnapshotMode::kFreeRoam;
  shift::games::fh2::Fh2AmbienceBiome biome = shift::games::fh2::Fh2AmbienceBiome::kTown;
  int race_mode = 0;
  int stinger_stage = 0;
  int rewind_mode = 0;  // 0=normal, 1=scrubbing, 2=paused preview
  uint32_t rewind_step_seq = 0u;
  bool radio_off = true;
  bool host_muted = false;
  bool vo_ducking = false;
};

shift::games::fh2::Fh2AmbienceBiome resolve_fh2_audio_biome(bool in_workshop,
                                                            shift::games::fh2::Fh2AudioSnapshotMode snap,
                                                            std::string_view hub_name);

void apply_fh2_frame_audio_mix(Fh2LiveAudioAdapter& adapter, const AudioConfig& cfg, const drive::Vehicle& v,
                               const Fh2AudioFrameMixParams& p);

Fh2LiveAudioAdapter* active_fh2_audio_adapter();

void configure_vfs_audio_adapter(Fh2LiveAudioAdapter& adapter, VfsAudioHost& audio_host,
                                 const std::filesystem::path& game_root, const std::filesystem::path& sound_dir,
                                 const std::filesystem::path& audio_tap_path, std::string_view game_id,
                                 std::string_view badge, const std::string& car_media,
                                 const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades,
                                 const drive::Vehicle* player_vehicle, bool headless, bool start_muted);

bool load_vfs_car_engine_audio(Fh2LiveAudioAdapter& adapter, VfsAudioHost& audio_host,
                               const shift::catalog::IRacingCatalog* catalog, std::string_view media_name,
                               double idle_rpm, double redline_rpm,
                               const shift::games::fh2::Fh2ActiveCarUpgrades& upgrades);

void shutdown_vfs_audio_adapter(Fh2LiveAudioAdapter& adapter, VfsAudioHost& audio_host, std::string_view badge,
                                const std::filesystem::path& audit_out_path = {});

}  // namespace carview
