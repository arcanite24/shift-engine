// Multi-title audio directors & per-title acoustic calibration profiles
// (ARCH-30, ARCH-31, ARCH-32):
// - AudioTitleProfile: FH1, FH2, FM3, FM4, and demo_arcade engine/tyre/curb/cockpit profiles.
// - IMusicDirector / MultiTitleMusicDirector: unified radio/soundtrack scheduler supporting
//   both MP3 radio streams (FH1/FH2) and standalone RIFF/WAVE loose .xma tracks (FM3/FM4).
// - IVoDirector / MultiTitleVoDirector: priority-queued voiceover & narration director with
//   mixer ducking targets, locale fallback chains, and live subtitle callbacks.
// - Procedural + decoded-music stereo WAV synthesizer for headless multi-title audio capture.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace audio {

// Per-title acoustic calibration (ARCH-31).
struct AudioTitleProfile {
  std::string game_id;
  std::string label;
  float engine_intake_gain = 1.0f;
  float engine_exhaust_gain = 1.0f;
  float gearbox_whine_gain = 0.15f;     // higher on FM3/FM4 sequential raceboxes
  float tyre_screech_threshold = 0.22f; // slip magnitude threshold
  float tyre_screech_gain = 0.65f;
  float curb_rumble_gain = 0.70f;
  float cockpit_reverb_wet = 0.18f;
  float pit_lane_ambience_gain = 0.0f;  // >0 on circuit titles (FM3/FM4)
  float music_default_gain = 0.35f;
  float vo_duck_gain = 0.35f;           // music gain multiplier when VO is active
  bool uses_loose_xma_music = false;    // true on FM3/FM4
  std::string default_soundtrack_label;
  std::vector<std::string> default_stations;
};

// Returns the acoustic calibration profile for a registered game id.
AudioTitleProfile audio_profile_for_game(std::string_view game_id);

// ---------------------------------------------------------------------------
// ARCH-30: Unified Music & Radio Scheduler (MP3 radio + loose XMA soundtrack)
// ---------------------------------------------------------------------------
struct MusicTrackEntry {
  std::string id;
  std::string title;
  std::string artist;
  std::string station;  // e.g. "Horizon Pulse", "FM3 Soundtrack"
  std::string vfs_path;
  bool is_loose_xma = false;
  bool is_intro_cue = false;
};

class IMusicDirector {
 public:
  virtual ~IMusicDirector() = default;
  virtual void clear_playlist() = 0;
  virtual void add_track(const MusicTrackEntry& track) = 0;
  virtual size_t track_count() const = 0;
  virtual int current_track_index() const = 0;
  virtual std::string current_track_title() const = 0;
  virtual bool select_track(int index) = 0;
  virtual bool next_track() = 0;
  virtual void set_volume(float linear_gain) = 0;
  virtual void set_duck_gain(float duck_mult) = 0;
  virtual void set_paused(bool paused) = 0;
  virtual bool is_paused() const = 0;
  // Mixes `frames` interleaved stereo float32 samples into `stereo_out` (additive).
  virtual void mix_into(float* stereo_out, size_t frames, int sample_rate) = 0;
};

class MultiTitleMusicDirector final : public IMusicDirector {
 public:
  using LazyDecodeFn =
      std::function<bool(const MusicTrackEntry& meta, std::vector<float>& out_pcm, int& out_channels, int& out_rate)>;

  MultiTitleMusicDirector() = default;

  void clear_playlist() override;
  void set_lazy_decoder(LazyDecodeFn fn) { lazy_decoder_ = std::move(fn); }
  void set_allow_decode_in_mix(bool allow) { allow_decode_in_mix_ = allow; }
  bool ensure_track_decoded(int index);
  int resolve_track_index(std::string_view track_key, int track_index) const;
  int resolve_next_track_index() const;
  bool is_track_intro_cue(int index) const;
  bool prepare_track_decode(int index, MusicTrackEntry& out_meta, LazyDecodeFn& out_decoder) const;
  bool install_decoded_pcm(int index, std::vector<float> interleaved_pcm, int channels, int sample_rate);
  void mark_decode_attempted(int index);
  bool select_resolved_at_no_decode(int index, uint32_t position_ms);
  void add_track(const MusicTrackEntry& track) override;
  // Loads decoded PCM directly for track `index` (or appends a new track if index < 0).
  bool load_pcm_track(const MusicTrackEntry& track, std::vector<float> interleaved_pcm, int channels, int sample_rate);
  // Decodes a standalone RIFF/WAVE loose .xma buffer (FM3/FM4) via in-process XMA2 decoder
  // and appends it to the playlist.
  bool load_loose_xma_track(const MusicTrackEntry& track, std::span<const uint8_t> xma_bytes,
                            std::string* error = nullptr);
  // Loads a standalone loose .xma file from disk and appends it to the playlist.
  bool load_loose_xma_file(const MusicTrackEntry& track, const std::filesystem::path& path,
                           std::string* error = nullptr);

  size_t track_count() const override { return tracks_.size(); }
  int current_track_index() const override { return current_index_; }
  std::string current_track_title() const override;
  bool select_track(int index) override;
  bool select_track_at(std::string_view track_key, int track_index, uint32_t position_ms);
  double play_cursor_seconds() const;
  bool next_track() override;
  void set_volume(float linear_gain) override;
  void set_duck_gain(float duck_mult) override;
  void set_paused(bool paused) override { paused_ = paused; }
  bool is_paused() const override { return paused_; }
  void mix_into(float* stereo_out, size_t frames, int sample_rate) override;

