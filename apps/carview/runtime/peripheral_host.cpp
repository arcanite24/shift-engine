#include "runtime/peripheral_host.h"

#include <algorithm>
#include <filesystem>

#include "display_hdr_win.h"
#include "gamepad_db.h"
#include "render/scene_host.h"
#include "renderer.h"
#include "slice12_runtime.h"
#include "touch_controls.h"

namespace carview {

PeripheralHost::PeripheralHost() = default;
PeripheralHost::~PeripheralHost() = default;

void PeripheralHost::init(SDL_Window* window, const std::filesystem::path& state_root, bool enable_hdr) {
  apply_sdl_gamepad_hints();
  (void)load_gamepad_mappings();
  if (!periph_rt_) periph_rt_ = std::make_unique<Slice12Runtime>();
  if (!touch_) touch_ = std::make_unique<TouchControls>();
  if (window) periph_rt_->set_window(window);
  periph_rt_->sync_wheel_devices();
  if (!state_root.empty()) set_display_hdr_restore_file(state_root / "hdr_restore.txt");
  set_hdr_enabled(enable_hdr);
}

void PeripheralHost::set_window(SDL_Window* window) {
  if (periph_rt_) periph_rt_->set_window(window);
}

void PeripheralHost::set_hdr_enabled(bool enabled) {
  if (enabled && !hdr_active_) {
    turn_on_display_hdr();
    hdr_active_ = true;
  } else if (!enabled && hdr_active_) {
    restore_display_hdr();
    hdr_active_ = false;
  }
}

void PeripheralHost::on_sdl_event(const SDL_Event& ev, const std::vector<SDL_Gamepad*>& pads) {
  if (!periph_rt_) return;
  periph_rt_->on_sdl_event(ev, pads);
  if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    periph_rt_->notify_keyboard_or_mouse_input();
  } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
    const SDL_JoystickID which = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ? ev.gbutton.which : ev.gaxis.which;
    periph_rt_->notify_gamepad_input(which, pads);
  } else if (ev.type == SDL_EVENT_JOYSTICK_ADDED || ev.type == SDL_EVENT_JOYSTICK_REMOVED) {
    periph_rt_->sync_wheel_devices();
  }
}

void PeripheralHost::notify_keyboard_or_mouse() {
  if (periph_rt_) periph_rt_->notify_keyboard_or_mouse_input();
}

void PeripheralHost::notify_gamepad(SDL_JoystickID which, const std::vector<SDL_Gamepad*>& pads) {
  if (periph_rt_) periph_rt_->notify_gamepad_input(which, pads);
}

void PeripheralHost::step_post_physics(const drive::Vehicle& vehicle, drive::DriveCamera& drive_cam,
                                       const std::vector<SDL_Gamepad*>& pads, bool driving_active, double dt_s,
                                       uint64_t now_ns, uint32_t timestamp_ms, double rumble_lo, double rumble_high) {
  if (!periph_rt_) return;
  periph_rt_->tick(vehicle, drive_cam, pads, driving_active, dt_s, now_ns, timestamp_ms, rumble_lo, rumble_high);
}

void PeripheralHost::toggle_frame_inspector() {
  inspector_.open = !inspector_.open;
}

void PeripheralHost::cycle_inspector_view(int delta) {
  const int count = static_cast<int>(InspectorView::kCount);
  const int cur = static_cast<int>(inspector_.view);
  inspector_.view = static_cast<InspectorView>((cur + (delta >= 0 ? 1 : count - 1)) % count);
}

void PeripheralHost::draw_frame_inspector(ui::List& out_ui, const Renderer& renderer, const SceneHost& gpu_host,
                                          uint32_t fb_w, uint32_t fb_h, double cpu_ms, float right_inset_px) {
  if (!inspector_.open || fb_w == 0u || fb_h == 0u) return;
  const auto rex = renderer.render_width() ? modern::Extent{renderer.render_width(), renderer.render_height()}
                                           : renderer.expected_render_extent(fb_w, fb_h);
  inspector_.render_w = rex.w;
  inspector_.render_h = rex.h;
  inspector_.output_w = renderer.target_width() ? renderer.target_width() : fb_w;
  inspector_.output_h = renderer.target_height() ? renderer.target_height() : fb_h;
  inspector_.cpu_ms = cpu_ms;
  inspector_.gpu_ms = renderer.gpu_frame_ms();
  inspector_.pass_timings = renderer.gpu_stages();
  const auto vram = renderer.vram_stats();
  inspector_.vram_used = vram.device_local_usage ? vram.device_local_usage : vram.allocation_bytes;
  inspector_.vram_budget = vram.device_local_budget;
  if (const Showroom* sr = gpu_host.showroom()) {
    const auto ws = sr->world_draw_stats();
    inspector_.world_draws = uint32_t(ws.drawn);
    inspector_.world_culled = uint32_t(ws.culled);
    inspector_.world_triangles = uint32_t(ws.indices / 3u);
    inspector_.shadow_draws = uint32_t(sr->shadow_draw_count());
    inspector_.resident_draws = sr->gpu_resident_draws();
  }
  inspector_.resident_cells = uint32_t(gpu_host.world_chunk_count());
  inspector_.vrs_active = renderer.vrs_active();
  inspector_.reverse_z = renderer.reverse_z();
  inspector_.hdr_mode = (renderer.hdr_active() != modern::HdrMode::kOff || hdr_active_) ? "HDR10" : "SDR";
  inspector_.upscaler = renderer.active_upscaler().label;
  build_frame_inspector(out_ui, inspector_, float(fb_w), float(fb_h), right_inset_px);
}

void PeripheralHost::release_all(const std::vector<SDL_Gamepad*>& pads) {
  if (periph_rt_) periph_rt_->release_all(pads);
}

void PeripheralHost::shutdown(const std::vector<SDL_Gamepad*>& pads) {
  if (periph_rt_) {
    periph_rt_->shutdown(pads);
    periph_rt_.reset();
  }
  touch_.reset();
  set_hdr_enabled(false);
}

}  // namespace carview
