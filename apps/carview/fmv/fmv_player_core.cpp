// Core FmvPlayer lifecycle, VFS/file opening, audio-clock-synced update, and UI drawing.
#include "fmv/fmv_internal.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <system_error>
#include <thread>

#include "audio/bake.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "ui4_chrome.h"

namespace carview {
namespace {

std::mutex& subtitle_resolver_mutex() {
  static std::mutex mu;
  return mu;
}

FmvPlayer::SubtitleResolver& subtitle_resolver_fn() {
  static FmvPlayer::SubtitleResolver fn;
  return fn;
}

FmvPlayer::MovieSubtitleProvider& movie_subtitle_provider_fn() {
  static FmvPlayer::MovieSubtitleProvider fn;
  return fn;
}

FmvPlayer::BannerSubtitleProvider& banner_subtitle_provider_fn() {
  static FmvPlayer::BannerSubtitleProvider fn;
  return fn;
}

bool parse_ffprobe_output(const std::string& text, FmvProbeInfo& out) {
  std::istringstream ss(text);
  std::string line;
  std::string cur_type;
  while (std::getline(ss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq);
    const std::string v = line.substr(eq + 1);
    if (k == "codec_type") {
      cur_type = v;
      if (cur_type == "audio") {
        out.has_audio = true;
        ++out.audio_streams;
      }
      continue;
    }
    if (cur_type != "video") continue;
    if (k == "width") {
      out.width = std::atoi(v.c_str());
    } else if (k == "height") {
      out.height = std::atoi(v.c_str());
    } else if (k == "duration") {
      const double d = std::strtod(v.c_str(), nullptr);
      if (d > out.duration_s) out.duration_s = d;
    } else if (k == "r_frame_rate") {
      const auto sl = v.find('/');
      if (sl != std::string::npos) {
        const double num = std::strtod(v.substr(0, sl).c_str(), nullptr);
        const double den = std::strtod(v.substr(sl + 1).c_str(), nullptr);
        if (num > 0.0 && den > 0.0) out.fps = num / den;
      } else {
        const double f = std::strtod(v.c_str(), nullptr);
        if (f > 0.0) out.fps = f;
      }
    }
  }
  return out.width > 0 && out.height > 0;
}

}  // namespace

namespace fmv_detail {

FmvPlayer::SubtitleResolver get_subtitle_resolver() {
  std::lock_guard<std::mutex> lk(subtitle_resolver_mutex());
  return subtitle_resolver_fn();
}

void set_subtitle_resolver_impl(FmvPlayer::SubtitleResolver fn) {
  std::lock_guard<std::mutex> lk(subtitle_resolver_mutex());
  subtitle_resolver_fn() = std::move(fn);
}

FmvPlayer::MovieSubtitleProvider get_movie_subtitle_provider() {
  std::lock_guard<std::mutex> lk(subtitle_resolver_mutex());
  return movie_subtitle_provider_fn();
}

void set_movie_subtitle_provider_impl(FmvPlayer::MovieSubtitleProvider fn) {
  std::lock_guard<std::mutex> lk(subtitle_resolver_mutex());
  movie_subtitle_provider_fn() = std::move(fn);
}

FmvPlayer::BannerSubtitleProvider get_banner_subtitle_provider() {
  std::lock_guard<std::mutex> lk(subtitle_resolver_mutex());
  return banner_subtitle_provider_fn();
}

void set_banner_subtitle_provider_impl(FmvPlayer::BannerSubtitleProvider fn) {
  std::lock_guard<std::mutex> lk(subtitle_resolver_mutex());
  banner_subtitle_provider_fn() = std::move(fn);
}

}  // namespace fmv_detail

FmvPlayer::~FmvPlayer() {
  close();
}

void FmvPlayer::set_subtitle_resolver(SubtitleResolver fn) {
  fmv_detail::set_subtitle_resolver_impl(std::move(fn));
}

void FmvPlayer::set_movie_subtitle_provider(MovieSubtitleProvider fn) {
  fmv_detail::set_movie_subtitle_provider_impl(std::move(fn));
}

void FmvPlayer::set_banner_subtitle_provider(BannerSubtitleProvider fn) {
  fmv_detail::set_banner_subtitle_provider_impl(std::move(fn));
}

bool FmvPlayer::has_native_wmv_decoder() {
#if defined(_WIN32) || defined(SHIFT_HAVE_FFMPEG_FMV)
  return true;
#else
  return false;
#endif
}

bool FmvPlayer::video_queue_full() const {
  std::lock_guard<std::mutex> lk(video_mu_);
  return video_q_.size() >= 6;
}

void FmvPlayer::push_video_frame(double pts, std::vector<uint8_t>&& rgba) {
  VideoFrame vf;
  vf.pts = pts;
  vf.rgba = std::move(rgba);
  std::lock_guard<std::mutex> lk(video_mu_);
  video_q_.push_back(std::move(vf));
}

void FmvPlayer::reset_stream_state(int target_w, int target_h, double fps, double duration_s, bool loop,
                                   std::string title) {
  width_ = target_w;
  height_ = target_h;
  fps_ = fps;
  duration_s_ = duration_s;
  loop_ = loop;
  title_ = std::move(title);

  current_frame_.assign(size_t(width_) * size_t(height_) * 4, 0);
  for (size_t i = 3; i < current_frame_.size(); i += 4) current_frame_[i] = 255;

  audio_ring_.clear();
  stop_.store(false, std::memory_order_release);
  video_eof_.store(false, std::memory_order_release);
  audio_eof_.store(false, std::memory_order_release);
  audio_frames_played_.store(0, std::memory_order_release);
  clock_s_ = 0.0;
  current_frame_pts_ = -1.0;
  pending_seek_pts_.store(-1.0, std::memory_order_release);
  seek_gen_.store(0u, std::memory_order_release);
  seek_done_gen_.store(0u, std::memory_order_release);
  eof_drain_elapsed_ = 0.0;
  eof_drain_stall_ = 0.0;
  eof_drain_last_played_ = -1;
  finished_ = false;
  paused_.store(false, std::memory_order_release);
  synthetic_ = false;
  frame_serial_ = 1;
  uploaded_serial_ = 0;
  active_.store(true, std::memory_order_release);
}

bool FmvPlayer::probe(const std::filesystem::path& wmv_path, FmvProbeInfo& out) {
  out = FmvProbeInfo{};
  std::error_code ec;
  if (wmv_path.empty() || !std::filesystem::exists(wmv_path, ec)) return false;
#ifdef _WIN32
  if (fmv_detail::is_wmv_path(wmv_path) && fmv_detail::mf_probe_wmv(wmv_path, out)) return true;
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
  if (fmv_detail::ff_probe_wmv(wmv_path, out)) return true;
#endif
  const auto ffmpeg = audio::find_ffmpeg();
  const auto ffprobe = fmv_detail::find_ffprobe_for(ffmpeg);
  if (ffprobe.empty()) return false;
  const std::string cmd =
      fmv_detail::quote_arg(ffprobe.string()) +
      " -v quiet -show_entries stream=codec_type,width,height,r_frame_rate,duration -of default=nw=1 " +
      fmv_detail::quote_arg(wmv_path.string());
  fmv_detail::PipeProcess pipe = fmv_detail::open_pipe_read(cmd);
  if (!pipe.stream) return false;
  std::string text;
  char buf[512];
  while (const size_t n = std::fread(buf, 1, sizeof buf, pipe.stream)) text.append(buf, n);
  fmv_detail::close_pipe(pipe, false);
  return parse_ffprobe_output(text, out);
}

bool FmvPlayer::probe_bytes(std::span<const uint8_t> bytes, FmvProbeInfo& out) {
  out = FmvProbeInfo{};
  if (bytes.empty()) return false;
#ifdef _WIN32
  if (fmv_detail::is_wmv_asf_bytes(bytes)) return fmv_detail::mf_probe_wmv_bytes(bytes, out);
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
  return fmv_detail::ff_probe_wmv_bytes(bytes, out);
#endif
  return false;
}

bool FmvPlayer::decode_frame_at(const std::filesystem::path& wmv_path, double time_s, int target_w, int target_h,
                                std::vector<uint8_t>& out_rgba, std::string* error) {
  std::error_code ec;
  if (wmv_path.empty() || !std::filesystem::exists(wmv_path, ec)) {
    if (error) *error = "FMV file not found: " + wmv_path.string();
    return false;
  }
  target_w = std::max(16, target_w);
  target_h = std::max(16, target_h);
#ifdef _WIN32
  if (fmv_detail::is_wmv_path(wmv_path) &&
      fmv_detail::mf_decode_frame_wmv(wmv_path, time_s, target_w, target_h, out_rgba, error)) {
    return true;
  }
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
  if (fmv_detail::ff_decode_frame_wmv(wmv_path, time_s, target_w, target_h, out_rgba, error)) return true;
#endif
  const auto ffmpeg = audio::find_ffmpeg();
  if (ffmpeg.empty()) {
    if (error) *error = "ffmpeg executable not found";
    return false;
  }
  char tbuf[32];
  std::snprintf(tbuf, sizeof tbuf, "%.3f", std::max(0.0, time_s));
  const std::string cmd = fmv_detail::quote_arg(ffmpeg.string()) + " -hide_banner -nostdin -v quiet -ss " + tbuf +
                          " -i " + fmv_detail::quote_arg(wmv_path.string()) +
                          " -map 0:v:0 -vframes 1 -vf scale=" + std::to_string(target_w) + ":" +
                          std::to_string(target_h) + " -pix_fmt rgba -f rawvideo pipe:1";
  fmv_detail::PipeProcess pipe = fmv_detail::open_pipe_read(cmd);
  if (!pipe.stream) {
    if (error) *error = "failed to launch ffmpeg";
    return false;
  }
  const size_t need = size_t(target_w) * size_t(target_h) * 4;
  out_rgba.resize(need);
  size_t got = 0;
  while (got < need) {
    const size_t n = std::fread(out_rgba.data() + got, 1, need - got, pipe.stream);
    if (n == 0) break;
    got += n;
  }
  fmv_detail::close_pipe(pipe, got < need);
  if (got < need) {
    out_rgba.clear();
    if (error) *error = "ffmpeg returned truncated frame (" + std::to_string(got) + "/" + std::to_string(need) + ")";
    return false;
  }
  return true;
}

bool FmvPlayer::decode_frame_bytes_at(std::span<const uint8_t> bytes, double time_s, int target_w, int target_h,
                                      std::vector<uint8_t>& out_rgba, std::string* error) {
  if (bytes.empty()) {
    if (error) *error = "empty FMV byte buffer";
    return false;
  }
  target_w = std::max(16, target_w);
  target_h = std::max(16, target_h);
#ifdef _WIN32
  if (fmv_detail::is_wmv_asf_bytes(bytes)) {
    return fmv_detail::mf_decode_frame_wmv_bytes(bytes, time_s, target_w, target_h, out_rgba, error);
  }
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
  return fmv_detail::ff_decode_frame_wmv_bytes(bytes, time_s, target_w, target_h, out_rgba, error);
#endif
  if (error) *error = "in-memory WMV decode unavailable on this platform";
  return false;
}

bool FmvPlayer::open(const std::filesystem::path& wmv_path, std::string_view language, int target_w, int target_h,
                     std::string* error, bool loop) {
  close();
  std::error_code ec;
  if (wmv_path.empty() || !std::filesystem::exists(wmv_path, ec)) {
    if (error) *error = "FMV not found: " + wmv_path.string();
    return false;
  }

#ifdef _WIN32
  const bool use_mf = fmv_detail::is_wmv_path(wmv_path);
  const bool use_inproc_ff = false;
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
  const bool use_mf = false;
  const bool use_inproc_ff = true;
#else
  const bool use_mf = false;
  const bool use_inproc_ff = false;
#endif
  std::filesystem::path ffmpeg;
  if (!use_mf && !use_inproc_ff) {
    ffmpeg = audio::find_ffmpeg();
    if (ffmpeg.empty()) {
      if (error) *error = "ffmpeg not found";
      return false;
    }
  }

  FmvProbeInfo info;
  const bool probed = probe(wmv_path, info);
  const int max_w = std::max(16, target_w);
  const int max_h = std::max(16, target_h);
  int fit_w = max_w;
  int fit_h = max_h;
  if (probed && info.width > 0 && info.height > 0)
    fmv_fit_aspect_size(info.width, info.height, max_w, max_h, fit_w, fit_h);
  const double fps = (probed && info.fps > 1.0 && info.fps <= 120.0) ? info.fps : 24.0;
  const double dur = (probed && info.duration_s > 0.0) ? info.duration_s : 0.0;

  FmvStreamDef def;
  auto def_path = wmv_path;
  def_path.replace_extension(".def");
  if (std::filesystem::exists(def_path, ec)) {
    std::string def_text;
    if (shift::core::read_text_file(def_path, def_text)) parse_fmv_def(def_text, def);
  }
  const int audio_stream_id = def.audio_stream_id_for(language);
  const int video_stream_id = def.video_id;

  subtitles_.clear();
  const auto sub_dir = wmv_path.parent_path() / (shift::core::lower_ascii(wmv_path.stem().string()) + "_subtitles");
  if (std::filesystem::is_directory(sub_dir, ec)) {
    const std::string lang = shift::core::upper_ascii(language.empty() ? "EN" : language);
    auto sub_file = sub_dir / (lang + ".xml");
    if (!std::filesystem::exists(sub_file, ec)) sub_file = sub_dir / "EN.xml";
    std::string sub_text;
    if (std::filesystem::exists(sub_file, ec) && shift::core::read_text_file(sub_file, sub_text)) {
      parse_fmv_subtitles(sub_text, subtitles_);
    }
  }

  reset_stream_state(fit_w, fit_h, fps, dur, loop, wmv_path.stem().string());

#ifdef _WIN32
  if (use_mf) {
    const bool decode_audio = !loop && (!probed || info.has_audio);
    if (!decode_audio) audio_eof_.store(true, std::memory_order_release);
    video_thread_ = std::thread(&FmvPlayer::mf_worker, this, wmv_path, video_stream_id, audio_stream_id, width_,
                                height_, loop, decode_audio);
    return true;
  }
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
  if (use_inproc_ff) {
    const bool decode_audio = !loop && (!probed || info.has_audio);
    if (!decode_audio) audio_eof_.store(true, std::memory_order_release);
    video_thread_ = std::thread(&FmvPlayer::ff_worker, this, wmv_path, video_stream_id, audio_stream_id, width_,
                                height_, loop, decode_audio);
    return true;
  }
#else
  (void)video_stream_id;
#endif

  const std::string loop_flag = loop ? " -stream_loop -1" : "";
  const std::string vcmd = fmv_detail::quote_arg(ffmpeg.string()) + " -hide_banner -nostdin -v quiet" + loop_flag +
                           " -i " + fmv_detail::quote_arg(wmv_path.string()) +
                           " -map 0:v:0 -vf scale=" + std::to_string(width_) + ":" + std::to_string(height_) +
                           " -pix_fmt rgba -f rawvideo pipe:1";
  video_thread_ = std::thread(&FmvPlayer::video_worker, this, vcmd, width_, height_, fps_);
  if (!loop && (!probed || info.has_audio)) {
    const std::string audio_map =
        (audio_stream_id >= 0) ? ("0:i:" + std::to_string(audio_stream_id) + "?") : std::string("0:a:0?");
    const std::string acmd = fmv_detail::quote_arg(ffmpeg.string()) + " -hide_banner -nostdin -v quiet -i " +
                             fmv_detail::quote_arg(wmv_path.string()) + " -map " + audio_map + " -ac 2 -ar " +
                             std::to_string(kAudioRate) + " -f f32le pipe:1";
    audio_thread_ = std::thread(&FmvPlayer::audio_worker, this, acmd);
  } else {
    audio_eof_.store(true, std::memory_order_release);
  }
  return true;
}

bool FmvPlayer::open_bytes(std::vector<uint8_t> bytes, std::string title, std::string_view def_xml,
                           std::string_view language, int target_w, int target_h, std::string* error, bool loop,
                           bool loop_audio) {
  close();
  if (bytes.empty()) {
    if (error) *error = "empty FMV byte buffer";
    return false;
  }
#if !defined(_WIN32) && !defined(SHIFT_HAVE_FFMPEG_FMV)
  (void)title;
  (void)def_xml;
  (void)language;
  (void)target_w;
  (void)target_h;
  (void)loop;
  (void)loop_audio;
  if (error) *error = "in-memory WMV playback unavailable on this platform";
  return false;
#else
#ifdef _WIN32
  if (!fmv_detail::is_wmv_asf_bytes(bytes)) {
    if (error) *error = "in-memory stream is not a WMV/ASF container";
    return false;
  }
#endif
  FmvProbeInfo info;
  if (!probe_bytes(bytes, info)) {
    if (error) *error = "failed to probe in-memory WMV stream";
    return false;
  }
  const int max_w = std::max(16, target_w);
  const int max_h = std::max(16, target_h);
  int fit_w = max_w;
  int fit_h = max_h;
  fmv_fit_aspect_size(info.width, info.height, max_w, max_h, fit_w, fit_h);
  const double fps = (info.fps > 1.0 && info.fps <= 120.0) ? info.fps : 24.0;
  const double dur = (info.duration_s > 0.0) ? info.duration_s : 0.0;

  FmvStreamDef def;
  if (!def_xml.empty()) parse_fmv_def(def_xml, def);
  const int audio_stream_id = def.audio_stream_id_for(language);
  const int video_stream_id = def.video_id;

  subtitles_.clear();
  reset_stream_state(fit_w, fit_h, fps, dur, loop, std::move(title));
  const bool decode_audio = info.has_audio && (!loop || loop_audio);
  if (!decode_audio) audio_eof_.store(true, std::memory_order_release);

#ifdef _WIN32
  video_thread_ = std::thread(&FmvPlayer::mf_worker_bytes, this, std::move(bytes), video_stream_id, audio_stream_id,
                              width_, height_, loop, decode_audio);
#else
  video_thread_ = std::thread(&FmvPlayer::ff_worker_bytes, this, std::move(bytes), video_stream_id, audio_stream_id,
                              width_, height_, loop, decode_audio);
#endif
  return true;
#endif
}

bool FmvPlayer::open_or_fallback(const std::filesystem::path& game_root, FmvMovieId id, std::string_view language,
                                 int target_w, int target_h, double fallback_duration_s,
                                 const std::filesystem::path& state_root) {
  (void)fallback_duration_s;
  movie_id_ = id;
  const auto path = resolve_movie(game_root, id, state_root);
  if (!path.empty() && open(path, language, target_w, target_h, nullptr)) {
    movie_id_ = id;
    return true;
  }
  return false;
}

void FmvPlayer::open_synthetic(int w, int h, double fps, double duration_s, std::string title) {
  close();
  reset_stream_state(std::max(16, w), std::max(16, h), std::clamp(fps, 1.0, 120.0), std::max(0.1, duration_s), false,
                     std::move(title));
  synthetic_ = true;
  render_synthetic_frame(0.0, current_frame_);
}

void FmvPlayer::close() {
  active_.store(false, std::memory_order_release);
  stop_.store(true, std::memory_order_release);
  if (video_thread_.joinable()) video_thread_.join();
  if (audio_thread_.joinable()) audio_thread_.join();
  {
    std::lock_guard<std::mutex> lk(video_mu_);
    video_q_.clear();
  }
  audio_ring_.clear();
  finished_ = false;
  paused_.store(false, std::memory_order_release);
  synthetic_ = false;
  subtitles_.clear();
}

void FmvPlayer::skip() {
  if (!active_.load(std::memory_order_acquire)) return;
  close();
  finished_ = true;
}

void FmvPlayer::set_subtitles(std::vector<FmvSubtitleCue> cues) {
  subtitles_ = std::move(cues);
  std::sort(subtitles_.begin(), subtitles_.end(),
            [](const FmvSubtitleCue& a, const FmvSubtitleCue& b) { return a.start_s < b.start_s; });
}

void FmvPlayer::push_audio_stereo(const float* stereo, size_t n_floats) {
  if (!stereo || n_floats == 0) return;
  size_t off = 0;
  while (off < n_floats && !stop_.load(std::memory_order_acquire)) {
    const size_t wrote = audio_ring_.write(stereo + off, n_floats - off);
    off += wrote;
    if (off < n_floats) std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
}

int FmvPlayer::current_subtitle_index() const {
  for (size_t i = 0; i < subtitles_.size(); ++i) {
    const double start = subtitles_[i].start_s;
    double end = -1.0;
    if (subtitles_[i].end_s > start) {
      end = subtitles_[i].end_s;
    } else if (subtitles_[i].duration_s > 0.0) {
      end = start + subtitles_[i].duration_s;
    } else {
      end = (i + 1 < subtitles_.size()) ? std::min(subtitles_[i + 1].start_s, start + 6.5) : (start + 5.5);
    }
    if (i + 1 < subtitles_.size() && subtitles_[i + 1].start_s > start) end = std::min(end, subtitles_[i + 1].start_s);
    if (clock_s_ >= start && clock_s_ < end) return subtitles_[i].index;
  }
  return -1;
}

std::string FmvPlayer::current_subtitle_text() const {
  if (!active_.load(std::memory_order_acquire)) return {};
  int idx = current_subtitle_index();
  if (idx < 0 && synthetic_) idx = int(clock_s_ / 3.0);
  if (idx < 0) return {};
  if (const auto fn = fmv_detail::get_movie_subtitle_provider()) return fn(movie_id_, title_, idx);
  return {};
}

void FmvPlayer::render_synthetic_frame(double t, std::vector<uint8_t>& rgba) const {
  const float phase = float(std::fmod(t * 0.5, 1.0));
  for (int y = 0; y < height_; ++y) {
    const float v = float(y) / float(std::max(1, height_ - 1));
    for (int x = 0; x < width_; ++x) {
      const float u = float(x) / float(std::max(1, width_ - 1));
      const float band = 0.5f + 0.5f * std::sin((u * 6.28318f) + phase * 6.28318f);
      uint8_t* p = &rgba[(size_t(y) * size_t(width_) + size_t(x)) * 4];
      p[0] = uint8_t(std::clamp(int((0.085f + 0.030f * (1.0f - v) + 0.015f * band) * 255.0f), 0, 255));
      p[1] = uint8_t(std::clamp(int((0.095f + 0.035f * (1.0f - v) + 0.015f * band) * 255.0f), 0, 255));
      p[2] = uint8_t(std::clamp(int((0.125f + 0.045f * v + 0.020f * band) * 255.0f), 0, 255));
      p[3] = 255;
    }
  }
}

bool FmvPlayer::update(double dt, bool audio_synced) {
  if (!active_.load(std::memory_order_acquire)) return false;
  if (paused_.load(std::memory_order_acquire)) return true;

  if (synthetic_) {
    clock_s_ += std::max(0.0, dt);
    if (clock_s_ >= duration_s_) {
      close();
      finished_ = true;
      return false;
    }
    render_synthetic_frame(clock_s_, current_frame_);
    ++frame_serial_;
    return true;
  }

  const int64_t played = audio_frames_played_.load(std::memory_order_acquire);
  if (audio_synced && played > 0 && !audio_eof_.load(std::memory_order_acquire)) {
    clock_s_ = fmv_pll_step_clock(clock_s_, dt, double(played) / double(kAudioRate));
  } else {
    clock_s_ += std::max(0.0, dt);
  }

  bool popped = false;
  bool q_empty = false;
  {
    std::lock_guard<std::mutex> lk(video_mu_);
    while (!video_q_.empty() && video_q_.front().pts <= clock_s_ + (0.5 / fps_)) {
      current_frame_pts_ = video_q_.front().pts;
      current_frame_ = std::move(video_q_.front().rgba);
      video_q_.pop_front();
      popped = true;
    }
    q_empty = video_q_.empty();
  }
  if (popped) ++frame_serial_;

  if (q_empty && video_eof_.load(std::memory_order_acquire)) {
    const size_t rem_audio = audio_ring_.available_read();
    const bool audio_pending = (rem_audio >= 2) || !audio_eof_.load(std::memory_order_acquire);
    const bool audio_consuming = audio_synced && (played > 0);
    if (audio_pending && audio_consuming && eof_drain_elapsed_ < 0.75) {
      if (played != eof_drain_last_played_) {
        eof_drain_last_played_ = played;
        eof_drain_stall_ = 0.0;
      } else {
        eof_drain_stall_ += std::max(0.0, dt);
      }
      eof_drain_elapsed_ += std::max(0.0, dt);
      if (eof_drain_stall_ < 0.15) return true;
    }
    close();
    finished_ = true;
    return false;
  }
  return true;
}

int FmvPlayer::read_audio(float* out, int frames) {
  if (!out || frames <= 0 || !active_.load(std::memory_order_acquire) || paused_.load(std::memory_order_acquire)) {
    return 0;
  }
  if (synthetic_) {
    const double base = double(audio_frames_played_.fetch_add(frames, std::memory_order_relaxed));
    for (int i = 0; i < frames; ++i) {
      const float s = 0.08f * std::sin(float((base + i) * 2.0 * 3.14159265 * 440.0 / kAudioRate));
      out[2 * i] = s;
      out[2 * i + 1] = s;
    }
    return frames;
  }
  const size_t avail_frames = audio_ring_.available_read() / 2;
  const int take = std::min(frames, int(avail_frames));
  if (take <= 0) return 0;
  const size_t got_floats = audio_ring_.read(out, size_t(take) * 2);
  const int got_frames = int(got_floats / 2);
  if (got_frames > 0) audio_frames_played_.fetch_add(got_frames, std::memory_order_relaxed);
  return got_frames;
}

void FmvPlayer::draw(ui::List& l, float screen_w, float screen_h, std::string_view subtitle_text) const {
  if (!active_.load(std::memory_order_acquire) || width_ <= 0 || height_ <= 0 ||
      current_frame_.size() < size_t(width_) * size_t(height_) * 4) {
    return;
  }
  l.fullscreen_backdrop(0, 0, screen_w, screen_h, ui::rgba(0, 0, 0, 255));

  std::array<float, 4> uv{};
  bool ok = false;
  if (frame_serial_ != uploaded_serial_) {
    ok = ui::atlas_update("fmv.frame", uint32_t(width_), uint32_t(height_), current_frame_, uv);
    if (ok) uploaded_serial_ = frame_serial_;
  } else {
    ok = ui::atlas_find("fmv.frame", uv);
    if (!ok) ok = ui::atlas_update("fmv.frame", uint32_t(width_), uint32_t(height_), current_frame_, uv);
  }
  if (ok) {
    const float video_aspect = float(width_) / float(height_);
    const float scr_aspect = screen_w / std::max(1.0f, screen_h);
    float draw_w = screen_w;
    float draw_h = screen_h;
    std::array<float, 4> draw_uv = uv;
    const float u_span = uv[2] - uv[0];
    const float v_span = uv[3] - uv[1];
    if (scr_aspect < video_aspect) {
      const float keep = std::clamp(scr_aspect / video_aspect, 0.25f, 1.0f);
      const float trim = 0.5f * (1.0f - keep) * u_span;
      draw_uv[0] += trim;
      draw_uv[2] -= trim;
    } else if (scr_aspect > video_aspect * 1.005f) {
      if (scr_aspect <= video_aspect * 1.25f) {
        const float keep = std::clamp(video_aspect / scr_aspect, 0.5f, 1.0f);
        const float trim = 0.5f * (1.0f - keep) * v_span;
        draw_uv[1] += trim;
        draw_uv[3] -= trim;
      } else {
        draw_w = screen_h * video_aspect;
      }
    }
    const float x0 = 0.5f * (screen_w - draw_w);
    const float y0 = 0.5f * (screen_h - draw_h);
    l.fullscreen_cover_image(x0, y0, x0 + draw_w, y0 + draw_h, draw_uv, uv, video_aspect);
  }

  const float s = screen_h / 720.0f;
  if (synthetic_ && !title_.empty()) {
    const auto banner_fn = fmv_detail::get_banner_subtitle_provider();
    const std::string banner_sub = banner_fn ? banner_fn() : std::string("CUTSCENE");
    ui4::title_banner(l, s, 68.0f * s, 62.0f * s, title_, banner_sub, true, 640.0f);
  }

  const std::string resolved_sub = subtitle_text.empty()
                                       ? (subtitles_enabled_ ? current_subtitle_text() : std::string{})
                                       : std::string(subtitle_text);
  if (!resolved_sub.empty()) {
    ui::TextStyle ts = ui4::style(ui::Font::kA, 17.5f * s, ui4::kWhite, ui::Align::kCenter, true);
    const float max_box_w = std::max(260.0f * s, screen_w * 0.80f);
    const float max_text_w = std::max(160.0f * s, max_box_w - 56.0f * s);
    const std::vector<std::string> lines = wrap_fmv_subtitle(resolved_sub, max_text_w, ts);
    if (!lines.empty()) {
      float widest = 0.0f;
      for (const auto& ln : lines) widest = std::max(widest, ui::List::measure(ln, ts));
      const float sw = std::clamp(widest + 56.0f * s, 320.0f * s, max_box_w);
      const float line_h = ts.size * 1.28f;
      const float box_h = std::max(38.0f * s, float(lines.size()) * line_h + 14.0f * s);
      const float box_y1 = screen_h - 86.0f * s;
      const float box_y0 = box_y1 - box_h;
      const float x0 = 0.5f * (screen_w - sw);
      const float x1 = 0.5f * (screen_w + sw);
      ui4::pill(l, x0, box_y0, x1, box_y1, ui4::kCharcoalDark, ui4::PillKind::kHud01);
      l.rect(x0, box_y0, x0 + 4.0f * s, box_y1, ui4::kPink);
      const float text_top = box_y0 + 0.5f * (box_h - float(lines.size()) * line_h);
      for (size_t li = 0; li < lines.size(); ++li) {
        l.text(screen_w * 0.5f, text_top + float(li) * line_h, lines[li], ts);
      }
    }
  }

  const float fade = fmv_veil_alpha(clock_s_, duration_s_, loop_);
  if (fade > 0.01f) {
    l.fullscreen_backdrop(0, 0, screen_w, screen_h, ui::rgba(0, 0, 0, uint8_t(std::lround(fade * 255.0f))));
  }
}

}  // namespace carview
