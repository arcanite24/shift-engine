#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "shift/ui/anark_evaluator.h"
#include "ui/ui4_texture_pool.h"

namespace carview {

enum class Ui4BatchPassKind : uint8_t {
  kColorMesh = 0,
  kStencilPush = 1,
  kStencilPop = 2,
  kRttBegin = 3,
  kRttEnd = 4,
};

struct Ui4ScissorRect {
  int32_t x = 0;
  int32_t y = 0;
  uint32_t width = 0;
  uint32_t height = 0;
};

struct Ui4PushConstants {
  std::array<float, 4> uv_scale_offset{1.0f, 1.0f, 0.0f, 0.0f};
  std::array<float, 4> uv_rot_flags{1.0f, 0.0f, 4.0f, 0.0f};
  std::array<float, 4> effect_rgba{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> effect_params{0.0f, 0.0f, 0.0f, 0.0f};
};

struct CompiledUi4Batch {
  Ui4BatchPassKind pass_kind = Ui4BatchPassKind::kColorMesh;
  shift::ui::v4::BlendMode blend_mode = shift::ui::v4::BlendMode::kAlpha;
  Ui4ScissorRect scissor{};
  uint32_t stencil_ref = 0;
  bool stencil_test = false;
  std::array<uint32_t, 3> texture_slots{0u, 0u, 0u};
  Ui4PushConstants push{};
  uint32_t first_vertex = 0;
  uint32_t vertex_count = 0;
  uint32_t first_index = 0;
  uint32_t index_count = 0;
  uint32_t rtt_group_id = 0;
  float rtt_opacity = 1.0f;
  float rtt_blur_radius_px = 0.0f;
};

struct CompiledUi4TextItem {
  Ui4ScissorRect scissor{};
  uint32_t stencil_ref = 0;
  bool stencil_test = false;
  std::array<float, 4> rect_px{0.0f, 0.0f, 0.0f, 0.0f};
  std::string text;
  shift::ui::RichTextDocument rich_text{};
  std::string font_name;
  float font_size_px = 20.0f;
  uint32_t horz_align = 0;
  uint32_t vert_align = 0;
  bool word_wrap = false;
  shift::ui::v4::TextEffect effect{};
  std::array<float, 4> color{1.0f, 1.0f, 1.0f, 1.0f};
};

struct CompiledUi4Frame {
  std::vector<shift::ui::v4::Ui4Vertex> vertices;
  std::vector<uint16_t> indices;
  std::vector<CompiledUi4Batch> batches;
  std::vector<CompiledUi4TextItem> texts;
  uint32_t max_stencil_depth = 0;
  uint32_t rtt_pass_count = 0;

  void clear() {
    vertices.clear();
    indices.clear();
    batches.clear();
    texts.clear();
    max_stencil_depth = 0;
    rtt_pass_count = 0;
  }
};

// Compiles a title-agnostic Layer 2 Ui4DrawList into hardware-scissored,
// stencil-stacked, texture-slot-resolved Layer 3 GPU batches.
void compile_ui4_draw_list(const shift::ui::v4::Ui4DrawList& src, uint32_t viewport_w, uint32_t viewport_h,
                           Ui4TexturePoolCore* tex_pool, uint64_t frame_index, CompiledUi4Frame& out);

}  // namespace carview
