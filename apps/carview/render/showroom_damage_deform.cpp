#include "render/showroom_damage_deform.h"
#include "showroom_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "shift/core/string_utils.h"

namespace carview {
namespace {

struct RestMorphVertex {
  uint32_t index = 0u;
  float rest_pos[3]{};
  float morph[3]{};
  float tex_scale = 1.0f;
  uint8_t rest_light_w = 0u;
};

struct ShowroomMorphStore {
  std::vector<RestMorphVertex> verts;
  std::unordered_map<uint32_t, size_t> index_to_slot;
  uint64_t applied_hash = 0u;
  bool applied_active = false;
  uint32_t detached_mask = 0u;
  uint32_t glass_broken_mask = 0u;
};

std::mutex g_morph_mu;
std::unordered_map<const Showroom*, std::unique_ptr<ShowroomMorphStore>> g_morphs;

float sample_voxel_trilinear(const float* grid, const std::array<float, 3>& bbox_min,
                             const std::array<float, 3>& inv_extent, const float pos[3]) {
  const float gx = (pos[0] - bbox_min[0]) * inv_extent[0] * 10.0f;
  const float gy = (pos[1] - bbox_min[1]) * inv_extent[1] * 10.0f;
  const float gz = (pos[2] - bbox_min[2]) * inv_extent[2] * 10.0f;
  const float fx_raw = std::floor(gx);
  const float fy_raw = std::floor(gy);
  const float fz_raw = std::floor(gz);
  const int cx = std::clamp(int(fx_raw), 0, 9);
  const int cy = std::clamp(int(fy_raw), 0, 9);
  const int cz = std::clamp(int(fz_raw), 0, 9);
  const float fx = std::clamp(gx - fx_raw, 0.0f, 1.0f);
  const float fy = std::clamp(gy - fy_raw, 0.0f, 1.0f);
  const float fz = std::clamp(gz - fz_raw, 0.0f, 1.0f);
  const float* v = grid + size_t(cz * 100 + cy * 10 + cx) * 8u;
  // Retail VS#0 corner layout: v[0..3] = y=1 corners (0,1,0),(1,1,0),(1,1,1),(0,1,1),
  // v[4..7] = y=0 corners (0,0,0),(1,0,0),(1,0,1),(0,0,1).
  // y_lerp = mix(c_lo.xywz, c_hi.xywz, fy) -> [0]=(x0,z0), [1]=(x1,z0), [2]=(x0,z1), [3]=(x1,z1)
  const float y0 = v[4] + (v[0] - v[4]) * fy;
  const float y1 = v[5] + (v[1] - v[5]) * fy;
  const float y2 = v[7] + (v[3] - v[7]) * fy;
  const float y3 = v[6] + (v[2] - v[6]) * fy;
  const float z0 = y0 + (y2 - y0) * fz;
  const float z1 = y1 + (y3 - y1) * fz;
  return std::clamp(z0 + (z1 - z0) * fx, 0.0f, 1.0f);
}

}  // namespace

uint64_t hash_voxel_damage(const float* grid_8000, const std::array<float, 3>& bbox_min,
                           const std::array<float, 3>& bbox_max) {
  uint64_t h = 14695981039346656037ull;
  auto mix_u32 = [&](uint32_t v) {
    h ^= uint64_t(v);
    h *= 1099511628211ull;
  };
  for (int i = 0; i < 3; ++i) {
    uint32_t u0 = 0u, u1 = 0u;
    std::memcpy(&u0, &bbox_min[size_t(i)], 4u);
    std::memcpy(&u1, &bbox_max[size_t(i)], 4u);
    mix_u32(u0);
    mix_u32(u1);
  }
  if (grid_8000) {
    for (size_t i = 0; i < 8000u; ++i) {
      uint32_t u = 0u;
      std::memcpy(&u, &grid_8000[i], 4u);
      mix_u32(u);
    }
  }
  return h ? h : 1ull;
}

void clear_showroom_damage_morphs(const Showroom* owner) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  g_morphs.erase(owner);
}

