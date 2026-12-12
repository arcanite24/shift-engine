// Title-agnostic GPU HUD builder with pluggable per-title HUD/overlay hooks.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/driving_hud_state.h"
#include "telemetry_hud.h"
#include "ui.h"
#include "ui/ui4_gpu_bridge.h"

namespace drive {
struct ConsumablesState;
class Vehicle;
}  // namespace drive
namespace race {
class IRacingLineProvider;
struct RacerProgress;
}  // namespace race
namespace shift::ui {
struct DigitalGaugeTelemetry;
struct UiViewModel;
}  // namespace shift::ui

namespace carview {

class DigitalGaugeRttHost;
struct MinimapCarMarker;
class MultiGameUi4Host;
class Renderer;
class Ui4GpuBridge;

struct DrivatarHudTag {
  std::array<float, 3> position{};
  std::string name;
  std::string car_class;
  int pi = 800;
};

struct HudModeOverlay {
  bool hide_all_hud = false;
  bool is_showroom = false;
  bool show_mirror = false;
  bool show_banner = false;
  bool banner_top_right = false;
  bool abs_enabled = true;
  bool tcs_enabled = true;
  bool stm_enabled = false;
  bool abs_active = false;
  bool tcs_active = false;
  bool stm_active = false;
  double rpm_rate = 0.0;
  double last_lap_s = 0.0;
  bool in_countdown = false;
  double countdown_remaining_s = 0.0;
  int countdown_digit = 0;
  std::string banner_title;
  std::string banner_detail;
  std::string_view activation_icon;
  float banner_progress = -1.0f;
  uint32_t banner_accent = 0;
  std::string assist_badge;

  bool has_view_proj = false;
  std::array<float, 16> view_proj{};
  std::array<float, 3> camera_eye{};
  std::vector<DrivatarHudTag> drivatar_tags;
  float speed_trap_flash_alpha = 0.0f;
  bool show_speed_trap_banner = false;
  double speed_trap_kmh = 0.0;
  bool speed_trap_pb = false;
  std::string speed_trap_title;
  std::string speed_trap_detail;
  float speed_trap_alpha = 1.0f;
  bool show_board_toast = false;
  std::string board_toast_title;
  std::string board_toast_detail;
  float board_toast_alpha = 1.0f;

  bool show_skill_chain = false;
  std::string skill_chain_label;
  int64_t skill_chain_points = 0;
  float skill_chain_mult = 1.0f;
  float skill_chain_timer_01 = 1.0f;
  bool skill_chain_song_active = false;
  bool show_skill_banked_toast = false;
  std::string skill_banked_title;
  std::string skill_banked_detail;
  float skill_banked_alpha = 1.0f;
  bool show_fast_travel_banner = false;
  std::string fast_travel_title;
  std::string fast_travel_detail;
  float fast_travel_alpha = 1.0f;
  RadioHudMetadata radio;
  float radio_toast_alpha = 0.0f;
};

struct SessionHudParams {
  Renderer* renderer = nullptr;
  Ui4GpuBridge* ui_bridge = nullptr;
  DigitalGaugeRttHost* gauge_host = nullptr;
  MultiGameUi4Host* ui4_host = nullptr;
  const shift::ui::UiViewModel* ui_vm = nullptr;
  float dt_seconds = 0.0f;
  const drive::Vehicle* vehicle = nullptr;
  const drive::ConsumablesState* consumables = nullptr;
  const race::RacerProgress* player_prog = nullptr;
  const race::IRacingLineProvider* minimap_line = nullptr;
  std::span<const MinimapCarMarker> minimap_cars{};
  size_t total_cars = 1;
  uint32_t total_laps = 1;
  TelemetryPage tel_page = TelemetryPage::kOff;
  uint32_t accent_rgba = ui::rgba(246, 152, 24, 255);
  bool suppress_showroom_dev_hud = false;
  std::string_view active_hub;
  std::string_view badge;
  std::string_view car_media;
  std::string_view track_label;
  std::string_view gpu_label;
  std::string_view cam_label;
  std::string_view radio_label;
  std::string_view vo_subtitle;
  std::string_view career_status;
  const HudModeOverlay* mode_overlay = nullptr;
  uint32_t fb_w = 0;
  uint32_t fb_h = 0;
  bool metric_units = true;
};

struct TitleHudHooks {
  std::function<bool(MultiGameUiScreen, const SessionHudParams&, ui::List&)> try_draw_overlay_screen;
  std::function<bool(MultiGameUiScreen, const SessionHudParams&, ui::List&)> try_draw_overlay_fallback;
  std::function<bool(const SessionHudParams&, ui::List&)> try_draw_native_hud;
  std::function<void(const SessionHudParams&, float vw, float vh, ui::List&)> draw_world_tags;
  std::function<void(const SessionHudParams&, float vw, float vh, float& next_toast_y, ui::List&)> draw_title_toasts;
  std::function<bool(const SessionHudParams&, const shift::ui::DigitalGaugeTelemetry&, ui::List&)>
      try_draw_native_tachometer;
};

void build_session_hud(const SessionHudParams& p, const TitleHudHooks& hooks, ui::List& out_ui,
                       bool* out_title_hud_drawn = nullptr);

}  // namespace carview