  size_t decoded_track_frames(int index) const;
  int decoded_track_rate(int index) const;

 private:
  struct LoadedTrack {
    MusicTrackEntry meta;
    std::vector<float> stereo_pcm;  // interleaved L/R
    int sample_rate = 48000;
    bool decode_attempted = false;
  };
  std::vector<LoadedTrack> tracks_;
  LazyDecodeFn lazy_decoder_;
  int current_index_ = -1;
  double play_cursor_frames_ = 0.0;
  float volume_ = 0.38f;
  float target_duck_ = 1.0f;
  float current_duck_ = 1.0f;
  bool paused_ = false;
  bool allow_decode_in_mix_ = true;
};

// ---------------------------------------------------------------------------
// ARCH-32: Generalized Voiceover & Narration Pipeline (IVoDirector)
// ---------------------------------------------------------------------------
enum class VoPriority : uint8_t {
  kAmbient = 0,
  kNavigation = 1,      // FH1/FH2 sat-nav / ANNA
  kCodriver = 2,        // FH1 Rally co-driver calls
  kCareerCritical = 3,  // FM3 career / FM4 Autovista / FH2 Ben & Ashley
};

struct VoCueRequest {
  std::string cue_id;
  std::string speaker;
  std::string locale = "en";
  std::string subtitle_text;
  VoPriority priority = VoPriority::kNavigation;
  double duration_s = 2.0;
  float duck_music_gain = 0.32f;
};

struct VoSubtitleEvent {
  std::string cue_id;
  std::string speaker;
  std::string locale;
  std::string text;
  double remaining_s = 0.0;
};

class IVoDirector {
 public:
  virtual ~IVoDirector() = default;
  virtual void set_preferred_locale(std::string locale) = 0;
  virtual const std::string& preferred_locale() const = 0;
  virtual void register_localized_line(std::string_view cue_id, std::string_view locale, std::string_view text) = 0;
  virtual std::string resolve_line(std::string_view cue_id, std::string_view fallback_text) const = 0;
  virtual bool enqueue(const VoCueRequest& req) = 0;
  virtual void step(double dt_s) = 0;
  virtual bool is_speaking() const = 0;
  virtual float current_music_duck_gain() const = 0;
  virtual const VoSubtitleEvent* active_subtitle() const = 0;
  virtual void set_subtitle_callback(std::function<void(const VoSubtitleEvent&)> cb) = 0;
};

class MultiTitleVoDirector final : public IVoDirector {
 public:
  void set_preferred_locale(std::string locale) override;
  const std::string& preferred_locale() const override { return locale_; }
  void register_localized_line(std::string_view cue_id, std::string_view locale, std::string_view text) override;
  std::string resolve_line(std::string_view cue_id, std::string_view fallback_text) const override;
  bool enqueue(const VoCueRequest& req) override;
  void step(double dt_s) override;
  bool is_speaking() const override { return active_; }
  float current_music_duck_gain() const override { return duck_gain_; }
  const VoSubtitleEvent* active_subtitle() const override { return active_ ? &active_sub_ : nullptr; }
  void set_subtitle_callback(std::function<void(const VoSubtitleEvent&)> cb) override { subtitle_cb_ = std::move(cb); }

 private:
  struct LocalizedEntry {
    std::string cue_id;
    std::string locale;
    std::string text;
  };
  void start_cue(const VoCueRequest& req);

  std::string locale_ = "en";
  std::vector<LocalizedEntry> localized_lines_;
  std::vector<VoCueRequest> queue_;
  VoCueRequest active_req_{};
  VoSubtitleEvent active_sub_{};
  bool active_ = false;
  double remaining_s_ = 0.0;
  float duck_gain_ = 1.0f;
  std::function<void(const VoSubtitleEvent&)> subtitle_cb_;
};

// ---------------------------------------------------------------------------
// Headless Multi-Title Driving Audio Stem Capture (Engine + Tyre + Music WAV)
// ---------------------------------------------------------------------------
struct DrivingAudioFrame {
  double rpm = 1000.0;
  double redline_rpm = 7500.0;
  double throttle = 0.0;
  double speed_mps = 0.0;
  double slip_mag = 0.0;
  double curb_intensity = 0.0;
  int gear = 1;
};

struct MultiTitleAudioStats {
  size_t total_frames = 0;
  int sample_rate = 48000;
  double rms_left = 0.0;
  double rms_right = 0.0;
  double peak_abs = 0.0;
  bool music_mixed = false;
};

// Synthesizes a stereo 48 kHz 16-bit PCM WAV file from recorded driving telemetry frames,
// calibrated by `profile`, optionally mixing in an active `IMusicDirector` (e.g. FM3 loose .xma).
bool render_multi_title_driving_wav(const std::filesystem::path& out_wav, const AudioTitleProfile& profile,
                                    std::span<const DrivingAudioFrame> telemetry_frames, double frame_dt_s,
                                    IMusicDirector* music = nullptr, int sample_rate = 48000,
                                    MultiTitleAudioStats* stats_out = nullptr, std::string* error = nullptr);

}  // namespace audio
