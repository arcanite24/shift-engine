#include "showroom_internal.h"

#include "fh1data/worker_pool.h"
#include "render/world_arena_swap_policy.h"
#include "render/world_inline_upload.h"
#include "render/world_material_residency.h"
#include "render/world_mesh_parallel_build.h"
#include "render/world_stream_metrics.h"
#include "render/world_tangent_pack.h"
#include "render/world_upload_scheduler.h"
#include "render/world_upload_timing.h"
#include "world_gpu_logic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace carview {

namespace {

int8_t snorm8(float v) { return int8_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f)); }

bool texture_has_cutout_alpha(const bake::Texture& tex) {
  return world_material_residency::texture_has_cutout_alpha(tex);
}

WorldGeometry build_textured_world(const WorldTriangles& world,
                                   std::unordered_map<uint32_t, bool>* cutout_cache = nullptr,
                                   std::mutex* cutout_cache_mutex = nullptr) {
  return build_textured_world_parallel(world, cutout_cache, cutout_cache_mutex);
}

thread_local std::array<double, 2> g_set_world_origin{0.0, 0.0};

}  // namespace

WorldGeometry build_world(const WorldTriangles& world) {
  if (!world.material.empty()) return build_textured_world(world);
  WorldGeometry out;
  const size_t n = world.group.size();
  if (n == 0) return out;
  // One vertex per corner with the face normal as the tangent frame's
  // first axis (the shader's normal is rotate(frame, +x)); grouped by colour.
  std::vector<std::vector<uint32_t>> by_group(world.colours.size());
  for (uint32_t t = 0; t < n; ++t)
    if (world.group[t] < by_group.size()) by_group[world.group[t]].push_back(t);
  auto& vertices = out.vertices;
  auto& indices = out.indices;
  vertices.reserve(n * 3);
  indices.reserve(n * 3);
  const bool has_smooth_normals = (world.normals.size() == world.positions.size());
  for (size_t g = 0; g < by_group.size(); ++g) {
    if (by_group[g].empty()) continue;
    WorldGeometry::Draw d;
    d.first_index = uint32_t(indices.size());
    for (uint32_t t : by_group[g]) {
      const auto& a = world.positions[size_t(t) * 3];
      const auto& b = world.positions[size_t(t) * 3 + 1];
      const auto& c = world.positions[size_t(t) * 3 + 2];
      const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
      const float e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
      float face_n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
      const float flen = std::sqrt(face_n[0] * face_n[0] + face_n[1] * face_n[1] + face_n[2] * face_n[2]);
      if (!(flen > 0)) continue;
      for (float& k : face_n) k /= flen;
      if (face_n[1] < 0)
        for (float& k : face_n) k = -k;  // up-facing; the shader faces it to the eye anyway
      const std::array<float, 3>* pts[3] = {&a, &b, &c};
      for (int vi = 0; vi < 3; ++vi) {
        float nv[3] = {face_n[0], face_n[1], face_n[2]};
        if (has_smooth_normals) {
          const auto& sn = world.normals[size_t(t) * 3 + size_t(vi)];
          const float sl = std::sqrt(sn[0] * sn[0] + sn[1] * sn[1] + sn[2] * sn[2]);
          if (sl > 1e-5f) nv[0] = sn[0] / sl, nv[1] = sn[1] / sl, nv[2] = sn[2] / sl;
        }
        // The rotation taking +x to the normal: (x cross n, 1 + x dot n), normalised.
        float q[4] = {0, -nv[2], nv[1], 1 + nv[0]};
        if (q[3] < 1e-4f) {
          q[0] = 0;
          q[1] = 1;
          q[2] = 0;
          q[3] = 0;
        }
        const float ql = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        bake::Vertex v{};
        for (int k = 0; k < 4; ++k) v.frame[size_t(k)] = int16_t(std::lround(q[k] / ql * 32767));
        v.lighting = {100, 0, 0, 0};  // open to the sky
        v.position = *pts[vi];
        indices.push_back(uint32_t(vertices.size()));
        vertices.push_back(v);
      }
      ++out.triangles;
    }
    d.index_count = uint32_t(indices.size()) - d.first_index;
    if (d.index_count == 0) continue;
    d.push.uv0[1] = d.push.uv0[3] = d.push.uv1[1] = d.push.uv1[3] = 1;
    for (int k = 0; k < 3; ++k) d.push.tint[k] = world.colours[g][size_t(k)];
    d.push.tint[3] = 1;
    d.push.params[0] = 11;  // the shader's kWorld
    d.push.params[1] = 16;  // kFlagNoSlot0
    d.flags_u32 = 16u;
    out.draws.push_back(d);
  }
  return out;
}

WorldGeometry Showroom::build_world(const WorldTriangles& world) {
  if (!world.material.empty()) return build_textured_world(world, &cutout_cache_, &cutout_cache_mutex_);
  return carview::build_world(world);
}

void Showroom::clear_world_cutout_cache() {
  std::lock_guard<std::mutex> lock(cutout_cache_mutex_);
  cutout_cache_.clear();
}

bool Showroom::set_world(const WorldTriangles& world, std::string& error) {
  g_set_world_origin = {world.origin_x, world.origin_z};
  return set_world(build_world(world), error);
}

