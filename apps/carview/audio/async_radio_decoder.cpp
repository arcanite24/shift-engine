#include "audio/async_radio_decoder.h"

#include <algorithm>
#include <utility>

#include "audio/xma_decode.h"
#include "radio_stream_decoder.h"

namespace carview {

AsyncRadioDecoder::~AsyncRadioDecoder() {
  stop();
}

void AsyncRadioDecoder::start(const shift::vfs::VirtualFileSystem* vfs) {
  stop();
  vfs_ = vfs;
  if (!vfs_) return;
  stop_ = false;
  has_request_ = false;
  has_result_ = false;
  ready_flag_.store(false, std::memory_order_release);
  worker_ = std::thread(&AsyncRadioDecoder::worker_loop, this);
}

void AsyncRadioDecoder::stop() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    stop_ = true;
    has_request_ = false;
    has_result_ = false;
  }
  active_gen_.fetch_add(1u, std::memory_order_acq_rel);
  ready_flag_.store(false, std::memory_order_release);
  cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  vfs_ = nullptr;
}

uint64_t AsyncRadioDecoder::request(RadioDecodeRequest req) {
  const uint64_t gen = active_gen_.fetch_add(1u, std::memory_order_acq_rel) + 1u;
  req.generation = gen;
  {
    std::lock_guard<std::mutex> lk(mu_);
    pending_req_ = std::move(req);
    has_request_ = true;
    has_result_ = false;
    ready_flag_.store(false, std::memory_order_release);
  }
  cv_.notify_one();
  return gen;
}

void AsyncRadioDecoder::cancel_pending() {
  active_gen_.fetch_add(1u, std::memory_order_acq_rel);
  std::lock_guard<std::mutex> lk(mu_);
  has_request_ = false;
  has_result_ = false;
  ready_flag_.store(false, std::memory_order_release);
}

bool AsyncRadioDecoder::take_ready(RadioDecodeResult& out) {
  if (!ready_flag_.load(std::memory_order_acquire)) return false;
  std::lock_guard<std::mutex> lk(mu_);
  if (!has_result_) {
    ready_flag_.store(false, std::memory_order_release);
    return false;
  }
  out = std::move(ready_res_);
  has_result_ = false;
  ready_flag_.store(false, std::memory_order_release);
  return out.generation == active_gen_.load(std::memory_order_acquire);
}

bool AsyncRadioDecoder::ensure_fsb_headers(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                           FsbHeaderCache& cache) {
  if (vpath.empty()) return false;
  if (cache.loaded && cache.vpath == vpath) return !cache.samples.empty();
  cache.vpath.assign(vpath);
  cache.file_size = 0u;
  cache.samples.clear();
  cache.loaded = true;
  std::string err;
  const auto fsz = vfs.file_size(vpath);
  if (fsz && *fsz >= 48ull) {
    std::vector<uint8_t> head;
    if (vfs.read_file_range(vpath, 0u, 48u, head, &err) && head.size() == 48u && head[0] == 'F' && head[1] == 'S' &&
        head[2] == 'B' && head[3] == '4') {
      const uint32_t hdr_bytes = static_cast<uint32_t>(head[8]) | (static_cast<uint32_t>(head[9]) << 8) |
                                 (static_cast<uint32_t>(head[10]) << 16) | (static_cast<uint32_t>(head[11]) << 24);
      if (hdr_bytes <= 16u * 1024u * 1024u && 48ull + uint64_t(hdr_bytes) <= *fsz) {
        std::vector<uint8_t> buf;
        if (vfs.read_file_range(vpath, 0u, 48u + size_t(hdr_bytes), buf, &err) &&
            buf.size() == 48u + size_t(hdr_bytes) && audio::read_fsb4(buf, cache.samples, &err, *fsz) &&
            !cache.samples.empty()) {
          cache.file_size = *fsz;
          return true;
        }
      }
    }
  }
  if (!fsz || *fsz <= 64ull * 1024ull * 1024ull) {
    std::vector<uint8_t> full;
    if (vfs.read_file(vpath, full, &err) && full.size() >= 48u &&
        audio::read_fsb4(full, cache.samples, &err, uint64_t(full.size())) && !cache.samples.empty()) {
      cache.file_size = uint64_t(full.size());
      return true;
    }
  }
  return false;
}

