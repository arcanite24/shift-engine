// Windows Media Foundation backend for carview_fmv (file paths + zero-temp-file VFS memory streams).
#include "fmv/fmv_internal.h"

#ifdef _WIN32

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <thread>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <objbase.h>
#include <shlwapi.h>
#include <windows.h>

#ifdef _MSC_VER
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")
#endif

namespace carview {
namespace {

struct MfSessionGuard {
  bool com_ok = false;
  bool mf_ok = false;
  MfSessionGuard() {
    const HRESULT hr_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    com_ok = SUCCEEDED(hr_com);
    if (SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET))) mf_ok = true;
  }
  ~MfSessionGuard() {
    if (mf_ok) MFShutdown();
    if (com_ok) CoUninitialize();
  }
};

struct MfVideoFormat {
  int src_w = 0;
  int src_h = 0;
  int stride = 0;
};

struct MfAudioFormat {
  bool enabled = false;
  int channels = 2;
  int rate = FmvPlayer::kAudioRate;
};

struct MfAudioResampleState {
  std::vector<float> downmix_scratch;
  std::vector<float> resample_scratch;
  double pos = 0.0;
  float prev[2] = {0.0f, 0.0f};
  bool have_prev = false;
};

void convert_bgra_to_rgba_scaled(const uint8_t* src, int src_w, int src_h, int src_stride, uint8_t* dst, int dst_w,
                                 int dst_h) {
  const bool flip_y = src_stride < 0;
  const int abs_stride = flip_y ? -src_stride : src_stride;
  const uint8_t* base = flip_y ? (src + int64_t(src_h - 1) * int64_t(abs_stride)) : src;
  for (int y = 0; y < dst_h; ++y) {
    const int sy = (src_h == dst_h) ? y : int((int64_t(y) * src_h) / dst_h);
    const uint8_t* row =
        flip_y ? (base - int64_t(sy) * int64_t(abs_stride)) : (base + int64_t(sy) * int64_t(abs_stride));
    uint8_t* out = dst + size_t(y) * size_t(dst_w) * 4;
    if (src_w == dst_w) {
      for (int x = 0; x < dst_w; ++x) {
        out[4 * x + 0] = row[4 * x + 2];
        out[4 * x + 1] = row[4 * x + 1];
        out[4 * x + 2] = row[4 * x + 0];
        out[4 * x + 3] = 255;
      }
      continue;
    }
    for (int x = 0; x < dst_w; ++x) {
      const int sx = int((int64_t(x) * src_w) / dst_w);
      out[4 * x + 0] = row[4 * sx + 2];
      out[4 * x + 1] = row[4 * sx + 1];
      out[4 * x + 2] = row[4 * sx + 0];
      out[4 * x + 3] = 255;
    }
  }
}

bool mf_create_reader_from_url(const std::filesystem::path& wmv_path, IMFSourceReader** out_reader) {
  *out_reader = nullptr;
  IMFAttributes* attrs = nullptr;
  if (FAILED(MFCreateAttributes(&attrs, 2))) return false;
  attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
  attrs->SetUINT32(MF_READWRITE_DISABLE_CONVERTERS, FALSE);
  const HRESULT hr = MFCreateSourceReaderFromURL(wmv_path.wstring().c_str(), attrs, out_reader);
  attrs->Release();
  return SUCCEEDED(hr) && *out_reader != nullptr;
}