bool Showroom::set_world(WorldGeometry geometry, std::string& error) {
  const auto [origin_x, origin_z] = std::exchange(g_set_world_origin, {0.0, 0.0});
  r_.wait_idle(), ++world_frame_;
  drop_pending_world();
  drop_fading_world(true);
  if (arena_on() && geometry.textured && !geometry.indices.empty()) {
    StagedWorld st;
    if (!stage_world(std::move(geometry), st, error, origin_x, origin_z)) return false;
    world_release_draws(world_draws_), world_draws_.clear();
    const bool ok = begin_world(std::move(st), error) && poll_world(true, nullptr);
    drop_fading_world(true);
    return ok;
  }
  world_origin_[0] = origin_x;
  world_origin_[1] = origin_z;
  r_.destroy_buffer(world_vertices_);
  r_.destroy_buffer(world_indices_);
  world_draws_.clear();
  world_triangles_ = 0;
  world_near_prop_reach_ = kPropReach;
  if (geometry.indices.empty()) {
    clear_world_cutout_cache();
    evict_world_textures();
    release_retired();
    return true;
  }
  if (!upload_world_textures(geometry.textures, error)) return false;
  world_textured_ = geometry.textured;
  const void* vertex_data =
      geometry.textured ? static_cast<const void*>(geometry.textured_vertices.data()) : geometry.vertices.data();
  const VkDeviceSize vertex_bytes = geometry.textured ? geometry.textured_vertices.size() * sizeof(WorldVertex)
                                                      : geometry.vertices.size() * sizeof(bake::Vertex);
  const VkBufferUsageFlags rt_geom_flags =
      r_.rt_supported()
          ? (VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
             VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)
          : 0;
  if (!r_.upload_buffer(vertex_data, vertex_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | rt_geom_flags,
                        world_vertices_) ||
      !r_.upload_buffer(geometry.indices.data(), geometry.indices.size() * sizeof(uint32_t),
                        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | rt_geom_flags, world_indices_)) {
    error = "world buffers";
    return false;
  }
  world_draws_ = std::move(geometry.draws);
  world_triangles_ = geometry.triangles;
  world_near_prop_reach_ = std::max(kPropReach, geometry.near_prop_reach);
  if (geometry.textured && !world_draws_.empty()) {
    StagedWorld tmp_st;
    const auto* idxs = geometry.indices.data();
    for (auto& d : world_draws_) {
      d.key = cpu_draw_key_seq_.fetch_add(1, std::memory_order_relaxed);
      if (d.prop_spans.empty() || d.index_count < 3) {
        d.prop_spans.clear();
        continue;
      }
      for (auto& sp : d.prop_spans) {
        sp.saved_indices.assign(idxs + size_t(d.first_index) + sp.rel_index_offset,
                                idxs + size_t(d.first_index) + sp.rel_index_offset + sp.index_count);
      }
      tmp_st.prop_spans.emplace_back(d.key, std::move(d.prop_spans));
    }
    install_world_prop_spans(tmp_st);
  }
  evict_world_textures();
  release_retired();
  return true;
}

