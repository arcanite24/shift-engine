// Pipe-based FFmpeg fallback + optional in-process libavformat/libavcodec FMV backend.
#include "fmv/fmv_internal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <system_error>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#endif

#if !defined(_WIN32) && defined(SHIFT_HAVE_FFMPEG_FMV)
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/imgutils.h>
#include <libavutil/log.h>
}
#endif

namespace carview {
namespace fmv_detail {

std::filesystem::path find_ffprobe_for(const std::filesystem::path& ffmpeg) {
  if (ffmpeg.empty()) return {};
  std::error_code ec;
  const auto probe = ffmpeg.parent_path() /
#ifdef _WIN32
                     "ffprobe.exe";
#else
                     "ffprobe";
#endif
  if (std::filesystem::exists(probe, ec)) return probe;
  return {};
}

std::string quote_arg(const std::string& s) {
  return "\"" + s + "\"";
}

PipeProcess open_pipe_read(const std::string& cmd) {
  PipeProcess out{};
#ifdef _WIN32
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;

  HANDLE read_pipe = nullptr;
  HANDLE write_pipe = nullptr;
  if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return out;
  SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

  HANDLE nul_in = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
  HANDLE nul_err = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);

  STARTUPINFOA si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdInput = (nul_in != INVALID_HANDLE_VALUE) ? nul_in : nullptr;
  si.hStdOutput = write_pipe;
  si.hStdError = (nul_err != INVALID_HANDLE_VALUE) ? nul_err : nullptr;

  PROCESS_INFORMATION pi{};
  std::string cmd_mut = cmd;
  const BOOL ok =
      CreateProcessA(nullptr, cmd_mut.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(write_pipe);
  if (nul_in != INVALID_HANDLE_VALUE) CloseHandle(nul_in);
  if (nul_err != INVALID_HANDLE_VALUE) CloseHandle(nul_err);

  if (!ok) {
    CloseHandle(read_pipe);
    return out;
  }
  CloseHandle(pi.hThread);
  const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(read_pipe), _O_RDONLY | _O_BINARY);
  if (fd < 0) {
    CloseHandle(read_pipe);
    TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hProcess);
    return out;
  }
  out.stream = _fdopen(fd, "rb");
  if (!out.stream) {
    _close(fd);
    TerminateProcess(pi.hProcess, 0);
    CloseHandle(pi.hProcess);
    return out;
  }
  out.win_process = pi.hProcess;
#elif defined(__EMSCRIPTEN__)
  (void)cmd;
#else
  int pipefd[2] = {-1, -1};
  if (::pipe(pipefd) != 0) return out;
  ::fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);

  const pid_t pid = ::fork();
  if (pid < 0) {
    ::close(pipefd[0]);
    ::close(pipefd[1]);
    return out;
  }
  if (pid == 0) {
    ::setpgid(0, 0);
    ::signal(SIGPIPE, SIG_DFL);
    ::close(pipefd[0]);
    if (pipefd[1] != STDOUT_FILENO) {
      while (::dup2(pipefd[1], STDOUT_FILENO) < 0 && errno == EINTR) {}
      ::close(pipefd[1]);
    }
    const int devnull = ::open("/dev/null", O_RDWR);
    if (devnull >= 0) {
      if (devnull != STDIN_FILENO) {
        while (::dup2(devnull, STDIN_FILENO) < 0 && errno == EINTR) {}
      }
      if (devnull != STDERR_FILENO) {
        while (::dup2(devnull, STDERR_FILENO) < 0 && errno == EINTR) {}
      }
      if (devnull != STDIN_FILENO && devnull != STDOUT_FILENO && devnull != STDERR_FILENO) ::close(devnull);
    }
    ::execl("/bin/sh", "sh", "-c", cmd.c_str(), static_cast<char*>(nullptr));
    ::_exit(127);
  }
  ::setpgid(pid, pid);
  ::close(pipefd[1]);
  out.stream = ::fdopen(pipefd[0], "rb");
  if (!out.stream) {
    ::close(pipefd[0]);
    ::kill(-pid, SIGKILL);
    ::kill(pid, SIGKILL);
    int st = 0;
    while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return out;
  }
  out.posix_pid = int64_t(pid);
