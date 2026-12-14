#include "shift/ui/anark_evaluator.h"

#include <algorithm>
#include <cmath>

namespace shift::ui::v4 {
namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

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

std::array<float, 3> world_to_camera_view(const std::array<float, 3>& world_pos, const AnarkCameraState& cam) {
  const float dx = world_pos[0] - cam.pos[0];
  const float dy = world_pos[1] - cam.pos[1];
  const float dz = world_pos[2] - cam.pos[2];
  if (std::fabs(cam.rot[0]) < 1e-5f && std::fabs(cam.rot[1]) < 1e-5f && std::fabs(cam.rot[2]) < 1e-5f) {
    return {dx, dy, dz};
  }
  const Mat4 inv_rot = mat4_rot_xyz(-cam.rot[0], -cam.rot[1], -cam.rot[2]);
  const auto v = mat4_mul_vec(inv_rot, dx, dy, dz, 0.0f);
  return {v[0], v[1], v[2]};
}

float camera_focal_y(const AnarkCameraState& cam) {
  const float fov_rad = std::clamp(cam.fov_deg, 10.0f, 160.0f) * kDegToRad;
  return (0.5f * AspectLayout::kDesignHeight) / std::tan(0.5f * fov_rad);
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
                     const AnarkCameraState& cam, const AspectLayout& aspect, Ui4DrawList& out) {
  if (obj.model.geometry_index >= asset.fbf.geometries.size()) return;
  const auto& geom = asset.fbf.geometries[obj.model.geometry_index];
  const float alpha = world_alpha * obj.model.base_opacity;
  if (alpha <= 1e-4f || geom.vertices.empty()) return;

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
        out_v.clip_pos = project_point_clip({wp[0], wp[1], wp[2]}, cam, aspect);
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
                    float world_alpha, const AnarkCameraState& cam, const AspectLayout& aspect, const Ui4ViewModel* vm,
                    const PromptGlyphMapper* glyphs, Ui4DrawList& out) {
  Ui4DrawCmd cmd{};
  cmd.kind = DrawCmdKind::kText;
  cmd.layer_index = (bn.layer_index < 8u) ? bn.layer_index : 0u;
  cmd.sort_depth = world_mat[11];
  float persp_scale = 1.0f;
  const auto center = project_point_px({world_mat[3], world_mat[7], world_mat[11]}, cam, aspect, &persp_scale);
  const float sx = std::hypot(world_mat[0], world_mat[4]);
  const float sy = std::hypot(world_mat[1], world_mat[5]);
  const float node_scale_x = (sx > 1e-4f) ? sx : 1.0f;
  const float node_scale_y = (sy > 1e-4f) ? sy : 1.0f;
  const float bw = obj.text.box_width * AspectLayout::kDesignWidth * aspect.uniform_scale * persp_scale * node_scale_x;
  const float bh =
      obj.text.box_height * AspectLayout::kDesignHeight * aspect.uniform_scale * persp_scale * node_scale_y;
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
  cmd.font_size_px = static_cast<float>(std::max<uint32_t>(8u, obj.text.font_size)) * aspect.uniform_scale *
                     persp_scale * node_scale_y;
  cmd.horz_align = obj.text.horz_align;
  cmd.vert_align = obj.text.vert_align;
  cmd.word_wrap = obj.text.word_wrap;
  cmd.text_effect = obj.text.effect;
  out.commands.push_back(std::move(cmd));
}

}  // namespace

std::array<float, 4> project_point_clip(const std::array<float, 3>& world_pos, const AnarkCameraState& cam,
                                        const AspectLayout& aspect) {
  const float half_w = 0.5f * std::max(1.0f, aspect.viewport_w);
  const float half_h = 0.5f * std::max(1.0f, aspect.viewport_h);
  const auto vp = world_to_camera_view(world_pos, cam);
  const float depth_span = std::max(1.0f, cam.clip_far - cam.clip_near);
  if (cam.orthographic) {
    const auto sp = aspect.map_scene_point(vp[0], vp[1]);
    const float ndc_z = std::clamp((vp[2] - cam.clip_near) / depth_span, 0.0f, 1.0f);
    return {(sp[0] / half_w) - 1.0f, (sp[1] / half_h) - 1.0f, ndc_z, 1.0f};
  }
  const float focal_y = camera_focal_y(cam);
  const float depth = std::max(cam.clip_near, vp[2]);
  const float clip_w = std::max(1e-3f, depth / focal_y);
  const auto center_px = aspect.map_scene_point(0.0f, 0.0f);
  const float ndc_cx = (center_px[0] / half_w) - 1.0f;
  const float ndc_cy = (center_px[1] / half_h) - 1.0f;
  const float clip_x = (vp[0] * aspect.uniform_scale / half_w) + ndc_cx * clip_w;
  const float clip_y = (-vp[1] * aspect.uniform_scale / half_h) + ndc_cy * clip_w;
  const float clip_z = std::clamp((depth - cam.clip_near) / depth_span, 0.0f, 1.0f) * clip_w;
  return {clip_x, clip_y, clip_z, clip_w};
}

