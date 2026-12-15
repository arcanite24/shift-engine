// Unified VFS-backed SDL3 live audio host for all Shift Engine titles.
// Discovers radio/soundtrack streams (loose XMA, MP3, or FSB4 radio banks) and
// car engine banks from the layered VFS, with lock-free hooks for per-title
// live engines (e.g. FH2), FMV stereo PCM, and WAV tap capture.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "engine_bank_scorer.h"

#ifndef SHIFT_VFS_AUDIO_PLAYBACK_ONLY
#include <SDL3/SDL.h>

#include "audio/fsb4.h"
#include "audio/live_multi_title_mixer.h"
#include "audio/pcm_tap_clock.h"
#include "shift/vfs/vfs.h"
#endif

namespace carview {

namespace detail {

inline double bounded_audio_frame_dt(double dt) {
  return std::isfinite(dt) && dt > 0.0 ? std::min(dt, 0.25) : 0.0;
}

template <typename TryTrack>
bool visit_radio_tracks(size_t count, size_t first, bool reverse, TryTrack try_track) {
  for (size_t offset = 0; offset < count; ++offset) {
    const size_t i = (first + (reverse ? count - offset : offset)) % count;
    if (try_track(i)) return true;
  }
  return false;
}

// Reset alongside the PCM swap, with the SDL callback excluded.
class RadioPlaybackClock {
 public:
  void reset(size_t source_frames, int source_rate, int output_rate) {
    const size_t frames =
        source_rate > 0 ? static_cast<size_t>(std::ceil(double(source_frames) * output_rate / source_rate)) : 0u;
    remaining_.store(frames, std::memory_order_relaxed);
  }
  void advance(size_t frames) {
    const size_t remaining = remaining_.load(std::memory_order_relaxed);
    remaining_.store(remaining - std::min(remaining, frames), std::memory_order_relaxed);
  }
  bool finished() const { return remaining_.load(std::memory_order_relaxed) == 0u; }

 private:
  std::atomic<size_t> remaining_{0u};
};

}  // namespace detail

// The mixer test target links shift_audio without SDL or the VFS.
#ifndef SHIFT_VFS_AUDIO_PLAYBACK_ONLY
class AsyncRadioDecoder;

class VfsAudioHost {
 public:
  static constexpr int kSampleRate = 48000;

  using FmvAudioFn = void (*)(void* ctx, float* out_stereo, int frames);
  using ExternalRenderFn = bool (*)(void* ctx, float* out_stereo, size_t frames);
  using PcmTapFn = void (*)(void* ctx, const float* stereo, size_t frames);
  using RadioPcmObserverFn = std::function<void(std::shared_ptr<const std::vector<float>>, int)>;
  struct NativeRadioHooks {
    std::function<void(int)> press_station;
    std::function<void(bool)> set_off;
    std::function<bool()> is_off;
    std::function<std::string()> now_playing;
    std::function<std::string()> active_vo;
  };

  VfsAudioHost();
  ~VfsAudioHost();

  VfsAudioHost(const VfsAudioHost&) = delete;
  VfsAudioHost& operator=(const VfsAudioHost&) = delete;

  bool init(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id, bool start_muted, bool headless,
            std::string* error = nullptr, bool start_radio_off = false);
  void update(const audio::LiveAudioTelemetry& tel, float dt);

  bool load_car_engine_bank(std::string_view car_media_name, double redline_rpm = 7500.0, int cylinder_count = 0,
                            char aspiration_code = 'N', bool is_rotary = false);
  bool using_real_xma_engine() const;
  std::string active_engine_bank_name() const;
  size_t loaded_engine_loops() const;
  bool render_wav_capture(const std::filesystem::path& wav_path, std::span<const audio::LiveAudioTelemetry> frames,
                          double frame_dt_s, audio::MultiTitleAudioStats* out_stats = nullptr,
                          std::string* error = nullptr);

  void next_station();
  void prev_station();
  void set_radio_off(bool off);
  bool radio_off() const { return native_radio_.is_off ? native_radio_.is_off() : radio_off_; }
  void next_track();
  void prev_track();
  void toggle_mute();
  void set_master_volume(float vol);
  void set_music_volume(float vol);
  void set_engine_volume(float vol);
  void set_sfx_volume(float vol);
  void set_muted(bool muted);

  bool muted() const;
  bool device_active() const;
  std::string now_playing_label() const;
  std::string active_vo_subtitle() const;
  size_t discovered_track_count() const;

