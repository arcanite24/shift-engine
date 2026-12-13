#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <memory>
#include <string>

#include "render/world_stream_metrics.h"
#include "shift/vfs/range_read_probe.h"
#include "world/collision_trace.h"

namespace carview {

// Worker writes one request, then future.get() transfers ownership back to
// the render thread. Durations are exclusive except read_ms, which is nested
// in worker phases. `total_ms` covers request -> renderer swap handoff (sum
// of the 9 PHASES for summarize-streaming.py); `request_to_present_ms` and
// `swap_to_present_ms` capture actual presentation after the frame finishes.
struct WorldStreamSample {
  using Clock = std::chrono::steady_clock;
  using Time = Clock::time_point;
  uint64_t request_id = 0;
  Time request = Clock::now();
  Time worker{}, gathered{}, meshed{}, built{}, staged{}, ready{}, submit{}, committed{};
  Time swapped{}, presented{};
  uint32_t present_frame = 0;
  shift::vfs::RangeReadStats io;
  WorldUploadMetrics gpu;
  double x = 0, z = 0, target_x = 0, target_z = 0, speed = 0;
  size_t queue_ready = 0, queue_submit = 0, textures = 0, tris = 0;
  size_t gpu_blocked_frames = 0, texture_blocked_frames = 0;
};

class WorldStreamTrace {
 public:
  using Sample = WorldStreamSample;
  static constexpr const char* kBaseHeader =
      "status,request_ms,x,z,target_x,target_z,speed_mps,move_m,lag_m,total_ms,reads,read_bytes,read_ms,"
      "max_read_ms,dispatch_ms,gather_ms,mesh_ms,build_ms,stage_ms,poll_ms,ready_wait_ms,commit_ms,swap_ms,"
      "queue_ready,queue_submit,texture_blocked_frames,gpu_blocked_frames,textures,triangles,"
      "request_qpc_ns,commit_qpc_ns,qpc_ns";
  static constexpr const char* kExtSuffix =
      ",request_id,swap_to_present_ms,request_to_present_ms,present_qpc_ns,present_frame,"
      "staged_v_bytes,staged_i_bytes,copied_v_bytes,copied_i_bytes,raw_copy_regions,coalesced_copy_regions,"
      "draws_total,draws_hit,draws_uploaded,arena_deferred,arena_resets,table_build_ms,"
      "gpu_table_white,gpu_table_missing,gpu_table_rows,gpu_tree_count,vram_alloc_mb";

  WorldStreamTrace() {
    const char* path = std::getenv("SHIFT_STREAM_TRACE");
    if (!path || !*path) return;
    out_.open(path, std::ios::app | std::ios::ate);
    out_.imbue(std::locale::classic());
    if (!out_.is_open()) return;
    if (out_.tellp() == 0) {
      out_ << kBaseHeader << kExtSuffix << std::endl;
      extended_ = true;
    } else {
      std::ifstream existing(path);
      std::string header;
      std::getline(existing, header);
      extended_ = header.ends_with(",vram_alloc_mb");
      legacy_ = !extended_ && !header.ends_with(",request_qpc_ns,commit_qpc_ns,qpc_ns");
    }
    out_ << std::fixed;
    out_.precision(3);
  }

  std::unique_ptr<Sample> start(double x_pos, double z_pos, double target_x, double target_z, double speed) {
    if (!out_.is_open()) return {};
    auto sample = std::make_unique<Sample>();
    sample->request_id = ++next_request_id_;
    sample->x = x_pos;
    sample->z = z_pos;
    sample->target_x = target_x;
    sample->target_z = target_z;
    sample->speed = speed;
    return sample;
  }

  void finish(std::unique_ptr<Sample> sample, const char* status) {
    if (!sample) return;
    const Sample& s = *sample;
    const auto end = (s.swapped != Sample::Time{}) ? s.swapped : Sample::Clock::now();
    out_ << status << ',' << ms(epoch_, s.request) << ',' << s.x << ',' << s.z << ',' << s.target_x << ',' << s.target_z
         << ',' << s.speed << ',' << std::hypot(x - s.x, z - s.z) << ',' << std::hypot(x - s.target_x, z - s.target_z)
         << ',' << ms(s.request, end) << ',' << s.io.reads << ',' << s.io.bytes << ',' << s.io.elapsed_ms << ','
         << s.io.longest_ms << ',' << ms(s.request, s.worker) << ',' << ms(s.worker, s.gathered) << ','
         << ms(s.gathered, s.meshed) << ',' << ms(s.meshed, s.built) << ',' << ms(s.built, s.staged) << ','
         << ms(s.staged, s.ready) << ',' << ms(s.ready, s.submit) << ',' << ms(s.submit, s.committed) << ','
         << ms(s.committed, end) << ',' << s.queue_ready << ',' << s.queue_submit << ',' << s.texture_blocked_frames
         << ',' << s.gpu_blocked_frames << ',' << s.textures << ',' << s.tris;
    if (!legacy_) {
      out_ << ',' << world::collision_trace::qpc_ns(s.request) << ','
           << (s.committed == Sample::Time{} ? -1 : world::collision_trace::qpc_ns(s.committed)) << ','
           << world::collision_trace::qpc_ns(end);
    }
    if (extended_) {
      const auto pres_ns = (s.presented == Sample::Time{}) ? -1 : world::collision_trace::qpc_ns(s.presented);
      const double vram_mb = double(s.gpu.vram_alloc_bytes) / (1024.0 * 1024.0);
      out_ << ',' << s.request_id << ',' << ms(end, s.presented) << ',' << ms(s.request, s.presented) << ',' << pres_ns
           << ',' << s.present_frame << ',' << s.gpu.staged_vertex_bytes << ',' << s.gpu.staged_index_bytes << ','
           << s.gpu.copied_vertex_bytes << ',' << s.gpu.copied_index_bytes << ',' << s.gpu.raw_copy_regions << ','
           << s.gpu.coalesced_copy_regions << ',' << s.gpu.draws_total << ',' << s.gpu.draws_resident_hit << ','
           << s.gpu.draws_uploaded << ',' << s.gpu.arena_deferred << ',' << s.gpu.arena_resets << ','
           << s.gpu.table_build_ms << ',' << s.gpu.gpu_table_white << ',' << s.gpu.gpu_table_missing << ','
           << s.gpu.gpu_table_rows << ',' << s.gpu.gpu_tree_count << ',' << vram_mb;
    }
    out_ << std::endl;
  }

  double x = 0, z = 0;
  std::unique_ptr<Sample> pending;
  std::unique_ptr<Sample> awaiting_present;

 private:
  static double ms(Sample::Time a, Sample::Time b) {
    if (a == Sample::Time{} || b == Sample::Time{}) return -1;
    return std::chrono::duration<double, std::milli>(b - a).count();
  }
  uint64_t next_request_id_ = 0;
  Sample::Time epoch_ = Sample::Clock::now();
  std::ofstream out_;
  bool legacy_ = false;
  bool extended_ = false;
};

}  // namespace carview