bool Showroom::stage_world(WorldGeometry geometry, StagedWorld& out, std::string& error, double origin_x,
                           double origin_z) {
  out = StagedWorld{};
  out.draws = std::move(geometry.draws);
  out.triangles = geometry.triangles;
  out.textured = geometry.textured;
  out.textures = std::move(geometry.textures);
  out.origin_x = origin_x;
  out.origin_z = origin_z;
  out.near_prop_reach = std::max(kPropReach, geometry.near_prop_reach);
  if (geometry.textured) {
    {
      std::lock_guard<std::mutex> clock(cutout_cache_mutex_);
      for (const auto& wt : out.textures) {
        if (!wt) continue;
        cutout_cache_[wt->record] =
            (wt->cutout_alpha >= 0) ? (wt->cutout_alpha != 0) : texture_has_cutout_alpha(wt->texture);
      }
      if (!cutout_cache_.empty()) {
        for (auto& d : out.draws) {
          if ((d.flags_u32 & 32u) == 0u || (d.flags_u32 & 262144u) != 0u || d.texture == kNoWorldTexture) continue;
          const auto it = cutout_cache_.find(d.texture);
          if (it != cutout_cache_.end() && !it->second) d.index_count = 0;
        }
      }
    }
  }
  if (geometry.indices.empty()) return true;
  if (arena_on() && geometry.textured) {
    // Extract hardware-instanced tree sprite quads before index relocalization.
    for (const auto& d : out.draws) {
      if (d.key != 0) continue;
      const uint32_t fl = uint32_t(std::lround(d.push.params[1]));
      if ((fl & 32u) == 0u || (fl & 262144u) != 0u || d.index_count < 6 || (d.index_count % 6) != 0) continue;
      for (uint32_t k = 0; k + 5 < d.index_count; k += 6) {
        const WorldVertex& v0 = geometry.textured_vertices[geometry.indices[size_t(d.first_index) + k + 0]];
        const WorldVertex& v1 = geometry.textured_vertices[geometry.indices[size_t(d.first_index) + k + 1]];
        const WorldVertex& v2 = geometry.textured_vertices[geometry.indices[size_t(d.first_index) + k + 2]];
        const WorldVertex& v3 = geometry.textured_vertices[geometry.indices[size_t(d.first_index) + k + 5]];
        if (v0.position[0] != v1.position[0] || v0.position[2] != v1.position[2]) continue;
        StagedWorld::TreeRaw tr{};
        for (int i = 0; i < 3; ++i) {
          tr.base[i] = v0.position[i];
          tr.up[i] = float(v0.normal[i]) / 127.0f;
        }
        tr.half_width = std::max(std::fabs(v0.uv1[0]), std::fabs(v1.uv1[0])),
        tr.height = std::max(v2.uv1[1], v3.uv1[1]);
        tr.uv[0] = v0.uv0[0], tr.uv[1] = v2.uv0[1], tr.uv[2] = v2.uv0[0], tr.uv[3] = v0.uv0[1];
        tr.rgba8 = uint32_t(v0.colour[0]) | (uint32_t(v0.colour[1]) << 8) |
                   (uint32_t(v0.colour[2]) << 16) | (uint32_t(v0.colour[3]) << 24);
        tr.texture = d.texture;
        tr.near_far_f16 = uint32_t(v0.uv2[0]) | (uint32_t(v0.uv2[1]) << 16u);
        const uint32_t mode_bits = (v1.uv2[0] == 0x3C00u) ? 1u : ((v1.uv2[0] == 0x4000u) ? 2u : 0u);
        tr.norm_mode = uint32_t(uint16_t(v0.centre[3])) | ((v0.normal[3] != 0 ? 1u : 0u) << 18u) | (mode_bits << 16u);
        out.trees.push_back(tr);
      }
    }
    // The resident arenas: relocalize indices and hash content keys (skipping pre-baked d.key != 0 draws).
    out.arena = true;
    fh1::parallel_for(out.draws.size(), [&](size_t di) {
      auto& d = out.draws[di];
      if (d.index_count == 0 || d.key != 0) return;
      uint32_t lo = ~0u, hi = 0;
      for (uint32_t k = 0; k < d.index_count; ++k) {
        const uint32_t v = geometry.indices[size_t(d.first_index) + k];
        lo = std::min(lo, v), hi = std::max(hi, v);
      }
      d.vertex_begin = lo;
      d.vertex_count = hi - lo + 1;
      for (uint32_t k = 0; k < d.index_count; ++k) geometry.indices[size_t(d.first_index) + k] -= lo;
      uint64_t h = 0x9e3779b97f4a7c15ull;
      for (uint32_t t : {d.texture, d.texture_b, d.splat, d.light_map, d.normal_map, d.ao_map, d.layer_c, d.spec_map})
        h = gpuworld::hash_mix(h, t);
      h = gpuworld::hash_mix(h, uint64_t(d.blend) | uint64_t(d.decal) << 8 | uint64_t(d.cull) << 16);
      for (float f : d.push.params) {
        uint32_t bits;
        std::memcpy(&bits, &f, sizeof bits);
        h = gpuworld::hash_mix(h, bits);
      }
      for (float f : d.push.tint) {
        uint32_t bits;
        std::memcpy(&bits, &f, sizeof bits);
        h = gpuworld::hash_mix(h, bits);
      }
      h = gpuworld::hash_mix(h, uint64_t(d.index_count) << 32 | d.vertex_count);
      h = gpuworld::hash_bytes(h, &geometry.indices[d.first_index], size_t(d.index_count) * sizeof(uint32_t));
      for (uint32_t v = lo; v <= hi; ++v) {
        const WorldVertex& wv = geometry.textured_vertices[v];
        h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[0]) + origin_x)));
        h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[1]))));
        h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[2]) + origin_z)));
        h = gpuworld::hash_bytes(h, reinterpret_cast<const unsigned char*>(&wv) + sizeof wv.position,
                                 sizeof wv - sizeof wv.position);
      }
      d.key = h;
    });
    // Populate saved_indices on the per-prop-instance spans extracted during build_textured_world()
    // using the relocalized arena indices.
    {
      const auto* idxs = geometry.indices.data();
      std::unordered_set<uint64_t> seen_prop_keys;
      for (auto& d : out.draws) {
        if (d.prop_spans.empty() || d.index_count < 3) {
          d.prop_spans.clear();
          continue;
        }
        if (!seen_prop_keys.insert(d.key).second) {
          d.prop_spans.clear();
          continue;
        }
        for (auto& sp : d.prop_spans) {
          sp.saved_indices.assign(idxs + size_t(d.first_index) + sp.rel_index_offset,
                                  idxs + size_t(d.first_index) + sp.rel_index_offset + sp.index_count);
        }
        out.prop_spans.emplace_back(d.key, std::move(d.prop_spans));
      }
    }
  } else if (geometry.textured) {
    // Non-arena CPU direct world path (macOS MoltenVK / Android): assign unique draw keys and
    // export per-prop-instance spans so GPU index masking on world_indices_ / fading_.indices
    // works identically to WorldGpu with zero duplicate static copies after shattering.
    const auto* idxs = geometry.indices.data();
    for (auto& d : out.draws) {
      if (d.key == 0) d.key = cpu_draw_key_seq_.fetch_add(1, std::memory_order_relaxed);
      if (d.prop_spans.empty() || d.index_count < 3) {
        d.prop_spans.clear();
        continue;
      }
      for (auto& sp : d.prop_spans) {
        sp.saved_indices.assign(idxs + size_t(d.first_index) + sp.rel_index_offset,
                                idxs + size_t(d.first_index) + sp.rel_index_offset + sp.index_count);
      }
      out.prop_spans.emplace_back(d.key, std::move(d.prop_spans));
    }
  }
  Renderer& r = r_;
  auto stage = [&](const void* data, VkDeviceSize size, std::shared_ptr<Renderer::Buffer>& buffer) {
    buffer = std::shared_ptr<Renderer::Buffer>(new Renderer::Buffer{}, [&r](Renderer::Buffer* b) {
      r.destroy_buffer(*b);
      delete b;
    });
    if (!r.create_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, *buffer))
      return false;
    void* mapped = nullptr;
    if (vmaMapMemory(r.allocator_, buffer->allocation, &mapped) != VK_SUCCESS) return false;
    std::memcpy(mapped, data, size_t(size));
    vmaUnmapMemory(r.allocator_, buffer->allocation);
    world_staging_bytes_.fetch_add(uint64_t(size), std::memory_order_relaxed);
    return true;
  };
  const bool staged_vertices =
      geometry.textured
          ? stage(geometry.textured_vertices.data(), geometry.textured_vertices.size() * sizeof(WorldVertex),
                  out.vertices)
          : stage(geometry.vertices.data(), geometry.vertices.size() * sizeof(bake::Vertex), out.vertices);
  if (!staged_vertices ||
      !stage(geometry.indices.data(), geometry.indices.size() * sizeof(uint32_t), out.indices)) {
    error = "world staging buffers";
    return false;
  }
  // On non-arena paths (macOS MoltenVK / Android), pre-allocate or reuse pooled DEVICE_LOCAL
  // destination vertex & index buffers on the background gather thread (VMA is thread-safe) so
  // begin_world() never blocks the main thread AND repeated 120 m swaps never thrash VMA's
  // 256 MB Metal MTLHeap blocks.
