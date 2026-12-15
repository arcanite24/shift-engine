// Title-agnostic `.fh1test` script parser, 60 Hz XInput mapper, `--camera-lock` JSON loader,
// 60 Hz physics JSONL formatter, semantic UI tree exporter (`<name>.ui.json`), and GPU/CPU
// UI alpha mask writer (`<name>.mask.png`) shared across all titles in GameSession.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "drive/cameras.h"
#include "drive/controls.h"
#include "drive/vehicle.h"
#include "ui.h"

namespace carview {

class Renderer;

// Standard Xbox 360 XInput button bitmasks.
inline constexpr uint16_t kXInputDPadUp = 0x0001u;
inline constexpr uint16_t kXInputDPadDown = 0x0002u;
inline constexpr uint16_t kXInputDPadLeft = 0x0004u;
inline constexpr uint16_t kXInputDPadRight = 0x0008u;
inline constexpr uint16_t kXInputStart = 0x0010u;
inline constexpr uint16_t kXInputBack = 0x0020u;
inline constexpr uint16_t kXInputLThumb = 0x0040u;
inline constexpr uint16_t kXInputRThumb = 0x0080u;
inline constexpr uint16_t kXInputLB = 0x0100u;
inline constexpr uint16_t kXInputRB = 0x0200u;
inline constexpr uint16_t kXInputA = 0x1000u;
inline constexpr uint16_t kXInputB = 0x2000u;
inline constexpr uint16_t kXInputX = 0x4000u;
inline constexpr uint16_t kXInputY = 0x8000u;

struct Fh1UiTextNode {
  std::string path;
  std::string text;
  std::array<float, 4> screen_bbox{0.0f, 0.0f, 0.0f, 0.0f};
  bool visible = true;
  std::string active_bgf_slide;
};

struct Fh1TestGamepad {
  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int16_t thumb_lx = 0;
  int16_t thumb_ly = 0;
  int16_t thumb_rx = 0;
  int16_t thumb_ry = 0;
};

struct Fh1TestInputStep {
  uint64_t frame = 0;
  Fh1TestGamepad pad{};
};

struct Fh1TestWaitStep {
  enum class Condition : uint8_t {
    kVehicle = 0,
    kFreeRoam,
    kVehicleMoved,
    kMovie,
    kFile,
    kRallyStageSaved,
  };
  uint64_t frame = 0;
  uint64_t max_frames = 0;
  Condition condition = Condition::kVehicle;
  double distance_m = 0.0;
  std::string argument;
};

const char* fh1test_wait_condition_name(Fh1TestWaitStep::Condition c);

struct Fh1TestCaptureStep {
  uint64_t frame = 0;
  std::string name;
};

struct Fh1TestScript {
  uint32_t clock_hz = 60;
  std::vector<Fh1TestInputStep> inputs;
  std::vector<Fh1TestWaitStep> waits;
  std::vector<Fh1TestCaptureStep> captures;
  bool has_audio_capture = false;
  uint64_t audio_capture_frame = 0;
  uint64_t stop_frame = 0;

  Fh1TestGamepad sample_input(uint64_t frame) const;
};

bool parse_fh1test_script(std::string_view text, Fh1TestScript& out, std::string& error);
bool load_fh1test_script(const std::filesystem::path& path, Fh1TestScript& out, std::string& error);

struct Fh1CameraLock {
  std::array<double, 3> eye{0.0, 0.0, 0.0};
  std::array<double, 3> forward{0.0, 0.0, 1.0};
  std::array<double, 3> up{0.0, 1.0, 0.0};
  double vfov_deg = 50.0;
  double near_z = 0.25;
  double far_z = 16000.0;
  bool has_tod = false;
  double tod_s = 43200.0;

  drive::CameraView to_camera_view() const;
};

bool parse_camera_lock_json(std::string_view json, Fh1CameraLock& out, std::string& error);
bool load_camera_lock_json(const std::filesystem::path& path, Fh1CameraLock& out, std::string& error);

void xinput_to_drive_input(const Fh1TestGamepad& pad, uint16_t prev_buttons, const drive::ControlSettings& controls,
                           drive::Input& out_input, double& out_look_yaw, bool& out_switch_camera_edge);

std::string format_physics_jsonl_line(const drive::Vehicle& vehicle, const drive::Input& input, uint64_t frame,
                                      double t_s);

struct Fh1TestWaitRecord {
  uint64_t frame = 0;
  std::string condition;
  uint64_t elapsed_frames = 0;
  bool timed_out = false;
};

struct Fh1TestCaptureRecord {
  uint64_t frame = 0;
  std::string name;
  double t_s = 0.0;
  std::string png_path;
  std::string ui_json_path;
  std::string mask_png_path;
  std::array<double, 3> pos{0.0, 0.0, 0.0};
  double yaw_deg = 0.0;
  double speed_mps = 0.0;
};

struct Fh1TestResultSummary {
  std::string script_path;
  std::string game_id;
  std::string car;
  bool parity_retail = false;
  bool camera_locked = false;
  uint32_t clock_hz = 60;
  uint32_t width = 1280;
  uint32_t height = 720;
  int fps_cap = 30;
  uint64_t stop_frame = 0;
  uint64_t total_ticks = 0;
  std::string physics_jsonl_path;
  std::string audio_wav_path;
  std::vector<Fh1TestWaitRecord> waits;
  std::vector<Fh1TestCaptureRecord> captures;
};

bool write_fh1test_result_json(const std::filesystem::path& path, const Fh1TestResultSummary& summary,
                               std::string& error);

bool write_ui_tree_json(const std::filesystem::path& path, std::string_view capture_name, uint64_t frame,
                        uint32_t width, uint32_t height, std::span<const ui::Instance> items, std::string& error,
                        std::span<const Fh1UiTextNode> text_nodes = {});

bool write_ui_alpha_mask_png(const std::filesystem::path& path, uint32_t width, uint32_t height,
                             std::span<const ui::Instance> items, std::string& error);

bool write_ui_alpha_mask_gpu(Renderer& renderer, const std::filesystem::path& path, uint32_t width, uint32_t height,
                             std::span<const ui::Instance> items, bool map_open, std::string& error);

inline void write_fh1test_profile_json(const std::filesystem::path& out_dir, std::string_view game_id,
                                       std::string_view car, int64_t credits, int num_races, int num_victories,
                                       size_t garage_cars, const drive::Vec3& vp) {
  std::error_code ec;
  std::filesystem::create_directories(out_dir, ec);
  if (std::FILE* pf = std::fopen((out_dir / "profile_export.json").string().c_str(), "wb")) {
    std::fprintf(pf,
                 "{\n  \"game_id\": \"%.*s\",\n  \"car\": \"%.*s\",\n  \"credits\": %lld,\n  \"num_races\": %d,\n"
                 "  \"num_victories\": %d,\n  \"garage_cars\": %zu,\n  \"position\": [%.6f, %.6f, %.6f]\n}\n",
                 static_cast<int>(game_id.size()), game_id.data(), static_cast<int>(car.size()), car.data(),
                 static_cast<long long>(credits), num_races, num_victories, garage_cars, vp.x, vp.y, vp.z);
    std::fclose(pf);
  }
}

}  // namespace carview
