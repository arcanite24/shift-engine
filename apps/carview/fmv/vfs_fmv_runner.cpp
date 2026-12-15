#include "fmv/vfs_fmv_runner.h"

#include <algorithm>
#include <cstdio>

#include "audio/vfs_audio_host.h"
#include "shift/core/string_utils.h"
#include "stb_image_write.h"

namespace carview {
namespace {

constexpr uint64_t kMaxVfsFmvBytes = 256ull * 1024ull * 1024ull;

std::string resolve_fmv_vpath_ci(const shift::vfs::VirtualFileSystem& vfs, std::string_view requested) {
  if (requested.empty()) return {};
  if (vfs.exists(requested)) return std::string(requested);
  const std::string low_req = shift::core::lower_ascii(requested);
  if (vfs.exists(low_req)) return low_req;
  const size_t slash = low_req.find_last_of("/\\");
  const std::string fname = (slash == std::string::npos) ? low_req : low_req.substr(slash + 1u);
  for (std::string_view dir : {"media/ui/videos", "Media/ui/Videos", "media/videos", "videos"}) {
    for (const auto& f : vfs.list_files(dir)) {
      const std::string fl = shift::core::lower_ascii(f);
      if (fl == low_req || fl.ends_with("/" + fname) || fl.ends_with("\\" + fname)) return f;
    }
  }
  return {};
}

bool read_fmv_bytes_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                             std::vector<uint8_t>& out) {
  out.clear();
  const uint64_t fsz = vfs.file_size(vpath).value_or(0ull);
  if (fsz > 0ull && fsz <= kMaxVfsFmvBytes) {
    if (vfs.read_file(vpath, out, nullptr) && !out.empty()) return true;
  }
  const uint64_t read_len = (fsz > 0ull) ? std::min<uint64_t>(fsz, kMaxVfsFmvBytes) : 0ull;
  if (read_len > 0ull && vfs.read_file_range(vpath, 0, size_t(read_len), out, nullptr) && !out.empty()) return true;
  return vfs.read_file(vpath, out, nullptr) && !out.empty();
}

std::string read_companion_def_xml(const shift::vfs::VirtualFileSystem& vfs, std::string_view resolved_vpath) {
  const size_t dot = resolved_vpath.find_last_of('.');
  if (dot == std::string_view::npos) return {};
  const std::string def_vpath = resolve_fmv_vpath_ci(vfs, std::string(resolved_vpath.substr(0, dot)) + ".def");
  if (def_vpath.empty()) return {};
  std::vector<uint8_t> raw;
  if (!vfs.read_file(def_vpath, raw, nullptr) || raw.empty()) return {};
  return std::string(reinterpret_cast<const char*>(raw.data()), raw.size());
}

void draw_letterboxed_frame(Renderer* renderer, Ui4GpuBridge& bridge, uint32_t video_w, uint32_t video_h,
                            const std::vector<uint8_t>& rgba, float screen_w, float screen_h, ui::List& out_ui) {
  if (!renderer || video_w == 0u || video_h == 0u || rgba.size() < size_t(video_w) * size_t(video_h) * 4u) return;
  const Ui4AtlasSlot slot =
      bridge.upload_rgba(renderer, "__fmv_active_frame", video_w, video_h, rgba, /*force_update=*/true,
                         /*max_dim=*/1024u);
  if (!slot.valid) return;
  const float src_aspect = float(video_w) / float(video_h);
  const float dst_aspect = screen_w / screen_h;
  float dw = screen_w;
  float dh = screen_h;
  if (dst_aspect > src_aspect)
    dw = screen_h * src_aspect;
  else
    dh = screen_w / src_aspect;
  const float dx = 0.5f * (screen_w - dw);
  const float dy = 0.5f * (screen_h - dh);
  out_ui.image(dx, dy, dx + dw, dy + dh, slot.uv, ui::rgba(255, 255, 255, 255));
}

}  // namespace

void VfsFmvRunner::fmv_audio_trampoline(void* ctx, float* out_stereo, int frames) {
  const int got = static_cast<FmvPlayer*>(ctx)->read_audio(out_stereo, frames);
  // Match retail FH2 movie bus gain (~ -4.2 dB vs raw decoded WMA Pro full-scale).
  constexpr float kRetailMovieBusGain = 0.62f;
  const int samples = got * 2;
  for (int i = 0; i < samples; ++i) out_stereo[i] *= kRetailMovieBusGain;
}

