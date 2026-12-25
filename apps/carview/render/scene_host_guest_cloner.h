// Asynchronous off-thread guest car clone uploader for SceneHost.
// Prevents synchronous load_from_bakes + Vulkan upload stalls on the render thread
// whenever duplicate AI/traffic instances spawn for an already-loaded car model.
#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "cars/bake.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

class Renderer;
class SceneHost;
class Showroom;

struct SharedCarBakes {
  cars::bake::Bake car;
  cars::bake::Bake wheel;
  cars::bake::Bake tyre;
  cars::bake::Bake tyre_textures;
  cars::bake::Bake shared;
};

struct GuestCloneRequest {
  size_t asset_index = 0;
  const SceneHost* host = nullptr;
  Renderer* renderer = nullptr;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  std::shared_ptr<const SharedCarBakes> bakes;
  std::filesystem::path game_root;
  std::string media_name;
  bool has_custom_livery = false;
  std::vector<uint8_t> custom_livery_rgba;
  cars::bake::TextureFormat custom_livery_fmt = cars::bake::TextureFormat::kRgba8;
  uint32_t custom_livery_w = 0;
  uint32_t custom_livery_h = 0;
  uint8_t upgrade_flags = 0u;
};

struct ReadyGuestClone {
  size_t asset_index = 0;
  std::unique_ptr<Showroom> guest;
};

std::unique_ptr<Showroom> build_guest_car_sync(const GuestCloneRequest& req);
cars::bake::Bake make_bootstrap_placeholder_car();

class AsyncGuestCloner {
 public:
  AsyncGuestCloner() = default;
  ~AsyncGuestCloner();
  AsyncGuestCloner(const AsyncGuestCloner&) = delete;
  AsyncGuestCloner& operator=(const AsyncGuestCloner&) = delete;

  void enqueue(GuestCloneRequest req);
  bool try_pop_ready(ReadyGuestClone& out);
  void stop();

 private:
  struct QueuedJob {
    uint64_t epoch = 0;
    GuestCloneRequest req;
  };
  struct QueuedReady {
    uint64_t epoch = 0;
    ReadyGuestClone item;
  };

  void worker_loop();

  std::mutex mu_;
  std::condition_variable cv_;
  std::thread worker_;
  bool stopping_ = false;
  uint64_t epoch_ = 1u;
  std::deque<QueuedJob> queue_;
  std::deque<QueuedReady> ready_;
};

}  // namespace carview