bool mf_create_reader_from_bytes(std::span<const uint8_t> bytes, IMFSourceReader** out_reader) {
  *out_reader = nullptr;
  if (bytes.empty() || bytes.size() > size_t(std::numeric_limits<UINT>::max())) return false;
  IStream* mem_stream = SHCreateMemStream(bytes.data(), static_cast<UINT>(bytes.size()));
  if (!mem_stream) return false;

  IMFByteStream* byte_stream = nullptr;
  const HRESULT bs_hr = MFCreateMFByteStreamOnStream(mem_stream, &byte_stream);
  mem_stream->Release();
  if (FAILED(bs_hr) || !byte_stream) return false;

  IMFAttributes* bs_attrs = nullptr;
  if (SUCCEEDED(byte_stream->QueryInterface(IID_PPV_ARGS(&bs_attrs))) && bs_attrs) {
    bs_attrs->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"video/x-ms-wmv");
    bs_attrs->SetString(MF_BYTESTREAM_ORIGIN_NAME, L"memory.wmv");
    bs_attrs->Release();
  }

  IMFAttributes* attrs = nullptr;
  if (FAILED(MFCreateAttributes(&attrs, 2))) {
    byte_stream->Release();
    return false;
  }
  attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
  attrs->SetUINT32(MF_READWRITE_DISABLE_CONVERTERS, FALSE);
  const HRESULT hr = MFCreateSourceReaderFromByteStream(byte_stream, attrs, out_reader);
  attrs->Release();
  byte_stream->Release();
  return SUCCEEDED(hr) && *out_reader != nullptr;
}

void mf_read_video_format(IMFSourceReader* reader, DWORD stream_idx, int fallback_w, int fallback_h,
                          MfVideoFormat& fmt) {
  fmt.src_w = fallback_w;
  fmt.src_h = fallback_h;
  fmt.stride = fallback_w * 4;
  IMFMediaType* cur = nullptr;
  if (FAILED(reader->GetCurrentMediaType(stream_idx, &cur)) || !cur) return;
  UINT32 w = 0;
  UINT32 h = 0;
  if (SUCCEEDED(MFGetAttributeSize(cur, MF_MT_FRAME_SIZE, &w, &h)) && w > 0 && h > 0) {
    fmt.src_w = int(w);
    fmt.src_h = int(h);
  }
  UINT32 st_u32 = 0;
  if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &st_u32))) {
    fmt.stride = int(static_cast<int32_t>(st_u32));
  } else {
    fmt.stride = fmt.src_w * 4;
  }
  cur->Release();
}

void mf_read_audio_format(IMFSourceReader* reader, DWORD stream_idx, MfAudioFormat& fmt) {
  IMFMediaType* cur = nullptr;
  if (FAILED(reader->GetCurrentMediaType(stream_idx, &cur)) || !cur) return;
  UINT32 ch_u32 = 2u;
  if (SUCCEEDED(cur->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &ch_u32)) && ch_u32 > 0) {
    fmt.channels = int(ch_u32);
  }
  UINT32 sr_u32 = UINT32(FmvPlayer::kAudioRate);
  if (SUCCEEDED(cur->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &sr_u32)) && sr_u32 >= 8000u) {
    fmt.rate = int(sr_u32);
  }
  cur->Release();
}

bool mf_probe_reader(IMFSourceReader* reader, FmvProbeInfo& out) {
  IMFMediaType* vtype = nullptr;
  if (SUCCEEDED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &vtype)) && vtype) {
    UINT32 w = 0;
    UINT32 h = 0;
    if (SUCCEEDED(MFGetAttributeSize(vtype, MF_MT_FRAME_SIZE, &w, &h))) {
      out.width = int(w);
      out.height = int(h);
    }
    UINT32 num = 0;
    UINT32 den = 0;
    if (SUCCEEDED(MFGetAttributeRatio(vtype, MF_MT_FRAME_RATE, &num, &den)) && num > 0 && den > 0) {
      out.fps = double(num) / double(den);
    }
    vtype->Release();
  }

  PROPVARIANT dur_var;
  PropVariantInit(&dur_var);
  if (SUCCEEDED(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &dur_var))) {
    if (dur_var.vt == VT_UI8) {
      out.duration_s = double(dur_var.uhVal.QuadPart) * 1e-7;
    } else if (dur_var.vt == VT_I8) {
      out.duration_s = double(dur_var.hVal.QuadPart) * 1e-7;
    }
    PropVariantClear(&dur_var);
  }

  for (DWORD s = 0; s < 32; ++s) {
    IMFMediaType* st = nullptr;
    const HRESULT hr = reader->GetNativeMediaType(s, 0, &st);
    if (hr == MF_E_INVALIDSTREAMNUMBER) break;
    if (SUCCEEDED(hr) && st) {
      GUID major{};
      if (SUCCEEDED(st->GetMajorType(&major)) && major == MFMediaType_Audio) {
        out.has_audio = true;
        ++out.audio_streams;
      }
      st->Release();
    }
  }
  return out.width > 0 && out.height > 0;
}