#ifndef __EMSCRIPTEN__
  if (!out.arena && out.vertices && out.indices) {
    const VkBufferUsageFlags world_rt_flags =
        r.rt_supported()
            ? (VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
               VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
               VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)
            : 0u;
    auto make_dev = [&](VkDeviceSize size, bool is_index, VkBufferUsageFlags usage,
                        std::shared_ptr<Renderer::Buffer>& dst) {
      Renderer::Buffer pooled{};
      if (acquire_pooled_world_buffer(size, is_index, pooled)) {
        dst = std::shared_ptr<Renderer::Buffer>(new Renderer::Buffer(pooled), [this, is_index](Renderer::Buffer* b) {
          if (b->buffer) recycle_world_buffer(*b, is_index);
          delete b;
        });
        return true;
      }
      // Allocate with 25% headroom (rounded to 256 KiB) so subsequent gathers reuse the buffer cleanly.
      const VkDeviceSize alloc_sz = ((size + size / 4 + 262143u) / 262144u) * 262144u;
      dst = std::shared_ptr<Renderer::Buffer>(new Renderer::Buffer{}, [this, is_index](Renderer::Buffer* b) {
        if (b->buffer) recycle_world_buffer(*b, is_index);
        delete b;
      });
      if (!r.create_buffer(alloc_sz, usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, *dst)) {
        dst.reset();
        return false;
      }
      return true;
    };
    (void)make_dev(out.vertices->size, false,
                   VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | world_rt_flags,
                   out.device_vertices);
    (void)make_dev(out.indices->size, true,
                   VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | world_rt_flags,
                   out.device_indices);
  }
#endif
  // The new textures' levels, packed (each from a 16-byte boundary), honouring TextureCap.
  VkDeviceSize texel_bytes = 0;
  out.texel_ranges.assign(out.textures.size(), {0, 0});
  out.texel_skips.assign(out.textures.size(), 0);
  for (size_t i = 0; i < out.textures.size(); ++i) {
    const auto& t = out.textures[i];
    if (!t || t->texture.levels.empty()) continue;
    VkDeviceSize bytes = 0;
    const uint32_t levels = texture_chain(t->texture, bytes);
    if (!levels) continue;  // uploaded apart, which reports it
    const uint32_t skip = modern::texture_levels_to_skip(t->texture.levels[0].width, t->texture.levels[0].height,
                                                         levels, texture_cap());
    VkDeviceSize kept_bytes = 0;
    for (uint32_t l = skip; l < levels; ++l) kept_bytes += t->texture.levels[l].data.size();
    out.texel_ranges[i] = {texel_bytes, levels};
    out.texel_skips[i] = skip;
    texel_bytes += (kept_bytes + 15) / 16 * 16;
  }
  if (texel_bytes) {
    // Pack texture levels directly into the mapped Vulkan staging buffer (eliminates
    // allocating a duplicate host vector and copying all texel data twice).
    out.texels = std::shared_ptr<Renderer::Buffer>(new Renderer::Buffer{}, [&r](Renderer::Buffer* b) {
      r.destroy_buffer(*b);
      delete b;
    });
    void* mapped = nullptr;
    const bool ok_buf =
        r.create_buffer(texel_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, *out.texels) &&
        vmaMapMemory(r.allocator_, out.texels->allocation, &mapped) == VK_SUCCESS;
    if (ok_buf && mapped) {
      auto* dst = static_cast<uint8_t*>(mapped);
      for (size_t i = 0; i < out.textures.size(); ++i) {
        if (!out.texel_ranges[i].second) continue;
        size_t at = size_t(out.texel_ranges[i].first);
        for (uint32_t l = out.texel_skips[i]; l < out.texel_ranges[i].second; ++l) {
          const auto& data = out.textures[i]->texture.levels[l].data;
          if (!data.empty()) std::memcpy(dst + at, data.data(), data.size());
          at += data.size();
        }
      }
      vmaUnmapMemory(r.allocator_, out.texels->allocation);
      world_staging_bytes_.fetch_add(uint64_t(texel_bytes), std::memory_order_relaxed);
    } else {
      out.texels.reset();  // every texture uploads apart instead
      out.texel_ranges.assign(out.textures.size(), {0, 0});
      out.texel_skips.assign(out.textures.size(), 0);
    }
  }
  // Their images and views too (thread-safe device calls; on the render
  // thread they cost a fraction of a millisecond each, tens per gather).
#ifndef __EMSCRIPTEN__
  if (out.texels && out.vertices && out.indices) {
    out.images = std::shared_ptr<std::vector<Renderer::Image>>(
        new std::vector<Renderer::Image>(out.textures.size()), [&r](std::vector<Renderer::Image>* v) {
          for (auto& i : *v) r.destroy_image(i);
          delete v;
        });
    for (size_t i = 0; i < out.textures.size(); ++i) {
      const auto& t = out.textures[i];
      if (!t || !out.texel_ranges[i].second) continue;
      {
        std::lock_guard<std::mutex> lock(world_textures_mutex_);
        if (world_textures_.count(t->record)) continue;
      }
      std::string why;
      if (!create_texture_image(t->texture, t->srgb, out.texel_ranges[i].second, (*out.images)[i], why,
                                out.texel_skips[i]))
        r.destroy_image((*out.images)[i]);  // begin_world tries again and reports it
    }
  }
#endif
  return true;
}


bool Showroom::acquire_pooled_world_buffer(VkDeviceSize min_size, bool is_index, Renderer::Buffer& out) {
  std::lock_guard<std::mutex> lock(world_buf_pool_mutex_);
  auto& pool = is_index ? free_world_ib_pool_ : free_world_vb_pool_;
  size_t best = pool.size();
  for (size_t i = 0; i < pool.size(); ++i) {
    if (pool[i].buffer && pool[i].size >= min_size && pool[i].size <= min_size * 2u + 4u * 1024u * 1024u) {
      if (best == pool.size() || pool[i].size < pool[best].size) best = i;
    }
  }
  if (best == pool.size()) return false;
  out = pool[best];
  pool.erase(pool.begin() + ptrdiff_t(best));
  return true;
}