void record_showroom_part_morphs(const Showroom* owner, size_t vertex_offset, std::span<const cars::bake::Vertex> verts,
                                 std::span<const cars::bake::DamageVertex> dmg_verts, float tex_scale) {
  if (!owner || verts.empty()) return;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto& ptr = g_morphs[owner];
  if (!ptr) ptr = std::make_unique<ShowroomMorphStore>();
  ptr->verts.reserve(ptr->verts.size() + verts.size());
  for (size_t i = 0; i < verts.size(); ++i) {
    RestMorphVertex rm{};
    rm.index = uint32_t(vertex_offset + i);
    for (int k = 0; k < 3; ++k) rm.rest_pos[k] = verts[i].position[k];
    if (i < dmg_verts.size()) {
      for (int k = 0; k < 3; ++k) rm.morph[k] = dmg_verts[i].displacement[k];
    }
    rm.tex_scale = tex_scale;
    rm.rest_light_w = verts[i].lighting[3];
    ptr->index_to_slot[rm.index] = ptr->verts.size();
    ptr->verts.push_back(rm);
  }
}

void clone_showroom_vertex_morph(const Showroom* owner, uint32_t src_vertex, uint32_t dst_vertex) {
  if (!owner || src_vertex == dst_vertex) return;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto it = g_morphs.find(owner);
  if (it == g_morphs.end() || !it->second) return;
  ShowroomMorphStore& st = *it->second;
  auto sit = st.index_to_slot.find(src_vertex);
  if (sit == st.index_to_slot.end() || sit->second >= st.verts.size()) return;
  RestMorphVertex copy = st.verts[sit->second];
  copy.index = dst_vertex;
  st.index_to_slot[dst_vertex] = st.verts.size();
  st.verts.push_back(copy);
}

bool apply_showroom_voxel_damage(const Showroom* owner, const CarVoxelDamagePayload& payload,
                                 std::vector<cars::bake::Vertex>& vertices, bool& out_has_active_voxels) {
  out_has_active_voxels = false;
  if (!owner || vertices.empty()) return false;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto it = g_morphs.find(owner);
  if (it == g_morphs.end() || !it->second || it->second->verts.empty()) return false;
  ShowroomMorphStore& st = *it->second;
  st.detached_mask = payload.detached_mask;
  st.glass_broken_mask = payload.glass_broken_mask;

  const bool valid_grid = payload.has_voxel_grid && payload.voxel_grid.size() == 8000u &&
                          (payload.bbox_max[0] - payload.bbox_min[0]) > 0.1f &&
                          (payload.bbox_max[1] - payload.bbox_min[1]) > 0.1f &&
                          (payload.bbox_max[2] - payload.bbox_min[2]) > 0.1f;
  if (!valid_grid) {
    if (!st.applied_active) return false;
    for (const auto& rm : st.verts) {
      if (rm.index >= vertices.size()) continue;
      auto& v = vertices[rm.index];
      for (int k = 0; k < 3; ++k) v.position[k] = rm.rest_pos[k];
      v.lighting[3] = rm.rest_light_w;
    }
    st.applied_active = false;
    st.applied_hash = 0u;
    return true;
  }

  const uint64_t h = payload.voxel_hash
                         ? payload.voxel_hash
                         : hash_voxel_damage(payload.voxel_grid.data(), payload.bbox_min, payload.bbox_max);
  if (st.applied_active && st.applied_hash == h) {
    out_has_active_voxels = true;
    return false;
  }

  bool any_nonzero = false;
  for (float v : payload.voxel_grid) {
    if (v > 0.001f) {
      any_nonzero = true;
      break;
    }
  }
  if (!any_nonzero) {
    if (!st.applied_active) return false;
    for (const auto& rm : st.verts) {
      if (rm.index >= vertices.size()) continue;
      auto& v = vertices[rm.index];
      for (int k = 0; k < 3; ++k) v.position[k] = rm.rest_pos[k];
      v.lighting[3] = rm.rest_light_w;
    }
    st.applied_active = false;
    st.applied_hash = h;
    return true;
  }

  const std::array<float, 3> inv_ext{
      1.0f / (payload.bbox_max[0] - payload.bbox_min[0]),
      1.0f / (payload.bbox_max[1] - payload.bbox_min[1]),
      1.0f / (payload.bbox_max[2] - payload.bbox_min[2]),
  };
  constexpr float kMorphDamageScale = 6.0f;  // GlobalCarAttribs.xml MorphDamageScale
  for (const auto& rm : st.verts) {
    if (rm.index >= vertices.size()) continue;
    const float dmg = sample_voxel_trilinear(payload.voxel_grid.data(), payload.bbox_min, inv_ext, rm.rest_pos);
    const float morph_t = std::clamp(dmg * kMorphDamageScale, 0.0f, 1.0f);
    const float tex_t = std::clamp(dmg * rm.tex_scale, 0.0f, 1.0f);
    auto& v = vertices[rm.index];
    for (int k = 0; k < 3; ++k) v.position[k] = rm.rest_pos[k] + morph_t * rm.morph[k];
    v.lighting[3] = uint8_t(std::clamp(std::lround(tex_t * 255.0f), 0l, 255l));
  }
  st.applied_active = true;
  st.applied_hash = h;
  out_has_active_voxels = true;
  return true;
}