std::array<float, 2> project_point_px(const std::array<float, 3>& world_pos, const AnarkCameraState& cam,
                                      const AspectLayout& aspect, float* out_persp_scale) {
  const auto vp = world_to_camera_view(world_pos, cam);
  float persp = 1.0f;
  if (!cam.orthographic) {
    const float focal_y = camera_focal_y(cam);
    const float depth = std::max(cam.clip_near, vp[2]);
    persp = focal_y / depth;
  }
  if (out_persp_scale) *out_persp_scale = persp;
  return aspect.map_scene_point(vp[0] * persp, vp[1] * persp);
}

AnarkCameraState AnarkSceneInstance::active_camera() const {
  AnarkCameraState cam{};
  if (!asset_ || !asset_->has_fbf) return cam;

  if (asset_->has_bsg) {
    const size_t n_nodes = asset_->bsg.nodes.size();
    std::vector<Mat4> world_mats(n_nodes, mat4_identity());
    for (size_t i = 0; i < n_nodes; ++i) {
      const auto& bn = asset_->bsg.nodes[i];
      ElementRuntimeState st{};
      st.pos = bn.pos;
      st.rot = bn.rot;
      st.scale = bn.scale;
      st.pivot = bn.pivot;
      if (asset_->has_bgf) {
        if (const auto it = native_to_elem_.find(bn.object_id); it != native_to_elem_.end()) {
          st = states_[it->second];
        }
      }
      const Mat4 local = node_local_matrix(st);
      world_mats[i] = (bn.parent_index >= 0 && static_cast<size_t>(bn.parent_index) < i)
                          ? mat4_mul(world_mats[static_cast<size_t>(bn.parent_index)], local)
                          : local;
      const auto oit = fbf_obj_index_.find(bn.object_id);
      if (oit == fbf_obj_index_.end()) continue;
      const auto& obj = asset_->fbf.objects[static_cast<size_t>(oit->second)];
      if (obj.kind != 2u) continue;
      cam.orthographic = st.cam_orthographic;
      cam.fov_deg = st.cam_fov_deg;
      cam.clip_near = st.cam_clip_near;
      cam.clip_far = st.cam_clip_far;
      cam.pos = {world_mats[i][3], world_mats[i][7], world_mats[i][11]};
      if (std::fabs(cam.pos[2]) < 1e-3f && std::fabs(obj.camera_matrix[14]) > 1e-3f) {
        cam.pos[2] = -std::fabs(obj.camera_matrix[14]);
      }
      cam.rot = st.rot;
      cam.valid = true;
      return cam;
    }
  }

  for (const auto& obj : asset_->fbf.objects) {
    if (obj.kind != 2u) continue;
    if (asset_->has_bgf) {
      if (const auto it = native_to_elem_.find(obj.object_id); it != native_to_elem_.end()) {
        const auto& st = states_[it->second];
        cam.orthographic = st.cam_orthographic;
        cam.fov_deg = st.cam_fov_deg;
        cam.clip_near = st.cam_clip_near;
        cam.clip_far = st.cam_clip_far;
        cam.pos = st.pos;
        cam.rot = st.rot;
      }
    }
    if (std::fabs(cam.pos[2]) < 1e-3f) {
      const float cz = std::fabs(obj.camera_matrix[14]) > 1e-3f ? std::fabs(obj.camera_matrix[14]) : 600.0f;
      cam.pos[2] = -cz;
    }
    cam.valid = true;
    return cam;
  }
  return cam;
}

