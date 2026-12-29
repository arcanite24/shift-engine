#include "audio/multi_title_audio.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>

#include "audio/xma_decode.h"

namespace audio {
namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

void write_u16_le(std::ofstream& f, uint16_t v) {
  uint8_t b[2] = {static_cast<uint8_t>(v & 0xFFu), static_cast<uint8_t>((v >> 8) & 0xFFu)};
  f.write(reinterpret_cast<const char*>(b), 2);
}

void write_u32_le(std::ofstream& f, uint32_t v) {
  uint8_t b[4] = {
      static_cast<uint8_t>(v & 0xFFu),
      static_cast<uint8_t>((v >> 8) & 0xFFu),
      static_cast<uint8_t>((v >> 16) & 0xFFu),
      static_cast<uint8_t>((v >> 24) & 0xFFu),
  };
  f.write(reinterpret_cast<const char*>(b), 4);
}

}  // namespace

AudioTitleProfile audio_profile_for_game(std::string_view game_id) {
  const std::string id = lower_ascii(game_id);
  AudioTitleProfile p{};
  if (id == "fm3") {
    p.game_id = "fm3";
    p.label = "Forza Motorsport 3 (Circuit Acoustics)";
    p.engine_intake_gain = 1.10f;
    p.engine_exhaust_gain = 1.15f;
    p.gearbox_whine_gain = 0.28f;
    p.tyre_screech_threshold = 0.16f;
    p.tyre_screech_gain = 0.78f;
    p.curb_rumble_gain = 0.90f;
    p.cockpit_reverb_wet = 0.26f;
    p.pit_lane_ambience_gain = 0.35f;
    p.music_default_gain = 0.34f;
    p.vo_duck_gain = 0.30f;
    p.uses_loose_xma_music = true;
    p.default_soundtrack_label = "FM3 Soundtrack";
    p.default_stations = {"FM3 Soundtrack"};
    return p;
  }
  if (id == "fm4") {
    p.game_id = "fm4";
    p.label = "Forza Motorsport 4 (Circuit + Autovista Acoustics)";
    p.engine_intake_gain = 0.60f;  // Retail AudioEngineConfig.xml gains
    p.engine_exhaust_gain = 0.60f;
    p.gearbox_whine_gain = 0.60f;
    p.tyre_screech_threshold = 0.15f;
    p.tyre_screech_gain = 0.50f;
    p.curb_rumble_gain = 0.60f;
    p.cockpit_reverb_wet = 0.28f;
    p.pit_lane_ambience_gain = 0.80f;
    p.music_default_gain = 0.70f;
    p.vo_duck_gain = 0.40f;
    p.uses_loose_xma_music = true;
    p.default_soundtrack_label = "FM4 Soundtrack";
    p.default_stations = {"FM4 Soundtrack"};
    return p;
  }
  if (id == "fh2") {
    p.game_id = "fh2";
    p.label = "Forza Horizon 2 (Southern Europe Open-World)";
    p.engine_intake_gain = 1.02f;
    p.engine_exhaust_gain = 1.08f;
    p.gearbox_whine_gain = 0.14f;
    p.tyre_screech_threshold = 0.22f;
    p.tyre_screech_gain = 0.65f;
    p.curb_rumble_gain = 0.60f;
    p.cockpit_reverb_wet = 0.18f;
    p.pit_lane_ambience_gain = 0.0f;
    p.music_default_gain = 0.42f;
    p.vo_duck_gain = 0.35f;
    p.uses_loose_xma_music = false;
    p.default_stations = {"Horizon Pulse",    "Horizon Bass Arena", "Horizon XS",
                          "Hospital Records", "Ninja Tune",         "Levante FM"};
    return p;
  }
  if (id == "demo_arcade" || id == "arcade") {
    p.game_id = "demo_arcade";
    p.label = "Demo Arcade (Synthetic WAV Synth)";
    p.engine_intake_gain = 0.90f;
    p.engine_exhaust_gain = 1.05f;
    p.gearbox_whine_gain = 0.22f;
    p.tyre_screech_threshold = 0.18f;
    p.tyre_screech_gain = 0.72f;
    p.curb_rumble_gain = 0.55f;
    p.cockpit_reverb_wet = 0.12f;
    p.pit_lane_ambience_gain = 0.0f;
    p.music_default_gain = 0.40f;
    p.vo_duck_gain = 0.40f;
    p.uses_loose_xma_music = false;
    p.default_stations = {"Horizon Pulse", "Horizon Bass Arena", "Horizon Rocks"};
    return p;
  }
  p.game_id = "fh1";
  p.label = "Forza Horizon (Colorado Open-World)";
  p.default_stations = {"Horizon Pulse", "Horizon Bass Arena", "Horizon Rocks"};
  return p;
}

