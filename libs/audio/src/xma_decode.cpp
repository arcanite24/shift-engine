#include "audio/xma_decode.h"
#include "audio/vfs_audio_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <system_error>
#include <unordered_map>

#include "audio/stream.h"

#ifdef SHIFT_HAVE_INPROCESS_XMA2
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244)
#endif
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/log.h>
#include <libavutil/mem.h>
}
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#endif

namespace audio {
namespace {

constexpr size_t kXmaPacket = 2048;

void put16_le(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
}

void put32_le(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
  out.push_back(uint8_t((v >> 16) & 0xFFu));
  out.push_back(uint8_t((v >> 24) & 0xFFu));
}

bool read_file_all(const std::filesystem::path& p, std::vector<uint8_t>& out) {
  return io_read_bytes(p, out);
}

// Persistent per-bank FSB4 header index cache: parses each .fsb header once instead
// of re-reading entire 50-200 MiB banks into RAM for every clip decode.
struct CachedFsbBank {
  uint64_t file_size = 0;
  std::filesystem::file_time_type mtime{};
  std::vector<FsbSample> samples;
};

bool get_cached_fsb4_sample(const std::filesystem::path& bank_path, uint32_t subsound, FsbSample& out_sample) {
  uint64_t fsz = 0;
  if (!io_file_size(bank_path, fsz) || fsz == 0) return false;
  std::error_code ec;
  const auto mt = is_vfs_audio_path(bank_path) ? std::filesystem::file_time_type{}
                                               : std::filesystem::last_write_time(bank_path, ec);
  const std::string key = bank_path.lexically_normal().string();

  static std::mutex s_bank_mu;
  static std::unordered_map<std::string, CachedFsbBank> s_bank_cache;
  {
    std::lock_guard<std::mutex> lk(s_bank_mu);
    auto it = s_bank_cache.find(key);
    if (it != s_bank_cache.end() && it->second.file_size == fsz && it->second.mtime == mt) {
      if (subsound >= it->second.samples.size()) return false;
      out_sample = it->second.samples[subsound];
      return true;
    }
  }

  std::vector<FsbSample> parsed;
  if (!read_fsb4_file_headers(bank_path, parsed, nullptr)) return false;
  const bool valid = subsound < parsed.size();
  if (valid) out_sample = parsed[subsound];
  {
    std::lock_guard<std::mutex> lk(s_bank_mu);
    s_bank_cache[key] = CachedFsbBank{fsz, mt, std::move(parsed)};
  }
  return valid;
}

bool read_file_range(const std::filesystem::path& p, uint64_t offset, uint32_t bytes, std::vector<uint8_t>& out) {
  return io_read_range(p, offset, bytes, out);
}

bool write_file_all(const std::filesystem::path& p, const void* data, size_t n) {
  std::ofstream f(p, std::ios::binary);
  f.write(static_cast<const char*>(data), std::streamsize(n));
  return bool(f);
}

bool decode_xma2_via_cli(const FsbSample& s, std::span<const uint8_t> raw_xma,
                         const std::filesystem::path& ffmpeg, const std::filesystem::path& temp_dir,
                         std::vector<float>& interleaved_out, int& out_channels, int& out_rate) {
  if (ffmpeg.empty()) return false;
  std::error_code ec;
  const auto work = temp_dir.empty() ? std::filesystem::temp_directory_path(ec) : temp_dir;
  std::filesystem::create_directories(work, ec);
  const auto id_str = std::to_string(reinterpret_cast<uintptr_t>(raw_xma.data())) + "_" + std::to_string(s.offset);
  const auto in_p = work / ("xma_" + id_str + ".wav");
  const auto out_p = work / ("xma_" + id_str + ".s16");
  std::filesystem::remove(out_p, ec);
  const auto wave = xma2_wave(s, raw_xma);
  if (!write_file_all(in_p, wave.data(), wave.size())) return false;
  std::string cmd = "\"" + ffmpeg.string() + "\" -hide_banner -nostdin -v error -y -i \"" + in_p.string() +
                    "\" -f s16le -acodec pcm_s16le \"" + out_p.string() + "\"";
#ifdef _WIN32
  cmd = "\"" + cmd + "\"";
#endif
  const int rc = std::system(cmd.c_str());
  std::vector<uint8_t> raw;
  const bool read_ok = (rc == 0) && read_file_all(out_p, raw) && raw.size() >= 2;
  std::filesystem::remove(in_p, ec);
  std::filesystem::remove(out_p, ec);
  if (!read_ok) return false;
  const int ch = std::max<int>(1, s.channels);
  const size_t frames = raw.size() / (2 * size_t(ch));
  if (frames == 0) return false;
  out_channels = ch;
  out_rate = s.rate > 0 ? s.rate : 48000;
  interleaved_out.resize(frames * size_t(ch));
  for (size_t i = 0; i < frames * size_t(ch); ++i) {
    const int16_t v = int16_t(raw[2 * i] | (raw[2 * i + 1] << 8));
    interleaved_out[i] = float(v) / 32768.0f;
  }
  return true;
}

#ifdef SHIFT_HAVE_INPROCESS_XMA2
void append_decoded_avframe(const AVFrame* frame, int ch, std::vector<float>& out) {
  const int nb = frame->nb_samples;
  const int fch = std::max(1, frame->channels);
  const size_t base = out.size();
  out.resize(base + size_t(nb) * size_t(ch));
  if (frame->format == AV_SAMPLE_FMT_FLTP) {
    for (int i = 0; i < nb; ++i) {
      for (int c = 0; c < ch; ++c) {
        const auto* plane = reinterpret_cast<const float*>(frame->extended_data[std::min(c, fch - 1)]);
        const float v = plane ? plane[i] : 0.0f;
        out[base + size_t(i) * size_t(ch) + size_t(c)] = std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f;
      }
    }
  } else if (frame->format == AV_SAMPLE_FMT_S16P) {
    for (int i = 0; i < nb; ++i) {
      for (int c = 0; c < ch; ++c) {
        const auto* plane = reinterpret_cast<const int16_t*>(frame->extended_data[std::min(c, fch - 1)]);
        out[base + size_t(i) * size_t(ch) + size_t(c)] = plane ? (float(plane[i]) / 32768.0f) : 0.0f;
      }
    }
  } else if (frame->format == AV_SAMPLE_FMT_FLT) {
    const auto* src = reinterpret_cast<const float*>(frame->data[0]);
    for (int i = 0; i < nb; ++i) {
      for (int c = 0; c < ch; ++c) {
        const float v = src ? src[size_t(i) * size_t(fch) + size_t(std::min(c, fch - 1))] : 0.0f;
        out[base + size_t(i) * size_t(ch) + size_t(c)] = std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f;
      }
    }
  } else if (frame->format == AV_SAMPLE_FMT_S16) {
    const auto* src = reinterpret_cast<const int16_t*>(frame->data[0]);
    for (int i = 0; i < nb; ++i) {
      for (int c = 0; c < ch; ++c) {
        out[base + size_t(i) * size_t(ch) + size_t(c)] =
            src ? (float(src[size_t(i) * size_t(fch) + size_t(std::min(c, fch - 1))]) / 32768.0f) : 0.0f;
      }
    }
  }
}

bool decode_xma_packets_with_codec(AVCodecID codec_id, int ch, int rate, uint32_t expected_frames,
                                   std::span<const uint8_t> extradata, std::span<const uint8_t> raw_xma,
                                   std::vector<float>& interleaved_out, int& out_channels, int& out_rate,
                                   std::string* error) {
  static std::once_flag s_log_once;
  std::call_once(s_log_once, []() { av_log_set_level(AV_LOG_QUIET); });
  const size_t aligned_bytes = (raw_xma.size() / kXmaPacket) * kXmaPacket;
  if (aligned_bytes < kXmaPacket) {
    if (error) *error = "XMA payload shorter than one 2048-byte packet";
    return false;
  }
  const AVCodec* codec = avcodec_find_decoder(codec_id);
  if (!codec) {
    if (error)
      *error = (codec_id == AV_CODEC_ID_XMA1) ? "AV_CODEC_ID_XMA1 decoder unavailable"
                                              : "AV_CODEC_ID_XMA2 decoder unavailable";
    return false;
  }
  AVCodecContext* ctx = avcodec_alloc_context3(codec);
  if (!ctx) {
    if (error) *error = "avcodec_alloc_context3 failed";
    return false;
  }
  ctx->channels = ch;
  ctx->sample_rate = rate;
  ctx->block_align = int(kXmaPacket);
  ctx->bits_per_coded_sample = 16;
  ctx->extradata_size = int(extradata.size());
  ctx->extradata = static_cast<uint8_t*>(av_mallocz(extradata.size() + AV_INPUT_BUFFER_PADDING_SIZE));
  if (!ctx->extradata) {
    avcodec_free_context(&ctx);
    if (error) *error = "extradata allocation failed";
    return false;
  }
  if (!extradata.empty()) std::memcpy(ctx->extradata, extradata.data(), extradata.size());

  // avcodec_open2 is not guaranteed thread-safe across concurrent threads in FFmpeg 4.x.
  static std::mutex s_open_mu;
  int open_rc = 0;
  {
    std::lock_guard<std::mutex> lk(s_open_mu);
    open_rc = avcodec_open2(ctx, codec, nullptr);
  }
  if (open_rc < 0) {
    avcodec_free_context(&ctx);
    if (error) *error = "avcodec_open2(XMA) failed";
    return false;
  }
  AVPacket* pkt = av_packet_alloc();
  AVFrame* frame = av_frame_alloc();
  if (!pkt || !frame) {
    if (pkt) av_packet_free(&pkt);
    if (frame) av_frame_free(&frame);
    avcodec_free_context(&ctx);
    if (error) *error = "packet/frame allocation failed";
    return false;
  }
  auto drain = [&]() {
    while (avcodec_receive_frame(ctx, frame) == 0) {
      append_decoded_avframe(frame, ch, interleaved_out);
      av_frame_unref(frame);
    }
  };
  constexpr size_t kMaxSaneFrames = 48000ull * 900ull;  // 15 min @ 48 kHz
  const size_t max_expected_frames = std::min<size_t>(kMaxSaneFrames, aligned_bytes * 16ull + 65536ull);
  if (expected_frames > 0 && size_t(expected_frames) <= max_expected_frames) {
    interleaved_out.reserve(size_t(expected_frames + 4096) * size_t(ch));
  }
  for (size_t off = 0; off + kXmaPacket <= aligned_bytes; off += kXmaPacket) {
    if (av_new_packet(pkt, int(kXmaPacket)) < 0) break;
    std::memcpy(pkt->data, raw_xma.data() + off, kXmaPacket);
    int eagain_retries = 0;
    for (;;) {
      const int sr = avcodec_send_packet(ctx, pkt);
      if (sr == AVERROR(EAGAIN)) {
        const size_t before = interleaved_out.size();
        drain();
        if (interleaved_out.size() == before && ++eagain_retries > 16) break;
        continue;
      }
      if (sr >= 0) drain();
      break;
    }
    av_packet_unref(pkt);
  }
  avcodec_send_packet(ctx, nullptr);
  drain();
  av_frame_free(&frame);
  av_packet_free(&pkt);
  avcodec_free_context(&ctx);
  if (interleaved_out.empty()) {
    if (error) *error = "XMA decoder produced 0 frames";
    return false;
  }
  if (expected_frames > 0 && size_t(expected_frames) <= max_expected_frames) {
    interleaved_out.resize(size_t(expected_frames) * size_t(ch), 0.0f);
  }
  out_channels = ch;
  out_rate = rate;
  return true;
}
#endif

}  // namespace

bool has_inprocess_xma2_decoder() {
#ifdef SHIFT_HAVE_INPROCESS_XMA2
  return true;
#else
  return false;
#endif
}

bool decode_xma2_interleaved(const FsbSample& s, std::span<const uint8_t> raw_xma, std::vector<float>& interleaved_out,
                             int& out_channels, int& out_rate, std::string* error) {
  interleaved_out.clear();
  out_channels = 0;
  out_rate = 0;
#ifndef SHIFT_HAVE_INPROCESS_XMA2
  (void)s;
  (void)raw_xma;
  if (error) *error = "in-process XMA2 decoder not enabled";
  return false;
#else
  const int ch = std::clamp<int>(s.channels ? s.channels : 1, 1, 8);
  const int rate = s.rate > 0 ? s.rate : 48000;
  const size_t aligned_bytes = (raw_xma.size() / kXmaPacket) * kXmaPacket;
  if (aligned_bytes < kXmaPacket) {
    if (error) *error = "XMA2 payload shorter than one 2048-byte packet";
    return false;
  }
  // Build standard 34-byte XMA2WAVEFORMATEX extradata (matches xma2_wave() speaker masks).
  const uint16_t num_streams = uint16_t((ch + 1) / 2);
  uint32_t channel_mask = 0x3u;
  switch (ch) {
    case 1:
      channel_mask = 0x4u;
      break;  // FC
    case 2:
      channel_mask = 0x3u;
      break;  // FL | FR
    case 4:
      channel_mask = 0x33u;
      break;  // FL | FR | BL | BR (quad)
    case 6:
      channel_mask = 0x3Fu;
      break;  // 5.1 (FL|FR|FC|LFE|BL|BR)
    case 8:
      channel_mask = 0x63Fu;
      break;  // 7.1
    default:
      channel_mask = (1u << ch) - 1u;
      break;
  }
  const uint16_t block_count = std::max<uint16_t>(1u, s.xma_block_count);
  const uint32_t bytes_per_block =
      (block_count > 1u)
          ? uint32_t((((aligned_bytes + block_count - 1u) / block_count + kXmaPacket - 1u) / kXmaPacket) * kXmaPacket)
          : uint32_t(raw_xma.size());
  const bool looping = (s.mode & 0x02u) != 0 && s.loop_end > s.loop_start && s.loop_end <= s.frames;
  const uint32_t loop_begin = looping ? s.loop_start : 0u;
  const uint32_t loop_length = looping ? (s.loop_end - s.loop_start) : 0u;
  std::vector<uint8_t> extra;
  extra.reserve(34);
  put16_le(extra, num_streams);
  put32_le(extra, channel_mask);
  put32_le(extra, s.frames);
  put32_le(extra, bytes_per_block);
  put32_le(extra, 0);                  // play begin
  put32_le(extra, s.frames);           // play length
  put32_le(extra, loop_begin);         // loop begin
  put32_le(extra, loop_length);        // loop length
  extra.push_back(looping ? 255 : 0);  // loop count
  extra.push_back(4);                  // encoder version
  put16_le(extra, block_count);        // block count
  return decode_xma_packets_with_codec(AV_CODEC_ID_XMA2, ch, rate, s.frames, extra, raw_xma, interleaved_out,
                                       out_channels, out_rate, error);
#endif
}

bool decode_xma2_mono(const FsbSample& s, std::span<const uint8_t> raw_xma, PcmSample& out, std::string* error) {
  std::vector<float> inter;
  int ch = 0, rate = 0;
  if (!decode_xma2_interleaved(s, raw_xma, inter, ch, rate, error)) return false;
  const size_t frames = inter.size() / size_t(std::max(1, ch));
  out.rate = rate;
  out.data.resize(frames);
  if (ch == 1) {
    std::copy_n(inter.data(), frames, out.data.data());
  } else {
    const float inv = 1.0f / float(ch);
    for (size_t i = 0; i < frames; ++i) {
      float acc = 0.0f;
      for (int c = 0; c < ch; ++c) acc += inter[i * size_t(ch) + size_t(c)];
      out.data[i] = acc * inv;
    }
  }
  return !out.data.empty();
}

bool decode_fsb_subsound_mono(const std::filesystem::path& bank_path, uint32_t subsound, PcmSample& out,
                              const std::filesystem::path& ffmpeg_fallback, const std::filesystem::path& temp_dir) {
  FsbSample s{};
  if (!get_cached_fsb4_sample(bank_path, subsound, s) || s.bytes == 0) return false;
  const int rate = s.rate > 0 ? s.rate : 48000;
  if (s.xma()) {
    std::vector<uint8_t> clip_bytes;
    if (!read_file_range(bank_path, s.offset, s.bytes, clip_bytes)) return false;
    const auto span = std::span<const uint8_t>(clip_bytes);
    if (decode_xma2_mono(s, span, out, nullptr)) return true;
    std::vector<float> inter;
    int ch = 0, dr = 0;
    if (!decode_xma2_via_cli(s, span, ffmpeg_fallback, temp_dir, inter, ch, dr)) return false;
    const size_t frames = inter.size() / size_t(std::max(1, ch));
    out.rate = dr;
    out.data.resize(frames);
    const float inv = 1.0f / float(std::max(1, ch));
    for (size_t i = 0; i < frames; ++i) {
      float acc = 0.0f;
      for (int c = 0; c < ch; ++c) acc += inter[i * size_t(ch) + size_t(c)];
      out.data[i] = acc * inv;
    }
    return !out.data.empty();
  }
  constexpr uint32_t kCompressedMask = 0x0BC00200u;  // MPEG | IMAADPCM | XMA | GCADPCM | CELT
  if ((s.mode & 0x00000010u) != 0u && (s.mode & kCompressedMask) == 0u) {
    std::vector<uint8_t> raw;
    if (!read_file_range(bank_path, s.offset, s.bytes, raw)) return false;
    const size_t ch = std::max<size_t>(1u, s.channels);
    const size_t frames = raw.size() / (2u * ch);
    if (frames == 0u) return false;
    out.rate = rate;
    out.data.resize(frames);
    const float inv = 1.0f / float(ch);
    for (size_t i = 0; i < frames; ++i) {
      float acc = 0.0f;
      for (size_t c = 0; c < ch; ++c) {
        const size_t at = (i * ch + c) * 2u;
        const int16_t v = static_cast<int16_t>(uint16_t(raw[at]) | (uint16_t(raw[at + 1u]) << 8));
        acc += float(v) / 32768.0f;
      }
      out.data[i] = acc * inv;
    }
    return true;
  }
  auto src = make_fsb_mpeg_source(bank_path, s.offset, s.bytes, rate);
  if (src && src->open()) {
    out.rate = src->rate();
    out.data.clear();
    const size_t max_frames =
        std::min<size_t>(size_t(std::max(1, out.rate)) * 7200ull,
                         std::max<size_t>(size_t(std::max(1, out.rate)) * 3600ull, size_t(s.frames) + 65536ull));
    float tmp[2048 * 2];
    while (out.data.size() < max_frames) {
      const int64_t got = src->read(tmp, 2048);
      if (got <= 0) break;
      for (int64_t i = 0; i < got; ++i) out.data.push_back(0.5f * (tmp[2 * i] + tmp[2 * i + 1]));
    }
    return !out.data.empty();
  }
  return false;
}

bool decode_fsb_subsound_stereo(const std::filesystem::path& bank_path, uint32_t subsound,
                                std::vector<float>& stereo_interleaved, int& out_rate,
                                const std::filesystem::path& ffmpeg_fallback, const std::filesystem::path& temp_dir) {
  stereo_interleaved.clear();
  out_rate = 0;
  FsbSample s{};
  if (!get_cached_fsb4_sample(bank_path, subsound, s) || s.bytes == 0) return false;
  const int rate = s.rate > 0 ? s.rate : 48000;
  if (s.xma()) {
    std::vector<uint8_t> clip_bytes;
    if (!read_file_range(bank_path, s.offset, s.bytes, clip_bytes)) return false;
    const auto span = std::span<const uint8_t>(clip_bytes);
    std::vector<float> inter;
    int ch = 0, dr = 0;
    if (!decode_xma2_interleaved(s, span, inter, ch, dr, nullptr) &&
        !decode_xma2_via_cli(s, span, ffmpeg_fallback, temp_dir, inter, ch, dr)) {
      return false;
    }
    const size_t frames = inter.size() / size_t(std::max(1, ch));
    out_rate = dr;
    if (ch == 2) {
      stereo_interleaved = std::move(inter);
    } else if (ch == 1) {
      stereo_interleaved.resize(frames * 2);
      for (size_t i = 0; i < frames; ++i) {
        stereo_interleaved[2 * i] = inter[i];
        stereo_interleaved[2 * i + 1] = inter[i];
      }
    } else if (ch >= 6) {
      // Standard 5.1 -> stereo fold (FL, FR, C, LFE, RL, RR).
      stereo_interleaved.resize(frames * 2);
      constexpr float kFold = 0.70710678f;
      for (size_t i = 0; i < frames; ++i) {
        const float* f = &inter[i * size_t(ch)];
        stereo_interleaved[2 * i] = std::clamp(f[0] + kFold * f[2] + kFold * f[4], -1.0f, 1.0f);
        stereo_interleaved[2 * i + 1] = std::clamp(f[1] + kFold * f[2] + kFold * f[5], -1.0f, 1.0f);
      }
    } else {
      stereo_interleaved.resize(frames * 2);
      for (size_t i = 0; i < frames; ++i) {
        stereo_interleaved[2 * i] = inter[i * size_t(ch)];
        stereo_interleaved[2 * i + 1] = inter[i * size_t(ch) + 1];
      }
    }
    return !stereo_interleaved.empty();
  }
  auto src = make_fsb_mpeg_source(bank_path, s.offset, s.bytes, rate);
  if (src && src->open()) {
    out_rate = src->rate();
    const size_t max_samples =
        std::min<size_t>(size_t(std::max(1, out_rate)) * 7200ull,
                         std::max<size_t>(size_t(std::max(1, out_rate)) * 3600ull, size_t(s.frames) + 65536ull)) *
        2ull;
    float tmp[2048 * 2];
    while (stereo_interleaved.size() < max_samples) {
      const int64_t got = src->read(tmp, 2048);
      if (got <= 0) break;
      stereo_interleaved.insert(stereo_interleaved.end(), tmp, tmp + size_t(got) * 2);
    }
    return !stereo_interleaved.empty();
  }
  return false;
}

bool parse_riff_xma_header(std::span<const uint8_t> bytes, RiffXmaInfo& out, std::string* error) {
  out = RiffXmaInfo{};
  auto fail = [&](const char* msg) {
    if (error) *error = msg;
    return false;
  };
  if (bytes.size() < 20 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
      std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
    return fail("not a RIFF/WAVE XMA buffer");
  }
  auto rd16 = [](const uint8_t* p) -> uint16_t { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); };
  auto rd32 = [](const uint8_t* p) -> uint32_t {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
  };