void VfsFmvRunner::attach_audio_host(VfsAudioHost* audio_host) {
  if (audio_host_ == audio_host) return;
  detach_audio();
  audio_host_ = audio_host;
}

void VfsFmvRunner::detach_audio() {
  if (audio_attached_ && audio_host_) {
    audio_host_->set_fmv_audio(nullptr, nullptr);
  }
  audio_attached_ = false;
}

bool VfsFmvRunner::start(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath, bool skippable, bool loop,
                         double fallback_duration_s, std::string* note) {
  stop();
  active_vpath_ = std::string(vpath);
  skippable_ = skippable;
  loop_ = loop;
  fallback_duration_s_ = std::clamp(fallback_duration_s, 0.1, 10.0);
  clock_s_ = next_frame_s_ = 0.0;
  frames_decoded_ = 0u;
  has_frame_ = finished_ = false;
  active_ = true;

  const std::string resolved = resolve_fmv_vpath_ci(vfs, vpath);
  if (resolved.empty()) {
    if (note) *note = "fmv missing in VFS (" + active_vpath_ + "), using timed splash fallback";
    return false;
  }
  active_vpath_ = resolved;

  std::vector<uint8_t> bytes;
  if (!read_fmv_bytes_from_vfs(vfs, resolved, bytes)) {
    if (note) *note = "fmv read failed (" + resolved + "), using timed splash fallback";
    return false;
  }

  std::string verr;
  if (shift::core::iends_with_ascii(resolved, ".wmv") ||
      audio::detect_video_container(bytes) == audio::VideoContainerKind::kWmvAsf) {
    const std::string def_xml = read_companion_def_xml(vfs, resolved);
    const bool want_loop_audio = (audio_host_ != nullptr);
    if (wmv_player_.open_bytes(std::move(bytes), resolved, def_xml, "EN", 1280, 720, &verr, loop, want_loop_audio)) {
      using_wmv_ = true;
      video_w_ = uint32_t(std::max(0, wmv_player_.width()));
      video_h_ = uint32_t(std::max(0, wmv_player_.height()));
      video_fps_ = wmv_player_.fps();
      if (audio_host_) {
        audio_host_->set_fmv_audio(&VfsFmvRunner::fmv_audio_trampoline, &wmv_player_);
        audio_attached_ = true;
      }
      if (note) {
        char buf[240];
        std::snprintf(buf, sizeof(buf),
#ifdef _WIN32
                      "fmv-start: %s (WMV/MF %ux%u %.1ffps dur=%.1fs audio=%d)",
#else
                      "fmv-start: %s (WMV/FFmpeg %ux%u %.1ffps dur=%.1fs audio=%d)",
#endif
                      resolved.c_str(), video_w_, video_h_, video_fps_, wmv_player_.duration(),
                      audio_attached_ ? 1 : 0);
        *note = buf;
      }
      return true;
    }
    if (note) *note = "fmv WMV decode unavailable (" + resolved + ": " + verr + "), using timed splash fallback";
    return false;
  }

  decoder_ = audio::create_video_decoder_for_bytes(bytes, &verr);
  if (!decoder_ || !decoder_->is_open()) {
    decoder_.reset();
    if (note) *note = "fmv decode unavailable (" + resolved + ": " + verr + "), using timed splash fallback";
    return false;
  }

  const auto& info = decoder_->info();
  video_w_ = info.width;
  video_h_ = info.height;
  video_fps_ = (info.fps >= 10.0 && info.fps <= 120.0) ? info.fps : 30.0;
  double pts = 0.0;
  if (decoder_->decode_next_rgba(frame_rgba_, &pts) && video_w_ > 0u && video_h_ > 0u &&
      frame_rgba_.size() >= size_t(video_w_) * size_t(video_h_) * 4u) {
    has_frame_ = true;
    frames_decoded_ = 1u;
  }
  if (note) {
    char buf[220];
    std::snprintf(buf, sizeof(buf), "fmv-start: %s (%s %ux%u %.1ffps frames=%u)", resolved.c_str(),
                  info.codec_tag.c_str(), video_w_, video_h_, video_fps_, info.frame_count);
    *note = buf;
  }
  return true;
}

void VfsFmvRunner::skip() {
  if (!active_ || !skippable_) return;
  detach_audio();
  if (using_wmv_) wmv_player_.skip();
  using_wmv_ = active_ = false;
  finished_ = true;
}