bool mf_decode_frame_from_reader(IMFSourceReader* reader, double time_s, int target_w, int target_h,
                                 std::vector<uint8_t>& out_rgba, std::string* error) {
  reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
  reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

  IMFMediaType* rgb_type = nullptr;
  if (FAILED(MFCreateMediaType(&rgb_type))) return false;
  rgb_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
  rgb_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
  const HRESULT set_hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, rgb_type);
  rgb_type->Release();
  if (FAILED(set_hr)) {
    if (error) *error = "Media Foundation RGB32 setup failed";
    return false;
  }

  MfVideoFormat vfmt{};
  mf_read_video_format(reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, target_w, target_h, vfmt);

  const LONGLONG target_hns = (time_s > 0.0) ? LONGLONG(time_s * 1e7) : 0;
  if (target_hns > 0) {
    PROPVARIANT pos;
    PropVariantInit(&pos);
    pos.vt = VT_I8;
    pos.hVal.QuadPart = target_hns;
    reader->SetCurrentPosition(GUID_NULL, pos);
    PropVariantClear(&pos);
  }

  bool got_any = false;
  for (int attempt = 0; attempt < 240; ++attempt) {
    DWORD flags = 0;
    LONGLONG ts = 0;
    IMFSample* sample = nullptr;
    const HRESULT hr = reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &ts, &sample);
    if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
      if (sample) sample->Release();
      break;
    }
    if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
      mf_read_video_format(reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, target_w, target_h, vfmt);
    }
    if (!sample) continue;
    // ASF/WMV seeks to the preceding keyframe; advance until reaching `target_hns`.
    if (target_hns > 0 && ts + 160000 < target_hns && attempt < 239) {
      sample->Release();
      continue;
    }
    IMFMediaBuffer* buf = nullptr;
    if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
      BYTE* data = nullptr;
      DWORD cur_len = 0;
      if (SUCCEEDED(buf->Lock(&data, nullptr, &cur_len)) && data &&
          cur_len >= DWORD(std::abs(vfmt.stride) * vfmt.src_h)) {
        out_rgba.resize(size_t(target_w) * size_t(target_h) * 4);
        convert_bgra_to_rgba_scaled(data, vfmt.src_w, vfmt.src_h, vfmt.stride, out_rgba.data(), target_w, target_h);
        got_any = true;
        buf->Unlock();
      }
      buf->Release();
    }
    sample->Release();
    if (got_any) return true;
  }

  if (error) *error = "Media Foundation decoded no video frame";
  return false;
}

std::vector<DWORD> mf_query_asf_stream_ids(IMFSourceReader* reader) {
  std::vector<DWORD> asf_stream_ids;
  IMFMediaSource* media_src = nullptr;
  if (FAILED(reader->GetServiceForStream(MF_SOURCE_READER_MEDIASOURCE, GUID_NULL, IID_PPV_ARGS(&media_src))) ||
      !media_src) {
    return asf_stream_ids;
  }
  IMFPresentationDescriptor* pd = nullptr;
  if (SUCCEEDED(media_src->CreatePresentationDescriptor(&pd)) && pd) {
    DWORD sd_count = 0;
    if (SUCCEEDED(pd->GetStreamDescriptorCount(&sd_count))) {
      asf_stream_ids.assign(sd_count, DWORD(-1));
      for (DWORD i = 0; i < sd_count; ++i) {
        BOOL sel = FALSE;
        IMFStreamDescriptor* sd = nullptr;
        if (SUCCEEDED(pd->GetStreamDescriptorByIndex(i, &sel, &sd)) && sd) {
          DWORD sid = DWORD(-1);
          if (SUCCEEDED(sd->GetStreamIdentifier(&sid))) asf_stream_ids[i] = sid;
          sd->Release();
        }
      }
    }
    pd->Release();
  }
  media_src->Release();
  return asf_stream_ids;
}

