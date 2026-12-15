// Generic single-slot coalescing background worker for non-blocking session saves
// and background tasks so disk I/O never stalls the interactive render loop.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace carview {

template <typename Payload>
class AsyncTaskSlot {
 public:
  using Executor = std::function<void(Payload&&)>;

  explicit AsyncTaskSlot(Executor exec = {}) : exec_(std::move(exec)) {}
  ~AsyncTaskSlot() { flush_and_stop(); }

  AsyncTaskSlot(const AsyncTaskSlot&) = delete;
  AsyncTaskSlot& operator=(const AsyncTaskSlot&) = delete;

  void set_executor(Executor exec) {
    std::lock_guard<std::mutex> lock(mu_);
    exec_ = std::move(exec);
  }

  // Enqueues the latest payload; coalesces pending items so only the newest snapshot runs.
  void enqueue(Payload payload) {
    {
      std::lock_guard<std::mutex> lock(mu_);
      if (!worker_.joinable()) {
        stop_ = false;
        worker_ = std::thread(&AsyncTaskSlot::worker_loop, this);
      }
      pending_ = std::move(payload);
      in_flight_.store(true, std::memory_order_release);
    }
    cv_.notify_one();
  }

  bool is_busy() const { return in_flight_.load(std::memory_order_acquire); }

  void flush_and_stop() {
    std::thread to_join;
    {
      std::lock_guard<std::mutex> lock(mu_);
      stop_ = true;
      to_join = std::move(worker_);
    }
    cv_.notify_one();
    if (to_join.joinable()) to_join.join();
    in_flight_.store(false, std::memory_order_release);
  }

 private:
  void worker_loop() {
    for (;;) {
      std::optional<Payload> job;
      Executor exec_copy;
      {
        std::unique_lock<std::mutex> lock(mu_);
        cv_.wait(lock, [this]() { return stop_ || pending_.has_value(); });
        if (!pending_.has_value()) {
          in_flight_.store(false, std::memory_order_release);
          if (stop_) break;
          continue;
        }
        job = std::move(pending_);
        pending_.reset();
        exec_copy = exec_;
      }
      if (job.has_value() && exec_copy) exec_copy(std::move(*job));
      std::lock_guard<std::mutex> lock(mu_);
      if (!pending_.has_value()) in_flight_.store(false, std::memory_order_release);
    }
  }

  Executor exec_;
  std::mutex mu_;
  std::condition_variable cv_;
  std::optional<Payload> pending_;
  std::atomic<bool> in_flight_{false};
  bool stop_ = false;
  std::thread worker_;
};

}  // namespace carview