void Showroom::recycle_world_buffer(Renderer::Buffer buf, bool is_index) {
  if (!buf.buffer) return;
  Renderer::Buffer drop{};
  {
    std::lock_guard<std::mutex> lock(world_buf_pool_mutex_);
    auto& pool = is_index ? free_world_ib_pool_ : free_world_vb_pool_;
    if (pool.size() < 2u) return pool.push_back(buf);
    size_t sm = 0;
    for (size_t i = 1; i < pool.size(); ++i)
      if (pool[i].size < pool[sm].size) sm = i;
    if (buf.size > pool[sm].size)
      drop = pool[sm], pool[sm] = buf;
    else
      drop = buf;
  }
  if (drop.buffer) r_.destroy_buffer(drop);
}

void Showroom::drain_world_buffer_pool() {
  std::vector<Renderer::Buffer> to_destroy;
  {
    std::lock_guard<std::mutex> lock(world_buf_pool_mutex_);
    to_destroy.insert(to_destroy.end(), free_world_vb_pool_.begin(), free_world_vb_pool_.end());
    to_destroy.insert(to_destroy.end(), free_world_ib_pool_.begin(), free_world_ib_pool_.end());
    free_world_vb_pool_.clear(), free_world_ib_pool_.clear();
  }
  for (auto& b : to_destroy) r_.destroy_buffer(b);
}

void Showroom::drop_pending_world() {
  auto inl = world_inline_upload::cancel(this);
  if (!inl.keep_alive.empty()) retire([b = std::move(inl.keep_alive)]() mutable { b.clear(); });
  if (!pending_world_) return;
  auto& p = *pending_world_;
  const bool had_fence = p.fence != VK_NULL_HANDLE;
  if (p.fence) {
    if (vkGetFenceStatus(r_.device_, p.fence) != VK_SUCCESS)
      vkWaitForFences(r_.device_, 1, &p.fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(r_.device_, p.fence, nullptr), p.fence = VK_NULL_HANDLE;
  }
  const bool all_done = world_upload_scheduler::all_slices_submitted(this) && !inl.was_active;
  world_upload_scheduler::clear_plan(this);
  if (had_fence && all_done)
    for (const auto& d : p.staged.draws)
      if (d.resident && arena_on()) arena_mark_draw_valid(d.key);
  world_release_draws(p.staged.draws);
  if (p.cmd) vkFreeCommandBuffers(r_.device_, r_.pool_, 1, &p.cmd);
  auto staged = std::make_shared<StagedWorld>(std::move(p.staged));
  reap([this, staged, v = p.vertices, i = p.indices]() mutable {
    recycle_world_buffer(v, false), recycle_world_buffer(i, true), staged.reset();
  });
  pending_world_.reset();
}

void Showroom::reap(std::function<void()> f) {
#ifdef __EMSCRIPTEN__
  // WebGPU resource releases must execute on the GPUDevice-owning render pthread.
  if (f) f();
  return;
#else
  if (!reaper_.joinable()) {
    reaper_ = std::thread([this] {
      std::unique_lock<std::mutex> lock(reap_mutex_);
      for (;;) {
        reap_cv_.wait(lock, [this] { return reap_stop_ || !reap_queue_.empty(); });
        if (reap_queue_.empty()) return;  // stopping, and drained
        auto job = std::move(reap_queue_.front());
        reap_queue_.pop_front();
        lock.unlock();
        job();
        lock.lock();
      }
    });
  }
  {
    std::lock_guard<std::mutex> lock(reap_mutex_);
    reap_queue_.push_back(std::move(f));
  }
  reap_cv_.notify_one();
#endif
}

void Showroom::retire(std::function<void()> f) {
  std::lock_guard<std::mutex> lock(retired_mutex_);
  retired_.push_back({r_.frames_submitted(), std::move(f)});
}

void Showroom::retire_pool_sets(std::vector<VkDescriptorSet> sets) {
  if (sets.empty()) return;
  std::lock_guard<std::mutex> lock(world_pool_mutex_);
  retired_pool_sets_.push_back({r_.frames_submitted(), std::move(sets)});
}

void Showroom::release_retired() {
  const uint64_t done = r_.frames_done();
  std::vector<std::function<void()>> due_callbacks;
  {
    std::lock_guard<std::mutex> rlock(retired_mutex_);
    for (size_t k = 0; k < retired_.size();) {
      if (retired_[k].first <= done) {
        due_callbacks.push_back(std::move(retired_[k].second));
        retired_.erase(retired_.begin() + ptrdiff_t(k));
      } else {
        ++k;
      }
    }
  }
  for (auto& cb : due_callbacks) reap(std::move(cb));

  std::vector<VkDescriptorSet> due_pool_sets;
  {
    std::lock_guard<std::mutex> plock(world_pool_mutex_);
    for (size_t k = 0; k < retired_sets_.size();) {
      if (retired_sets_[k].first <= done) {
        free_world_sets_.insert(free_world_sets_.end(), retired_sets_[k].second.begin(), retired_sets_[k].second.end());
        retired_sets_.erase(retired_sets_.begin() + ptrdiff_t(k));
      } else {
        ++k;
      }
    }
    for (size_t k = 0; k < retired_pool_sets_.size();) {
      if (retired_pool_sets_[k].first <= done) {
        due_pool_sets.insert(due_pool_sets.end(), retired_pool_sets_[k].second.begin(),
                             retired_pool_sets_[k].second.end());
        retired_pool_sets_.erase(retired_pool_sets_.begin() + ptrdiff_t(k));
      } else {
        ++k;
      }
    }
  }
  if (pool_ && !due_pool_sets.empty()) {
    vkFreeDescriptorSets(r_.device_, pool_, uint32_t(due_pool_sets.size()), due_pool_sets.data());
  }
  if (gpu_world_) gpu_world_->reclaim_retired_slots();
}

void Showroom::stop_reaper() {
  world_inline_upload::erase_host(this);
  std::vector<std::pair<uint64_t, std::function<void()>>> remaining;
  {
    std::lock_guard<std::mutex> rlock(retired_mutex_);
    remaining.swap(retired_);
  }
  for (auto& [tag, f] : remaining) f();
  {
    std::lock_guard<std::mutex> plock(world_pool_mutex_);
    retired_sets_.clear(), retired_pool_sets_.clear(), free_world_sets_.clear();
  }
  if (reaper_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(reap_mutex_);
      reap_stop_ = true;
    }
    reap_cv_.notify_one(), reaper_.join();
  }
  drain_world_buffer_pool();
}