bool mf_select_streams(IMFSourceReader* reader, int target_video_id, int target_audio_id, DWORD& video_idx,
                       DWORD& audio_idx) {
  video_idx = DWORD(-1);
  audio_idx = DWORD(-1);
  DWORD matched_audio_idx = DWORD(-1);
  const std::vector<DWORD> asf_stream_ids = mf_query_asf_stream_ids(reader);

  for (DWORD s = 0; s < 64; ++s) {
    IMFMediaType* st = nullptr;
    const HRESULT hr = reader->GetNativeMediaType(s, 0, &st);
    if (hr == MF_E_INVALIDSTREAMNUMBER) break;
    if (FAILED(hr) || !st) continue;
    GUID major{};
    if (SUCCEEDED(st->GetMajorType(&major))) {
      const DWORD asf_id = (s < asf_stream_ids.size()) ? asf_stream_ids[s] : DWORD(-1);
      if (major == MFMediaType_Video) {
        if (video_idx == DWORD(-1) || (target_video_id >= 0 && asf_id == DWORD(target_video_id))) video_idx = s;
      } else if (major == MFMediaType_Audio) {
        if (audio_idx == DWORD(-1)) audio_idx = s;
        if (target_audio_id >= 0 && asf_id == DWORD(target_audio_id)) matched_audio_idx = s;
      }
    }
    st->Release();
  }
  if (matched_audio_idx != DWORD(-1)) audio_idx = matched_audio_idx;
  return video_idx != DWORD(-1);
}

bool mf_try_set_pcm_format(IMFSourceReader* reader, DWORD audio_idx, IMFMediaType* pcm_type, UINT32 ch, UINT32 rate) {
  pcm_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  pcm_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
  pcm_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, ch);
  pcm_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
  pcm_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
  pcm_type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, ch * 4u);
  pcm_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * ch * 4u);
  return SUCCEEDED(reader->SetCurrentMediaType(audio_idx, nullptr, pcm_type));
}

MfAudioFormat mf_configure_audio(IMFSourceReader* reader, DWORD audio_idx, bool decode_audio) {
  MfAudioFormat afmt{};
  if (!decode_audio || audio_idx == DWORD(-1)) return afmt;
  reader->SetStreamSelection(audio_idx, TRUE);

  UINT32 native_ch = 2u;
  UINT32 native_rate = UINT32(FmvPlayer::kAudioRate);
  IMFMediaType* native_mt = nullptr;
  if (SUCCEEDED(reader->GetNativeMediaType(audio_idx, 0, &native_mt)) && native_mt) {
    native_mt->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &native_ch);
    native_mt->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &native_rate);
    native_mt->Release();
  }
  native_ch = std::clamp<UINT32>(native_ch, 1u, 8u);
  if (native_rate < 8000u || native_rate > 192000u) native_rate = UINT32(FmvPlayer::kAudioRate);

  IMFMediaType* pcm_type = nullptr;
  if (FAILED(MFCreateMediaType(&pcm_type)) || !pcm_type) return afmt;
  const bool ok = mf_try_set_pcm_format(reader, audio_idx, pcm_type, 2u, UINT32(FmvPlayer::kAudioRate)) ||
                  (native_rate != UINT32(FmvPlayer::kAudioRate) &&
                   mf_try_set_pcm_format(reader, audio_idx, pcm_type, 2u, native_rate)) ||
                  mf_try_set_pcm_format(reader, audio_idx, pcm_type, native_ch, native_rate);
  pcm_type->Release();

  if (!ok) {
    reader->SetStreamSelection(audio_idx, FALSE);
    return afmt;
  }
  afmt.enabled = true;
  afmt.channels = int(native_ch);
  afmt.rate = int(native_rate);
  mf_read_audio_format(reader, audio_idx, afmt);
  return afmt;
}