#endif
  return out;
}

void close_pipe(PipeProcess& p, bool abort_early) {
#ifdef _WIN32
  if (p.stream) {
    std::fclose(p.stream);
    p.stream = nullptr;
  }
  if (p.win_process) {
    HANDLE proc = static_cast<HANDLE>(p.win_process);
    const DWORD wait_ms = abort_early ? 25u : 2000u;
    if (WaitForSingleObject(proc, wait_ms) == WAIT_TIMEOUT) {
      TerminateProcess(proc, 0);
      WaitForSingleObject(proc, 200u);
    }
    CloseHandle(proc);
    p.win_process = nullptr;
  }
#elif defined(__EMSCRIPTEN__)
  (void)p;
  (void)abort_early;
#else
  if (p.stream) {
    std::fclose(p.stream);
    p.stream = nullptr;
  }
  if (p.posix_pid > 0) {
    const pid_t pid = static_cast<pid_t>(p.posix_pid);
    int st = 0;
    if (abort_early) {
      if (::kill(-pid, SIGTERM) != 0) ::kill(pid, SIGTERM);
      bool reaped = false;
      for (int i = 0; i < 10; ++i) {
        const pid_t r = ::waitpid(pid, &st, WNOHANG);
        if (r == pid || (r < 0 && errno != EINTR)) {
          reaped = true;
          break;
        }
        ::usleep(5000);
      }
      if (!reaped) {
        ::kill(-pid, SIGKILL);
        ::kill(pid, SIGKILL);
        while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
      }
    } else {
      while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    }
    p.posix_pid = -1;
  }
#endif
}

}  // namespace fmv_detail