bool Showroom::submit_pending_world_upload(PendingWorld& p, bool allow_blocking_reset, std::string& error) {
  if (!p.staged.vertices || !p.staged.indices) {
    p.deferred_arena_place = false;
    return true;
  }
  const bool fenced = p.staged.vertices && p.staged.indices && p.staged.texels;
  const VkDeviceSize vb = p.staged.vertices->size, ib = p.staged.indices->size;
  stream_metrics::begin_upload(this, uint64_t(vb), uint64_t(ib), uint32_t(p.staged.draws.size()));
  VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  alloc.commandPool = r_.pool_;
  alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  alloc.commandBufferCount = 1;
  VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  const bool arena = p.staged.arena && arena_on();
  world_upload_scheduler::set_arena_active(this, arena_on());
  std::vector<WorldGpu::Copy> arena_vertex_copies, arena_index_copies;
  bool deferred_busy = false;
  if (arena && !place_world_arena(p.staged, arena_vertex_copies, arena_index_copies, error, &deferred_busy,
                                  allow_blocking_reset)) {
    return false;
  }
  if (deferred_busy) {
    p.deferred_arena_place = true;
    return true;
  }
  p.deferred_arena_place = false;
  const VkBufferUsageFlags world_rt_flags =
      r_.rt_supported()
          ? (VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
             VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)
          : 0u;
  if (!arena) {
    if (p.staged.device_vertices && p.staged.device_vertices->buffer && p.staged.device_vertices->size >= vb)
      p.vertices = *p.staged.device_vertices, *p.staged.device_vertices = {};
    else if (!r_.create_buffer(vb,
                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | world_rt_flags,
                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, p.vertices))
      return error = "world buffers", false;
    if (p.staged.device_indices && p.staged.device_indices->buffer && p.staged.device_indices->size >= ib)
      p.indices = *p.staged.device_indices, *p.staged.device_indices = {};
    else if (!r_.create_buffer(ib, VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | world_rt_flags,
                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, p.indices))
      return error = "world buffers", false;
  }
  const bool use_xfer = world_upload_scheduler::use_async_world_transfer(r_.transfer_queue_);
  auto record_fenced_tex = [this](VkCommandBuffer cmd, StagedWorld& st) {
    for (size_t k = 0; k < st.textures.size() && k < st.texel_ranges.size(); ++k) {
      const auto& t = st.textures[k];
      if (!t || !st.texel_ranges[k].second) continue;
      {
        std::lock_guard<std::mutex> lock(world_textures_mutex_);
        if (world_textures_.count(t->record)) continue;
      }
      std::string why;
      Renderer::Image* made = st.images && k < st.images->size() ? &(*st.images)[k] : nullptr;
      const uint32_t skip = k < st.texel_skips.size() ? st.texel_skips[k] : 0u;
      if (!begin_world_texture(*t, st.texels->buffer, st.texel_ranges[k].first, st.texel_ranges[k].second, skip, cmd,
                               made, why))
        add_note("world texture " + t->texture.name + ": " + why);
    }
  };
  if (arena && !allow_blocking_reset && !use_xfer && world_inline_upload::enabled()) {
    std::vector<WorldGpu::Copy> slice_v, slice_i;
    (void)world_upload_scheduler::begin_plan(this, std::move(arena_vertex_copies), std::move(arena_index_copies), false,
                                             slice_v, slice_i);
    std::function<void(VkCommandBuffer)> tex_cb;
    if (fenced)
      tex_cb = [this, record_fenced_tex](VkCommandBuffer cmd) {
        if (pending_world_ && pending_world_->staged.texels) record_fenced_tex(cmd, pending_world_->staged);
      };
    world_inline_upload::enqueue(this, p.staged.vertices, p.staged.indices, p.staged.texels, std::move(slice_v),
                                 std::move(slice_i), std::move(tex_cb));
    return true;
  }
  if (vkAllocateCommandBuffers(r_.device_, &alloc, &p.cmd) != VK_SUCCESS ||
      vkCreateFence(r_.device_, &fence, nullptr, &p.fence) != VK_SUCCESS)
    return error = "world buffers", false;
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(p.cmd, &begin);
  if (arena) {
    std::vector<WorldGpu::Copy> slice_v, slice_i;
    (void)world_upload_scheduler::begin_plan(this, std::move(arena_vertex_copies), std::move(arena_index_copies),
                                             allow_blocking_reset, slice_v, slice_i);
    gpu_world_->record_copies(p.cmd, p.staged.vertices->buffer, slice_v, p.staged.indices->buffer, slice_i);
  } else {
    const VkBufferCopy v{0, 0, vb}, i{0, 0, ib};
    vkCmdCopyBuffer(p.cmd, p.staged.vertices->buffer, p.vertices.buffer, 1, &v);
    vkCmdCopyBuffer(p.cmd, p.staged.indices->buffer, p.indices.buffer, 1, &i);
    stream_metrics::record_non_arena_copy(this, uint64_t(vb), uint64_t(ib), uint32_t(p.staged.draws.size()));
  }
  if (fenced) record_fenced_tex(p.cmd, p.staged);
  vkEndCommandBuffer(p.cmd);
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount = 1, submit.pCommandBuffers = &p.cmd;
  VkQueue dst_q = use_xfer ? r_.transfer_queue_ : r_.queue_;
  std::mutex& dst_m = use_xfer ? r_.transfer_queue_mutex_ : r_.queue_mutex_;
  const VkResult submitted = world_upload_timing::submit_pending_cmd_timed(
      r_, use_xfer, dst_q, dst_m, submit, p.fence,
      arena ? world_upload_timing::sum_copy_bytes(arena_vertex_copies) : uint64_t(vb),
      arena ? world_upload_timing::sum_copy_bytes(arena_index_copies) : uint64_t(ib),
      fenced ? p.staged.textures.size() : 0u, arena ? (arena_vertex_copies.size() + arena_index_copies.size()) : 2u,
      allow_blocking_reset);
  if (submitted != VK_SUCCESS)
    return vkDestroyFence(r_.device_, p.fence, nullptr), p.fence = VK_NULL_HANDLE, error = "world upload submit", false;
  return true;
}