bool mf_seek_to_start(IMFSourceReader* reader) {
  PROPVARIANT pos;
  PropVariantInit(&pos);
  pos.vt = VT_I8;
  pos.hVal.QuadPart = 0;
  const HRESULT hr = reader->SetCurrentPosition(GUID_NULL, pos);
  PropVariantClear(&pos);
  return SUCCEEDED(hr);
}

void mf_decode_audio_buffer(const BYTE* data, DWORD cur_len, const MfAudioFormat& afmt, MfAudioResampleState& rs,
                            std::vector<float>& out_stereo) {
  out_stereo.clear();
  const size_t n_floats = cur_len / sizeof(float);
  const auto* fptr = reinterpret_cast<const float*>(data);
  const float* stereo_ptr = fptr;
  size_t stereo_frames = 0;
  if (afmt.channels == 2) {
    stereo_frames = n_floats / 2;
  } else {
    stereo_frames = n_floats / size_t(std::max(1, afmt.channels));
    rs.downmix_scratch.resize(stereo_frames * 2);
    downmix_interleaved_to_stereo(fptr, afmt.channels, stereo_frames, rs.downmix_scratch.data());
    stereo_ptr = rs.downmix_scratch.data();
  }
  if (stereo_frames == 0) return;
  if (afmt.rate > 0 && afmt.rate != FmvPlayer::kAudioRate) {
    const size_t out_frames = resample_stereo_linear(stereo_ptr, stereo_frames, afmt.rate, FmvPlayer::kAudioRate,
                                                     rs.pos, rs.prev, rs.have_prev, rs.resample_scratch);
    if (out_frames > 0) out_stereo.assign(rs.resample_scratch.begin(), rs.resample_scratch.begin() + out_frames * 2);
  } else {
    out_stereo.assign(stereo_ptr, stereo_ptr + stereo_frames * 2);
  }
}

}  // namespace