#if !defined(_WIN32) && defined(SHIFT_HAVE_FFMPEG_FMV)
namespace {

struct AvMemReader {
  const uint8_t* data = nullptr;
  size_t size = 0;
  size_t pos = 0;
};

int av_mem_read(void* opaque, uint8_t* buf, int buf_size) {
  auto* m = static_cast<AvMemReader*>(opaque);
  if (!m || m->pos >= m->size) return AVERROR_EOF;
  const size_t avail = m->size - m->pos;
  const size_t take = std::min(avail, size_t(std::max(0, buf_size)));
  std::memcpy(buf, m->data + m->pos, take);
  m->pos += take;
  return int(take);
}

int64_t av_mem_seek(void* opaque, int64_t offset, int whence) {
  auto* m = static_cast<AvMemReader*>(opaque);
  if (!m) return AVERROR(EINVAL);
  if (whence == AVSEEK_SIZE) return int64_t(m->size);
  int64_t base = 0;
  if (whence == SEEK_CUR)
    base = int64_t(m->pos);
  else if (whence == SEEK_END)
    base = int64_t(m->size);
  const int64_t next = base + offset;
  if (next < 0 || size_t(next) > m->size) return AVERROR(EINVAL);
  m->pos = size_t(next);
  return next;
}

bool ff_open_mem_format(AvMemReader& mem, AVFormatContext** out_fmt, AVIOContext** out_avio) {
  *out_fmt = nullptr;
  *out_avio = nullptr;
  constexpr int kIoBuf = 32768;
  auto* io_buf = static_cast<uint8_t*>(av_malloc(kIoBuf));
  if (!io_buf) return false;
  AVIOContext* avio = avio_alloc_context(io_buf, kIoBuf, 0, &mem, &av_mem_read, nullptr, &av_mem_seek);
  if (!avio) {
    av_free(io_buf);
    return false;
  }
  AVFormatContext* fmt = avformat_alloc_context();
  if (!fmt) {
    av_free(avio->buffer);
    avio_context_free(&avio);
    return false;
  }
  fmt->pb = avio;
  fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
  if (avformat_open_input(&fmt, nullptr, nullptr, nullptr) < 0 || !fmt) {
    av_free(avio->buffer);
    avio_context_free(&avio);
    return false;
  }
  *out_fmt = fmt;
  *out_avio = avio;
  return true;
}

void ff_close_mem_format(AVFormatContext*& fmt, AVIOContext*& avio) {
  if (fmt) avformat_close_input(&fmt);
  if (avio) {
    av_free(avio->buffer);
    avio_context_free(&avio);
  }
}

void convert_yuv420p_to_rgba_scaled(const AVFrame* frame, uint8_t* dst, int dst_w, int dst_h) {
  const int src_w = frame->width;
  const int src_h = frame->height;
  if (src_w <= 0 || src_h <= 0 || !frame->data[0] || !frame->data[1] || !frame->data[2]) return;
  const uint8_t* y_plane = frame->data[0];
  const uint8_t* u_plane = frame->data[1];
  const uint8_t* v_plane = frame->data[2];
  const int y_stride = frame->linesize[0];
  const int u_stride = frame->linesize[1];
  const int v_stride = frame->linesize[2];
  const bool same_size = (src_w == dst_w && src_h == dst_h);
  for (int y = 0; y < dst_h; ++y) {
    const int sy = same_size ? y : int((int64_t(y) * src_h) / dst_h);
    const uint8_t* y_row = y_plane + int64_t(sy) * y_stride;
    const uint8_t* u_row = u_plane + int64_t(sy >> 1) * u_stride;
    const uint8_t* v_row = v_plane + int64_t(sy >> 1) * v_stride;
    uint8_t* out = dst + size_t(y) * size_t(dst_w) * 4;
    if (same_size) {
      for (int x = 0; x < dst_w; ++x) {
        const int Y = int(y_row[x]) - 16;
        const int U = int(u_row[x >> 1]) - 128;
        const int V = int(v_row[x >> 1]) - 128;
        const int c = (Y > 0 ? Y : 0) * 298;
        out[4 * x + 0] = uint8_t(std::clamp((c + 409 * V + 128) >> 8, 0, 255));
        out[4 * x + 1] = uint8_t(std::clamp((c - 100 * U - 208 * V + 128) >> 8, 0, 255));
        out[4 * x + 2] = uint8_t(std::clamp((c + 516 * U + 128) >> 8, 0, 255));
        out[4 * x + 3] = 255;
      }
      continue;
    }
    for (int x = 0; x < dst_w; ++x) {
      const int sx = int((int64_t(x) * src_w) / dst_w);
      const int Y = int(y_row[sx]) - 16;
      const int U = int(u_row[sx >> 1]) - 128;
      const int V = int(v_row[sx >> 1]) - 128;
      const int c = (Y > 0 ? Y : 0) * 298;
      out[4 * x + 0] = uint8_t(std::clamp((c + 409 * V + 128) >> 8, 0, 255));
      out[4 * x + 1] = uint8_t(std::clamp((c - 100 * U - 208 * V + 128) >> 8, 0, 255));
      out[4 * x + 2] = uint8_t(std::clamp((c + 516 * U + 128) >> 8, 0, 255));
      out[4 * x + 3] = 255;
    }
  }
}

bool ff_probe_format(AVFormatContext* fmt, FmvProbeInfo& out) {
  if (avformat_find_stream_info(fmt, nullptr) < 0) return false;
  if (fmt->duration > 0) out.duration_s = double(fmt->duration) / double(AV_TIME_BASE);
  for (unsigned i = 0; i < fmt->nb_streams; ++i) {
    const AVStream* st = fmt->streams[i];
    if (!st || !st->codecpar) continue;
    if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && out.width == 0) {
      out.width = st->codecpar->width;
      out.height = st->codecpar->height;
      const AVRational fr = st->avg_frame_rate.num > 0 ? st->avg_frame_rate : st->r_frame_rate;
      if (fr.num > 0 && fr.den > 0) out.fps = double(fr.num) / double(fr.den);
    } else if (st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
      out.has_audio = true;
      ++out.audio_streams;
    }
  }
  return out.width > 0 && out.height > 0;
}