bool showroom_has_active_voxel_damage(const Showroom* owner) {
  if (!owner) return false;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto it = g_morphs.find(owner);
  return it != g_morphs.end() && it->second && it->second->applied_active;
}

uint32_t showroom_glass_broken_mask(const Showroom* owner) {
  if (!owner) return 0u;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto it = g_morphs.find(owner);
  return (it != g_morphs.end() && it->second) ? it->second->glass_broken_mask : 0u;
}

uint32_t showroom_extra_detached_mask(const Showroom* owner) {
  if (!owner) return 0u;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto it = g_morphs.find(owner);
  return (it != g_morphs.end() && it->second) ? it->second->detached_mask : 0u;
}

void set_showroom_damage_masks(const Showroom* owner, uint32_t detached_mask, uint32_t glass_broken_mask) {
  if (!owner) return;
  std::lock_guard<std::mutex> lk(g_morph_mu);
  auto& ptr = g_morphs[owner];
  if (!ptr) ptr = std::make_unique<ShowroomMorphStore>();
  ptr->detached_mask = detached_mask;
  ptr->glass_broken_mask = glass_broken_mask;
}

void find_shared_damage_textures(const cars::bake::Bake& shared, const cars::bake::Texture*& out_dirt_pat,
                                 const cars::bake::Texture*& out_dirt_mask,
                                 const cars::bake::Texture*& out_glass_crack) {
  out_dirt_pat = nullptr;
  out_dirt_mask = nullptr;
  out_glass_crack = nullptr;
  for (const auto& t : shared.textures) {
    const std::string n = shift::core::lower_ascii(t.name);
    if (!out_dirt_pat && n == "dirt_pattern.xds")
      out_dirt_pat = &t;
    else if (!out_dirt_mask && n == "dirt_mask.xds")
      out_dirt_mask = &t;
    else if (!out_glass_crack && n == "glass_texture.xds")
      out_glass_crack = &t;
  }
}