bool Showroom::begin_world(StagedWorld staged, std::string& error) {
  // One copy in flight at a time: a newer world replaces a pending one.
  drop_pending_world();
  // Staged worker textures copy in the fenced upload below; any remaining ones upload directly.
  const bool fenced = staged.vertices && staged.indices && staged.texels;
  std::vector<std::shared_ptr<const WorldTextureData>> apart;
  for (size_t i = 0; i < staged.textures.size(); ++i)
    if (fenced && staged.textures[i] && staged.textures[i]->is_cubemap)
      queue_deferred_world_texture(staged.textures[i]);
    else if (!fenced || i >= staged.texel_ranges.size() || !staged.texel_ranges[i].second)
      apart.push_back(staged.textures[i]);
  if (!upload_world_textures(apart, error)) return false;
  auto p = std::make_unique<PendingWorld>();
  p->staged = std::move(staged);
  const bool had_world_before = !world_draws_.empty();
  const bool allow_reset = !had_world_before || std::hypot(p->staged.origin_x - world_origin_[0],
                                                           p->staged.origin_z - world_origin_[1]) > 250.0;
  if (p->staged.vertices && p->staged.indices && !submit_pending_world_upload(*p, allow_reset, error)) {
    world_arena_swap::clear_arena_reset(this);
    pending_world_ = std::move(p), drop_pending_world();
    return false;
  }
  const bool arena_reset = world_arena_swap::consume_arena_reset(this);
  const bool need_immediate_swap = world_arena_swap::should_immediate_swap(
      p->deferred_arena_place, had_world_before, arena_reset, p->staged.arena && arena_on(), world_draws_.empty(),
      p->staged.vertices && p->staged.indices, !p->staged.draws.empty());
  pending_world_ = std::move(p);
  if (!pending_world_->fence && !world_inline_upload::is_active(this)) evict_world_textures();
  if (need_immediate_swap) (void)poll_world(true, nullptr);
  return true;
}