// ---------------------------------------------------------------------------
// MultiTitleMusicDirector
// ---------------------------------------------------------------------------
void MultiTitleMusicDirector::clear_playlist() {
  tracks_.clear();
  current_index_ = -1;
  play_cursor_frames_ = 0.0;
}

void MultiTitleMusicDirector::add_track(const MusicTrackEntry& track) {
  LoadedTrack lt{};
  lt.meta = track;
  tracks_.push_back(std::move(lt));
  if (current_index_ < 0) {
    current_index_ = 0;
    play_cursor_frames_ = 0.0;
  }
}

bool MultiTitleMusicDirector::load_pcm_track(const MusicTrackEntry& track, std::vector<float> interleaved_pcm,
                                             int channels, int sample_rate) {
  if (interleaved_pcm.empty() || channels <= 0 || sample_rate <= 0) return false;
  const size_t frames = interleaved_pcm.size() / static_cast<size_t>(channels);
  if (frames == 0) return false;

  LoadedTrack lt{};
  lt.meta = track;
  lt.sample_rate = sample_rate;
  lt.stereo_pcm.resize(frames * 2);
  if (channels == 1) {
    for (size_t i = 0; i < frames; ++i) {
      lt.stereo_pcm[i * 2] = interleaved_pcm[i];
      lt.stereo_pcm[i * 2 + 1] = interleaved_pcm[i];
    }
  } else {
    for (size_t i = 0; i < frames; ++i) {
      lt.stereo_pcm[i * 2] = interleaved_pcm[i * static_cast<size_t>(channels)];
      lt.stereo_pcm[i * 2 + 1] = interleaved_pcm[i * static_cast<size_t>(channels) + 1];
    }
  }
  tracks_.push_back(std::move(lt));
  if (current_index_ < 0) {
    current_index_ = 0;
    play_cursor_frames_ = 0.0;
  }
  return true;
}

bool MultiTitleMusicDirector::load_loose_xma_track(const MusicTrackEntry& track, std::span<const uint8_t> xma_bytes,
                                                   std::string* error) {
  std::vector<float> pcm;
  int ch = 0, rate = 0;
  if (!decode_loose_xma_interleaved(xma_bytes, pcm, ch, rate, error)) return false;
  MusicTrackEntry copy = track;
  copy.is_loose_xma = true;
  return load_pcm_track(copy, std::move(pcm), ch, rate);
}

bool MultiTitleMusicDirector::load_loose_xma_file(const MusicTrackEntry& track, const std::filesystem::path& path,
                                                  std::string* error) {
  std::vector<float> pcm;
  int ch = 0, rate = 0;
  if (!decode_loose_xma_file(path, pcm, ch, rate, error)) return false;
  MusicTrackEntry copy = track;
  copy.is_loose_xma = true;
  return load_pcm_track(copy, std::move(pcm), ch, rate);
}

std::string MultiTitleMusicDirector::current_track_title() const {
  if (current_index_ < 0 || static_cast<size_t>(current_index_) >= tracks_.size()) return {};
  return tracks_[static_cast<size_t>(current_index_)].meta.title;
}

bool MultiTitleMusicDirector::is_track_intro_cue(int index) const {
  return index >= 0 && static_cast<size_t>(index) < tracks_.size() &&
         tracks_[static_cast<size_t>(index)].meta.is_intro_cue;
}

bool MultiTitleMusicDirector::prepare_track_decode(int index, MusicTrackEntry& out_meta,
                                                   LazyDecodeFn& out_decoder) const {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size() || !lazy_decoder_) return false;
  const auto& tr = tracks_[static_cast<size_t>(index)];
  if (!tr.stereo_pcm.empty() || tr.decode_attempted) return false;
  out_meta = tr.meta;
  out_decoder = lazy_decoder_;
  return true;
}