void Showroom::refresh_shared_damage_textures() {
  if (!r_.device_ || shared_.textures.empty()) return;
  const bool need_dp = shared_dirt_pattern_.bytes <= 64u;
  const bool need_dm = shared_dirt_mask_.bytes <= 64u;
  const bool need_gc = shared_glass_crack_.bytes <= 64u;
  if (!need_dp && !need_dm && !need_gc) return;
  const cars::bake::Texture* dp = nullptr;
  const cars::bake::Texture* dm = nullptr;
  const cars::bake::Texture* gc = nullptr;
  find_shared_damage_textures(shared_, dp, dm, gc);
  std::vector<TextureUploadItem> batch;
  GpuTexture new_dp{}, new_dm{}, new_gc{};
  if (need_dp && dp) batch.push_back({dp, true, &new_dp, false});
  if (need_dm && dm) batch.push_back({dm, false, &new_dm, false});
  if (need_gc && gc) batch.push_back({gc, true, &new_gc, false});
  if (batch.empty()) return;
  std::string err;
  if (!upload_textures_batch(batch, err)) {
    r_.destroy_image(new_dp);
    r_.destroy_image(new_dm);
    r_.destroy_image(new_gc);
    return;
  }
  GpuTexture old_dp{}, old_dm{}, old_gc{};
  if (new_dp.view) {
    old_dp = shared_dirt_pattern_;
    shared_dirt_pattern_ = new_dp;
  }
  if (new_dm.view) {
    old_dm = shared_dirt_mask_;
    shared_dirt_mask_ = new_dm;
  }
  if (new_gc.view) {
    old_gc = shared_glass_crack_;
    shared_glass_crack_ = new_gc;
  }
  retire([this, old_dp, old_dm, old_gc]() mutable {
    r_.destroy_image(old_dp);
    r_.destroy_image(old_dm);
    r_.destroy_image(old_gc);
  });
}

void Showroom::set_voxel_damage(const CarVoxelDamagePayload& dmg) {
  damage_dirt_[0] = std::clamp(dmg.body_dirt, 0.0f, 1.0f);
  damage_dirt_[1] = std::clamp(dmg.tyre_dirt, 0.0f, 1.0f);
  damage_dirt_[2] = std::clamp(dmg.glass_damage[0], 0.0f, 1.0f);
  damage_dirt_[3] = std::clamp(dmg.overall_damage, 0.0f, 1.0f);
  for (int i = 0; i < 4; ++i) damage_corners_[i] = std::clamp(dmg.glass_damage[size_t(i)], 0.0f, 1.0f);
  dmg_front_bumper_detached_ = (dmg.detached_mask & (1u << 0)) != 0u;
  dmg_rear_bumper_detached_ = (dmg.detached_mask & (1u << 1)) != 0u;
  dmg_left_mirror_detached_ = (dmg.detached_mask & (1u << 2)) != 0u;
  dmg_right_mirror_detached_ = (dmg.detached_mask & (1u << 3)) != 0u;
  dmg_wing_detached_ = (dmg.detached_mask & (1u << 4)) != 0u;
  set_showroom_damage_masks(this, dmg.detached_mask, dmg.glass_broken_mask);

  bool active_voxels = false;
  const bool verts_changed = apply_showroom_voxel_damage(this, dmg, vertices_, active_voxels);
  if (verts_changed && r_.device_ && !vertices_.empty() && vertex_buffer_.buffer != VK_NULL_HANDLE) {
    const VkBufferUsageFlags rt_geom_flags =
        r_.rt_supported() ? (VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                             VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)
                          : 0u;
    Renderer::Buffer new_vb{};
    if (r_.upload_buffer(vertices_.data(), vertices_.size() * sizeof(bake::Vertex),
                         VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | rt_geom_flags, new_vb)) {
      Renderer::Buffer old_vb = vertex_buffer_;
      vertex_buffer_ = new_vb;
      retire([this, old_vb]() mutable { r_.destroy_buffer(old_vb); });
    }
  }
  uint32_t rt_bits = uint32_t(std::max(frame_.rim_tint_dirt[3], 0.0f) + 0.5f);
  if (dmg.has_voxel_grid || active_voxels)
    rt_bits |= 4u;
  else
    rt_bits &= ~4u;
  frame_.rim_tint_dirt[3] = float(rt_bits);
  for (int i = 0; i < 4; ++i) {
    frame_.damage_dirt[i] = damage_dirt_[i];
    frame_.damage_corners[i] = damage_corners_[i];
  }
  apply_damage_part_transforms(0.0f);
}

}  // namespace carview
