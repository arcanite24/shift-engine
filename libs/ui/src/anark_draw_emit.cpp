#include "shift/ui/anark_evaluator.h"

#include <algorithm>
#include <cmath>

namespace shift::ui::v4 {
namespace {

using Mat4 = std::array<float, 16>;

Mat4 mat4_identity() {
  return {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
}

Mat4 mat4_mul(const Mat4& a, const Mat4& b) {
  Mat4 out{};
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a[r * 4 + k] * b[k * 4 + c];
      out[r * 4 + c] = sum;
    }
  }
  return out;
}

std::array<float, 4> mat4_mul_vec(const Mat4& m, float x, float y, float z, float w) {
  return {
      m[0] * x + m[1] * y + m[2] * z + m[3] * w,
      m[4] * x + m[5] * y + m[6] * z + m[7] * w,
      m[8] * x + m[9] * y + m[10] * z + m[11] * w,
      m[12] * x + m[13] * y + m[14] * z + m[15] * w,
  };
}

Mat4 mat4_translate(float x, float y, float z) {
  Mat4 m = mat4_identity();
  m[3] = x;
  m[7] = y;
  m[11] = z;
  return m;
}

Mat4 mat4_scale(float x, float y, float z) {
  Mat4 m = mat4_identity();
  m[0] = x;
  m[5] = y;
  m[10] = z;
  return m;
}

Mat4 mat4_rot_xyz(float rx, float ry, float rz) {
  const float cx = std::cos(rx);
  const float sx = std::sin(rx);
  const float cy = std::cos(ry);
  const float sy = std::sin(ry);
  const float cz = std::cos(rz);
  const float sz = std::sin(rz);

  Mat4 mx = mat4_identity();
  mx[5] = cx;
  mx[6] = -sx;
  mx[9] = sx;
  mx[10] = cx;

  Mat4 my = mat4_identity();
  my[0] = cy;
  my[2] = sy;
  my[8] = -sy;
  my[10] = cy;

  Mat4 mz = mat4_identity();
  mz[0] = cz;
  mz[1] = -sz;
  mz[4] = sz;
  mz[5] = cz;
  return mat4_mul(mz, mat4_mul(my, mx));
}

Mat4 node_local_matrix(const ElementRuntimeState& st) {
  const Mat4 t = mat4_translate(st.pos[0], st.pos[1], st.pos[2]);
  const Mat4 tp = mat4_translate(st.pivot[0], st.pivot[1], st.pivot[2]);
  const Mat4 r = mat4_rot_xyz(st.rot[0], st.rot[1], st.rot[2]);
  const Mat4 s = mat4_scale(st.scale[0], st.scale[1], st.scale[2]);
  const Mat4 tnp = mat4_translate(-st.pivot[0], -st.pivot[1], -st.pivot[2]);
  return mat4_mul(t, mat4_mul(tp, mat4_mul(r, mat4_mul(s, tnp))));
}

PromptGlyphFamily to_markup_family_emit(PromptFamily f) {
  switch (f) {
    case PromptFamily::kPlayStation:
      return PromptGlyphFamily::kPlayStation;
    case PromptFamily::kSteamDeck:
      return PromptGlyphFamily::kSteamDeck;
    case PromptFamily::kKeyboard:
      return PromptGlyphFamily::kKeyboard;
    default:
      return PromptGlyphFamily::kXbox360;
  }
}

uint32_t pack_rgba_u32(const std::array<float, 4>& c) {
  auto ch = [](float v) -> uint32_t { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  return (ch(c[0]) << 24) | (ch(c[1]) << 16) | (ch(c[2]) << 8) | ch(c[3]);
}

void bind_submesh_material(const AnarkSceneV4& asset, const std::unordered_map<uint32_t, std::vector<int>>& mat_texs,
                           const FbfObject& mat_obj, const ElementRuntimeState& st, Ui4DrawCmd& cmd,
                           std::array<float, 4>& tint) {
  cmd.blend_mode = mat_obj.material.blend_mode();
  cmd.cull_mode = mat_obj.material.cull_mode;
  for (size_t c = 0; c < 4u; ++c) tint[c] *= mat_obj.material.diffuse[c];

  const auto tit = mat_texs.find(mat_obj.object_id);
  if (tit == mat_texs.end()) return;
  const size_t n_slots = std::min<size_t>(3u, tit->second.size());
  for (size_t slot = 0; slot < n_slots; ++slot) {
    const auto& tex = asset.fbf.objects[static_cast<size_t>(tit->second[slot])].texture;
    cmd.textures[slot] = (slot == 0u && !st.texture_override.empty()) ? st.texture_override : tex.path;
    if (slot == 0u) {
      cmd.uv_mode = tex.uv_mode;
      cmd.color_op = tex.color_op;
      cmd.address_u = tex.address_u;
      cmd.address_v = tex.address_v;
      cmd.uv_scale_offset = {tex.scale_u * st.uv_scale_u, tex.scale_v * st.uv_scale_v, tex.position_u + st.uv_pos_u,
                             tex.position_v + st.uv_pos_v};
      cmd.uv_rotation = tex.rotation_uv + st.uv_rot;
    }
  }
}

void emit_model_node(const AnarkSceneV4& asset, const std::unordered_map<uint32_t, std::vector<int>>& model_mats,
                     const std::unordered_map<uint32_t, std::vector<int>>& mat_texs, const BsgNode& bn,
                     const FbfObject& obj, const ElementRuntimeState& st, const Mat4& world_mat, float world_alpha,
                     const AspectLayout& aspect, Ui4DrawList& out) {
  if (obj.model.geometry_index >= asset.fbf.geometries.size()) return;
  const auto& geom = asset.fbf.geometries[obj.model.geometry_index];
  const float alpha = world_alpha * obj.model.base_opacity;
  if (alpha <= 1e-4f || geom.vertices.empty()) return;

  const float half_w = 0.5f * std::max(1.0f, aspect.viewport_w);
  const float half_h = 0.5f * std::max(1.0f, aspect.viewport_h);
  const float sx_abs = std::fabs(world_mat[0]);
  const float sy_abs = std::fabs(world_mat[5]);
  const bool full_bleed = (geom.is_unit_quad && sx_abs >= 1254.0f && sy_abs >= 705.0f &&
                           std::fabs(world_mat[3]) < 16.0f && std::fabs(world_mat[7]) < 16.0f);

  const auto mit = model_mats.find(obj.object_id);
  const size_t sub_count = std::max<size_t>(1u, geom.submeshes.size());
  for (size_t sm_idx = 0; sm_idx < sub_count; ++sm_idx) {
    Ui4DrawCmd cmd{};
    cmd.kind = DrawCmdKind::kMesh;
    cmd.layer_index = (bn.layer_index < 8u) ? bn.layer_index : 0u;
    cmd.sort_depth = world_mat[11];
    std::array<float, 4> tint{st.diffuse[0], st.diffuse[1], st.diffuse[2], st.diffuse[3] * alpha};
    if (mit != model_mats.end() && sm_idx < mit->second.size()) {
      const auto& mat_obj = asset.fbf.objects[static_cast<size_t>(mit->second[sm_idx])];
      bind_submesh_material(asset, mat_texs, mat_obj, st, cmd, tint);
    }

    cmd.first_vertex = static_cast<uint32_t>(out.vertices.size());
    cmd.vertex_count = static_cast<uint32_t>(geom.vertices.size());
    for (const auto& v : geom.vertices) {
      const auto wp = mat4_mul_vec(world_mat, v.pos[0], v.pos[1], v.pos[2], 1.0f);
      Ui4Vertex out_v{};
      if (full_bleed) {
        out_v.clip_pos = {(v.pos[0] >= 0.0f ? 1.0f : -1.0f), (v.pos[1] >= 0.0f ? -1.0f : 1.0f), 0.0f, 1.0f};
      } else {
        const auto sp = aspect.map_scene_point(wp[0], wp[1]);
        const float persp_w = std::max(0.1f, 1.0f - wp[2] * 0.0008f);
        out_v.clip_pos = {(sp[0] / half_w) - 1.0f, (sp[1] / half_h) - 1.0f, std::clamp(wp[2] * 0.0001f, 0.0f, 1.0f),
                          persp_w};
      }
      out_v.uv0 = v.uv;
      out_v.uv1 = v.uv;
      out_v.color = tint;
      out.vertices.push_back(out_v);
    }

    cmd.first_index = static_cast<uint32_t>(out.indices.size());
    if (sm_idx < geom.submeshes.size() && !geom.submeshes[sm_idx].indices.empty()) {
      const auto& idx_vec = geom.submeshes[sm_idx].indices;
      out.indices.insert(out.indices.end(), idx_vec.begin(), idx_vec.end());
      cmd.index_count = static_cast<uint32_t>(idx_vec.size());
    } else {
      for (uint16_t vi = 0; vi < static_cast<uint16_t>(geom.vertices.size()); ++vi) out.indices.push_back(vi);
      cmd.index_count = static_cast<uint32_t>(geom.vertices.size());
    }
    out.commands.push_back(std::move(cmd));
  }
}

void emit_text_node(const BsgNode& bn, const FbfObject& obj, const ElementRuntimeState& st, const Mat4& world_mat,
                    float world_alpha, const AspectLayout& aspect, const Ui4ViewModel* vm,
                    const PromptGlyphMapper* glyphs, Ui4DrawList& out) {
  Ui4DrawCmd cmd{};
  cmd.kind = DrawCmdKind::kText;
  cmd.layer_index = (bn.layer_index < 8u) ? bn.layer_index : 0u;
  cmd.sort_depth = world_mat[11];
  const auto center = aspect.map_scene_point(world_mat[3], world_mat[7]);
  const float bw = obj.text.box_width * AspectLayout::kDesignWidth * aspect.uniform_scale;
  const float bh = obj.text.box_height * AspectLayout::kDesignHeight * aspect.uniform_scale;
  cmd.rect_px = {center[0] - 0.5f * bw, center[1] - 0.5f * bh, center[0] + 0.5f * bw, center[1] + 0.5f * bh};
  const std::string raw = !st.text_string.empty() ? st.text_string : obj.text.default_text;
  const PromptFamily pf = vm ? vm->prompt_family() : PromptFamily::kXbox360;
  cmd.text_color = {st.text_color[0], st.text_color[1], st.text_color[2], st.text_color[3] * world_alpha};
  cmd.rich_text = parse_rich_str_markup(raw, {}, to_markup_family_emit(pf), pack_rgba_u32(cmd.text_color));
  if (glyphs && cmd.rich_text.prompt_glyph_count > 0) {
    const std::string_view tid = vm ? std::string_view(vm->title_id()) : std::string_view("shared");
    for (auto& span : cmd.rich_text.spans) {
      if (span.is_prompt_glyph) span.prompt_label = glyphs->resolve(span.prompt_token, pf, tid).bracketed;
    }
  }
  cmd.text = cmd.rich_text.plain_text;
  cmd.font_name = obj.text.font_name;
  cmd.font_size_px = static_cast<float>(std::max<uint32_t>(8u, obj.text.font_size)) * aspect.uniform_scale;
  cmd.horz_align = obj.text.horz_align;
  cmd.vert_align = obj.text.vert_align;
  cmd.word_wrap = obj.text.word_wrap;
  cmd.text_effect = obj.text.effect;
  out.commands.push_back(std::move(cmd));
}

}  // namespace

void AnarkSceneInstance::emit_draw_list(const AspectLayout& aspect, const Ui4ViewModel* vm,
                                        const PromptGlyphMapper* glyphs, Ui4DrawList& out) const {
  if (!asset_ || !asset_->has_fbf || !asset_->has_bsg) return;
  const size_t n_nodes = asset_->bsg.nodes.size();
  std::vector<Mat4> world_mats(n_nodes, mat4_identity());
  std::vector<float> world_alpha(n_nodes, 1.0f);
  std::vector<uint8_t> node_vis(n_nodes, 1u);

  for (size_t i = 0; i < n_nodes; ++i) {
    const auto& bn = asset_->bsg.nodes[i];
    ElementRuntimeState st{};
    st.pos = bn.pos;
    st.rot = bn.rot;
    st.scale = bn.scale;
    st.pivot = bn.pivot;
    st.opacity = bn.opacity;
    bool active = true;
    if (asset_->has_bgf) {
      if (const auto it = native_to_elem_.find(bn.object_id); it != native_to_elem_.end()) {
        st = states_[it->second];
        active = is_element_time_active(it->second);
      }
    }
    const Mat4 local = node_local_matrix(st);
    if (bn.parent_index >= 0 && static_cast<size_t>(bn.parent_index) < i) {
      world_mats[i] = mat4_mul(world_mats[static_cast<size_t>(bn.parent_index)], local);
      world_alpha[i] = world_alpha[static_cast<size_t>(bn.parent_index)] * st.opacity;
      node_vis[i] = (node_vis[static_cast<size_t>(bn.parent_index)] && active) ? 1u : 0u;
    } else {
      world_mats[i] = local;
      world_alpha[i] = st.opacity;
      node_vis[i] = active ? 1u : 0u;
    }

    if (!node_vis[i] || !bn.active_drawable || world_alpha[i] <= 1e-4f) continue;
    const auto oit = fbf_obj_index_.find(bn.object_id);
    if (oit == fbf_obj_index_.end()) continue;
    const auto& obj = asset_->fbf.objects[static_cast<size_t>(oit->second)];
    if (obj.kind == 4u) {
      emit_model_node(*asset_, model_materials_, material_textures_, bn, obj, st, world_mats[i], world_alpha[i], aspect,
                      out);
    } else if (obj.kind == 1u) {
      emit_text_node(bn, obj, st, world_mats[i], world_alpha[i], aspect, vm, glyphs, out);
    }
  }
}

}  // namespace shift::ui::v4
