// Internal helpers shared across carview_fmv translation units.
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "fmv_player.h"

namespace carview::fmv_detail {

FmvPlayer::SubtitleResolver get_subtitle_resolver();
void set_subtitle_resolver_impl(FmvPlayer::SubtitleResolver fn);
FmvPlayer::MovieSubtitleProvider get_movie_subtitle_provider();
void set_movie_subtitle_provider_impl(FmvPlayer::MovieSubtitleProvider fn);
FmvPlayer::BannerSubtitleProvider get_banner_subtitle_provider();
void set_banner_subtitle_provider_impl(FmvPlayer::BannerSubtitleProvider fn);

bool is_wmv_path(const std::filesystem::path& p);
bool is_wmv_asf_bytes(std::span<const uint8_t> bytes);

std::filesystem::path find_ffprobe_for(const std::filesystem::path& ffmpeg);
std::string quote_arg(const std::string& s);

struct PipeProcess {
  std::FILE* stream = nullptr;
  void* win_process = nullptr;
  int64_t posix_pid = -1;
};

PipeProcess open_pipe_read(const std::string& cmd);
void close_pipe(PipeProcess& p, bool abort_early = false);

#ifdef _WIN32
bool mf_probe_wmv(const std::filesystem::path& wmv_path, FmvProbeInfo& out);
bool mf_probe_wmv_bytes(std::span<const uint8_t> bytes, FmvProbeInfo& out);
bool mf_decode_frame_wmv(const std::filesystem::path& wmv_path, double time_s, int target_w, int target_h,
                         std::vector<uint8_t>& out_rgba, std::string* error);
bool mf_decode_frame_wmv_bytes(std::span<const uint8_t> bytes, double time_s, int target_w, int target_h,
                               std::vector<uint8_t>& out_rgba, std::string* error);
#elif defined(SHIFT_HAVE_FFMPEG_FMV)
bool ff_probe_wmv(const std::filesystem::path& wmv_path, FmvProbeInfo& out);
bool ff_probe_wmv_bytes(std::span<const uint8_t> bytes, FmvProbeInfo& out);
bool ff_decode_frame_wmv(const std::filesystem::path& wmv_path, double time_s, int target_w, int target_h,
                         std::vector<uint8_t>& out_rgba, std::string* error);
bool ff_decode_frame_wmv_bytes(std::span<const uint8_t> bytes, double time_s, int target_w, int target_h,
                               std::vector<uint8_t>& out_rgba, std::string* error);
#endif

}  // namespace carview::fmv_detail