int AnarkSceneInstance::find_element_by_name(std::string_view name, int parent_elem) const {
  if (!asset_ || name.empty()) return -1;
  const uint32_t h31 = hash31(name);
  for (size_t i = 0; i < states_.size(); ++i) {
    if (parent_elem >= 0 && asset_->has_bgf) {
      int32_t p = asset_->bgf.elements[i].parent_index;
      bool under = false;
      while (p >= 0 && static_cast<size_t>(p) < states_.size()) {
        if (p == parent_elem) {
          under = true;
          break;
        }
        p = asset_->bgf.elements[static_cast<size_t>(p)].parent_index;
      }
      if (!under) continue;
    }
    if (asset_->has_bgf) {
      const auto& el = asset_->bgf.elements[i];
      if (el.name_hash == h31) return static_cast<int>(i);
      if (el.native_id != 0u) {
        if (const auto oit = fbf_obj_index_.find(el.native_id); oit != fbf_obj_index_.end()) {
          if (asset_->fbf.objects[static_cast<size_t>(oit->second)].name == name) return static_cast<int>(i);
        }
      }
    } else if (asset_->has_bsg && i < asset_->bsg.nodes.size()) {
      const auto oit = fbf_obj_index_.find(asset_->bsg.nodes[i].object_id);
      if (oit != fbf_obj_index_.end() && asset_->fbf.objects[static_cast<size_t>(oit->second)].name == name) {
        return static_cast<int>(i);
      }
    }
  }
  return -1;
}

std::array<float, 4> AnarkSceneInstance::element_screen_rect(uint32_t elem_idx, const AspectLayout& aspect) const {
  if (!asset_ || !asset_->has_bsg || elem_idx >= states_.size()) return {0.0f, 0.0f, 0.0f, 0.0f};
  const AnarkCameraState cam = active_camera();
  const size_t n_nodes = asset_->bsg.nodes.size();
  std::vector<Mat4> world_mats(n_nodes, mat4_identity());
  for (size_t i = 0; i < n_nodes; ++i) {
    const auto& bn = asset_->bsg.nodes[i];
    ElementRuntimeState st{};
    st.pos = bn.pos;
    st.rot = bn.rot;
    st.scale = bn.scale;
    st.pivot = bn.pivot;
    uint32_t mapped_elem = static_cast<uint32_t>(i);
    if (asset_->has_bgf) {
      if (const auto it = native_to_elem_.find(bn.object_id); it != native_to_elem_.end()) {
        mapped_elem = it->second;
        st = states_[mapped_elem];
      } else {
        mapped_elem = UINT32_MAX;
      }
    }
    const Mat4 local = node_local_matrix(st);
    world_mats[i] = (bn.parent_index >= 0 && static_cast<size_t>(bn.parent_index) < i)
                        ? mat4_mul(world_mats[static_cast<size_t>(bn.parent_index)], local)
                        : local;
    if (mapped_elem != elem_idx) continue;
    const auto p0 = mat4_mul_vec(world_mats[i], bn.bbox_min[0], bn.bbox_min[1], bn.bbox_min[2], 1.0f);
    const auto p1 = mat4_mul_vec(world_mats[i], bn.bbox_max[0], bn.bbox_max[1], bn.bbox_max[2], 1.0f);
    const auto s0 = project_point_px({p0[0], p0[1], p0[2]}, cam, aspect);
    const auto s1 = project_point_px({p1[0], p1[1], p1[2]}, cam, aspect);
    return {std::min(s0[0], s1[0]), std::min(s0[1], s1[1]), std::max(s0[0], s1[0]), std::max(s0[1], s1[1])};
  }
  return {0.0f, 0.0f, 0.0f, 0.0f};
}

void AnarkSceneInstance::emit_draw_list(const AspectLayout& aspect, const Ui4ViewModel* vm,
                                        const PromptGlyphMapper* glyphs, Ui4DrawList& out) const {
  if (!asset_ || !asset_->has_fbf || !asset_->has_bsg) return;
  const AnarkCameraState cam = active_camera();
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
      emit_model_node(*asset_, model_materials_, material_textures_, bn, obj, st, world_mats[i], world_alpha[i], cam,
                      aspect, out);
    } else if (obj.kind == 1u) {
      emit_text_node(bn, obj, st, world_mats[i], world_alpha[i], cam, aspect, vm, glyphs, out);
    }
  }
}

}  // namespace shift::ui::v4