bool MultiTitleMusicDirector::install_decoded_pcm(int index, std::vector<float> interleaved_pcm, int channels,
                                                  int sample_rate) {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size()) return false;
  auto& tr = tracks_[static_cast<size_t>(index)];
  tr.decode_attempted = true;
  if (interleaved_pcm.empty() || channels <= 0 || sample_rate <= 0) return false;
  const size_t frames = interleaved_pcm.size() / static_cast<size_t>(channels);
  if (frames == 0u) return false;
  tr.sample_rate = sample_rate;
  tr.stereo_pcm.resize(frames * 2u);
  if (channels == 1) {
    for (size_t i = 0; i < frames; ++i) {
      tr.stereo_pcm[i * 2u] = interleaved_pcm[i];
      tr.stereo_pcm[i * 2u + 1u] = interleaved_pcm[i];
    }
  } else {
    for (size_t i = 0; i < frames; ++i) {
      tr.stereo_pcm[i * 2u] = interleaved_pcm[i * static_cast<size_t>(channels)];
      tr.stereo_pcm[i * 2u + 1u] = interleaved_pcm[i * static_cast<size_t>(channels) + 1u];
    }
  }
  return true;
}

void MultiTitleMusicDirector::mark_decode_attempted(int index) {
  if (index >= 0 && static_cast<size_t>(index) < tracks_.size()) {
    tracks_[static_cast<size_t>(index)].decode_attempted = true;
  }
}

bool MultiTitleMusicDirector::ensure_track_decoded(int index) {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size()) return false;
  if (!tracks_[static_cast<size_t>(index)].stereo_pcm.empty()) return true;
  MusicTrackEntry meta{};
  LazyDecodeFn decoder;
  if (!prepare_track_decode(index, meta, decoder)) return false;
  mark_decode_attempted(index);
  std::vector<float> pcm;
  int ch = 0;
  int rate = 0;
  if (!decoder(meta, pcm, ch, rate)) return false;
  return install_decoded_pcm(index, std::move(pcm), ch, rate);
}

int MultiTitleMusicDirector::resolve_track_index(std::string_view track_key, int track_index) const {
  auto stem_lower = [](std::string_view s) {
    const size_t slash = s.find_last_of("\\/");
    if (slash != std::string_view::npos) s = s.substr(slash + 1u);
    const size_t dot = s.find_last_of('.');
    if (dot != std::string_view::npos) s = s.substr(0u, dot);
    return lower_ascii(s);
  };
  int resolved = -1;
  if (!track_key.empty()) {
    const std::string raw_lo = lower_ascii(track_key);
    const std::string stem_lo = stem_lower(track_key);
    // Pass 1: exact track id or .xma stem match (distinguishes *_Intro.xma from main song sharing title).
    for (size_t i = 0; i < tracks_.size(); ++i) {
      const auto& m = tracks_[i].meta;
      if (lower_ascii(m.id) == raw_lo || stem_lower(m.vfs_path) == stem_lo) {
        resolved = int(i);
        break;
      }
    }
    // Pass 2: display title fallback when caller passes a song title rather than an id/stem.
    if (resolved < 0) {
      for (size_t i = 0; i < tracks_.size(); ++i) {
        if (lower_ascii(tracks_[i].meta.title) == raw_lo) {
          resolved = int(i);
          if (!tracks_[i].meta.is_intro_cue) break;
        }
      }
    }
  } else if (track_index >= 0 && static_cast<size_t>(track_index) < tracks_.size()) {
    resolved = track_index;
  }
  return resolved;
}

int MultiTitleMusicDirector::resolve_next_track_index() const {
  if (tracks_.empty()) return -1;
  const int prev = current_index_;
  const int count = static_cast<int>(tracks_.size());
  int next = (prev + 1) % count;
  if (prev >= 0 && prev < count && tracks_[static_cast<size_t>(prev)].meta.is_intro_cue &&
      !tracks_[static_cast<size_t>(next)].meta.is_intro_cue &&
      tracks_[static_cast<size_t>(next)].meta.title == tracks_[static_cast<size_t>(prev)].meta.title && count > 2) {
    next = (next + 1) % count;
  }
  return next;
}