  bool got_fmt = false;
  bool got_data = false;
  size_t pos = 12;
  while (pos + 8 <= bytes.size()) {
    const uint8_t* hdr = bytes.data() + pos;
    const uint32_t csz = rd32(hdr + 4);
    const size_t body = pos + 8;
    if (body + csz > bytes.size()) break;
    if (std::memcmp(hdr, "fmt ", 4) == 0 && csz >= 16) {
      out.format_tag = rd16(bytes.data() + body);
      if (out.format_tag == 0x0165u && csz >= 32) {
        // XMAWAVEFORMAT: 12-byte header + num_streams * 20-byte XMASTREAMFORMAT.
        const uint16_t num_streams = std::max<uint16_t>(1u, rd16(bytes.data() + body + 8));
        int total_ch = 0;
        int rate = 0;
        for (uint16_t si = 0; si < num_streams && body + 12 + size_t(si + 1) * 20 <= body + csz; ++si) {
          const uint8_t* st = bytes.data() + body + 12 + size_t(si) * 20;
          if (rate == 0) rate = int(rd32(st + 4));
          total_ch += int(st[17]);
        }
        out.channels = std::clamp(total_ch > 0 ? total_ch : 2, 1, 8);
        out.sample_rate = rate > 0 ? rate : 48000;
        const size_t xma1_extra_sz = 8u + size_t(num_streams) * 20u;
        if (csz >= 4u + xma1_extra_sz) {
          out.xma1_extradata.assign(bytes.data() + body + 4u, bytes.data() + body + 4u + xma1_extra_sz);
        }
        got_fmt = true;
      } else if (out.format_tag == 0x0166u && csz >= 52) {
        // XMA2WAVEFORMATEX: standard 18-byte WAVEFORMATEX + 34-byte XMA2 extra.
        out.channels = std::clamp<int>(rd16(bytes.data() + body + 2), 1, 8);
        out.sample_rate = int(rd32(bytes.data() + body + 4));
        out.sample_frames = rd32(bytes.data() + body + 24);
        out.block_count = std::max<uint16_t>(1u, rd16(bytes.data() + body + 50));
        got_fmt = true;
      } else {
        return fail("unsupported RIFF XMA format tag");
      }
    } else if (std::memcmp(hdr, "data", 4) == 0) {
      out.data_offset = body;
      out.data_size = csz;
      got_data = true;
    }
    pos = body + csz + (csz & 1u);
  }
  if (!got_fmt || !got_data || out.data_size == 0) {
    return fail("RIFF XMA missing fmt or data chunk");
  }
  return true;
}