bool Showroom::poll_world(bool wait, bool* swapped) {
  if (swapped) *swapped = false;
  release_retired();
  if (!pending_world_) return true;
  auto& p = *pending_world_;
  if (p.deferred_arena_place) {
    std::string sub_err;
    if (!submit_pending_world_upload(p, wait, sub_err))
      return add_note("world deferred upload: " + sub_err), drop_pending_world(), false;
    if (p.deferred_arena_place) return true;
  }
  if (p.staged.arena && arena_on() && world_inline_upload::is_active(this)) {
    bool inline_ready = true;
    world_inline_upload::RetireBuffers keep;
    if (!world_inline_upload::poll(
            this, wait, r_.frames_submitted(), [this](const auto& fn) { return r_.submit_once(fn); },
            [this]() { r_.wait_idle(); }, *gpu_world_, inline_ready, keep))
      return drop_pending_world(), false;
    if (!keep.empty()) retire([b = std::move(keep)]() mutable { b.clear(); });
    if (!inline_ready) return true;
  }
  if (p.fence) {
    const VkResult status = vkGetFenceStatus(r_.device_, p.fence);
    if (status != VK_SUCCESS) {
      if (!wait) return true;
      if (vkWaitForFences(r_.device_, 1, &p.fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) return false;
    }
    if (p.staged.arena && arena_on()) {
      const bool use_xfer = world_upload_scheduler::use_async_world_transfer(r_.transfer_queue_);
      VkQueue dst_q = use_xfer ? r_.transfer_queue_ : r_.queue_;
      std::mutex& dst_m = use_xfer ? r_.transfer_queue_mutex_ : r_.queue_mutex_;
      for (bool submitted_next = false;;) {
        if (!world_upload_scheduler::submit_next_slice(this, r_.device_, r_.pool_, dst_q, dst_m, *gpu_world_,
                                                       p.staged.vertices->buffer, p.staged.indices->buffer, wait, p.cmd,
                                                       p.fence, submitted_next, &r_, use_xfer)) {
          return drop_pending_world(), false;
        }
        if (!submitted_next) break;
        if (!wait) return true;
        if (vkWaitForFences(r_.device_, 1, &p.fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) return false;
      }
    }
  }
  // Defer old scenery release until in-flight frame finishes; cross-fade if swap_fade_seconds_ > 0.
  drop_fading_world(false);
  if (p.staged.arena && arena_on()) {
    const uint64_t tag = r_.frames_submitted();
    const bool fade = !gpu_world_ && swap_fade_seconds_ > 0 && world_textured_ && !world_draws_.empty();
    thread_local std::vector<uint64_t> new_keys, old_keys;
    install_world_prop_spans(p.staged);
    if (fade) {
      new_keys.clear(), old_keys.clear();
      new_keys.reserve(p.staged.draws.size()), old_keys.reserve(world_draws_.size());
      for (const auto& d : p.staged.draws)
        if (d.resident) arena_mark_draw_valid(d.key), new_keys.push_back(d.key);
      for (const auto& d : world_draws_)
        if (d.resident) old_keys.push_back(d.key);
      std::sort(new_keys.begin(), new_keys.end()), std::sort(old_keys.begin(), old_keys.end());
    } else {
      for (uint64_t key : p.staged.uploaded_keys) arena_mark_draw_valid(key);
    }
    fading_ = FadingWorld{}, fading_.arena = true;
    fading_.origin[0] = world_origin_[0], fading_.origin[1] = world_origin_[1],
    fading_.near_prop_reach = world_near_prop_reach_;
    if (fade) fading_.draws.reserve(world_draws_.size() / 4 + 16);
    for (auto& d : world_draws_) {
      if (!d.resident) continue;
      if (fade && d.cull && !std::binary_search(new_keys.begin(), new_keys.end(), d.key))
        d.fade_in = false, fading_.draws.push_back(d);
      else
        arena_release_draw(d.key, tag);
    }
    auto old_draws = std::make_shared<std::vector<WorldGeometry::Draw>>(std::move(world_draws_));
    auto old_trees = std::make_shared<std::vector<StagedWorld::TreeRaw>>(std::move(world_trees_));
    world_draws_ = std::move(p.staged.draws);
    bool any_fade_in = false;
    if (fade) {
      for (auto& d : world_draws_) {
        d.fade_in = d.resident && d.cull && !std::binary_search(old_keys.begin(), old_keys.end(), d.key);
        any_fade_in |= d.fade_in;
      }
    }
    if (!fading_.draws.empty() || any_fade_in) fading_on_ = true, fade_start_ = std::chrono::steady_clock::now();
    world_triangles_ = p.staged.triangles, world_textured_ = p.staged.textured;
    world_near_prop_reach_ = std::max(kPropReach, p.staged.near_prop_reach);
    const bool origin_changed = (world_origin_[0] != p.staged.origin_x || world_origin_[1] != p.staged.origin_z);
    const bool trees_changed = !old_trees->empty() || !p.staged.trees.empty();
    world_origin_[0] = p.staged.origin_x, world_origin_[1] = p.staged.origin_z;
    world_trees_ = std::move(p.staged.trees);
    reap([od = std::move(old_draws), ot = std::move(old_trees)]() mutable { od.reset(), ot.reset(); });
    ++world_generation_, world_upload_scheduler::note_published(this, true, origin_changed, trees_changed);
    if (origin_changed) gpu_world_->invalidate_hiz(), have_prev_vp_ = false;
    gpu_table_dirty_ = false;
    std::string table_error;
    if (!build_gpu_table(table_error)) add_note("world draw table: " + table_error);
    bool over_budget = false;
    {
      std::lock_guard<std::mutex> lock(world_textures_mutex_);
      for (uint32_t rec : active_gpu_table_records_) world_lru_.touch(rec, world_frame_);
      const auto wb = world_lru_.budget();
      over_budget = (wb.max_bytes && world_lru_.total_bytes() > wb.max_bytes) ||
                    (wb.max_count && world_lru_.count() > wb.max_count);
    }
    drop_pending_world();
    if (over_budget) evict_world_textures();
    if (swapped) *swapped = true;
    return true;
  }
  if (swap_fade_seconds_ > 0 && world_textured_ && p.staged.textured && world_vertices_.buffer && p.vertices.buffer) {
    fading_.vertices = world_vertices_, fading_.indices = world_indices_, fading_.draws = std::move(world_draws_);
    fading_.origin[0] = world_origin_[0], fading_.origin[1] = world_origin_[1];
    fading_.near_prop_reach = world_near_prop_reach_, fading_on_ = true;
    fade_start_ = std::chrono::steady_clock::now();
  } else {
    retire([this, v = world_vertices_, i = world_indices_]() mutable {
      recycle_world_buffer(v, false), recycle_world_buffer(i, true);
    });
  }
  world_vertices_ = p.vertices, world_indices_ = p.indices, p.vertices = {}, p.indices = {};
  if (world_vertices_.buffer) {
    world_draws_ = std::move(p.staged.draws), world_triangles_ = p.staged.triangles;
    world_textured_ = p.staged.textured, world_near_prop_reach_ = std::max(kPropReach, p.staged.near_prop_reach);
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    for (const auto& d : world_draws_) {
      for (uint32_t rec : {d.texture, d.texture_b, d.splat, d.light_map, d.normal_map, d.ao_map, d.layer_c, d.spec_map})
        if (rec != kNoWorldTexture) world_lru_.touch(rec, world_frame_);
    }
  } else {
    world_draws_.clear(), world_triangles_ = 0, world_near_prop_reach_ = kPropReach;
  }
  world_origin_[0] = p.staged.origin_x, world_origin_[1] = p.staged.origin_z, ++world_generation_;
  install_world_prop_spans(p.staged), drop_pending_world(), evict_world_textures(), release_retired();
  if (swapped) *swapped = true;
  return true;
}

bool Showroom::set_world(StagedWorld staged, std::string& error) {
  return begin_world(std::move(staged), error) && poll_world(true, nullptr);
}

void Showroom::drop_fading_world(bool now) {
  if (!fading_on_) return;
  fading_on_ = false;
  if (fading_.arena) {
    world_release_draws(fading_.draws);
    fading_.draws.clear();
    fading_.arena = false;
    if (!now) evict_world_textures();
    return;
  }
  fading_.draws.clear();
  if (now) {
    r_.destroy_buffer(fading_.vertices), r_.destroy_buffer(fading_.indices);
  } else {
    retire([this, v = fading_.vertices, i = fading_.indices]() mutable {
      recycle_world_buffer(v, false), recycle_world_buffer(i, true);
    });
    evict_world_textures();
  }
  fading_.vertices = {}, fading_.indices = {};
}
}  // namespace carview