bool MultiTitleMusicDirector::select_resolved_at_no_decode(int index, uint32_t position_ms) {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size()) return false;
  const auto& tr = tracks_[static_cast<size_t>(index)];
  if (tr.stereo_pcm.empty() && lazy_decoder_) return false;
  current_index_ = index;
  const size_t frames = tr.stereo_pcm.size() / 2u;
  const double want = double(position_ms) * 0.001 * double(std::max(1, tr.sample_rate));
  play_cursor_frames_ = (frames > 0u) ? std::clamp(want, 0.0, double(frames - 1u)) : std::max(0.0, want);
  return true;
}

bool MultiTitleMusicDirector::select_track(int index) {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size()) return false;
  if (tracks_[static_cast<size_t>(index)].stereo_pcm.empty() && lazy_decoder_ && !ensure_track_decoded(index)) {
    return false;
  }
  current_index_ = index;
  play_cursor_frames_ = 0.0;
  return true;
}

bool MultiTitleMusicDirector::select_track_at(std::string_view track_key, int track_index, uint32_t position_ms) {
  const int resolved = resolve_track_index(track_key, track_index);
  if (resolved < 0 || !select_track(resolved)) return false;
  return select_resolved_at_no_decode(resolved, position_ms);
}

double MultiTitleMusicDirector::play_cursor_seconds() const {
  if (current_index_ < 0 || static_cast<size_t>(current_index_) >= tracks_.size()) return 0.0;
  return play_cursor_frames_ / double(std::max(1, tracks_[static_cast<size_t>(current_index_)].sample_rate));
}

bool MultiTitleMusicDirector::next_track() {
  const int next = resolve_next_track_index();
  if (next < 0) return false;
  current_index_ = next;
  play_cursor_frames_ = 0.0;
  (void)ensure_track_decoded(current_index_);
  return true;
}

void MultiTitleMusicDirector::set_volume(float linear_gain) { volume_ = std::clamp(linear_gain, 0.0f, 2.0f); }

void MultiTitleMusicDirector::set_duck_gain(float duck_mult) { target_duck_ = std::clamp(duck_mult, 0.0f, 1.0f); }

size_t MultiTitleMusicDirector::decoded_track_frames(int index) const {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size()) return 0;
  return tracks_[static_cast<size_t>(index)].stereo_pcm.size() / 2;
}

int MultiTitleMusicDirector::decoded_track_rate(int index) const {
  if (index < 0 || static_cast<size_t>(index) >= tracks_.size()) return 0;
  return tracks_[static_cast<size_t>(index)].sample_rate;
}

void MultiTitleMusicDirector::mix_into(float* stereo_out, size_t frames, int sample_rate) {
  if (!stereo_out || frames == 0 || sample_rate <= 0 || paused_ || current_index_ < 0 ||
      static_cast<size_t>(current_index_) >= tracks_.size()) {
    return;
  }
  if (allow_decode_in_mix_) (void)ensure_track_decoded(current_index_);
  const auto* tr = &tracks_[static_cast<size_t>(current_index_)];
  size_t src_frames = tr->stereo_pcm.size() / 2;
  if (src_frames == 0 || tr->sample_rate <= 0) return;

  double step = static_cast<double>(tr->sample_rate) / static_cast<double>(sample_rate);
  const float smooth = 1.0f - std::exp(-12.0f / static_cast<float>(sample_rate));

  for (size_t i = 0; i < frames; ++i) {
    current_duck_ += (target_duck_ - current_duck_) * smooth;
    const float gain = volume_ * current_duck_;

    if (play_cursor_frames_ >= static_cast<double>(src_frames)) {
      if (tr->meta.is_intro_cue && static_cast<size_t>(current_index_ + 1) < tracks_.size()) {
        ++current_index_;
        play_cursor_frames_ = 0.0;
        if (allow_decode_in_mix_) (void)ensure_track_decoded(current_index_);
        tr = &tracks_[static_cast<size_t>(current_index_)];
        src_frames = tr->stereo_pcm.size() / 2;
        if (src_frames == 0 || tr->sample_rate <= 0) return;
        step = static_cast<double>(tr->sample_rate) / static_cast<double>(sample_rate);
      } else {
        while (play_cursor_frames_ >= static_cast<double>(src_frames)) {
          play_cursor_frames_ -= static_cast<double>(src_frames);
        }
      }
    }
    const size_t i0 = static_cast<size_t>(play_cursor_frames_);
    const size_t i1 = (i0 + 1) % src_frames;
    const float frac = static_cast<float>(play_cursor_frames_ - static_cast<double>(i0));

    const float l = tr->stereo_pcm[i0 * 2] * (1.0f - frac) + tr->stereo_pcm[i1 * 2] * frac;
    const float r = tr->stereo_pcm[i0 * 2 + 1] * (1.0f - frac) + tr->stereo_pcm[i1 * 2 + 1] * frac;
    stereo_out[i * 2] += l * gain;
    stereo_out[i * 2 + 1] += r * gain;
    play_cursor_frames_ += step;
  }
}