bool decode_loose_xma_interleaved(std::span<const uint8_t> riff_bytes, std::vector<float>& interleaved_out,
                                  int& out_channels, int& out_rate, std::string* error) {
  RiffXmaInfo info;
  if (!parse_riff_xma_header(riff_bytes, info, error)) return false;
  const auto payload = riff_bytes.subspan(info.data_offset, info.data_size);
#ifdef SHIFT_HAVE_INPROCESS_XMA2
  if (info.format_tag == 0x0165u && !info.xma1_extradata.empty()) {
    interleaved_out.clear();
    out_channels = 0;
    out_rate = 0;
    return decode_xma_packets_with_codec(AV_CODEC_ID_XMA1, info.channels, info.sample_rate, info.sample_frames,
                                         info.xma1_extradata, payload, interleaved_out, out_channels, out_rate, error);
  }
#endif
  FsbSample s{};
  s.channels = uint16_t(info.channels);
  s.rate = info.sample_rate;
  s.frames = info.sample_frames;
  s.xma_block_count = info.block_count;
  return decode_xma2_interleaved(s, payload, interleaved_out, out_channels, out_rate, error);
}

bool decode_loose_xma_file(const std::filesystem::path& xma_path, std::vector<float>& interleaved_out,
                           int& out_channels, int& out_rate, std::string* error) {
  std::vector<uint8_t> bytes;
  if (!read_file_all(xma_path, bytes)) {
    if (error) *error = "failed to read XMA file: " + xma_path.string();
    return false;
  }
  return decode_loose_xma_interleaved(bytes, interleaved_out, out_channels, out_rate, error);
}

}  // namespace audio
