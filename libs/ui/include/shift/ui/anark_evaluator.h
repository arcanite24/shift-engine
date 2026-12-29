#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "shift/ui/anark_scene_v4.h"
#include "shift/ui/aspect_layout.h"
#include "shift/ui/backdrop_calibration.h"
#include "shift/ui/prompt_glyphs.h"
#include "shift/ui/respack_registry.h"
#include "shift/ui/text_markup.h"

namespace shift::ui::v4 {

// ---------------- Layer-3-Ready Draw Command IR ----------------

enum class DrawCmdKind : uint8_t {
  kMesh = 0,
  kText = 1,
  kClipPushRect = 2,
  kClipPopRect = 3,
  kClipPushMask = 4,
  kClipPopMask = 5,
  kRttBegin = 6,
  kRttEnd = 7,
};

struct Ui4Vertex {
  std::array<float, 4> clip_pos{0.0f, 0.0f, 0.0f, 1.0f};  // homogeneous clip coords (x,y,z,w)
  std::array<float, 2> uv0{0.0f, 0.0f};
  std::array<float, 2> uv1{0.0f, 0.0f};
  std::array<float, 4> color{1.0f, 1.0f, 1.0f, 1.0f};
};

struct Ui4DrawCmd {
  DrawCmdKind kind = DrawCmdKind::kMesh;
  uint8_t layer_index = 0;
  float sort_depth = 0.0f;
  BlendMode blend_mode = BlendMode::kAlpha;
  uint32_t cull_mode = 2u;
  uint32_t uv_mode = 0u;
  uint32_t color_op = 4u;
  uint32_t address_u = 2u;
  uint32_t address_v = 2u;
  std::array<std::string, 3> textures{};  // 0=albedo, 1=mask, 2=detail
  std::array<float, 4> uv_scale_offset{1.0f, 1.0f, 0.0f, 0.0f};
  float uv_rotation = 0.0f;
  std::array<float, 4> rect_px{0.0f, 0.0f, 0.0f, 0.0f};  // scissor / text box in screen px
  uint32_t first_vertex = 0;
  uint32_t vertex_count = 0;
  uint32_t first_index = 0;
  uint32_t index_count = 0;

  // Text payload (valid when kind == kText)
  std::string text;
  RichTextDocument rich_text{};
  std::string font_name;
  float font_size_px = 20.0f;
  uint32_t horz_align = 0;
  uint32_t vert_align = 0;
  bool word_wrap = false;
  TextEffect text_effect{};
  std::array<float, 4> text_color{1.0f, 1.0f, 1.0f, 1.0f};

  // Offscreen RTT / group opacity payload (valid for kRttBegin / kRttEnd)
  uint32_t rtt_group_id = 0;
  float rtt_opacity = 1.0f;
  float rtt_blur_radius_px = 0.0f;
};

struct Ui4DrawList {
  std::vector<Ui4Vertex> vertices;
  std::vector<uint16_t> indices;
  std::vector<Ui4DrawCmd> commands;
  AspectLayout aspect{};
  BackdropBlurProfile backdrop{};
  float backdrop_alpha = 0.0f;
  bool has_backdrop_blur = false;
  float paper_white_nits = HdrUiCalibration::kDefaultPaperWhiteNits;

  void clear() {
    vertices.clear();
    indices.clear();
    commands.clear();
    backdrop_alpha = 0.0f;
    has_backdrop_blur = false;
  }
};

// ---------------- Audio & ViewModel ----------------

struct Ui4AudioEvent {
  std::string scene_name;
  std::string play_name;
  std::string fmod_group;
  std::string fmod_cue;
  bool is_looping = false;
  float duration_sec = 0.0f;
};

struct Ui4ListItem {
  std::string id;
  std::string label;
  std::string sublabel;
  std::string icon_texture;
  bool enabled = true;
  bool locked = false;
  bool selected = false;
  float progress = 0.0f;
};

class Ui4ViewModel {
 public:
  void set_text(std::string_view key, std::string value);
  void set_number(std::string_view key, float value);
  void set_bool(std::string_view key, bool value);
  void set_texture(std::string_view key, std::string path);
  void set_list(std::string_view key, std::vector<Ui4ListItem> items);

  const std::string* find_text(std::string_view key) const;
  float find_number(std::string_view key, float fallback = 0.0f) const;
  bool find_bool(std::string_view key, bool fallback = false) const;
  const std::string* find_texture(std::string_view key) const;
  const std::vector<Ui4ListItem>* find_list(std::string_view key) const;

