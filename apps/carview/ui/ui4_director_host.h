#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include "shift/ui/anark_runtime.h"
#include "shift/ui/ui4_director.h"
#include "shift/vfs/vfs.h"
#include "ui.h"

struct VkCommandBuffer_T;

namespace carview {

class Renderer;
struct Ui4RttTarget;

struct RadialTachSweepSpec {
  float center_x_px = 0.0f;
  float center_y_px = 0.0f;
  float inner_radius_px = 70.0f;
  float outer_radius_px = 86.0f;
  float start_angle_rad = -2.2f;
  float rpm_angle_rad = 0.0f;
  float redline_angle_rad = 1.6f;
  float end_angle_rad = 2.2f;
  float viewport_w = 1280.0f;
  float viewport_h = 720.0f;
  std::array<float, 4> fill_rgba{1.0f, 1.0f, 1.0f, 0.92f};
  std::array<float, 4> redline_rgba{0.92f, 0.32f, 0.15f, 0.96f};
};

// Title-agnostic Layer 2/3 UI4 Director Host shared across FH2, FH1, FM3, FM4,
// and future ForzaTech / Anark UI4 titles (Q015).
class Ui4DirectorHost {
 public:
  using AudioSinkFn = std::function<void(const shift::ui::v4::Ui4AudioEvent&)>;

  Ui4DirectorHost() = default;

  // Loads ResPack.xml, ui_show_screens.xml, and ui4audio.xml from any mounted title VFS.
  void init_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view title_id);
  void shutdown();

  void set_audio_sink(AudioSinkFn fn) { audio_sink_ = std::move(fn); }
  void set_active_renderer(const Renderer* r) { active_renderer_ = r; }
  const Renderer* active_renderer() const { return active_renderer_; }

  // Loads and caches a parsed Layer 1 AnarkSceneV4 triplet (.fbf/.bsg/.bgf) from mounted UI.zip / VFS.
  std::shared_ptr<const shift::ui::v4::AnarkSceneV4> load_scene_v4(const shift::vfs::VirtualFileSystem& vfs,
                                                                   std::string_view scene_stem);

  // Advances persistent Ui4SceneDirector layers and dispatches resolved ui4audio FMOD cues.
  void tick(float dt_sec, float viewport_w, float viewport_h);

  // Emits a named ui4audio event for `scene_name` (resolved via ui4audio.xml overrides + defaults).
  bool emit_ui_cue(std::string_view scene_name, std::string_view play_name);

  // Builds a hardware 8-bit stenciled radial gauge sweep Ui4DrawList (annulus mask + RPM & redline fans).
  static void build_radial_tach_sweep_draw_list(const RadialTachSweepSpec& spec, shift::ui::v4::Ui4DrawList& out);

  // Submits a stenciled radial gauge sweep to Layer 3 Ui4VkRenderer (returns true if queued on GPU).
  bool submit_radial_tach_sweep(const RadialTachSweepSpec& spec) const;

  // Translates evaluated Anark UI4 commands into a Layer 3 GPU Ui4DrawList (quads, polygons, clips, blends).
  static void build_draw_list_from_commands(std::span<const shift::ui::UiDrawCommand> cmds, uint32_t width,
                                            uint32_t height, shift::ui::v4::Ui4DrawList& out);

  // Renders evaluated Anark UI4 commands into a pooled offscreen Vulkan 1.3 RTT target (DigitalGauges / group RTT).
  static Ui4RttTarget* render_commands_to_gpu_rtt(const Renderer* renderer, ::VkCommandBuffer_T* cmd, uint32_t group_id,
                                                  uint32_t width, uint32_t height, uint64_t frame_index,
                                                  std::span<const shift::ui::UiDrawCommand> cmds,
                                                  std::string* error = nullptr);

  // Clears any pending Layer 3 UI4 draw list on the active renderer (call at start of UI pass).
  void clear_pending_gpu_ui4() const;

  // Emits a calibrated edge-to-edge full-bleed backdrop covering non-16:9 viewports cleanly.
  static void draw_aspect_backdrop(ui::List& out_ui, float fw, float fh, std::string_view title_id,
                                   shift::ui::BackdropOverlayKind kind, float elapsed_sec, bool entering = true,
                                   float alpha_scale = 1.0f);

  // Unified non-16:9 backdrop + overlay slot timing + ui4audio intro/navigation cue dispatcher.
  void prepare_scene_overlay(ui::List& out_ui, float fw, float fh, std::string_view slot_key,
                             std::string_view scene_name, shift::ui::BackdropOverlayKind backdrop_kind,
                             int focus_id = -1, float alpha_scale = 1.0f, float dt_sec = 1.0f / 60.0f);
  void reset_overlay_slot(std::string_view slot_key);
  std::string_view active_overlay_slot() const { return active_overlay_slot_; }
  int overlay_focus_for(std::string_view slot_key) const;

  // Maps a ui4audio play event name into a canonical menu SFX category (0=move, 1=select, 2=back, 3=open/tab).
  static int classify_audio_cue_kind(std::string_view play_name);

  shift::ui::v4::Ui4SceneDirector& director() { return director_; }
  const shift::ui::v4::Ui4SceneDirector& director() const { return director_; }
  shift::ui::v4::Ui4ViewModel& view_model() { return vm_; }
  bool initialized() const { return initialized_; }

 private:
  struct OverlaySlotState {
    float elapsed_sec = 0.0f;
    int last_focus = -1;
  };
  bool initialized_ = false;
  std::string title_id_ = "shared";
  std::string active_overlay_slot_;
  const Renderer* active_renderer_ = nullptr;
  shift::ui::v4::Ui4SceneDirector director_;
  shift::ui::v4::Ui4ViewModel vm_;
  AudioSinkFn audio_sink_;
  std::unordered_map<std::string, std::shared_ptr<const shift::ui::v4::AnarkSceneV4>> scene_cache_;
  std::unordered_map<std::string, OverlaySlotState> overlay_states_;
};

Ui4DirectorHost& ui4_director_host();

}  // namespace carview
