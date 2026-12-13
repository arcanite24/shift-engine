#include "runtime/live_telemetry_writer.h"

#include <chrono>
#include <cmath>

#include "drive/vehicle.h"
#include "render/scene_host.h"
#include "renderer.h"
#include "shift/core/string_utils.h"

namespace carview {

LiveTelemetryWriter::~LiveTelemetryWriter() {
  close();
}

bool LiveTelemetryWriter::open(const std::filesystem::path& path) {
  close();
  if (path.empty()) return false;
  std::error_code ec;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
  ofs_.open(path, std::ios::trunc);
  written_ = 0;
  return ofs_.is_open();
}

void LiveTelemetryWriter::write_sample(const LiveTelemetrySample& s) {
  if (!ofs_.is_open()) return;
  // Windows MSVC steady_clock and the controller's perf_counter_ns share the QPC epoch.
  using namespace std::chrono;
  const auto timestamp = duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
  ofs_ << "{\"qpc_ns\":" << timestamp << ",\"sample_seq\":" << written_ << ",\"t_s\":" << s.elapsed_s
       << ",\"frame\":" << s.frame << ",\"screen\":\"" << shift::core::json_escape(s.screen)
       << "\",\"shell_open\":" << (s.shell_open ? "true" : "false") << ",\"car\":\""
       << shift::core::json_escape(s.car_media) << "\",\"pos\":[" << s.pos_x << "," << s.pos_y << "," << s.pos_z
       << "],\"speed_kmh\":" << s.speed_kmh << ",\"rpm\":" << s.rpm << ",\"gear\":" << s.gear
       << ",\"xma_engine\":" << (s.xma_engine ? "true" : "false") << ",\"radio\":\""
       << shift::core::json_escape(s.radio_label) << "\",\"yaw_rad\":" << s.yaw_rad << ",\"gas\":" << s.gas
       << ",\"brake\":" << s.brake << ",\"steer\":" << s.steer << ",\"clutch\":" << s.clutch
       << ",\"clutch_output_rpm\":" << s.clutch_output_rpm << ",\"engine_torque_nm\":" << s.engine_torque_nm;
  if (s.has_frame_timings) {
    ofs_ << ",\"frame_ms\":" << s.frame_ms << ",\"work_ms\":" << s.work_ms << ",\"sim_ms\":" << s.sim_ms
         << ",\"stream_ms\":" << s.stream_ms << ",\"hud_ms\":" << s.hud_ms << ",\"draw_ms\":" << s.draw_ms
         << ",\"fence_wait_ms\":" << s.fence_wait_ms << ",\"acquire_ms\":" << s.acquire_ms
         << ",\"draw_record_ms\":" << s.draw_record_ms << ",\"queue_lock_ms\":" << s.queue_lock_ms
         << ",\"submit_ms\":" << s.submit_ms << ",\"present_ms\":" << s.present_ms
         << ",\"acquire_timeout\":" << (s.acquire_timeout ? "true" : "false")
         << ",\"world_swapped\":" << (s.world_swapped ? "true" : "false")
         << ",\"streaming_active\":" << (s.streaming_active ? "true" : "false")
         << ",\"deferred_tex_queue\":" << s.deferred_tex_queue << ",\"frames_in_flight\":" << s.frames_in_flight
         << ",\"vram_alloc_mb\":" << s.vram_alloc_mb;
  }
  ofs_ << "}\n";
  ++written_;
  ofs_.flush();
}

void LiveTelemetryWriter::write_vehicle_sample(LiveTelemetrySample sample, const drive::Vehicle* vehicle) {
  if (vehicle) {
    const auto position = vehicle->position();
    const auto forward = drive::rotate(vehicle->orientation(), {0, 0, 1});
    const auto& input = vehicle->shaped_input();
    sample.pos_x = position.x;
    sample.pos_y = position.y;
    sample.pos_z = position.z;
    sample.speed_kmh = std::fabs(vehicle->speed()) * 3.6;
    sample.rpm = vehicle->rpm();
    sample.gear = vehicle->gear();
    sample.yaw_rad = std::atan2(forward.x, forward.z);
    sample.gas = input.throttle;
    sample.brake = input.brake;
    sample.steer = input.steer;
    sample.clutch = vehicle->clutch();
    sample.clutch_output_rpm = vehicle->clutch_output_rpm();
    sample.engine_torque_nm = vehicle->engine_torque(sample.rpm, vehicle->applied_throttle());
  }
  write_sample(sample);
}

void LiveTelemetryWriter::write_interactive_sample(LiveTelemetrySample sample, const drive::Vehicle* vehicle,
                                                   const Renderer& renderer, const SceneHost& gpu_host) {
  const auto ft = renderer.last_frame_timings();
  sample.has_frame_timings = true;
  sample.fence_wait_ms = ft.fence_wait_ms;
  sample.acquire_ms = ft.acquire_ms;
  sample.draw_record_ms = ft.draw_record_ms;
  sample.queue_lock_ms = ft.queue_lock_ms;
  sample.submit_ms = ft.submit_ms;
  sample.present_ms = ft.present_ms;
  sample.acquire_timeout = ft.acquire_timed_out;
  sample.streaming_active = gpu_host.is_async_world_streaming();
  if (const auto* sr = gpu_host.showroom()) sample.deferred_tex_queue = uint32_t(sr->deferred_upload_queue_size());
  sample.frames_in_flight = renderer.frames_in_flight();
  sample.vram_alloc_mb = double(renderer.vram_stats().allocation_bytes) / (1024.0 * 1024.0);
  write_vehicle_sample(sample, vehicle);
}

void LiveTelemetryWriter::close() {
  if (ofs_.is_open()) {
    ofs_.flush();
    ofs_.close();
  }
}

}  // namespace carview