// ---------------------------------------------------------------------------
// MultiTitleVoDirector (ARCH-32)
// ---------------------------------------------------------------------------
void MultiTitleVoDirector::set_preferred_locale(std::string locale) {
  locale_ = lower_ascii(locale);
  if (locale_.empty()) locale_ = "en";
}

void MultiTitleVoDirector::register_localized_line(std::string_view cue_id, std::string_view locale,
                                                   std::string_view text) {
  const std::string cid(cue_id);
  const std::string loc = lower_ascii(locale);
  for (auto& e : localized_lines_) {
    if (e.cue_id == cid && e.locale == loc) {
      e.text = std::string(text);
      return;
    }
  }
  localized_lines_.push_back(LocalizedEntry{cid, loc, std::string(text)});
}

std::string MultiTitleVoDirector::resolve_line(std::string_view cue_id, std::string_view fallback_text) const {
  const std::string cid(cue_id);
  // 1. Exact preferred locale match.
  for (const auto& e : localized_lines_) {
    if (e.cue_id == cid && e.locale == locale_) return e.text;
  }
  // 2. Language-prefix match (e.g. "es-mx" -> "es").
  const size_t dash = locale_.find('-');
  if (dash != std::string::npos) {
    const std::string base = locale_.substr(0, dash);
    for (const auto& e : localized_lines_) {
      if (e.cue_id == cid && e.locale == base) return e.text;
    }
  }
  // 3. English fallback.
  for (const auto& e : localized_lines_) {
    if (e.cue_id == cid && e.locale == "en") return e.text;
  }
  // 4. First available localized line for this cue.
  for (const auto& e : localized_lines_) {
    if (e.cue_id == cid) return e.text;
  }
  return std::string(fallback_text);
}

void MultiTitleVoDirector::start_cue(const VoCueRequest& req) {
  active_req_ = req;
  active_ = true;
  remaining_s_ = std::max(0.05, req.duration_s);
  duck_gain_ = std::clamp(req.duck_music_gain, 0.1f, 1.0f);
  active_sub_.cue_id = req.cue_id;
  active_sub_.speaker = req.speaker;
  active_sub_.locale = locale_;
  active_sub_.text = resolve_line(req.cue_id, req.subtitle_text);
  active_sub_.remaining_s = remaining_s_;
  if (subtitle_cb_) subtitle_cb_(active_sub_);
}

bool MultiTitleVoDirector::enqueue(const VoCueRequest& req) {
  if (req.cue_id.empty()) return false;
  if (!active_) {
    start_cue(req);
    return true;
  }
  if (static_cast<uint8_t>(req.priority) > static_cast<uint8_t>(active_req_.priority)) {
    // Higher-priority narration preempts lower-priority ambient/sat-nav lines immediately.
    start_cue(req);
    return true;
  }
  queue_.push_back(req);
  std::stable_sort(queue_.begin(), queue_.end(), [](const VoCueRequest& a, const VoCueRequest& b) {
    return static_cast<uint8_t>(a.priority) > static_cast<uint8_t>(b.priority);
  });
  return true;
}

void MultiTitleVoDirector::step(double dt_s) {
  if (dt_s <= 0.0) return;
  if (active_) {
    remaining_s_ -= dt_s;
    active_sub_.remaining_s = std::max(0.0, remaining_s_);
    if (remaining_s_ <= 0.0) {
      active_ = false;
      if (!queue_.empty()) {
        VoCueRequest next = queue_.front();
        queue_.erase(queue_.begin());
        start_cue(next);
      } else {
        duck_gain_ = 1.0f;
      }
    }
  } else {
    duck_gain_ = 1.0f;
  }
}

