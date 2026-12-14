#include "shift/ui/anark_scene_v4.h"

#include <cmath>
#include <cstring>

namespace shift::ui::v4 {
namespace {

struct BeReader {
  const uint8_t* data = nullptr;
  size_t size = 0;
  size_t pos = 0;

  bool have(size_t n) const { return n <= size && pos <= size - n; }

  bool u8(uint8_t& out) {
    if (!have(1u)) return false;
    out = data[pos++];
    return true;
  }

  bool u16(uint16_t& out) {
    if (!have(2u)) return false;
    out = static_cast<uint16_t>((uint16_t(data[pos]) << 8) | uint16_t(data[pos + 1]));
    pos += 2u;
    return true;
  }

  bool u32(uint32_t& out) {
    if (!have(4u)) return false;
    const uint8_t* p = data + pos;
    pos += 4u;
    out = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
    return true;
  }

  bool f32(float& out) {
    uint32_t bits = 0;
    if (!u32(bits)) return false;
    std::memcpy(&out, &bits, sizeof(out));
    return true;
  }

  bool str(std::string& out) {
    uint32_t len = 0;
    if (!u32(len) || !have(len)) return false;
    out.assign(reinterpret_cast<const char*>(data + pos), len);
    pos += len;
    return true;
  }

  template <size_t N>
  bool floats(std::array<float, N>& out) {
    for (size_t i = 0; i < N; ++i) {
      if (!f32(out[i])) return false;
    }
    return true;
  }

