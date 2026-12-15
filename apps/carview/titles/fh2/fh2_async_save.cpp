#include "titles/fh2/fh2_async_save.h"

#include <utility>

namespace carview {

Fh2AsyncSaveQueue::~Fh2AsyncSaveQueue() {
  flush_and_stop();
}

void Fh2AsyncSaveQueue::enqueue(const std::filesystem::path& state_root, shift::games::fh2::Fh2SaveState state) {
  if (state_root.empty()) return;
  {
    std::lock_guard<std::mutex> lock(mu_);
    pending_ = PendingSave{state_root, std::move(state)};
    in_flight_.store(true, std::memory_order_release);
    if (!worker_.joinable()) {
      stop_ = false;
      worker_ = std::thread(&Fh2AsyncSaveQueue::worker_loop, this);
    }
  }
  cv_.notify_one();
}

void Fh2AsyncSaveQueue::flush_and_stop() {
  std::thread to_join;
  {
    std::lock_guard<std::mutex> lock(mu_);
    if (!worker_.joinable()) {
      pending_.reset();
      in_flight_.store(false, std::memory_order_release);
      return;
    }
    stop_ = true;
    to_join = std::move(worker_);
  }
  cv_.notify_one();
  if (to_join.joinable()) to_join.join();
  in_flight_.store(false, std::memory_order_release);
}

void Fh2AsyncSaveQueue::worker_loop() {
  for (;;) {
    std::optional<PendingSave> job;
    {
      std::unique_lock<std::mutex> lock(mu_);
      cv_.wait(lock, [this]() { return pending_.has_value() || stop_; });
      if (pending_.has_value()) {
        job = std::move(pending_);
        pending_.reset();
      } else if (stop_) {
        in_flight_.store(false, std::memory_order_release);
        break;
      }
    }
    if (job.has_value()) {
      (void)shift::games::fh2::save_fh2_state(job->state_root, job->state, nullptr);
      std::lock_guard<std::mutex> lock(mu_);
      if (!pending_.has_value()) in_flight_.store(false, std::memory_order_release);
    }
  }
}

}  // namespace carview