  audio::LiveMultiTitleMixer& mixer() { return mixer_; }
  const audio::LiveMultiTitleMixer& mixer() const { return mixer_; }
  audio::MultiTitleVoDirector& vo_director() { return vo_director_; }
  const audio::AudioTitleProfile& profile() const { return profile_; }

  void set_fmv_audio(FmvAudioFn fn, void* ctx);
  void set_gameplay_audio_suppressed(bool suppressed);
  std::string_view mixer_snapshots() const { return mixer_snapshots_; }
  void set_external_renderer(ExternalRenderFn fn, void* ctx);
  void set_pcm_tap(PcmTapFn fn, void* ctx);
  // Call after disabling the PCM tap.
  bool write_pcm_tap_clock(const std::filesystem::path& wav, size_t frames) const {
    return pcm_tap_clock_.write(wav, frames);
  }
  void set_radio_pcm_observer(RadioPcmObserverFn fn);
  void set_radio_vo_observer(std::function<void(uint32_t)> fn) { radio_vo_observer_.swap(fn); }
  void set_native_radio_hooks(NativeRadioHooks hooks);

  void shutdown();

 private:
  enum class TrackFormat : uint8_t {
    kNone = 0,
    kLooseXma,
    kMp3,
    kFsb4Subsound,
    kBankMetadata,
  };

  struct DiscoveredTrack {
    audio::MusicTrackEntry meta;
    TrackFormat format = TrackFormat::kNone;
    int fsb_subsound_index = -1;
    bool decode_attempted = false;
    std::shared_ptr<const std::vector<float>> decoded_pcm;
    int decoded_rate = kSampleRate;
  };

  static void SDLCALL sdl_audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                                         int total_amount);

  void discover_music_tracks(const shift::vfs::VirtualFileSystem& vfs);
  void discover_loose_xma_tracks(const shift::vfs::VirtualFileSystem& vfs);
  void discover_radio_bank_tracks(const shift::vfs::VirtualFileSystem& vfs);
  void activate_track(size_t index);
  void play_station_from(size_t first, bool reverse = false);
  void drain_async_radio_decode();
  bool publish_radio_pcm(const DiscoveredTrack* track, std::string_view station);
  void ensure_track_decoded(DiscoveredTrack& track);
  bool ensure_radio_fsb_headers_loaded(std::string_view fsb_vpath);
  void enqueue_station_switch_vo(std::string_view station);
  void switch_station_delta(int delta);

  audio::AudioTitleProfile profile_{};
  audio::LiveMultiTitleMixer mixer_;
  audio::MultiTitleMusicDirector music_director_;
  audio::MultiTitleVoDirector vo_director_;

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::string mixer_snapshots_;
  SDL_AudioStream* stream_ = nullptr;
  bool sdl_audio_inited_by_us_ = false;
  bool device_active_ = false;
  bool headless_ = true;

  std::vector<DiscoveredTrack> tracks_;
  std::vector<std::string> stations_;
  size_t current_track_index_ = 0;
  size_t current_station_index_ = 0;
  bool radio_off_ = false;
  bool radio_track_active_ = false;
  detail::RadioPlaybackClock radio_clock_;

  int prev_gear_ = 1;
  double prev_collision_ = 0.0;
  std::string last_vo_cue_id_;

  std::shared_ptr<const audio::EngineSampleBank> engine_bank_;
  size_t loaded_engine_loops_ = 0;

  std::string cached_radio_fsb_vpath_;
  uint64_t cached_radio_fsb_size_ = 0;
  std::vector<audio::FsbSample> cached_radio_fsb_samples_;
  bool radio_fsb_headers_loaded_ = false;
  std::vector<audio::Fh2RadioLstEntry> radio_vo_cues_;
  size_t radio_vo_rr_cursor_ = 0;
  NativeRadioHooks native_radio_{};

  std::atomic<FmvAudioFn> fmv_audio_fn_{nullptr};
  std::atomic<void*> fmv_audio_ctx_{nullptr};
  std::atomic<bool> gameplay_audio_suppressed_{false};
  std::atomic<ExternalRenderFn> external_render_fn_{nullptr};
  std::atomic<void*> external_render_ctx_{nullptr};
  audio::PcmTapClock pcm_tap_clock_;
  PcmTapFn pcm_tap_fn_ = nullptr;
  void* pcm_tap_ctx_ = nullptr;
  RadioPcmObserverFn radio_pcm_observer_;
  std::function<void(uint32_t)> radio_vo_observer_;
  std::unique_ptr<AsyncRadioDecoder> radio_decoder_;
  bool async_radio_reverse_ = false;
};
#endif

}  // namespace carview
