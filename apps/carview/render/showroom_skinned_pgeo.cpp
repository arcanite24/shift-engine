// Triple-buffered persistently-mapped Vulkan dynamic vertex buffer side-table
// for CPU-skinned kind-4 `.pgeo` props/NPCs.
#include "render/showroom_skinned_pgeo.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "renderer.h"
#include "showroom.h"
#include "world/pgeo_skinning.h"

namespace carview::showroom_skinned_pgeo {
namespace {

constexpr uint32_t kSlots = 4u;

struct SlotBuf {
  VkBuffer buffer = VK_NULL_HANDLE;
  VmaAllocation allocation = VK_NULL_HANDLE;
  void* mapped = nullptr;
  VkDeviceSize cap = 0u;
  bool valid = false;
};

struct SkinnedMeshKey {
  uint64_t instance_id = 0u;
  uint32_t submesh_index = 0u;
  bool operator==(const SkinnedMeshKey&) const = default;
};

struct SkinnedMeshKeyHash {
  size_t operator()(const SkinnedMeshKey& k) const noexcept {
    return std::hash<uint64_t>{}(k.instance_id ^ (uint64_t(k.submesh_index) * 0x9E3779B97F4A7C15ull));
  }
};

struct SkinnedMeshRing {
  std::array<SlotBuf, kSlots> slots{};
  uint32_t last_slot = 0u;
  uint32_t write_cursor = 0u;
  uint32_t missing_hold_frames = 0u;
  bool has_any = false;
  uint64_t last_bones_hash = 0u;
  uint16_t last_bone_count = 0u;
  size_t last_vert_count = 0u;
  float last_center[3]{0.0f, 0.0f, 0.0f};
  float last_radius = 1.0f;
};

struct OwnerState {
  std::unordered_map<SkinnedMeshKey, SkinnedMeshRing, SkinnedMeshKeyHash> rings;
  std::array<std::vector<SlotBuf>, kSlots> retired{};
  uint32_t last_drained_slot = UINT32_MAX;
};

struct UnpackedPaletteCache {
  const void* src_ptr = nullptr;
  uint16_t bone_count = 0u;
  uint64_t hash = 0u;
  std::array<world::PgeoUnpackedBone, kMaxSkinnedPgeoBones> bones{};
};

std::mutex g_mu;
std::unordered_map<const Showroom*, OwnerState> g_states;
std::atomic<uint64_t> g_skipped_unskinned{0u};
thread_local const Showroom* tl_batch_owner = nullptr;
thread_local OwnerState* tl_batch_state = nullptr;

inline int8_t fast_snorm8(float x) noexcept {
  const int v = int(x * 127.0f + (x >= 0.0f ? 0.5f : -0.5f));
  return int8_t(v < -127 ? -127 : (v > 127 ? 127 : v));
}

uint64_t hash_bones_palette(const world::PgeoBone32* bones, uint32_t bone_count) noexcept {
  const auto* q = reinterpret_cast<const uint64_t*>(bones);
  const size_t n64 = size_t(bone_count) * (sizeof(world::PgeoBone32) / sizeof(uint64_t));
  uint64_t h = 14695981039346656037ull ^ (uint64_t(bone_count) << 32u);
  for (size_t i = 0u; i < n64; ++i) {
    h ^= q[i];
    h *= 1099511628211ull;
  }
  return h;
}

const UnpackedPaletteCache& get_unpacked_palette(const world::PgeoBone32* bones, uint16_t bone_count,
                                                 uint64_t bones_hash) noexcept {
  thread_local UnpackedPaletteCache cache{};
  if (cache.src_ptr == bones && cache.bone_count == bone_count && cache.hash == bones_hash) return cache;
  for (uint32_t bi = 0u; bi < uint32_t(bone_count); ++bi) {
    world::PgeoUnpackedBone& dst = cache.bones[bi];
    const bool finite_t =
        std::isfinite(bones[bi].trans[0]) && std::isfinite(bones[bi].trans[1]) && std::isfinite(bones[bi].trans[2]);
    dst.t[0] = finite_t ? bones[bi].trans[0] : 0.0f;
    dst.t[1] = finite_t ? bones[bi].trans[1] : 0.0f;
    dst.t[2] = finite_t ? bones[bi].trans[2] : 0.0f;
    bool finite_r = true;
    for (int k = 0; k < 9; ++k) {
      dst.r[k] = world::pgeo_half_to_float(bones[bi].rot_f16[k]);
      if (!std::isfinite(dst.r[k])) finite_r = false;
    }
    if (!finite_r) {
      dst.r[0] = dst.r[4] = dst.r[8] = 1.0f;
      dst.r[1] = dst.r[2] = dst.r[3] = dst.r[5] = dst.r[6] = dst.r[7] = 0.0f;
    }
  }
  cache.src_ptr = bones;
  cache.bone_count = bone_count;
  cache.hash = bones_hash;
  return cache;
}

bool create_mapped_host_vb(VmaAllocator allocator, VkDeviceSize bytes, SlotBuf& out) {
  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = bytes;
  bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
  bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO;
  aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  aci.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  VmaAllocationInfo info{};
  if (vmaCreateBuffer(allocator, &bci, &aci, &out.buffer, &out.allocation, &info) != VK_SUCCESS || !info.pMappedData) {
    if (out.buffer != VK_NULL_HANDLE) vmaDestroyBuffer(allocator, out.buffer, out.allocation);
    out = {};
    return false;
  }
  out.mapped = info.pMappedData;
  out.cap = bytes;
  return true;
}

bool skin_and_pack_direct(const world::AnimatedPgeoSubmesh& sm, const world::PgeoUnpackedBone* palette,
                          uint32_t bone_count, WorldVertex* dst, float out_center[3], float& out_radius) noexcept {
  const size_t nv = sm.vertices.size();
  float min_x = 1e30f, min_y = 1e30f, min_z = 1e30f;
  float max_x = -1e30f, max_y = -1e30f, max_z = -1e30f;
  constexpr float kInv255 = 1.0f / 255.0f;

  for (size_t vi = 0u; vi < nv; ++vi) {
    const auto& v = sm.vertices[vi];
    const float px = v.pos[0], py = v.pos[1], pz = v.pos[2];
    const float nx = v.normal[0], ny = v.normal[1], nz = v.normal[2];
    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
    float onx = 0.0f, ony = 0.0f, onz = 0.0f;

    if (v.bone_weights[1] == 0u && v.bone_weights[2] == 0u && v.bone_weights[3] == 0u) {
      const uint32_t bi = std::min<uint32_t>(v.bone_indices[0], bone_count - 1u);
      const world::PgeoUnpackedBone& b = palette[bi];
      ox = px * b.r[0] + py * b.r[3] + pz * b.r[6] + b.t[0];
      oy = px * b.r[1] + py * b.r[4] + pz * b.r[7] + b.t[1];
      oz = px * b.r[2] + py * b.r[5] + pz * b.r[8] + b.t[2];
      onx = nx * b.r[0] + ny * b.r[3] + nz * b.r[6];
      ony = nx * b.r[1] + ny * b.r[4] + nz * b.r[7];
      onz = nx * b.r[2] + ny * b.r[5] + nz * b.r[8];
    } else {
      float w_sum = 0.0f;
      for (int k = 0; k < 4; ++k) {
        const uint8_t wb = v.bone_weights[size_t(k)];
        if (wb == 0u) continue;
        const uint32_t bi = std::min<uint32_t>(v.bone_indices[size_t(k)], bone_count - 1u);
        const float w = float(wb) * kInv255;
        w_sum += w;
        const world::PgeoUnpackedBone& b = palette[bi];
        ox += w * (px * b.r[0] + py * b.r[3] + pz * b.r[6] + b.t[0]);
        oy += w * (px * b.r[1] + py * b.r[4] + pz * b.r[7] + b.t[1]);
        oz += w * (px * b.r[2] + py * b.r[5] + pz * b.r[8] + b.t[2]);
        onx += w * (nx * b.r[0] + ny * b.r[3] + nz * b.r[6]);
        ony += w * (nx * b.r[1] + ny * b.r[4] + nz * b.r[7]);
        onz += w * (nx * b.r[2] + ny * b.r[5] + nz * b.r[8]);
      }
      if (w_sum <= 1e-4f) {
        const world::PgeoUnpackedBone& b = palette[std::min<uint32_t>(v.bone_indices[0], bone_count - 1u)];
        ox = px * b.r[0] + py * b.r[3] + pz * b.r[6] + b.t[0];
        oy = px * b.r[1] + py * b.r[4] + pz * b.r[7] + b.t[1];
        oz = px * b.r[2] + py * b.r[5] + pz * b.r[8] + b.t[2];
        onx = nx * b.r[0] + ny * b.r[3] + nz * b.r[6];
        ony = nx * b.r[1] + ny * b.r[4] + nz * b.r[7];
        onz = nx * b.r[2] + ny * b.r[5] + nz * b.r[8];
      } else if (std::fabs(w_sum - 1.0f) > 0.02f) {
        const float inv_w = 1.0f / w_sum;
        ox *= inv_w, oy *= inv_w, oz *= inv_w;
      }
    }

    const float nl2 = onx * onx + ony * ony + onz * onz;
    if (nl2 > 1e-10f) {
      const float inv_n = 1.0f / std::sqrt(nl2);
      onx *= inv_n, ony *= inv_n, onz *= inv_n;
    } else {
      onx = 0.0f, ony = 1.0f, onz = 0.0f;
    }

    min_x = std::min(min_x, ox), max_x = std::max(max_x, ox);
    min_y = std::min(min_y, oy), max_y = std::max(max_y, oy);
    min_z = std::min(min_z, oz), max_z = std::max(max_z, oz);

    WorldVertex o{};
    o.position[0] = ox, o.position[1] = oy, o.position[2] = oz;
    o.normal[0] = fast_snorm8(onx), o.normal[1] = fast_snorm8(ony), o.normal[2] = fast_snorm8(onz);
    o.uv0[0] = v.uv[0], o.uv0[1] = v.uv[1];
    o.colour[0] = o.colour[1] = o.colour[2] = o.colour[3] = 255u;
    dst[vi] = o;
  }

  out_center[0] = 0.5f * (min_x + max_x);
  out_center[1] = 0.5f * (min_y + max_y);
  out_center[2] = 0.5f * (min_z + max_z);
  const float hx = 0.5f * (max_x - min_x);
  const float hy = 0.5f * (max_y - min_y);
  const float hz = 0.5f * (max_z - min_z);
  out_radius = std::sqrt(hx * hx + hy * hy + hz * hz) + 0.5f;
  return true;
}

}  // namespace

BatchScope::BatchScope(const Showroom* owner) {
  if (!owner) return;
  prev_owner_ = tl_batch_owner;
  prev_state_ = tl_batch_state;
  if (tl_batch_owner != owner) {
    g_mu.lock();
    locked_ = true;
    tl_batch_owner = owner;
    tl_batch_state = &g_states[owner];
  }
}

BatchScope::~BatchScope() {
  if (locked_) {
    tl_batch_owner = prev_owner_;
    tl_batch_state = static_cast<OwnerState*>(prev_state_);
    g_mu.unlock();
  }
}

VkBuffer upload(const Showroom* owner, VmaAllocator allocator, uint64_t instance_id, uint32_t submesh_index,
                const world::AnimatedPgeoSubmesh& sm, const void* skin_bones, uint16_t bone_count, uint32_t frame_slot,
                float* out_bounds_radius, float out_bounds_center[3]) {
  if (!owner || !allocator || instance_id == 0u || sm.vertices.empty()) {
    g_skipped_unskinned.fetch_add(1u, std::memory_order_relaxed);
    return VK_NULL_HANDLE;
  }
  const uint32_t drain_slot = frame_slot % kSlots;
  const bool in_batch = (tl_batch_owner == owner && tl_batch_state != nullptr);
  std::unique_lock<std::mutex> lock(g_mu, std::defer_lock);
  if (!in_batch) lock.lock();
  OwnerState& owner_state = in_batch ? *tl_batch_state : g_states[owner];
  if (owner_state.last_drained_slot != drain_slot) {
    for (auto& old_sb : owner_state.retired[drain_slot]) {
      if (old_sb.buffer != VK_NULL_HANDLE) vmaDestroyBuffer(allocator, old_sb.buffer, old_sb.allocation);
    }
    owner_state.retired[drain_slot].clear();
    owner_state.last_drained_slot = drain_slot;
  }

  const SkinnedMeshKey key{instance_id, submesh_index};
  SkinnedMeshRing& ring = owner_state.rings[key];
  if (!skin_bones || bone_count == 0u || bone_count > kMaxSkinnedPgeoBones) {
    // Hold last valid animated vertex buffer across brief (<=4 frame) cutscene transitions;
    // never fall back to static T-pose mesh.
    if (ring.has_any && ring.missing_hold_frames < 4u) {
      ++ring.missing_hold_frames;
      if (out_bounds_radius) *out_bounds_radius = ring.last_radius;
      if (out_bounds_center) std::memcpy(out_bounds_center, ring.last_center, sizeof(ring.last_center));
      return ring.slots[ring.last_slot].buffer;
    }
    g_skipped_unskinned.fetch_add(1u, std::memory_order_relaxed);
    return VK_NULL_HANDLE;
  }

  ring.missing_hold_frames = 0u;
  const auto* bones = static_cast<const world::PgeoBone32*>(skin_bones);
  const uint64_t bones_hash = hash_bones_palette(bones, uint32_t(bone_count));
  const VkDeviceSize bytes = VkDeviceSize(sm.vertices.size()) * sizeof(WorldVertex);
  if (ring.has_any && ring.last_bones_hash == bones_hash && ring.last_bone_count == bone_count &&
      ring.last_vert_count == sm.vertices.size()) {
    if (out_bounds_radius) *out_bounds_radius = ring.last_radius;
    if (out_bounds_center) std::memcpy(out_bounds_center, ring.last_center, sizeof(ring.last_center));
    return ring.slots[ring.last_slot].buffer;
  }

  const uint32_t slot = ring.write_cursor;
  ring.write_cursor = (ring.write_cursor + 1u) % kSlots;
  SlotBuf& sb = ring.slots[slot];
  if (sb.cap < bytes) {
    if (sb.buffer != VK_NULL_HANDLE) owner_state.retired[drain_slot].push_back(sb);
    sb = {};
    if (!create_mapped_host_vb(allocator, bytes, sb)) return VK_NULL_HANDLE;
  }
  const auto& pal = get_unpacked_palette(bones, bone_count, bones_hash);
  float center[3]{0.0f, 0.0f, 0.0f};
  float radius = 1.0f;
  if (!skin_and_pack_direct(sm, pal.bones.data(), uint32_t(bone_count), static_cast<WorldVertex*>(sb.mapped), center,
                            radius)) {
    return ring.has_any ? ring.slots[ring.last_slot].buffer : VK_NULL_HANDLE;
  }
  sb.valid = true;
  ring.last_slot = slot;
  ring.has_any = true;
  ring.last_bones_hash = bones_hash;
  ring.last_bone_count = bone_count;
  ring.last_vert_count = sm.vertices.size();
  std::memcpy(ring.last_center, center, sizeof(center));
  ring.last_radius = radius;
  if (out_bounds_radius) *out_bounds_radius = radius;
  if (out_bounds_center) std::memcpy(out_bounds_center, center, sizeof(center));
  return sb.buffer;
}

uint64_t skipped_unskinned_count() noexcept {
  return g_skipped_unskinned.load(std::memory_order_relaxed);
}

void shutdown(const Showroom* owner, VmaAllocator allocator) {
  std::lock_guard<std::mutex> lock(g_mu);
  const auto oit = g_states.find(owner);
  if (oit == g_states.end()) return;
  for (auto& [_, ring] : oit->second.rings) {
    for (auto& sb : ring.slots) {
      if (sb.buffer != VK_NULL_HANDLE && allocator) vmaDestroyBuffer(allocator, sb.buffer, sb.allocation);
    }
  }
  for (auto& q : oit->second.retired) {
    for (auto& sb : q) {
      if (sb.buffer != VK_NULL_HANDLE && allocator) vmaDestroyBuffer(allocator, sb.buffer, sb.allocation);
    }
  }
  g_states.erase(oit);
}

}  // namespace carview::showroom_skinned_pgeo