  void set_prompt_family(PromptFamily family) { prompt_family_ = family; }
  PromptFamily prompt_family() const { return prompt_family_; }
  void set_title_id(std::string title_id) { title_id_ = std::move(title_id); }
  const std::string& title_id() const { return title_id_; }
  void set_localizer(std::function<std::string(std::string_view)> fn) { localizer_ = std::move(fn); }
  std::string localize(std::string_view key) const;

 private:
  std::unordered_map<std::string, std::string> texts_;
  std::unordered_map<std::string, float> numbers_;
  std::unordered_map<std::string, bool> bools_;
  std::unordered_map<std::string, std::string> textures_;
  std::unordered_map<std::string, std::vector<Ui4ListItem>> lists_;
  PromptFamily prompt_family_ = PromptFamily::kXbox360;
  std::string title_id_ = "shared";
  std::function<std::string(std::string_view)> localizer_;
};

// ---------------- Timeline & Curve Math ----------------

float evaluate_curve_v4(const BgfCurve& curve, float time_ms);
void restart_dynamic_curve_v4(BgfCurve& curve, float live_value);

struct SlideClock {
  float time_ms = 0.0f;
  float duration_ms = 0.0f;
  // Anark 4.0.7 retail bitfield:
  // bits 0..1 = loop_count (0=infinite, 1..3=finite cycles)
  // bit 2 (0x04) = paused
  // bit 3 (0x08) = ping_pong (reverses odd cycles & suppresses completed=1 unless play_through)
  // bit 4 (0x10) = play_through (fires COMMAND_GOTONEXTSLIDE on finish)
  uint8_t flags = 0;
  bool paused = false;
  bool reversed = false;
  uint32_t cycles_completed = 0;
  bool completed = false;

  // Advances clock by dt_ms. Returns true when a finite slide reaches its end.
  bool advance(float dt_ms);
  bool should_play_through() const { return (flags & 0x10u) != 0u; }
};

// ---------------- Camera Projection (Anark 4.0.7 kCamera) ----------------

struct AnarkCameraState {
  bool orthographic = true;
  float fov_deg = 60.0f;
  float clip_near = 10.0f;
  float clip_far = 100000.0f;
  std::array<float, 3> pos{0.0f, 0.0f, -600.0f};
  std::array<float, 3> rot{0.0f, 0.0f, 0.0f};
  bool valid = false;
};

// Projects a 3D scene-space point through an Anark kCamera + AspectLayout into
// Vulkan homogeneous clip coordinates (x, y, z, w) preserving perspective-correct UV/color interpolation.
std::array<float, 4> project_point_clip(const std::array<float, 3>& world_pos, const AnarkCameraState& cam,
                                        const AspectLayout& aspect);

// Projects a 3D scene-space point into viewport pixels and optionally outputs the
// local perspective scale factor (`1.0` when orthographic or on the z = 0 plane at fov ~ 62 deg).
std::array<float, 2> project_point_px(const std::array<float, 3>& world_pos, const AnarkCameraState& cam,
                                      const AspectLayout& aspect, float* out_persp_scale = nullptr);

// ---------------- Unified Live Scene Instance ----------------

struct ElementRuntimeState {
  std::array<float, 3> pos{0.0f, 0.0f, 0.0f};
  std::array<float, 3> rot{0.0f, 0.0f, 0.0f};
  std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
  std::array<float, 3> pivot{0.0f, 0.0f, 0.0f};
  float opacity = 1.0f;  // [0..1]
  bool active = true;
  bool eyeball = true;
  bool ever_activated = false;
  int32_t start_time_ms = 0;
  int32_t end_time_ms = -1;  // <0 = unbounded
  int32_t time_offset_ms = 0;

  // Camera properties (populated for kCamera elements from BGF/FBF).
  bool cam_orthographic = true;
  float cam_fov_deg = 60.0f;
  float cam_clip_near = 10.0f;
  float cam_clip_far = 100000.0f;

  std::array<float, 4> diffuse{1.0f, 1.0f, 1.0f, 1.0f};
  std::array<float, 4> text_color{1.0f, 1.0f, 1.0f, 1.0f};
  std::string text_string;
  std::string texture_override;
  float uv_pos_u = 0.0f;
  float uv_pos_v = 0.0f;
  float uv_scale_u = 1.0f;
  float uv_scale_v = 1.0f;
  float uv_rot = 0.0f;