bool AsyncRadioDecoder::decode_job(const shift::vfs::VirtualFileSystem& vfs, const RadioDecodeRequest& req,
                                   FsbHeaderCache& cache, std::shared_ptr<const std::vector<float>>& out_pcm,
                                   int& out_rate) {
  out_pcm.reset();
  out_rate = req.default_rate;
  if (req.format == RadioDecodeFormat::kFsb4Subsound) {
    if (req.fsb_subsound_index < 0 || !ensure_fsb_headers(vfs, req.meta.vfs_path, cache)) return false;
    const size_t idx = size_t(req.fsb_subsound_index);
    if (idx >= cache.samples.size()) return false;
    std::vector<float> stereo;
    int rate = req.default_rate;
    if (!decode_full_fsb4_radio_track(vfs, req.meta.vfs_path, cache.file_size, cache.samples[idx], req.default_rate,
                                      stereo, rate, nullptr) ||
        stereo.size() < 4u || rate <= 0) {
      return false;
    }
    out_pcm = std::make_shared<const std::vector<float>>(std::move(stereo));
    out_rate = rate;
    return true;
  }
  if (req.format == RadioDecodeFormat::kLooseXma) {
    std::vector<uint8_t> raw;
    std::string err;
    if (!vfs.read_file(req.meta.vfs_path, raw, &err) || raw.empty()) return false;
    audio::MultiTitleMusicDirector dir;
    if (!dir.load_loose_xma_track(req.meta, raw, &err)) return false;
    const size_t frames = dir.decoded_track_frames(0);
    const int rate = dir.decoded_track_rate(0);
    if (frames < 2u || rate <= 0) return false;
    auto pcm = std::make_shared<std::vector<float>>(frames * 2u, 0.0f);
    dir.set_volume(1.0f);
    dir.set_duck_gain(1.0f);
    dir.set_paused(false);
    dir.select_track(0);
    dir.mix_into(pcm->data(), frames, rate);
    out_pcm = std::move(pcm);
    out_rate = rate;
    return true;
  }
  if (req.format == RadioDecodeFormat::kMp3) {
    std::vector<uint8_t> raw;
    std::string err;
    if (!vfs.read_file(req.meta.vfs_path, raw, &err) || raw.empty()) return false;
    std::vector<float> stereo;
    int rate = 0;
    if (!audio::decode_mp3_stereo_interleaved(raw, stereo, rate, &err) || stereo.size() < 4u || rate <= 0) return false;
    out_pcm = std::make_shared<const std::vector<float>>(std::move(stereo));
    out_rate = rate;
    return true;
  }
  return false;
}

void AsyncRadioDecoder::worker_loop() {
  FsbHeaderCache cache;
  while (true) {
    RadioDecodeRequest req{};
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [&]() { return stop_ || has_request_; });
      if (stop_) return;
      req = std::move(pending_req_);
      has_request_ = false;
    }
    if (!vfs_ || req.generation != active_gen_.load(std::memory_order_acquire)) continue;
    std::shared_ptr<const std::vector<float>> pcm;
    int rate = req.default_rate;
    (void)decode_job(*vfs_, req, cache, pcm, rate);
    if (req.generation != active_gen_.load(std::memory_order_acquire)) continue;
    std::lock_guard<std::mutex> lk(mu_);
    if (!stop_ && !has_request_ && req.generation == active_gen_.load(std::memory_order_acquire)) {
      ready_res_ = {req.generation, req.track_index, std::move(pcm), rate};
      has_result_ = true;
      ready_flag_.store(true, std::memory_order_release);
    }
  }
}

}  // namespace carview
