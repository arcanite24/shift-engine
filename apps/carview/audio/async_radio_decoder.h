// Background radio track decoder for VfsAudioHost so station switches,
// radio toggles, and track transitions never stall the main render thread.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "audio/fsb4.h"
#include "audio/live_multi_title_mixer.h"
#include "shift/vfs/vfs.h"

namespace carview {

enum class RadioDecodeFormat : uint8_t {
  kNone = 0,
  kLooseXma,
  kMp3,
  kFsb4Subsound,
};

struct RadioDecodeRequest {
  uint64_t generation = 0;
  size_t track_index = 0;
  audio::MusicTrackEntry meta;
  RadioDecodeFormat format = RadioDecodeFormat::kNone;
  int fsb_subsound_index = -1;
  int default_rate = 48000;
};

struct RadioDecodeResult {
  uint64_t generation = 0;
  size_t track_index = 0;
  std::shared_ptr<const std::vector<float>> pcm;
  int rate = 48000;
};

class AsyncRadioDecoder {
 public:
  AsyncRadioDecoder() = default;
  ~AsyncRadioDecoder();
  AsyncRadioDecoder(const AsyncRadioDecoder&) = delete;
  AsyncRadioDecoder& operator=(const AsyncRadioDecoder&) = delete;

  void start(const shift::vfs::VirtualFileSystem* vfs);
  void stop();

  uint64_t request(RadioDecodeRequest req);
  void cancel_pending();
  bool take_ready(RadioDecodeResult& out);

 private:
  struct FsbHeaderCache {
    std::string vpath;
    uint64_t file_size = 0;
    std::vector<audio::FsbSample> samples;
    bool loaded = false;
  };

  static bool ensure_fsb_headers(const shift::vfs::VirtualFileSystem& vfs, std::string_view vpath,
                                 FsbHeaderCache& cache);
  static bool decode_job(const shift::vfs::VirtualFileSystem& vfs, const RadioDecodeRequest& req, FsbHeaderCache& cache,
                         std::shared_ptr<const std::vector<float>>& out_pcm, int& out_rate);
  void worker_loop();

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::thread worker_;
  std::mutex mu_;
  std::condition_variable cv_;
  bool stop_ = false;
  bool has_request_ = false;
  RadioDecodeRequest pending_req_{};
  bool has_result_ = false;
  RadioDecodeResult ready_res_{};
  std::atomic<bool> ready_flag_{false};
  std::atomic<uint64_t> active_gen_{0};
};

}  // namespace carview
