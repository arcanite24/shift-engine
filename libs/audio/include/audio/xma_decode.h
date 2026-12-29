// In-process XMA2 (Xbox Media Audio 2) decoder backed by LGPL FFmpeg libavcodec
// (wmaprodec / ff_xma2_decoder) when built with SHIFT_EMBED_XMA2=ON.
// Eliminates external `ffmpeg` CLI process spawning and temp files across
// Windows, Linux, macOS, and Android.
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "audio/engine_player.h"
#include "audio/fsb4.h"

namespace audio {

// Returns true when the in-process XMA2 decoder is compiled in.
bool has_inprocess_xma2_decoder();

// Decodes one FSB4 XMA2 subsound directly from memory into interleaved float32
// PCM (`[-1, 1]`, `out_channels` channels at `out_rate` Hz).
// If `s.frames > 0`, trims or zero-pads to the exact declared sample count.
bool decode_xma2_interleaved(const FsbSample& s, std::span<const uint8_t> raw_xma,
                             std::vector<float>& interleaved_out, int& out_channels, int& out_rate,
                             std::string* error = nullptr);

// Convenience wrapper that mixes all channels down to mono `PcmSample`.
bool decode_xma2_mono(const FsbSample& s, std::span<const uint8_t> raw_xma, PcmSample& out,
                      std::string* error = nullptr);

// Decodes one FSB4 subsound (XMA2 in-process, or MPEG via dr_mp3) into mono
// `PcmSample`. Falls back to `ffmpeg_fallback` CLI only when in-process XMA2
// is disabled.
bool decode_fsb_subsound_mono(const std::filesystem::path& bank_path, uint32_t subsound, PcmSample& out,
                              const std::filesystem::path& ffmpeg_fallback = {},
                              const std::filesystem::path& temp_dir = {});

// Decodes one FSB4 subsound (XMA2 in-process, or MPEG via dr_mp3) into stereo
// interleaved float32 PCM (`2 * frames` floats).
bool decode_fsb_subsound_stereo(const std::filesystem::path& bank_path, uint32_t subsound,
                                std::vector<float>& stereo_interleaved, int& out_rate,
                                const std::filesystem::path& ffmpeg_fallback = {},
                                const std::filesystem::path& temp_dir = {});

// Parsed header of a standalone RIFF/WAVE XMA/XMA2 file (e.g. FM3/FM4 Audio/Music/*.xma).
struct RiffXmaInfo {
  uint16_t format_tag = 0;    // 0x0165 (XMA1/XMA2) or 0x0166 (XMA2WAVEFORMATEX)
  int channels = 0;
  int sample_rate = 0;
  uint32_t sample_frames = 0;
  uint16_t block_count = 1;
  size_t data_offset = 0;
  size_t data_size = 0;
  // Verbatim XMAWAVEFORMAT extradata (fmt chunk bytes from offset +4: 8 + 20 * num_streams)
  // for AV_CODEC_ID_XMA1 (format_tag == 0x0165). Empty for XMA2 (0x0166).
  std::vector<uint8_t> xma1_extradata;
};

// Parses a standalone RIFF/WAVE XMA/XMA2 header without decoding audio samples.
bool parse_riff_xma_header(std::span<const uint8_t> bytes, RiffXmaInfo& out, std::string* error = nullptr);

// Decodes a standalone RIFF/WAVE .xma buffer (FM3/FM4 loose music tracks) directly
// into interleaved float32 PCM (`[-1, 1]`, `out_channels` at `out_rate` Hz).
bool decode_loose_xma_interleaved(std::span<const uint8_t> riff_bytes, std::vector<float>& interleaved_out,
                                  int& out_channels, int& out_rate, std::string* error = nullptr);

// Decodes a standalone .xma file on disk into interleaved float32 PCM.
bool decode_loose_xma_file(const std::filesystem::path& xma_path, std::vector<float>& interleaved_out,
                           int& out_channels, int& out_rate, std::string* error = nullptr);

}  // namespace audio
