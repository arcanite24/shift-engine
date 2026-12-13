// Lightweight live interactive session JSONL telemetry recorder for side-by-side parity
// and Phase 0+ frame-timing / streaming attribution.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace drive {
class Vehicle;
}

namespace carview {
class Renderer;
class SceneHost;

struct LiveTelemetrySample {
  double elapsed_s = 0.0;
  uint32_t frame = 0;
  std::string_view screen;
  bool shell_open = false;
  std::string_view car_media;
  double pos_x = 0.0;
  double pos_y = 0.0;
  double pos_z = 0.0;
  double speed_kmh = 0.0;
  double rpm = 0.0;
  int gear = 1;
  bool xma_engine = false;
  std::string_view radio_label;
  double yaw_rad = 0.0;
  double gas = 0.0;
  double brake = 0.0;
  double steer = 0.0;
  double clutch = 0.0;
  double clutch_output_rpm = 0.0;
  double engine_torque_nm = 0.0;
  // Frame & streaming attribution (Phase 0):
  bool has_frame_timings = false;
  double frame_ms = 0.0;
  double work_ms = 0.0;
  double sim_ms = 0.0;
  double stream_ms = 0.0;
  double hud_ms = 0.0;
  double draw_ms = 0.0;
  double fence_wait_ms = 0.0;
  double acquire_ms = 0.0;
  double draw_record_ms = 0.0;
  double queue_lock_ms = 0.0;
  double submit_ms = 0.0;
  double present_ms = 0.0;
  bool acquire_timeout = false;
  bool world_swapped = false;
  bool streaming_active = false;
  uint32_t deferred_tex_queue = 0;
  uint32_t frames_in_flight = 0;
  double vram_alloc_mb = 0.0;
};

class LiveTelemetryWriter {
 public:
  LiveTelemetryWriter() = default;
  ~LiveTelemetryWriter();

  LiveTelemetryWriter(const LiveTelemetryWriter&) = delete;
  LiveTelemetryWriter& operator=(const LiveTelemetryWriter&) = delete;

  bool open(const std::filesystem::path& path);
  bool is_open() const { return ofs_.is_open(); }
  void write_sample(const LiveTelemetrySample& sample);
  void write_vehicle_sample(LiveTelemetrySample sample, const drive::Vehicle* vehicle);
  void write_interactive_sample(LiveTelemetrySample sample, const drive::Vehicle* vehicle, const Renderer& renderer,
                                const SceneHost& gpu_host);
  void close();

 private:
  std::ofstream ofs_;
  uint32_t written_ = 0;
};

}  // namespace carview