  // Slide-owner state (valid for components owning >= 1 slide)
  bool owns_slides = false;
  int current_slide_local = -1;  // 0 = master, 1..N-1 = active slides
  int prev_slide_local = -1;
  bool auto_advance_on_end = false;
  SlideClock clock{};
};

struct FrameLists {
  std::vector<uint32_t> dirty;
  std::vector<uint32_t> traversal;
  std::vector<uint32_t> activation;
  std::vector<uint32_t> deactivation;
  std::vector<uint32_t> slide_exit;
  std::vector<uint32_t> slide_enter;

  void clear() {
    dirty.clear();
    traversal.clear();
    activation.clear();
    deactivation.clear();
    slide_exit.clear();
    slide_enter.clear();
  }
};

class AnarkSceneInstance {
 public:
  AnarkSceneInstance() = default;
  bool init(std::string scene_name, std::shared_ptr<const AnarkSceneV4> asset);

  const std::string& scene_name() const { return scene_name_; }
  const AnarkSceneV4* asset() const { return asset_.get(); }
  const std::shared_ptr<const AnarkSceneV4>& asset_shared() const { return asset_; }
  const FrameLists& last_frame_lists() const { return frame_lists_; }

  // Advances slide clocks, evaluates active curves, executes queued commands,
  // and handles child auto-enter + finite timeline completion.
  void tick(float dt_sec, const Ui4AudioConfig* audio_cfg = nullptr);

  // Slide control (1-based active slide index; 0 is master slide).
  bool goto_slide(uint32_t owner_elem_idx, int slide_local_idx, bool fire_exit = true);
  bool goto_slide_by_name(uint32_t owner_elem_idx, std::string_view slide_name);
  bool goto_next_slide(uint32_t owner_elem_idx, int step = 1);
  bool goto_previous_slide(uint32_t owner_elem_idx, int step = 1);
  bool back_slide(uint32_t owner_elem_idx);

  // Fires an Anark event (e.g. "onSelect", "onBack", "onSlideEnter") on an element.
  void fire_event(uint32_t owner_elem_idx, uint32_t evt_hash);

  // Queries slide, camera, and element runtime state.
  std::string current_slide_name(uint32_t owner_elem_idx) const;
  bool is_slide_finished(uint32_t owner_elem_idx) const;
  float read_float_attr(std::string_view attr_name, float fallback = 0.0f) const;
  AnarkCameraState active_camera() const;
  int find_element_by_name(std::string_view name, int parent_elem = -1) const;
  std::array<float, 4> element_screen_rect(uint32_t elem_idx, const AspectLayout& aspect) const;
  ElementRuntimeState* mutable_element(uint32_t elem_idx);
  const ElementRuntimeState* element(uint32_t elem_idx) const;
  size_t element_count() const { return states_.size(); }

  // Compiles evaluated scene graph + 4x4 perspective projection + AspectLayout into draw commands.
  void emit_draw_list(const AspectLayout& aspect, const Ui4ViewModel* vm, const PromptGlyphMapper* glyphs,
                      Ui4DrawList& out) const;

  std::vector<Ui4AudioEvent> drain_audio_events();

 private:
  struct QueuedCommand {
    uint32_t target_elem = 0;
    uint32_t command_hash = 0;
    uint32_t arg1 = 0;
    uint32_t arg2 = 0;
    std::string arg2_str;
  };

  void apply_property(uint32_t elem_idx, const PropertyValue& pv);
  void apply_numeric_attr(uint32_t elem_idx, uint32_t attr_hash, float value);
  float read_numeric_attr(uint32_t elem_idx, uint32_t attr_hash) const;
  void apply_slide_tracks(uint32_t owner_elem_idx, int global_slide_idx, bool capture_dynamic);
  void process_command_queue(const Ui4AudioConfig* audio_cfg);
  void emit_audio_cue(std::string_view play_name, const Ui4AudioConfig* audio_cfg);
  bool is_element_time_active(uint32_t elem_idx) const;

  std::string scene_name_;
  std::shared_ptr<const AnarkSceneV4> asset_;
  std::vector<ElementRuntimeState> states_;
  std::vector<BgfCurve> live_curves_;
  std::vector<std::vector<int>> owner_slides_;
  std::unordered_map<uint32_t, uint32_t> native_to_elem_;
  std::unordered_map<uint32_t, int> fbf_obj_index_;
  std::unordered_map<uint32_t, std::vector<int>> model_materials_;
  std::unordered_map<uint32_t, std::vector<int>> material_textures_;
  std::vector<QueuedCommand> cmd_queue_;
  FrameLists frame_lists_;
  std::vector<uint32_t> pending_audio_slide_enters_;
  std::vector<Ui4AudioEvent> pending_audio_;
};

}  // namespace shift::ui::v4
