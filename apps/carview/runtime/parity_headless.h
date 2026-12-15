// Headless SPVA parity runner shared across all titles (Q015-clean: title specifics via callbacks).
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "audio/live_multi_title_mixer.h"
#include "drive/cameras.h"
#include "drive/controls.h"
#include "drive/vehicle.h"
#include "drive_cli.h"
#include "runtime/parity_script_io.h"
#include "ui.h"
#include "ui/ui4_gpu_bridge.h"

namespace carview {

class Renderer;

struct MultiGameParityFrame {
  float vp[16]{};
  double vp_d[16]{};
  std::array<float, 3> eye{0.0f, 0.0f, 0.0f};
  std::array<double, 3> eye_d{0.0, 0.0, 0.0};
  bool has_vp_d = false;
  bool is_cockpit = false;
  bool hide_hud = false;
  std::string cam_name;
  float near_z = 0.25f;
  float far_z = 4500.0f;
  float proj00 = 1.0f;
  float proj11 = 1.0f;
};

struct MultiGameHeadlessParityCallbacks {
  std::function<void(int step, bool interactive_player, const drive::Input& input)> step_sim;
  std::function<void(int step, const drive::CameraView* lock_view, MultiGameParityFrame& out)> eval_camera;
  std::function<void(int step, const MultiGameParityFrame& cam, ui::List& out_ui,
                     std::vector<Fh1UiTextNode>& out_nodes)>
      build_ui;
  std::function<bool(int step, const MultiGameParityFrame& cam, const ui::List& ui_list, std::vector<uint8_t>& out_rgba,
                     std::string& err)>
      render_frame;
  std::function<audio::LiveAudioTelemetry(bool handbrake)> sample_audio;
  std::function<bool(const std::filesystem::path& wav_path, const std::vector<audio::LiveAudioTelemetry>& frames,
                     std::string& summary)>
      write_audio_wav;
  std::function<void(MultiGameUiScreen screen)> set_ui_screen;
  std::function<MultiGameUiScreen()> get_ui_screen;
  std::function<void(const std::filesystem::path& out_dir)> export_profile;
  std::function<const drive::Vehicle*()> player_vehicle;

  // Optional title-supplied live PCM tap & telemetry post-processing hooks (wired by titles/<id>/).
  std::function<bool(const std::filesystem::path& wav_path, double duration_s, bool include_preroll)>
      begin_live_audio_tap;
  std::function<void(const drive::Vehicle& vehicle)> step_live_audio_tap;
  std::function<bool(std::string* out_summary)> flush_live_audio_tap;
  std::function<void(const std::filesystem::path& wav_path, const std::vector<audio::LiveAudioTelemetry>& frames)>
      postprocess_audio_wav;
  std::function<void(const drive::Vehicle& vehicle, std::string& io_line)> transform_physics_jsonl;
};

// Scores a candidate car body .xds atlas member.
int score_car_body_atlas(std::string_view base_lower, std::string_view media_name, bool loaded_lod0);

// Attaches shared FMOD live PCM tap and y_cg physics JSONL transform hooks.
void attach_shared_fmod_parity_hooks(MultiGameHeadlessParityCallbacks& cb);

// Executes the shared headless parity loop and returns 0 on success.
int run_multi_game_headless_parity(const DriveConfig& cfg, Renderer& renderer, const std::string& game_id,
                                   const std::string& badge, uint32_t fb_w, uint32_t fb_h,
                                   const MultiGameHeadlessParityCallbacks& cb);

}  // namespace carview