void VfsFmvRunner::stop() {
  detach_audio();
  wmv_player_.close();
  using_wmv_ = false;
  decoder_.reset();
  frame_rgba_.clear();
  video_w_ = video_h_ = 0u;
  clock_s_ = next_frame_s_ = 0.0;
  frames_decoded_ = 0u;
  has_frame_ = active_ = finished_ = false;
  active_vpath_.clear();
}

bool VfsFmvRunner::step_and_render(Renderer* renderer, Ui4GpuBridge& bridge, double dt_s, uint32_t fb_w, uint32_t fb_h,
                                   ui::List& out_ui) {
  if (!active_) return false;
  const double step_dt = std::clamp(dt_s, 0.0, 0.1);
  clock_s_ += step_dt;
  const float w = float(std::max<uint32_t>(1u, fb_w));
  const float h = float(std::max<uint32_t>(1u, fb_h));

  if (using_wmv_) {
    const bool audio_synced = audio_attached_ && audio_host_ && audio_host_->device_active() && !audio_host_->muted();
    if (!wmv_player_.update(step_dt, audio_synced)) {
      detach_audio();
      using_wmv_ = active_ = false;
      finished_ = true;
      return false;
    }
    ++frames_decoded_;
    out_ui.rect(0.0f, 0.0f, w, h, ui::rgba(0, 0, 0, 255));
    draw_letterboxed_frame(renderer, bridge, uint32_t(std::max(0, wmv_player_.width())),
                           uint32_t(std::max(0, wmv_player_.height())), wmv_player_.current_frame(), w, h, out_ui);
    if (show_skip_hint_ && skippable_ && !loop_ && clock_s_ < 4.5) {
      ui::TextStyle hint{};
      hint.size = std::max(14.0f, h * 0.022f);
      hint.color = ui::rgba(232, 236, 244, 215);
      hint.keep_case = true;
      out_ui.text(w * 0.052f, h * 0.912f, "(>) Skip", hint);
    }
    return true;
  }

  if (decoder_ && decoder_->is_open()) {
    const double frame_step = 1.0 / std::max(10.0, video_fps_);
    if (clock_s_ >= next_frame_s_) {
      next_frame_s_ = clock_s_ + frame_step;
      double pts = 0.0;
      if (decoder_->decode_next_rgba(frame_rgba_, &pts)) {
        has_frame_ = (video_w_ > 0u && video_h_ > 0u && frame_rgba_.size() >= size_t(video_w_) * size_t(video_h_) * 4u);
        ++frames_decoded_;
      } else if (loop_) {
        (void)decoder_->seek_frame(0u);
        if (decoder_->decode_next_rgba(frame_rgba_, &pts)) {
          has_frame_ = true;
          ++frames_decoded_;
        }
      } else {
        active_ = false;
        finished_ = true;
        return false;
      }
    }
  } else if (!loop_ && clock_s_ >= fallback_duration_s_) {
    active_ = false;
    finished_ = true;
    return false;
  }

  out_ui.rect(0.0f, 0.0f, w, h, ui::rgba(0, 0, 0, 255));
  if (has_frame_) draw_letterboxed_frame(renderer, bridge, video_w_, video_h_, frame_rgba_, w, h, out_ui);
  if (show_skip_hint_ && skippable_ && !loop_ && clock_s_ < 4.5) {
    ui::TextStyle hint{};
    hint.size = std::max(14.0f, h * 0.022f);
    hint.color = ui::rgba(232, 236, 244, 215);
    hint.keep_case = true;
    out_ui.text(w * 0.052f, h * 0.912f, "(>) Skip", hint);
  }
  return true;
}