// ---------------------------------------------------------------------------
// Headless Multi-Title Audio Stem WAV Renderer
// ---------------------------------------------------------------------------
bool render_multi_title_driving_wav(const std::filesystem::path& out_wav, const AudioTitleProfile& profile,
                                    std::span<const DrivingAudioFrame> telemetry_frames, double frame_dt_s,
                                    IMusicDirector* music, int sample_rate, MultiTitleAudioStats* stats_out,
                                    std::string* error) {
  if (telemetry_frames.empty() || frame_dt_s <= 0.0 || sample_rate < 8000) {
    if (error) *error = "invalid driving audio capture parameters";
    return false;
  }
  const double total_s = static_cast<double>(telemetry_frames.size()) * frame_dt_s;
  const size_t total_samples = static_cast<size_t>(std::max(1.0, std::round(total_s * sample_rate)));
  std::vector<float> mix(total_samples * 2, 0.0f);

  double phase_f0 = 0.0, phase_f2 = 0.0, phase_whine = 0.0, phase_tyre = 0.0, phase_curb = 0.0;
  uint32_t rng = 0x13579BDFu;
  auto next_noise = [&rng]() -> float {
    rng = rng * 1664525u + 1013904223u;
    return (static_cast<float>((rng >> 8) & 0xFFFFu) / 32767.5f) - 1.0f;
  };

  const double inv_sr = 1.0 / static_cast<double>(sample_rate);
  for (size_t i = 0; i < total_samples; ++i) {
    const double t = static_cast<double>(i) * inv_sr;
    const double fpos = std::clamp(t / frame_dt_s, 0.0, static_cast<double>(telemetry_frames.size() - 1));
    const size_t idx0 = static_cast<size_t>(fpos);
    const size_t idx1 = std::min(telemetry_frames.size() - 1, idx0 + 1);
    const double a = fpos - static_cast<double>(idx0);

    const auto& f0 = telemetry_frames[idx0];
    const auto& f1 = telemetry_frames[idx1];
    const double rpm = std::clamp(f0.rpm * (1.0 - a) + f1.rpm * a, 700.0, 14000.0);
    const double thr = std::clamp(f0.throttle * (1.0 - a) + f1.throttle * a, 0.0, 1.0);
    const double spd = std::max(0.0, f0.speed_mps * (1.0 - a) + f1.speed_mps * a);
    const double slip = std::max(0.0, f0.slip_mag * (1.0 - a) + f1.slip_mag * a);
    const double curb = std::clamp(f0.curb_intensity * (1.0 - a) + f1.curb_intensity * a, 0.0, 1.0);

    // 4-cylinder/6-cylinder firing fundamental + 2nd/3rd harmonics + intake/exhaust balance.
    const double fund_hz = (rpm / 60.0) * 2.0;
    phase_f0 += kTwoPi * fund_hz * inv_sr;
    phase_f2 += kTwoPi * (fund_hz * 1.5) * inv_sr;
    if (phase_f0 > kTwoPi) phase_f0 -= kTwoPi;
    if (phase_f2 > kTwoPi) phase_f2 -= kTwoPi;

    const float load_env = 0.25f + 0.75f * static_cast<float>(thr);
    const float exhaust =
        (0.55f * static_cast<float>(std::sin(phase_f0)) + 0.30f * static_cast<float>(std::sin(phase_f0 * 2.0)) +
         0.15f * static_cast<float>(std::sin(phase_f0 * 3.0))) *
        profile.engine_exhaust_gain * load_env * 0.26f;
    const float intake =
        (0.65f * static_cast<float>(std::sin(phase_f2)) + 0.35f * static_cast<float>(std::sin(phase_f2 * 2.0))) *
        profile.engine_intake_gain * (0.20f + 0.80f * static_cast<float>(thr)) * 0.14f;

    // Straight-cut motorsport transmission whine proportional to speed + load.
    const double whine_hz = 280.0 + spd * 26.0 + rpm * 0.05;
    phase_whine += kTwoPi * whine_hz * inv_sr;
    if (phase_whine > kTwoPi) phase_whine -= kTwoPi;
    const float whine = static_cast<float>(std::sin(phase_whine)) * profile.gearbox_whine_gain *
                        static_cast<float>(std::clamp(spd / 45.0, 0.0, 1.0)) * 0.09f;

    // Tyre slip screech + road noise.
    float tyre = 0.0f;
    if (slip > profile.tyre_screech_threshold && spd > 2.0) {
      const float env = static_cast<float>(std::clamp((slip - profile.tyre_screech_threshold) * 1.8, 0.0, 1.0));
      phase_tyre += kTwoPi * (740.0 + 180.0 * env) * inv_sr;
      if (phase_tyre > kTwoPi) phase_tyre -= kTwoPi;
      tyre = (0.55f * static_cast<float>(std::sin(phase_tyre)) + 0.45f * next_noise()) * env *
             profile.tyre_screech_gain * 0.16f;
    }

    // Curb rumble thump + wind noise.
    phase_curb += kTwoPi * (32.0 + spd * 0.9) * inv_sr;
    if (phase_curb > kTwoPi) phase_curb -= kTwoPi;
    const float curb_sig = static_cast<float>(std::sin(phase_curb)) * static_cast<float>(curb) *
                           profile.curb_rumble_gain * 0.14f;
    const float wind = next_noise() * static_cast<float>(std::clamp(spd / 80.0, 0.0, 1.0)) * 0.035f;

    const float mono = exhaust + intake + whine + tyre + curb_sig + wind;
    // Slight stereo width between intake (L) and exhaust (R).
    mix[i * 2] = mono + intake * 0.15f - exhaust * 0.08f;
    mix[i * 2 + 1] = mono - intake * 0.15f + exhaust * 0.08f;
  }

  bool music_mixed = false;
  if (music && music->track_count() > 0) {
    music->mix_into(mix.data(), total_samples, sample_rate);
    music_mixed = true;
  }

  double sum_l2 = 0.0, sum_r2 = 0.0, peak = 0.0;
  std::vector<int16_t> pcm16(total_samples * 2);
  for (size_t i = 0; i < total_samples; ++i) {
    const float l = std::clamp(std::tanh(mix[i * 2]), -1.0f, 1.0f);
    const float r = std::clamp(std::tanh(mix[i * 2 + 1]), -1.0f, 1.0f);
    sum_l2 += static_cast<double>(l) * static_cast<double>(l);
    sum_r2 += static_cast<double>(r) * static_cast<double>(r);
    peak = std::max(peak, std::max(std::fabs(static_cast<double>(l)), std::fabs(static_cast<double>(r))));
    pcm16[i * 2] = static_cast<int16_t>(std::lrintf(l * 32767.0f));
    pcm16[i * 2 + 1] = static_cast<int16_t>(std::lrintf(r * 32767.0f));
  }

  if (out_wav.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(out_wav.parent_path(), ec);
  }
  std::ofstream f(out_wav, std::ios::binary);
  if (!f) {
    if (error) *error = "failed to open output wav: " + out_wav.string();
    return false;
  }
  const uint32_t data_bytes = static_cast<uint32_t>(pcm16.size() * sizeof(int16_t));
  f.write("RIFF", 4);
  write_u32_le(f, 36u + data_bytes);
  f.write("WAVE", 4);
  f.write("fmt ", 4);
  write_u32_le(f, 16u);
  write_u16_le(f, 1u);  // PCM
  write_u16_le(f, 2u);  // stereo
  write_u32_le(f, static_cast<uint32_t>(sample_rate));
  write_u32_le(f, static_cast<uint32_t>(sample_rate * 4));
  write_u16_le(f, 4u);
  write_u16_le(f, 16u);
  f.write("data", 4);
  write_u32_le(f, data_bytes);
  f.write(reinterpret_cast<const char*>(pcm16.data()), static_cast<std::streamsize>(data_bytes));
  if (!f.good()) {
    if (error) *error = "failed writing wav payload";
    return false;
  }

  if (stats_out) {
    stats_out->total_frames = total_samples;
    stats_out->sample_rate = sample_rate;
    stats_out->rms_left = std::sqrt(sum_l2 / static_cast<double>(total_samples));
    stats_out->rms_right = std::sqrt(sum_r2 / static_cast<double>(total_samples));
    stats_out->peak_abs = peak;
    stats_out->music_mixed = music_mixed;
  }
  return true;
}

}  // namespace audio