bool ff_decode_frame_from_format(AVFormatContext* fmt, double time_s, int target_w, int target_h,
                                 std::vector<uint8_t>& out_rgba, std::string* error) {
  if (avformat_find_stream_info(fmt, nullptr) < 0) return false;
  int vidx = -1;
  for (unsigned i = 0; i < fmt->nb_streams; ++i) {
    if (fmt->streams[i]->codecpar && fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
      vidx = int(i);
      break;
    }
  }
  if (vidx < 0) return false;
  const AVCodec* dec = avcodec_find_decoder(fmt->streams[vidx]->codecpar->codec_id);
  AVCodecContext* vctx = dec ? avcodec_alloc_context3(dec) : nullptr;
  if (!vctx || avcodec_parameters_to_context(vctx, fmt->streams[vidx]->codecpar) < 0 ||
      avcodec_open2(vctx, dec, nullptr) < 0) {
    if (vctx) avcodec_free_context(&vctx);
    return false;
  }
  if (time_s > 0.0) {
    av_seek_frame(fmt, -1, int64_t(time_s * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(vctx);
  }
  AVPacket* pkt = av_packet_alloc();
  AVFrame* fr = av_frame_alloc();
  bool got = false;
  while (pkt && fr && av_read_frame(fmt, pkt) >= 0) {
    if (pkt->stream_index == vidx && avcodec_send_packet(vctx, pkt) >= 0) {
      if (avcodec_receive_frame(vctx, fr) == 0) {
        out_rgba.resize(size_t(target_w) * size_t(target_h) * 4);
        convert_yuv420p_to_rgba_scaled(fr, out_rgba.data(), target_w, target_h);
        got = true;
      }
    }
    av_packet_unref(pkt);
    if (got) break;
  }
  if (fr) av_frame_free(&fr);
  if (pkt) av_packet_free(&pkt);
  avcodec_free_context(&vctx);
  if (!got && error) *error = "libavcodec decoded no video frame";
  return got;
}

void ff_convert_audio_frame(const AVFrame* af, std::vector<float>& inter_buf, std::vector<float>& stereo_buf,
                            std::vector<float>& resamp_buf, std::vector<float>& out_stereo) {
  out_stereo.clear();
  const int nb = af->nb_samples;
  const int ch = std::max(1, af->channels);
  const int sr = af->sample_rate > 0 ? af->sample_rate : FmvPlayer::kAudioRate;
  if (nb <= 0) return;
  inter_buf.resize(size_t(nb) * size_t(ch));
  if (af->format == AV_SAMPLE_FMT_FLTP) {
    for (int i = 0; i < nb; ++i) {
      for (int c = 0; c < ch; ++c) {
        inter_buf[size_t(i) * size_t(ch) + size_t(c)] = reinterpret_cast<const float*>(af->extended_data[c])[i];
      }
    }
  } else if (af->format == AV_SAMPLE_FMT_FLT) {
    std::memcpy(inter_buf.data(), af->data[0], inter_buf.size() * sizeof(float));
  } else if (af->format == AV_SAMPLE_FMT_S16P) {
    for (int i = 0; i < nb; ++i) {
      for (int c = 0; c < ch; ++c) {
        inter_buf[size_t(i) * size_t(ch) + size_t(c)] =
            float(reinterpret_cast<const int16_t*>(af->extended_data[c])[i]) / 32768.0f;
      }
    }
  } else if (af->format == AV_SAMPLE_FMT_S16) {
    const auto* src = reinterpret_cast<const int16_t*>(af->data[0]);
    for (size_t i = 0; i < inter_buf.size(); ++i) inter_buf[i] = float(src[i]) / 32768.0f;
  } else {
    std::fill(inter_buf.begin(), inter_buf.end(), 0.0f);
  }
  stereo_buf.resize(size_t(nb) * 2);
  downmix_interleaved_to_stereo(inter_buf.data(), ch, size_t(nb), stereo_buf.data());
  if (sr == FmvPlayer::kAudioRate) {
    out_stereo = stereo_buf;
    return;
  }
  const size_t out_n =
      std::max<size_t>(1, size_t(std::llround(double(nb) * double(FmvPlayer::kAudioRate) / double(sr))));
  resamp_buf.resize(out_n * 2);
  const double step = double(nb) / double(out_n);
  for (size_t i = 0; i < out_n; ++i) {
    const double pos = double(i) * step;
    const size_t k0 = std::min(size_t(nb - 1), size_t(pos));
    const size_t k1 = std::min(size_t(nb - 1), k0 + 1);
    const float frac = float(pos - double(k0));
    resamp_buf[2 * i] = stereo_buf[2 * k0] + (stereo_buf[2 * k1] - stereo_buf[2 * k0]) * frac;
    resamp_buf[2 * i + 1] = stereo_buf[2 * k0 + 1] + (stereo_buf[2 * k1 + 1] - stereo_buf[2 * k0 + 1]) * frac;
  }
  out_stereo = resamp_buf;
}

AVCodecContext* ff_open_stream_decoder(AVFormatContext* fmt, int stream_idx) {
  if (stream_idx < 0) return nullptr;
  const AVCodec* dec = avcodec_find_decoder(fmt->streams[stream_idx]->codecpar->codec_id);
  if (!dec) return nullptr;
  AVCodecContext* ctx = avcodec_alloc_context3(dec);
  if (!ctx || avcodec_parameters_to_context(ctx, fmt->streams[stream_idx]->codecpar) < 0) {
    if (ctx) avcodec_free_context(&ctx);
    return nullptr;
  }
  if (fmt->streams[stream_idx]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
    ctx->thread_count = int(std::clamp<unsigned>(std::thread::hardware_concurrency() / 2u, 2u, 4u));
  }
  if (avcodec_open2(ctx, dec, nullptr) < 0) {
    avcodec_free_context(&ctx);
    return nullptr;
  }
  return ctx;
}

}  // namespace

namespace fmv_detail {

bool ff_probe_wmv(const std::filesystem::path& wmv_path, FmvProbeInfo& out) {
  av_log_set_level(AV_LOG_QUIET);
  AVFormatContext* fmt = nullptr;
  if (avformat_open_input(&fmt, wmv_path.string().c_str(), nullptr, nullptr) < 0 || !fmt) return false;
  const bool ok = ff_probe_format(fmt, out);
  avformat_close_input(&fmt);
  return ok;
}

bool ff_probe_wmv_bytes(std::span<const uint8_t> bytes, FmvProbeInfo& out) {
  av_log_set_level(AV_LOG_QUIET);
  AvMemReader mem{bytes.data(), bytes.size(), 0};
  AVFormatContext* fmt = nullptr;
  AVIOContext* avio = nullptr;
  if (!ff_open_mem_format(mem, &fmt, &avio)) return false;
  const bool ok = ff_probe_format(fmt, out);
  ff_close_mem_format(fmt, avio);
  return ok;
}

bool ff_decode_frame_wmv(const std::filesystem::path& wmv_path, double time_s, int target_w, int target_h,
                         std::vector<uint8_t>& out_rgba, std::string* error) {
  av_log_set_level(AV_LOG_QUIET);
  AVFormatContext* fmt = nullptr;
  if (avformat_open_input(&fmt, wmv_path.string().c_str(), nullptr, nullptr) < 0 || !fmt) {
    if (error) *error = "libavformat failed to open " + wmv_path.string();
    return false;
  }
  const bool ok = ff_decode_frame_from_format(fmt, time_s, target_w, target_h, out_rgba, error);
  avformat_close_input(&fmt);
  return ok;
}

bool ff_decode_frame_wmv_bytes(std::span<const uint8_t> bytes, double time_s, int target_w, int target_h,
                               std::vector<uint8_t>& out_rgba, std::string* error) {
  av_log_set_level(AV_LOG_QUIET);
  AvMemReader mem{bytes.data(), bytes.size(), 0};
  AVFormatContext* fmt = nullptr;
  AVIOContext* avio = nullptr;
  if (!ff_open_mem_format(mem, &fmt, &avio)) {
    if (error) *error = "libavformat failed to open in-memory WMV stream";
    return false;
  }
  const bool ok = ff_decode_frame_from_format(fmt, time_s, target_w, target_h, out_rgba, error);
  ff_close_mem_format(fmt, avio);
  return ok;
}

}  // namespace fmv_detail

void FmvPlayer::ff_run_format(void* fmt_ptr, int target_video_id, int target_audio_id, int target_w, int target_h,
                              bool loop, bool decode_audio) {
  auto* fmt = static_cast<AVFormatContext*>(fmt_ptr);
  if (avformat_find_stream_info(fmt, nullptr) < 0) return;

  int vidx = -1;
  int aidx = -1;
  int matched_aidx = -1;
  for (unsigned i = 0; i < fmt->nb_streams; ++i) {
    const AVStream* st = fmt->streams[i];
    if (!st || !st->codecpar) continue;
    if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
      if (vidx < 0 || (target_video_id >= 0 && st->id == target_video_id)) vidx = int(i);
    } else if (st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
      if (aidx < 0) aidx = int(i);
      if (target_audio_id >= 0 && st->id == target_audio_id) matched_aidx = int(i);
    }
  }
  if (matched_aidx >= 0) aidx = matched_aidx;

  AVCodecContext* vctx = ff_open_stream_decoder(fmt, vidx);
  AVCodecContext* actx = decode_audio ? ff_open_stream_decoder(fmt, aidx) : nullptr;
  if (!actx) audio_eof_.store(true, std::memory_order_release);

  AVPacket* pkt = av_packet_alloc();
  AVFrame* fr = av_frame_alloc();
  std::vector<float> inter_buf;
  std::vector<float> stereo_buf;
  std::vector<float> resamp_buf;
  std::vector<float> audio_out;
  const size_t dst_bytes = size_t(target_w) * size_t(target_h) * 4;
  double pts_offset = 0.0;
  double last_pts = 0.0;

  while (vctx && pkt && fr && !stop_.load(std::memory_order_acquire)) {
    const bool v_full = video_queue_full();
    const bool a_full = !actx || (audio_ring_.available_read() >= size_t(kAudioRate) * 2);
    if (v_full && a_full) {
      std::this_thread::sleep_for(std::chrono::milliseconds(4));
      continue;
    }
    if (av_read_frame(fmt, pkt) < 0) {
      if (loop && av_seek_frame(fmt, -1, 0, AVSEEK_FLAG_BACKWARD) >= 0) {
        avcodec_flush_buffers(vctx);
        if (actx) avcodec_flush_buffers(actx);
        pts_offset = last_pts + (1.0 / std::max(1.0, fps_));
        continue;
      }
      break;
    }
    if (pkt->stream_index == vidx && avcodec_send_packet(vctx, pkt) >= 0) {
      while (avcodec_receive_frame(vctx, fr) == 0) {
        const int64_t best_ts = (fr->best_effort_timestamp != AV_NOPTS_VALUE) ? fr->best_effort_timestamp : 0;
        const double pts = pts_offset + std::max(0.0, double(best_ts) * av_q2d(fmt->streams[vidx]->time_base));
        last_pts = std::max(last_pts, pts);
        std::vector<uint8_t> rgba(dst_bytes);
        convert_yuv420p_to_rgba_scaled(fr, rgba.data(), target_w, target_h);
        push_video_frame(pts, std::move(rgba));
      }
    } else if (actx && pkt->stream_index == aidx) {
      const bool audio_stalled = a_full && (audio_ring_.available_write() < size_t(kAudioRate) / 2 ||
                                            audio_frames_played_.load(std::memory_order_acquire) == 0);
      if (!audio_stalled && avcodec_send_packet(actx, pkt) >= 0) {
        while (avcodec_receive_frame(actx, fr) == 0) {
          ff_convert_audio_frame(fr, inter_buf, stereo_buf, resamp_buf, audio_out);
          if (!audio_out.empty()) push_audio_stereo(audio_out.data(), audio_out.size());
        }
      }
    }
    av_packet_unref(pkt);
  }

  if (fr) av_frame_free(&fr);
  if (pkt) av_packet_free(&pkt);
  if (actx) avcodec_free_context(&actx);
  if (vctx) avcodec_free_context(&vctx);
}