  bool skip(size_t n) {
    if (!have(n)) return false;
    pos += n;
    return true;
  }
};

bool fail(std::string* error, const char* msg) {
  if (error) *error = msg;
  return false;
}

bool read_text_object(BeReader& r, uint32_t version, FbfText& t) {
  uint8_t wrap_byte = 0;
  if (!r.u32(t.flags) || !r.str(t.default_text) || !r.str(t.style) || !r.f32(t.box_width) || !r.f32(t.box_height) ||
      !r.str(t.font_name) || !r.u32(t.font_size) || !r.u32(t.horz_align) || !r.u32(t.vert_align) ||
      !r.u32(t.render_style) || !r.f32(t.leading) || !r.f32(t.tracking) || !r.f32(t.horz_scroll) ||
      !r.f32(t.vert_scroll) || !r.u8(wrap_byte)) {
    return false;
  }
  t.word_wrap = (wrap_byte != 0u);
  if (version >= 1008u && !r.f32(t.wrap_width)) return false;
  if (version < 1007u) return true;

  uint8_t has_eff = 0;
  if (!r.u8(has_eff)) return false;
  t.effect.has_effects = (has_eff != 0u);
  if (!t.effect.has_effects) return true;

  uint8_t shadow_en = 0;
  uint8_t outline_en = 0;
  uint8_t bevel_en = 0;
  if (!r.u8(shadow_en) || !r.floats(t.effect.drop_shadow_rgba) || !r.floats(t.effect.drop_shadow_offset) ||
      !r.u8(outline_en) || !r.floats(t.effect.outline_rgba) || !r.f32(t.effect.outline_width) || !r.u8(bevel_en) ||
      !r.floats(t.effect.outline_bevel_dir) || !r.f32(t.effect.outline_bevel_strength)) {
    return false;
  }
  t.effect.drop_shadow_enable = (shadow_en != 0u);
  t.effect.outline_enable = (outline_en != 0u);
  t.effect.outline_bevel_enable = (bevel_en != 0u);
  return true;
}

bool read_material_object(BeReader& r, FbfMaterial& m) {
  return r.floats(m.diffuse) && r.floats(m.ambient) && r.floats(m.specular) && r.floats(m.emissive) && r.f32(m.power) &&
         r.u32(m.owner_model_id) && r.u32(m.material_slot) && r.u32(m.cull_mode) && r.u32(m.reserved_rs1) &&
         r.u32(m.z_func) && r.u32(m.src_blend) && r.u32(m.dst_blend) && r.u32(m.alpha_test_enable) &&
         r.u32(m.transparency_mode);
}

bool read_light_object(BeReader& r, FbfLight& l) {
  return r.u32(l.type) && r.floats(l.diffuse) && r.floats(l.specular) && r.floats(l.ambient) && r.floats(l.position) &&
         r.floats(l.direction) && r.f32(l.range) && r.f32(l.falloff) && r.f32(l.atten0) && r.f32(l.atten1) &&
         r.f32(l.atten2) && r.f32(l.theta) && r.f32(l.phi);
}

bool read_texture_object(BeReader& r, FbfTexture& t) {
  return r.u32(t.owner_material_id) && r.str(t.path) && r.floats(t.uv_matrix) && r.f32(t.rotation_uv) &&
         r.f32(t.position_u) && r.f32(t.position_v) && r.f32(t.scale_u) && r.f32(t.scale_v) && r.f32(t.pivot_u) &&
         r.f32(t.pivot_v) && r.u32(t.uv_mode) && r.u32(t.color_op) && r.u32(t.color_arg1) && r.u32(t.color_arg2) &&
         r.u32(t.address_u) && r.u32(t.address_v);
}

bool read_fbf_object(BeReader& r, uint32_t version, FbfObject& obj, std::string* error) {
  if (!r.u32(obj.kind) || !r.u32(obj.object_id) || !r.str(obj.name)) {
    return fail(error, "FBF truncated object header");
  }
  switch (obj.kind) {
    case 1u:
      return read_text_object(r, version, obj.text) || fail(error, "FBF truncated kText");
    case 2u:
      return r.floats(obj.camera_matrix) || fail(error, "FBF truncated kCamera");
    case 3u:
      return (r.f32(obj.layer.left) && r.f32(obj.layer.top) && r.f32(obj.layer.anchor_x) && r.f32(obj.layer.anchor_y) &&
              r.f32(obj.layer.width) && r.f32(obj.layer.height)) ||
             fail(error, "FBF truncated kLayer");
    case 4u:
      return (r.u32(obj.model.geometry_index) && r.f32(obj.model.base_opacity)) || fail(error, "FBF truncated kModel");
    case 5u:
      return read_material_object(r, obj.material) || fail(error, "FBF truncated kMaterial");
    case 6u:
      return read_light_object(r, obj.light) || fail(error, "FBF truncated kLight");
    case 7u:
      return read_texture_object(r, obj.texture) || fail(error, "FBF truncated kTexture");
    case 11u:
      return r.u32(obj.extended11_word) || fail(error, "FBF truncated kExtended11");
    default:
      return true;  // kGroup (0) and empty custom/reserved kinds have 0-byte body
  }
}

bool check_is_unit_quad(const Geometry& g) {
  if (g.vertex_count != 4u || g.submeshes.size() > 1u) return false;
  const float dx = std::fabs(g.aabb_max[0] - g.aabb_min[0]);
  const float dy = std::fabs(g.aabb_max[1] - g.aabb_min[1]);
  const float dz = std::fabs(g.aabb_max[2] - g.aabb_min[2]);
  return dz < 1e-3f && std::fabs(dx - 1.0f) < 2e-2f && std::fabs(dy - 1.0f) < 2e-2f &&
         std::fabs(g.aabb_min[0] + 0.5f) < 2e-2f && std::fabs(g.aabb_min[1] + 0.5f) < 2e-2f;
}

bool decode_geometry_buffers(Geometry& g, uint32_t submesh_count, std::span<const uint8_t> extra_blob,
                             std::span<const uint8_t> gpu_blob, std::string* error) {
  constexpr size_t kVertexStride = 32u;
  if (g.vertex_count > 0u) {
    const uint64_t vb_end = uint64_t(g.vb_gpu_offset) + uint64_t(g.vertex_count) * kVertexStride;
    if (vb_end > gpu_blob.size()) return fail(error, "FBF geometry vertex buffer out of bounds");
    BeReader vr{gpu_blob.data(), gpu_blob.size(), g.vb_gpu_offset};
    g.vertices.resize(g.vertex_count);
    for (uint32_t v = 0; v < g.vertex_count; ++v) {
      if (!vr.floats(g.vertices[v].pos) || !vr.floats(g.vertices[v].normal) || !vr.floats(g.vertices[v].uv)) {
        return fail(error, "FBF truncated vertex stream");
      }
    }
  }

  g.submeshes.resize(submesh_count);
  for (uint32_t s = 0; s < submesh_count; ++s) {
    const uint64_t desc_off = uint64_t(g.extra_offset) + uint64_t(s) * 36u;
    if (desc_off + 36u > extra_blob.size()) return fail(error, "FBF submesh descriptor out of bounds");
    BeReader sr{extra_blob.data(), extra_blob.size(), static_cast<size_t>(desc_off)};
    Submesh& sm = g.submeshes[s];
    uint32_t ib_byte_size = 0;
    if (!sr.u32(sm.index_count) || !sr.skip(24u) || !sr.u32(sm.ib_gpu_offset) || !sr.u32(ib_byte_size)) {
      return fail(error, "FBF truncated submesh descriptor");
    }
    const uint64_t ib_end = uint64_t(sm.ib_gpu_offset) + uint64_t(sm.index_count) * 2u;
    if (ib_end > gpu_blob.size()) return fail(error, "FBF submesh index buffer out of bounds");
    BeReader ir{gpu_blob.data(), gpu_blob.size(), sm.ib_gpu_offset};
    sm.indices.resize(sm.index_count);
    for (uint32_t i = 0; i < sm.index_count; ++i) {
      if (!ir.u16(sm.indices[i])) return fail(error, "FBF truncated index stream");
    }
  }
  g.is_unit_quad = check_is_unit_quad(g);
  return true;
}

bool read_geometry_table(BeReader& r, std::vector<Geometry>& out_geoms, std::string* error) {
  if (r.pos == r.size) return true;
  uint32_t geom_count = 0;
  uint32_t extra_bytes = 0;
  uint32_t gpu_bytes = 0;
  if (!r.u32(geom_count) || !r.u32(extra_bytes) || !r.u32(gpu_bytes)) {
    return fail(error, "FBF truncated geometry table header");
  }
  const uint64_t desc_bytes = uint64_t(geom_count) * 96u;
  if (!r.have(desc_bytes + extra_bytes + gpu_bytes)) {
    return fail(error, "FBF geometry table exceeds file size");
  }

  struct RawGeomMeta {
    uint32_t submesh_count = 0;
  };
  out_geoms.resize(geom_count);
  std::vector<RawGeomMeta> metas(geom_count);
  for (uint32_t i = 0; i < geom_count; ++i) {
    Geometry& g = out_geoms[i];
    g.index = i;
    float dummy_w0 = 0.0f;
    float dummy_w1 = 0.0f;
    uint32_t vb_fetch0 = 0;
    uint32_t vb_fetch1 = 0;
    if (!r.u32(g.vertex_count) || !r.u32(metas[i].submesh_count) || !r.skip(8u) || !r.floats(g.aabb_min) ||
        !r.f32(dummy_w0) || !r.floats(g.aabb_max) || !r.f32(dummy_w1) || !r.skip(24u) || !r.u32(vb_fetch0) ||
        !r.u32(vb_fetch1) || !r.u32(g.extra_offset) || !r.skip(12u)) {
      return fail(error, "FBF truncated geometry descriptor");
    }
    g.vb_gpu_offset = vb_fetch0 & 0xFFFFFFFCu;
    g.vb_byte_size = ((vb_fetch1 & 0x03FFFFFCu) >> 2) * 4u;
  }

  const std::span<const uint8_t> extra_blob(r.data + r.pos, extra_bytes);
  r.pos += extra_bytes;
  const std::span<const uint8_t> gpu_blob(r.data + r.pos, gpu_bytes);
  r.pos += gpu_bytes;

  for (uint32_t i = 0; i < geom_count; ++i) {
    if (!decode_geometry_buffers(out_geoms[i], metas[i].submesh_count, extra_blob, gpu_blob, error)) {
      return false;
    }
  }
  return true;
}

}  // namespace

int FbfDocument::find_object(uint32_t id) const {
  for (size_t i = 0; i < objects.size(); ++i) {
    if (objects[i].object_id == id) return static_cast<int>(i);
  }
  return -1;
}

bool parse_fbf_v4(std::span<const uint8_t> data, FbfDocument& out, std::string* error) {
  out = FbfDocument{};
  if (data.size() < 8u) return fail(error, "FBF buffer too small");
  BeReader r{data.data(), data.size(), 0u};
  uint32_t object_count = 0;
  if (!r.u32(out.version) || !r.u32(object_count)) return fail(error, "FBF missing header");
  if (out.version < 1006u || out.version > 1008u) return fail(error, "FBF unsupported version");
  if (object_count > 100000u) return fail(error, "FBF unreasonable object_count");

  out.objects.resize(object_count);
  for (uint32_t i = 0; i < object_count; ++i) {
    if (!read_fbf_object(r, out.version, out.objects[i], error)) return false;
  }
  if (!read_geometry_table(r, out.geometries, error)) return false;
  if (r.pos != r.size) return fail(error, "FBF unexpected trailing bytes");
  return true;
}

}  // namespace shift::ui::v4