namespace fmv_detail {

bool mf_probe_wmv(const std::filesystem::path& wmv_path, FmvProbeInfo& out) {
  MfSessionGuard guard;
  if (!guard.mf_ok) return false;
  IMFSourceReader* reader = nullptr;
  if (!mf_create_reader_from_url(wmv_path, &reader)) return false;
  const bool ok = mf_probe_reader(reader, out);
  reader->Release();
  return ok;
}

bool mf_probe_wmv_bytes(std::span<const uint8_t> bytes, FmvProbeInfo& out) {
  MfSessionGuard guard;
  if (!guard.mf_ok) return false;
  IMFSourceReader* reader = nullptr;
  if (!mf_create_reader_from_bytes(bytes, &reader)) return false;
  const bool ok = mf_probe_reader(reader, out);
  reader->Release();
  return ok;
}

bool mf_decode_frame_wmv(const std::filesystem::path& wmv_path, double time_s, int target_w, int target_h,
                         std::vector<uint8_t>& out_rgba, std::string* error) {
  MfSessionGuard guard;
  if (!guard.mf_ok) {
    if (error) *error = "Media Foundation unavailable";
    return false;
  }
  IMFSourceReader* reader = nullptr;
  if (!mf_create_reader_from_url(wmv_path, &reader)) {
    if (error) *error = "Media Foundation failed to open " + wmv_path.string();
    return false;
  }
  const bool ok = mf_decode_frame_from_reader(reader, time_s, target_w, target_h, out_rgba, error);
  reader->Release();
  return ok;
}

bool mf_decode_frame_wmv_bytes(std::span<const uint8_t> bytes, double time_s, int target_w, int target_h,
                               std::vector<uint8_t>& out_rgba, std::string* error) {
  MfSessionGuard guard;
  if (!guard.mf_ok) {
    if (error) *error = "Media Foundation unavailable";
    return false;
  }
  IMFSourceReader* reader = nullptr;
  if (!mf_create_reader_from_bytes(bytes, &reader)) {
    if (error) *error = "Media Foundation failed to open in-memory WMV stream";
    return false;
  }
  const bool ok = mf_decode_frame_from_reader(reader, time_s, target_w, target_h, out_rgba, error);
  reader->Release();
  return ok;
}

bool mf_apply_seek_request(IMFSourceReader* reader, double req_seek, LONGLONG& seek_skip_until_hns, double& pts_offset,
                           double& last_pts, bool& v_eof, bool& a_eof, bool audio_enabled) {
  PROPVARIANT pos;
  PropVariantInit(&pos);
  pos.vt = VT_I8;
  pos.hVal.QuadPart = LONGLONG(req_seek * 1e7);
  const bool ok = SUCCEEDED(reader->SetCurrentPosition(GUID_NULL, pos));
  PropVariantClear(&pos);
  if (!ok) return false;
  seek_skip_until_hns = LONGLONG(req_seek * 1e7);
  pts_offset = 0.0;
  last_pts = req_seek;
  v_eof = false;
  a_eof = !audio_enabled;
  return true;
}

enum class SampleDecodeResult { kNone, kVideo, kAudio };

SampleDecodeResult mf_decode_sample(IMFSample* sample, DWORD actual_stream, DWORD video_idx, DWORD audio_idx,
                                    const MfVideoFormat& vfmt, const MfAudioFormat& afmt, MfAudioResampleState& rs,
                                    LONGLONG& seek_skip_until_hns, LONGLONG ts, double pts_offset, double& last_pts,
                                    size_t dst_bytes, int target_w, int target_h, std::vector<float>& audio_out,
                                    std::vector<uint8_t>& out_rgba, double& out_pts) {
  if (!sample) return SampleDecodeResult::kNone;
  IMFMediaBuffer* buf = nullptr;
  if (FAILED(sample->ConvertToContiguousBuffer(&buf)) || !buf) return SampleDecodeResult::kNone;
  BYTE* data = nullptr;
  DWORD cur_len = 0;
  if (FAILED(buf->Lock(&data, nullptr, &cur_len)) || !data || cur_len == 0) {
    buf->Release();
    return SampleDecodeResult::kNone;
  }
  SampleDecodeResult res = SampleDecodeResult::kNone;
  if (actual_stream == video_idx && cur_len >= DWORD(std::abs(vfmt.stride) * vfmt.src_h)) {
    if (seek_skip_until_hns < 0 || ts + 160000 >= seek_skip_until_hns) {
      seek_skip_until_hns = -1;
      out_pts = pts_offset + std::max(0.0, double(ts) * 1e-7);
      last_pts = std::max(last_pts, out_pts);
      out_rgba.resize(dst_bytes);
      convert_bgra_to_rgba_scaled(data, vfmt.src_w, vfmt.src_h, vfmt.stride, out_rgba.data(), target_w, target_h);
      res = SampleDecodeResult::kVideo;
    }
  } else if (afmt.enabled && actual_stream == audio_idx) {
    mf_decode_audio_buffer(data, cur_len, afmt, rs, audio_out);
    if (!audio_out.empty()) res = SampleDecodeResult::kAudio;
  }
  buf->Unlock();
  buf->Release();
  return res;
}

}  // namespace fmv_detail