void FmvPlayer::ff_worker(std::filesystem::path wmv_path, int target_video_id, int target_audio_id, int target_w,
                          int target_h, bool loop, bool decode_audio) {
  av_log_set_level(AV_LOG_QUIET);
  AVFormatContext* fmt = nullptr;
  if (avformat_open_input(&fmt, wmv_path.string().c_str(), nullptr, nullptr) >= 0 && fmt) {
    ff_run_format(fmt, target_video_id, target_audio_id, target_w, target_h, loop, decode_audio);
    avformat_close_input(&fmt);
  }
  video_eof_.store(true, std::memory_order_release);
  audio_eof_.store(true, std::memory_order_release);
}

void FmvPlayer::ff_worker_bytes(std::vector<uint8_t> bytes, int target_video_id, int target_audio_id, int target_w,
                                int target_h, bool loop, bool decode_audio) {
  av_log_set_level(AV_LOG_QUIET);
  AvMemReader mem{bytes.data(), bytes.size(), 0};
  AVFormatContext* fmt = nullptr;
  AVIOContext* avio = nullptr;
  if (ff_open_mem_format(mem, &fmt, &avio)) {
    ff_run_format(fmt, target_video_id, target_audio_id, target_w, target_h, loop, decode_audio);
    ff_close_mem_format(fmt, avio);
  }
  video_eof_.store(true, std::memory_order_release);
  audio_eof_.store(true, std::memory_order_release);
}
#endif

