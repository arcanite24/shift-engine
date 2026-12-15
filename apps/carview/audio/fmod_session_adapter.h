// Shared title-agnostic live FMOD session audio adapter binding
// audio::FmodSessionEngine into VfsAudioHost's SDL callback, native Radio/VO/SatNav
// hooks, and deterministic headless/FTUE WAV tap.
#pragma once

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "audio/fmod_session_engine.h"
#include "drive/vehicle.h"
#include "traffic/gps.h"

namespace shift::catalog {
class IRacingCatalog;
}
namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

struct AudioConfig;
class VfsAudioHost;

// Shared retail GPS prompt -> SatNavCue resolver used by all open-world ForzaTech titles.
bool satnav_cue_for_gps_event(const traffic::GpsPromptEvent& gev, audio::SatNavCue& out_cue) noexcept;
const char* route_vo_trigger_for_dest_kind(traffic::GpsDestKind kind) noexcept;

class FmodSessionAdapter {
 public:
  FmodSessionAdapter() = default;
  ~FmodSessionAdapter();

  FmodSessionAdapter(const FmodSessionAdapter&) = delete;
  FmodSessionAdapter& operator=(const FmodSessionAdapter&) = delete;

  bool attach(VfsAudioHost* host, const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& disc_root,
              const std::filesystem::path& cache_dir, const audio::AudioTitleDescriptor& desc,
              const std::string& car_media, const audio::CarAudioUpgrades& upgrades, double idle_rpm,
              double redline_rpm, const drive::Vec3& spawn_pos, bool wait_for_sfx_decode, std::string* note = nullptr);

  void attach_tap_only(VfsAudioHost* host, const std::filesystem::path& wav_path, double max_seconds = 60.0);
  void enable_pcm_tap(const std::filesystem::path& wav_path, double max_seconds = 60.0, bool include_preroll = false);
  bool flush_pcm_tap(std::string* summary = nullptr);

  bool swap_car(const std::string& car_media, const audio::CarAudioUpgrades& upgrades, double idle_rpm,
                double redline_rpm, std::string* note = nullptr);
  void push_vehicle(const drive::Vehicle& vehicle, bool muted = false);
  void push_other_cars(std::span<const audio::OtherCarAudio> cars);

  void sync_music_pcm(std::shared_ptr<const std::vector<float>> stereo_pcm, int src_rate);
  bool play_radio_vo_subsound(uint32_t subsound_idx, float gain = 0.90f);
  void set_music_gain(float gain);
  void apply_audio_config(const AudioConfig& cfg, bool host_muted = false);
  void set_snapshot_mode(audio::AudioSnapshotMode mode);
  void set_biome_hint(audio::AmbienceBiome biome);

  void trigger_ui(audio::UiCue cue);
  void play_ui_event(std::string_view play_name, std::string_view scene = {}, float gain = 1.0f);
  void trigger_freeroam_stinger(audio::FreeroamStinger kind);
  void trigger_vo(std::string_view trigger_id, bool interrupt = false, int variant = -1);
  void trigger_satnav(audio::SatNavCue cue);
  void trigger_gps_prompt(const traffic::GpsPromptEvent& gev);
  void radio_trigger_immediate(std::string_view gameplay_event);
  void radio_trigger_special(std::string_view gameplay_event);
  void radio_trigger_festival_update(std::string_view gameplay_event);

  void step_offline_frames(size_t frames);
  void sync_rewind_tape_cue(int rewind_mode, uint32_t rewind_step_seq);

  bool active() const { return engine_ && engine_->active(); }
  audio::FmodSessionEngine* engine() { return engine_.get(); }
  const audio::FmodSessionEngine* engine() const { return engine_.get(); }
  void detach();

 private:
  static bool external_render_trampoline(void* ctx, float* out_stereo, size_t frames);
  static void pcm_tap_trampoline(void* ctx, const float* stereo, size_t frames);

  VfsAudioHost* host_ = nullptr;
  std::unique_ptr<audio::FmodSessionEngine> engine_;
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

struct SessionAudioFrameMixParams {
  audio::AudioSnapshotMode snapshot_mode = audio::AudioSnapshotMode::kFreeRoam;
  audio::AmbienceBiome biome = audio::AmbienceBiome::kTown;
  int race_mode = 0;
  int stinger_stage = 0;
  int rewind_mode = 0;  // 0=normal, 1=scrubbing, 2=paused preview
  uint32_t rewind_step_seq = 0u;
  double time_of_day_hour = 12.0;
  bool radio_off = true;
  bool host_muted = false;
};

void apply_session_frame_audio_mix(FmodSessionAdapter& adapter, const AudioConfig& cfg, const drive::Vehicle& v,
                                   const SessionAudioFrameMixParams& p);

FmodSessionAdapter* active_fmod_audio_adapter();

void configure_session_audio_adapter(FmodSessionAdapter& adapter, VfsAudioHost& audio_host,
                                     const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& game_root,
                                     const std::filesystem::path& sound_dir,
                                     const std::filesystem::path& audio_tap_path, std::string_view game_id,
                                     std::string_view badge, const std::string& car_media,
                                     const audio::CarAudioUpgrades& upgrades, const drive::Vehicle* player_vehicle,
                                     bool headless, bool start_muted);

bool load_session_car_engine_audio(FmodSessionAdapter& adapter, VfsAudioHost& audio_host,
                                   const shift::catalog::IRacingCatalog* catalog, std::string_view media_name,
                                   double idle_rpm, double redline_rpm, const audio::CarAudioUpgrades& upgrades);

void shutdown_session_audio_adapter(FmodSessionAdapter& adapter, VfsAudioHost& audio_host, std::string_view badge,
                                    const std::filesystem::path& audit_out_path = {});

}  // namespace carview