void FmvPlayer::mf_run_reader(void* reader_ptr, int target_video_id, int target_audio_id, int target_w, int target_h,
                              bool loop, bool decode_audio) {
  auto* reader = static_cast<IMFSourceReader*>(reader_ptr);
  reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);

  DWORD video_idx = DWORD(-1);
  DWORD audio_idx = DWORD(-1);
  if (!mf_select_streams(reader, target_video_id, target_audio_id, video_idx, audio_idx)) return;

  reader->SetStreamSelection(video_idx, TRUE);
  IMFMediaType* rgb_type = nullptr;
  if (SUCCEEDED(MFCreateMediaType(&rgb_type))) {
    rgb_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    rgb_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    reader->SetCurrentMediaType(video_idx, nullptr, rgb_type);
    rgb_type->Release();
  }

  MfVideoFormat vfmt{};
  mf_read_video_format(reader, video_idx, target_w, target_h, vfmt);
  MfAudioFormat afmt = mf_configure_audio(reader, audio_idx, decode_audio);
  if (!afmt.enabled) audio_eof_.store(true, std::memory_order_release);

  const size_t dst_bytes = size_t(target_w) * size_t(target_h) * 4;
  MfAudioResampleState rs{};
  std::vector<float> audio_out;
  double pts_offset = 0.0, last_pts = 0.0;
  LONGLONG seek_skip_until_hns = -1;
  bool v_eof = false, a_eof = !afmt.enabled;

  while (!stop_.load(std::memory_order_acquire)) {
    const double req_seek = pending_seek_pts_.exchange(-1.0, std::memory_order_acq_rel);
    if (req_seek >= 0.0) {
      if (fmv_detail::mf_apply_seek_request(reader, req_seek, seek_skip_until_hns, pts_offset, last_pts, v_eof, a_eof,
                                            afmt.enabled)) {
        std::lock_guard<std::mutex> lk(video_mu_);
        video_q_.clear();
      }
      seek_done_gen_.store(seek_gen_.load(std::memory_order_acquire), std::memory_order_release);
    }
    const bool v_full = video_queue_full();
    const bool a_full = !afmt.enabled || (audio_ring_.available_read() >= size_t(kAudioRate) * 2);
    if (v_eof && !loop && (a_eof || a_full)) break;
    if (v_full && a_full) {
      std::this_thread::sleep_for(std::chrono::milliseconds(4));
      continue;
    }

    DWORD want_stream = MF_SOURCE_READER_ANY_STREAM;
    if ((v_full || v_eof) && !a_full && !a_eof)
      want_stream = audio_idx;
    else if ((a_full || a_eof) && !v_full && !v_eof)
      want_stream = video_idx;

    DWORD actual_stream = 0, flags = 0;
    LONGLONG ts = 0;
    IMFSample* sample = nullptr;
    if (FAILED(reader->ReadSample(want_stream, 0, &actual_stream, &flags, &ts, &sample))) {
      if (sample) sample->Release();
      break;
    }
    if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
      if (actual_stream == video_idx)
        mf_read_video_format(reader, video_idx, target_w, target_h, vfmt);
      else if (actual_stream == audio_idx)
        mf_read_audio_format(reader, audio_idx, afmt);
    }
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
      if (sample) sample->Release();
      v_eof = v_eof || (actual_stream == video_idx || actual_stream != audio_idx);
      a_eof = a_eof || (actual_stream == audio_idx || actual_stream != video_idx);
      if (v_eof && !loop) {
        video_eof_.store(true, std::memory_order_release);
        if (a_eof || !afmt.enabled || audio_ring_.available_read() >= size_t(kAudioRate) * 2) break;
      }
      if (v_eof && a_eof) {
        if (!loop || !mf_seek_to_start(reader)) break;
        pts_offset = last_pts + (1.0 / std::max(1.0, fps_));
        v_eof = false;
        a_eof = !afmt.enabled;
      }
      continue;
    }
    std::vector<uint8_t> rgba;
    double out_pts = 0.0;
    const auto decoded =
        fmv_detail::mf_decode_sample(sample, actual_stream, video_idx, audio_idx, vfmt, afmt, rs, seek_skip_until_hns,
                                     ts, pts_offset, last_pts, dst_bytes, target_w, target_h, audio_out, rgba, out_pts);
    if (decoded == fmv_detail::SampleDecodeResult::kVideo)
      push_video_frame(out_pts, std::move(rgba));
    else if (decoded == fmv_detail::SampleDecodeResult::kAudio)
      push_audio_stereo(audio_out.data(), audio_out.size());
    if (sample) sample->Release();
  }
}