int run_vfs_play_intro_cli(const DriveConfig& cfg, const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id,
                           std::string_view badge) {
  if (!cfg.play_intro) return -1;
  std::string intro_vpath = resolve_fmv_vpath_ci(vfs, cfg.intro_video_vpath);
  if (intro_vpath.empty()) {
    for (std::string_view cand : audio::default_intro_video_candidates(game_id)) {
      intro_vpath = resolve_fmv_vpath_ci(vfs, cand);
      if (!intro_vpath.empty()) break;
    }
  }
  if (intro_vpath.empty()) {
    uint64_t best_sz = 0;
    for (std::string_view dir : {"media/ui/videos", "media/videos", "videos"}) {
      for (const auto& f : vfs.list_files(dir)) {
        if (!shift::core::iends_with_ascii(f, ".bik") && !shift::core::iends_with_ascii(f, ".wmv")) continue;
        if (shift::core::icontains_ascii(f, "loading")) continue;
        const uint64_t sz = vfs.file_size(f).value_or(1ull);
        if (intro_vpath.empty() || sz > best_sz) {
          best_sz = sz;
          intro_vpath = f;
        }
      }
    }
  }
  if (intro_vpath.empty()) {
    std::printf("[%.*s] fmv-intro: no .bik/.wmv intro video found in VFS\n", int(badge.size()), badge.data());
    return -1;
  }

  std::vector<uint8_t> vid_bytes;
  if (!read_fmv_bytes_from_vfs(vfs, intro_vpath, vid_bytes)) {
    std::printf("[%.*s] fmv-intro: failed to read %s\n", int(badge.size()), badge.data(), intro_vpath.c_str());
    return -1;
  }

  std::string verr;
  if (shift::core::iends_with_ascii(intro_vpath, ".wmv") ||
      audio::detect_video_container(vid_bytes) == audio::VideoContainerKind::kWmvAsf) {
    FmvProbeInfo info{};
    const bool probed = FmvPlayer::probe_bytes(vid_bytes, info);
    const int target_w = (probed && info.width > 0) ? info.width : 1280;
    const int target_h = (probed && info.height > 0) ? info.height : 720;
    const double target_s = (probed && info.duration_s > 1.5) ? std::min(2.0, info.duration_s * 0.25) : 0.4;
    std::vector<uint8_t> frame_rgba;
    const bool decoded = FmvPlayer::decode_frame_bytes_at(vid_bytes, target_s, target_w, target_h, frame_rgba, &verr);
    std::printf("[%.*s] fmv-intro: path=%s codec=WMV/MF %dx%d fps=%.2f dur=%.2fs audio=%d decoded=%d\n",
                int(badge.size()), badge.data(), intro_vpath.c_str(), target_w, target_h, info.fps, info.duration_s,
                info.audio_streams, decoded ? 1 : 0);
    if (cfg.headless && decoded && !cfg.out.empty() && frame_rgba.size() >= size_t(target_w) * size_t(target_h) * 4u) {
      if (stbi_write_png(cfg.out.c_str(), target_w, target_h, 4, frame_rgba.data(), target_w * 4)) {
        std::printf("[%.*s] fmv-wrote %s (%dx%d, pts=%.2fs)\n", int(badge.size()), badge.data(), cfg.out.c_str(),
                    target_w, target_h, target_s);
      }
      return 0;
    }
    return decoded ? 0 : -1;
  }

  auto decoder = audio::create_video_decoder_for_bytes(vid_bytes, &verr);
  if (!decoder || !decoder->is_open()) {
    std::printf("[%.*s] fmv-intro: skipped %s (%s)\n", int(badge.size()), badge.data(), intro_vpath.c_str(),
                verr.c_str());
    return -1;
  }
  const auto& vinfo = decoder->info();
  const uint32_t target_frame = vinfo.frame_count > 12u ? std::min<uint32_t>(12u, vinfo.frame_count / 4u) : 0u;
  (void)decoder->seek_frame(target_frame);
  std::vector<uint8_t> frame_rgba;
  double pts_s = 0.0;
  const bool decoded = decoder->decode_next_rgba(frame_rgba, &pts_s);
  std::printf("[%.*s] fmv-intro: path=%s codec=%s %ux%u fps=%.2f frames=%u audio=%u decoded=%d\n", int(badge.size()),
              badge.data(), intro_vpath.c_str(), vinfo.codec_tag.c_str(), vinfo.width, vinfo.height, vinfo.fps,
              vinfo.frame_count, vinfo.audio_tracks, decoded ? 1 : 0);
  if (cfg.headless && decoded && !cfg.out.empty() && vinfo.width > 0u && vinfo.height > 0u &&
      frame_rgba.size() >= size_t(vinfo.width) * size_t(vinfo.height) * 4u) {
    if (stbi_write_png(cfg.out.c_str(), int(vinfo.width), int(vinfo.height), 4, frame_rgba.data(),
                       int(vinfo.width * 4u))) {
      std::printf("[%.*s] fmv-wrote %s (%ux%u, frame=%u, pts=%.2fs)\n", int(badge.size()), badge.data(),
                  cfg.out.c_str(), vinfo.width, vinfo.height, target_frame, pts_s);
    }
    return 0;
  }
  return -1;
}

}  // namespace carview