void FmvPlayer::video_worker(std::string cmd, int w, int h, double fps) {
  fmv_detail::PipeProcess pipe = fmv_detail::open_pipe_read(cmd);
  if (!pipe.stream) {
    video_eof_.store(true, std::memory_order_release);
    return;
  }
  const size_t frame_bytes = size_t(w) * size_t(h) * 4;
  int64_t idx = 0;
  while (!stop_.load(std::memory_order_acquire)) {
    if (video_queue_full()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(4));
      continue;
    }
    std::vector<uint8_t> rgba(frame_bytes);
    constexpr size_t kReadChunk = 65536;
    size_t got = 0;
    while (got < frame_bytes && !stop_.load(std::memory_order_relaxed)) {
      const size_t want = std::min(frame_bytes - got, kReadChunk);
      const size_t n = std::fread(rgba.data() + got, 1, want, pipe.stream);
      if (n == 0) break;
      got += n;
    }
    if (got < frame_bytes) break;
    push_video_frame(double(idx) / fps, std::move(rgba));
    ++idx;
  }
  fmv_detail::close_pipe(pipe, stop_.load(std::memory_order_acquire));
  video_eof_.store(true, std::memory_order_release);
}

void FmvPlayer::audio_worker(std::string cmd) {
  fmv_detail::PipeProcess pipe = fmv_detail::open_pipe_read(cmd);
  if (!pipe.stream) {
    audio_eof_.store(true, std::memory_order_release);
    return;
  }
  constexpr size_t kChunkFloats = 2048 * 2;
  float buf[kChunkFloats];
  while (!stop_.load(std::memory_order_acquire)) {
    if (audio_ring_.available_read() >= size_t(kAudioRate) * 2 || audio_ring_.available_write() < kChunkFloats) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      continue;
    }
    const size_t n = std::fread(buf, sizeof(float), kChunkFloats, pipe.stream);
    if (n == 0) break;
    push_audio_stereo(buf, n);
  }
  fmv_detail::close_pipe(pipe, stop_.load(std::memory_order_acquire));
  audio_eof_.store(true, std::memory_order_release);
}

#ifndef _WIN32
bool FmvPlayer::sync_to_pts(double target_pts_s) {
  if (!active_.load(std::memory_order_acquire) || target_pts_s < 0.0) return false;
  double t = target_pts_s;
  if (loop_ && duration_s_ > 0.0) {
    t = std::fmod(t, duration_s_);
    if (t < 0.0) t += duration_s_;
  }
  const double half_frame = 0.5 / std::max(1.0, fps_);
  std::lock_guard<std::mutex> lk(video_mu_);
  bool popped = false;
  while (!video_q_.empty() && video_q_.front().pts <= t + half_frame) {
    current_frame_pts_ = video_q_.front().pts;
    current_frame_ = std::move(video_q_.front().rgba);
    video_q_.pop_front();
    popped = true;
  }
  if (popped) ++frame_serial_;
  clock_s_ = t;
  return !current_frame_.empty();
}
#endif

}  // namespace carview
