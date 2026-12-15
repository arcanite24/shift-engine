// Serialized background save queue for FH2 sessions so disk I/O never stalls the render loop.
#pragma once

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>

#include "games/fh2/fh2_save.h"

namespace carview {

class Fh2AsyncSaveQueue {
 public:
  Fh2AsyncSaveQueue() = default;
  ~Fh2AsyncSaveQueue();

  Fh2AsyncSaveQueue(const Fh2AsyncSaveQueue&) = delete;
  Fh2AsyncSaveQueue& operator=(const Fh2AsyncSaveQueue&) = delete;

  // Enqueues the latest save snapshot; coalesces pending writes so only the newest state is written.
  void enqueue(const std::filesystem::path& state_root, shift::games::fh2::Fh2SaveState state);

  // Returns true while a save snapshot is queued or actively being written on the worker thread.
  bool is_busy() const { return in_flight_.load(std::memory_order_acquire); }

  // Drains any pending save synchronously and joins the background worker thread.
  void flush_and_stop();

 private:
  void worker_loop();

  struct PendingSave {
    std::filesystem::path state_root;
    shift::games::fh2::Fh2SaveState state;
  };

  std::mutex mu_;
  std::condition_variable cv_;
  std::optional<PendingSave> pending_;
  std::atomic<bool> in_flight_{false};
  bool stop_ = false;
  std::thread worker_;
};

}  // namespace carview
