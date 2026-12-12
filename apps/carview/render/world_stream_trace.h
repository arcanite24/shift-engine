#pragma once

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <memory>
#include <string>

#include "shift/vfs/range_read_probe.h"
#include "world/collision_trace.h"

namespace carview {

// Worker writes one request, then future.get() transfers ownership back to
// the render thread. Durations are exclusive except read_ms, which is nested
// in worker phases. Swap is the renderer's handoff, before presentation.
struct WorldStreamSample {
  using Clock = std::chrono::steady_clock;
  using Time = Clock::time_point;
  Time request = Clock::now();
  Time worker{}, gathered{}, meshed{}, built{}, staged{}, ready{}, submit{}, committed{};
  shift::vfs::RangeReadStats io;
  double x = 0, z = 0, target_x = 0, target_z = 0, speed = 0;
  size_t queue_ready = 0, queue_submit = 0, textures = 0, tris = 0;
  size_t gpu_blocked_frames = 0, texture_blocked_frames = 0;
};

class WorldStreamTrace {
 public:
  using Sample = WorldStreamSample;
  WorldStreamTrace() {
    const char* path = std::getenv("SHIFT_STREAM_TRACE");
    if (!path || !*path) return;
    out_.open(path, std::ios::app | std::ios::ate);
    out_.imbue(std::locale::classic());
    if (!out_.is_open()) return;
    if (out_.tellp() == 0)
      out_ << "status,request_ms,x,z,target_x,target_z,speed_mps,move_m,lag_m,total_ms,reads,read_bytes,read_ms,"
              "max_read_ms,dispatch_ms,gather_ms,mesh_ms,build_ms,stage_ms,poll_ms,ready_wait_ms,commit_ms,swap_ms,"
              "queue_ready,queue_submit,texture_blocked_frames,gpu_blocked_frames,textures,triangles,"
              "request_qpc_ns,commit_qpc_ns,qpc_ns"
           << std::endl;
    else {
      std::ifstream existing(path);
      std::string header;
      std::getline(existing, header);
      legacy_ = !header.ends_with(",request_qpc_ns,commit_qpc_ns,qpc_ns");
    }
    out_ << std::fixed;
    out_.precision(3);
  }

  std::unique_ptr<Sample> start(double x, double z, double target_x, double target_z, double speed) const {
    if (!out_.is_open()) return {};
    auto sample = std::make_unique<Sample>();
    sample->x = x;
    sample->z = z;
    sample->target_x = target_x;
    sample->target_z = target_z;
    sample->speed = speed;
    return sample;
  }

  void finish(std::unique_ptr<Sample> sample, const char* status) {
    if (!sample) return;
    const Sample& s = *sample;
    const auto end = Sample::Clock::now();
    out_ << status << ',' << ms(epoch_, s.request) << ',' << s.x << ',' << s.z << ',' << s.target_x << ',' << s.target_z
         << ',' << s.speed << ',' << std::hypot(x - s.x, z - s.z) << ',' << std::hypot(x - s.target_x, z - s.target_z)
         << ',' << ms(s.request, end) << ',' << s.io.reads << ',' << s.io.bytes << ',' << s.io.elapsed_ms << ','
         << s.io.longest_ms << ',' << ms(s.request, s.worker) << ',' << ms(s.worker, s.gathered) << ','
         << ms(s.gathered, s.meshed) << ',' << ms(s.meshed, s.built) << ',' << ms(s.built, s.staged) << ','
         << ms(s.staged, s.ready) << ',' << ms(s.ready, s.submit) << ',' << ms(s.submit, s.committed) << ','
         << ms(s.committed, end) << ',' << s.queue_ready << ',' << s.queue_submit << ',' << s.texture_blocked_frames
         << ',' << s.gpu_blocked_frames << ',' << s.textures << ',' << s.tris;
    if (!legacy_)
      out_ << ',' << world::collision_trace::qpc_ns(s.request) << ','
           << (s.committed == Sample::Time{} ? -1 : world::collision_trace::qpc_ns(s.committed)) << ','
           << world::collision_trace::qpc_ns(end);
    out_ << std::endl;
  }

  double x = 0, z = 0;
  std::unique_ptr<Sample> pending;

 private:
  static double ms(Sample::Time a, Sample::Time b) {
    if (a == Sample::Time{} || b == Sample::Time{}) return -1;
    return std::chrono::duration<double, std::milli>(b - a).count();
  }
  Sample::Time epoch_ = Sample::Clock::now();
  std::ofstream out_;
  bool legacy_ = false;
};

}  // namespace carview
