#include "ui/ui4_draw_compiler.h"

#include <algorithm>
#include <cmath>

namespace carview {
namespace {

Ui4ScissorRect intersect_scissor(const Ui4ScissorRect& a, const std::array<float, 4>& rect_px, uint32_t vw,
                                 uint32_t vh) {
  const int32_t rx0 = std::clamp(static_cast<int32_t>(std::floor(rect_px[0])), 0, static_cast<int32_t>(vw));
  const int32_t ry0 = std::clamp(static_cast<int32_t>(std::floor(rect_px[1])), 0, static_cast<int32_t>(vh));
  const int32_t rx1 = std::clamp(static_cast<int32_t>(std::ceil(rect_px[2])), rx0, static_cast<int32_t>(vw));
  const int32_t ry1 = std::clamp(static_cast<int32_t>(std::ceil(rect_px[3])), ry0, static_cast<int32_t>(vh));

  const int32_t ax1 = a.x + static_cast<int32_t>(a.width);
  const int32_t ay1 = a.y + static_cast<int32_t>(a.height);
  const int32_t ix0 = std::max(a.x, rx0);
  const int32_t iy0 = std::max(a.y, ry0);
  const int32_t ix1 = std::max(ix0, std::min(ax1, rx1));
  const int32_t iy1 = std::max(iy0, std::min(ay1, ry1));
  return {ix0, iy0, static_cast<uint32_t>(ix1 - ix0), static_cast<uint32_t>(iy1 - iy0)};
}

Ui4PushConstants build_mesh_push(const shift::ui::v4::Ui4DrawCmd& cmd, const std::array<uint32_t, 3>& slots,
                                 bool alpha_test) {
  Ui4PushConstants pc{};
  pc.uv_scale_offset = cmd.uv_scale_offset;
  uint32_t flags = 0u;
  if (slots[0] != 0u) flags |= 1u;
  if (slots[1] != 0u) flags |= 2u;
  if (slots[2] != 0u) flags |= 4u;
  if (alpha_test) flags |= 8u;
  if (cmd.address_u == 0u) flags |= 16u;
  if (cmd.address_v == 0u) flags |= 32u;
  if (cmd.blend_mode == shift::ui::v4::BlendMode::kPremul) flags |= 64u;
  if (cmd.address_u == 3u) flags |= 128u;
  if (cmd.address_v == 3u) flags |= 256u;
  pc.uv_rot_flags = {std::cos(cmd.uv_rotation), std::sin(cmd.uv_rotation), static_cast<float>(cmd.color_op),
                     static_cast<float>(flags)};
  return pc;
}

}  // namespace

void compile_ui4_draw_list(const shift::ui::v4::Ui4DrawList& src, uint32_t viewport_w, uint32_t viewport_h,
                           Ui4TexturePoolCore* tex_pool, uint64_t frame_index, CompiledUi4Frame& out) {
  out.clear();
  out.vertices = src.vertices;
  out.indices = src.indices;

  std::vector<Ui4ScissorRect> scissor_stack;
  scissor_stack.push_back({0, 0, viewport_w, viewport_h});
  uint32_t stencil_depth = 0u;

  for (const auto& cmd : src.commands) {
    using K = shift::ui::v4::DrawCmdKind;
    if (cmd.kind == K::kClipPushRect) {
      scissor_stack.push_back(intersect_scissor(scissor_stack.back(), cmd.rect_px, viewport_w, viewport_h));
      continue;
    }
    if (cmd.kind == K::kClipPopRect) {
      if (scissor_stack.size() > 1u) scissor_stack.pop_back();
      continue;
    }
    if (cmd.kind == K::kClipPushMask || cmd.kind == K::kClipPopMask) {
      const bool pushing = (cmd.kind == K::kClipPushMask);
      if (!pushing && stencil_depth == 0u) continue;
      CompiledUi4Batch b{};
      b.pass_kind = pushing ? Ui4BatchPassKind::kStencilPush : Ui4BatchPassKind::kStencilPop;
      b.scissor = scissor_stack.back();
      b.stencil_ref = stencil_depth;
      b.stencil_test = (stencil_depth > 0u);
      if (tex_pool && !cmd.textures[0].empty()) b.texture_slots[0] = tex_pool->lookup(cmd.textures[0], frame_index);
      b.push = build_mesh_push(cmd, b.texture_slots, /*alpha_test=*/true);
      b.first_vertex = cmd.first_vertex;
      b.vertex_count = cmd.vertex_count;
      b.first_index = cmd.first_index;
      b.index_count = cmd.index_count;
      out.batches.push_back(b);
      if (pushing) {
        ++stencil_depth;
        out.max_stencil_depth = std::max(out.max_stencil_depth, stencil_depth);
      } else {
        --stencil_depth;
      }
      continue;
    }
    if (cmd.kind == K::kRttBegin || cmd.kind == K::kRttEnd) {
      CompiledUi4Batch b{};
      b.pass_kind = (cmd.kind == K::kRttBegin) ? Ui4BatchPassKind::kRttBegin : Ui4BatchPassKind::kRttEnd;
      b.scissor = scissor_stack.back();
      b.rtt_group_id = cmd.rtt_group_id;
      b.rtt_opacity = cmd.rtt_opacity;
      b.rtt_blur_radius_px = cmd.rtt_blur_radius_px;
      out.batches.push_back(b);
      if (cmd.kind == K::kRttBegin) ++out.rtt_pass_count;
      continue;
    }
    if (cmd.kind == K::kText) {
      CompiledUi4TextItem ti{};
      ti.scissor = scissor_stack.back();
      ti.stencil_ref = stencil_depth;
      ti.stencil_test = (stencil_depth > 0u);
      ti.rect_px = cmd.rect_px;
      ti.text = cmd.text;
      ti.rich_text = cmd.rich_text;
      ti.font_name = cmd.font_name;
      ti.font_size_px = cmd.font_size_px;
      ti.horz_align = cmd.horz_align;
      ti.vert_align = cmd.vert_align;
      ti.word_wrap = cmd.word_wrap;
      ti.effect = cmd.text_effect;
      ti.color = cmd.text_color;
      out.texts.push_back(std::move(ti));
      continue;
    }
    if (cmd.kind == K::kMesh) {
      if (cmd.index_count == 0u || cmd.vertex_count == 0u) continue;
      if (scissor_stack.back().width == 0u || scissor_stack.back().height == 0u) continue;
      CompiledUi4Batch b{};
      b.pass_kind = Ui4BatchPassKind::kColorMesh;
      b.blend_mode = cmd.blend_mode;
      b.scissor = scissor_stack.back();
      b.stencil_ref = stencil_depth;
      b.stencil_test = (stencil_depth > 0u);
      if (tex_pool) {
        for (size_t s = 0; s < 3u; ++s) {
          if (!cmd.textures[s].empty()) b.texture_slots[s] = tex_pool->lookup(cmd.textures[s], frame_index);
        }
      }
      b.push = build_mesh_push(cmd, b.texture_slots, /*alpha_test=*/false);
      b.first_vertex = cmd.first_vertex;
      b.vertex_count = cmd.vertex_count;
      b.first_index = cmd.first_index;
      b.index_count = cmd.index_count;
      out.batches.push_back(b);
    }
  }
}

}  // namespace carview