void FmvPlayer::mf_worker(std::filesystem::path wmv_path, int target_video_id, int target_audio_id, int target_w,
                          int target_h, bool loop, bool decode_audio) {
  MfSessionGuard guard;
  IMFSourceReader* reader = nullptr;
  if (guard.mf_ok && mf_create_reader_from_url(wmv_path, &reader)) {
    mf_run_reader(reader, target_video_id, target_audio_id, target_w, target_h, loop, decode_audio);
    reader->Release();
  }
  video_eof_.store(true, std::memory_order_release);
  audio_eof_.store(true, std::memory_order_release);
}

void FmvPlayer::mf_worker_bytes(std::vector<uint8_t> bytes, int target_video_id, int target_audio_id, int target_w,
                                int target_h, bool loop, bool decode_audio) {
  MfSessionGuard guard;
  IMFSourceReader* reader = nullptr;
  if (guard.mf_ok && mf_create_reader_from_bytes(bytes, &reader)) {
    mf_run_reader(reader, target_video_id, target_audio_id, target_w, target_h, loop, decode_audio);
    reader->Release();
  }
  video_eof_.store(true, std::memory_order_release);
  audio_eof_.store(true, std::memory_order_release);
}

bool FmvPlayer::sync_to_pts(double target_pts_s) {
  if (!active_.load(std::memory_order_acquire) || target_pts_s < 0.0) return false;
  double t = target_pts_s;
  if (loop_ && duration_s_ > 0.0) {
    t = std::fmod(t, duration_s_);
    if (t < 0.0) t += duration_s_;
  }
  const double half_frame = 0.5 / std::max(1.0, fps_);
  if (current_frame_pts_ >= 0.0 && std::fabs(current_frame_pts_ - t) <= half_frame && !current_frame_.empty()) {
    clock_s_ = t;
    return true;
  }
  auto pop_to_target = [&]() -> bool {
    bool popped = false;
    std::lock_guard<std::mutex> lk(video_mu_);
    while (!video_q_.empty() && video_q_.front().pts <= t + half_frame) {
      current_frame_pts_ = video_q_.front().pts;
      current_frame_ = std::move(video_q_.front().rgba);
      video_q_.pop_front();
      popped = true;
    }
    return popped;
  };
  if (pop_to_target()) {
    ++frame_serial_;
    if (std::fabs(current_frame_pts_ - t) <= (1.5 / std::max(1.0, fps_))) {
      clock_s_ = t;
      return true;
    }
  }
  const bool need_seek =
      (current_frame_pts_ < 0.0) || (t + half_frame < current_frame_pts_) || (t - current_frame_pts_ > 0.35);
  if (need_seek) {
    const uint64_t gen = seek_gen_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
    pending_seek_pts_.store(t, std::memory_order_release);
    current_frame_pts_ = -1.0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
    while (!stop_.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) {
      if (seek_done_gen_.load(std::memory_order_acquire) >= gen) {
        if (pop_to_target()) {
          ++frame_serial_;
          clock_s_ = t;
          return true;
        }
        if (video_eof_.load(std::memory_order_acquire)) break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return current_frame_pts_ >= 0.0;
  }
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
  while (!stop_.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) {
    if (pop_to_target()) {
      ++frame_serial_;
      if (std::fabs(current_frame_pts_ - t) <= (1.5 / std::max(1.0, fps_))) break;
    }
    if (video_eof_.load(std::memory_order_acquire)) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  clock_s_ = t;
  return !current_frame_.empty();
}

}  // namespace carview

#endif  // _WIN32
