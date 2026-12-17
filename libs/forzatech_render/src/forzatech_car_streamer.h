#pragma once

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "renderer.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "titles/shared/vfs_carbin_bake.h"

namespace shift::forzatech_render {

struct ReadyCarBake {
  std::string key;
  std::string media_name;
  bool prefer_slod = false;
  bool for_player = false;
  bool ok = false;
  carview::VfsCarBakeBundle bundle{};
  std::unique_ptr<carview::Showroom> uploaded_guest;
};

// Non-blocking multi-threaded background .carbin CPU baker + guest GPU uploader so
// shift_render_record_frame never stalls the Vulkan submission thread on vkWaitForFences
// when AI/traffic cars spawn.
class AsyncCarStreamer {
 public:
  ~AsyncCarStreamer() { stop(); }

  void start(const shift::vfs::VirtualFileSystem* vfs, const shift::catalog::IRacingCatalog* catalog,
             carview::Renderer* renderer = nullptr, std::filesystem::path game_root = {}) {
    stop();
    std::lock_guard<std::mutex> lk(mu_);
    vfs_ = vfs;
    catalog_ = catalog;
    renderer_ = renderer;
    game_root_ = std::move(game_root);
    stopping_ = false;
    const size_t hw = std::thread::hardware_concurrency();
    const size_t worker_count = std::clamp<size_t>(hw / 4u, 2u, 4u);
    workers_.reserve(worker_count);
    for (size_t i = 0; i < worker_count; ++i) {
      workers_.emplace_back([this]() { worker_loop(); });
    }
  }

  void stop() {
    std::vector<std::thread> to_join;
    {
      std::lock_guard<std::mutex> lk(mu_);
      stopping_ = true;
      queue_.clear();
      to_join.swap(workers_);
    }
    cv_.notify_all();
    for (auto& w : to_join) {
      if (w.joinable()) w.join();
    }
    std::lock_guard<std::mutex> lk(mu_);
    queued_or_done_.clear();
    ready_.clear();
    vfs_ = nullptr;
    catalog_ = nullptr;
    renderer_ = nullptr;
    game_root_.clear();
  }

  void enqueue(const std::string& key, const std::string& media_name, bool prefer_slod, bool for_player) {
    if (key.empty() || media_name.empty()) return;
    std::lock_guard<std::mutex> lk(mu_);
    if (stopping_ || !vfs_ || !catalog_) return;
    if (!queued_or_done_.insert(key).second) return;
    Job job{key, media_name, prefer_slod, for_player};
    if (for_player) {
      queue_.push_front(std::move(job));
    } else {
      queue_.push_back(std::move(job));
    }
    cv_.notify_one();
  }

  bool try_pop_ready(ReadyCarBake& out) {
    std::lock_guard<std::mutex> lk(mu_);
    if (ready_.empty()) return false;
    out = std::move(ready_.front());
    ready_.pop_front();
    return true;
  }

 private:
  struct Job {
    std::string key;
    std::string media_name;
    bool prefer_slod = false;
    bool for_player = false;
  };

  void worker_loop() {
    while (true) {
      Job job{};
      const shift::vfs::VirtualFileSystem* vfs = nullptr;
      const shift::catalog::IRacingCatalog* catalog = nullptr;
      carview::Renderer* renderer = nullptr;
      std::filesystem::path game_root;
      {
        std::unique_lock<std::mutex> lk(mu_);
        cv_.wait(lk, [&]() { return stopping_ || !queue_.empty(); });
        if (stopping_) return;
        job = std::move(queue_.front());
        queue_.pop_front();
        vfs = vfs_;
        catalog = catalog_;
        renderer = renderer_;
        game_root = game_root_;
      }
      ReadyCarBake res{};
      res.key = job.key;
      res.media_name = job.media_name;
      res.prefer_slod = job.prefer_slod;
      res.for_player = job.for_player;
      std::string err;
      if (vfs && catalog) {
        res.ok = carview::build_car_bake_from_vfs(*vfs, *catalog, job.media_name, "cor_corrado_95", job.prefer_slod,
                                                  res.bundle, err);
      }
      if (res.ok && !job.for_player && renderer != nullptr) {
        auto gs = std::make_unique<carview::Showroom>(*renderer);
        gs->set_guest();
        carview::ShowroomOptions opt{};
        opt.prefer_lod1 = true;
        opt.game_root = game_root;
        auto paint_ptr = std::make_shared<const carview::VfsCarPaint>(res.bundle.paint);
        const carview::VfsCarPaintScope paint_scope(opt, paint_ptr);
        std::string uerr;
        if (gs->load_from_bakes(res.bundle.car, res.bundle.wheel, res.bundle.tyre, res.bundle.tyre_textures,
                                res.bundle.shared, opt, uerr) &&
            gs->upload(uerr)) {
          res.uploaded_guest = std::move(gs);
        }
      }
      std::lock_guard<std::mutex> lk(mu_);
      if (!stopping_) {
        if (res.for_player) {
          ready_.push_front(std::move(res));
        } else {
          ready_.push_back(std::move(res));
        }
      }
    }
  }

  std::mutex mu_;
  std::condition_variable cv_;
  std::vector<std::thread> workers_;
  bool stopping_ = false;
  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  const shift::catalog::IRacingCatalog* catalog_ = nullptr;
  carview::Renderer* renderer_ = nullptr;
  std::filesystem::path game_root_;
  std::deque<Job> queue_;
  std::deque<ReadyCarBake> ready_;
  std::unordered_set<std::string> queued_or_done_;
};

}  // namespace shift::forzatech_render
