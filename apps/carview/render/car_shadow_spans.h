#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace carview {

#ifdef VK_VERSION_1_0
// Uploads a car's vertex and index buffers in a single staged GPU submission (zero dual-fence hitch).
template <typename CreateBufFn, typename DestroyBufFn, typename SubmitOnceFn, typename AllocT, typename BufferT,
          typename UsageT>
inline bool upload_car_vb_ib_single_submit(CreateBufFn&& create_buf, DestroyBufFn&& destroy_buf,
                                           SubmitOnceFn&& submit_once, AllocT allocator, const void* vb_data,
                                           uint64_t vb_sz, const void* ib_data, uint64_t ib_sz, UsageT rt_geom_flags,
                                           BufferT& out_vb, BufferT& out_ib) {
  if (vb_sz == 0 || ib_sz == 0) return false;
  const uint64_t ib_off = (vb_sz + 15u) & ~uint64_t(15u);
  const uint64_t total = ib_off + ib_sz;
  BufferT stage{};
  if (!create_buf(total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stage)) {
    return false;
  }
  void* mapped = nullptr;
  bool ok = (vmaMapMemory(allocator, stage.allocation, &mapped) == VK_SUCCESS);
  if (ok) {
    std::memcpy(mapped, vb_data, size_t(vb_sz));
    std::memcpy(static_cast<uint8_t*>(mapped) + ib_off, ib_data, size_t(ib_sz));
    vmaUnmapMemory(allocator, stage.allocation);
    ok = create_buf(vb_sz, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | rt_geom_flags,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out_vb) &&
         create_buf(ib_sz, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | rt_geom_flags,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out_ib) &&
         submit_once([&](VkCommandBuffer cmd) {
           VkBufferCopy cv{0, 0, vb_sz};
           VkBufferCopy ci{ib_off, 0, ib_sz};
           vkCmdCopyBuffer(cmd, stage.buffer, out_vb.buffer, 1, &cv);
           vkCmdCopyBuffer(cmd, stage.buffer, out_ib.buffer, 1, &ci);
         });
  }
  destroy_buf(stage);
  if (!ok) {
    destroy_buf(out_vb);
    destroy_buf(out_ib);
  }
  return ok;
}
#endif

// Rebuilds the contiguous rigid-body shadow index span and per-wheel / animated-part
// shadow slice list from the active car draw list (`far_draws` if non-empty else `draws`).
// Must run before uploading `indices` to GPU on both initial upload and hot-swap car reload
// (`reload_car` / `reload_car_from_bakes`), otherwise `shadow_body_count_` stays pinned to
// the 3-index bootstrap placeholder triangle and the player car casts zero CSM shadow.
template <typename DrawT, typename SliceT>
void rebuild_car_shadow_spans(const std::vector<DrawT>& ssrc, std::vector<uint32_t>& indices, bool guest,
                              bool have_drive_lod1, bool skip_interior_class, uint32_t& shadow_body_first,
                              uint32_t& shadow_body_count, float shadow_body_model[16],
                              std::vector<SliceT>& shadow_wheel_slices) {
  shadow_body_first = uint32_t(indices.size());
  shadow_body_count = 0u;
  shadow_wheel_slices.clear();

  bool have_body_m = false;
  auto is_shadow_caster = [&](const DrawT& d) -> bool {
    if (d.glass || d.detached || d.is_blur_rim || d.cockpit_role >= 0) return false;
    if (d.lod_group == 4u || (!guest && have_drive_lod1 && (d.lod_group == 1u || d.lod_group == 3u))) return false;
    const uint32_t kl = uint32_t(d.push.params[0] + 0.5f);
    if (kl == 5u || kl == 8u) return false;  // kGauge, kCaliper
    if (skip_interior_class && kl == 4u) return false;
    return true;
  };

  for (uint32_t di = 0u; di < uint32_t(ssrc.size()); ++di) {
    const auto& d = ssrc[di];
    if (!is_shadow_caster(d)) continue;
    const bool rigid_body = (d.wheel < 0) && (guest || d.anim_part == 0);
    if (rigid_body && (!have_body_m || std::memcmp(d.push.model, shadow_body_model, 16u * sizeof(float)) == 0)) {
      if (!have_body_m) {
        std::memcpy(shadow_body_model, d.push.model, 16u * sizeof(float));
        have_body_m = true;
      }
      const uint32_t base_v = uint32_t(d.vertex_offset);
      const size_t src_end = size_t(d.first_index) + size_t(d.index_count);
      if (src_end <= indices.size()) {
        indices.reserve(indices.size() + d.index_count);
        for (uint32_t k = 0u; k < d.index_count; ++k) {
          indices.push_back(indices[d.first_index + k] + base_v);
        }
      }
    }
  }
  shadow_body_count = uint32_t(indices.size()) - shadow_body_first;

  for (uint32_t di = 0u; di < uint32_t(ssrc.size()); ++di) {
    const auto& d = ssrc[di];
    if (!is_shadow_caster(d)) continue;
    const bool rigid_body = (d.wheel < 0) && (guest || d.anim_part == 0);
    const bool in_merged_body = (shadow_body_count > 0u) && rigid_body &&
                                (std::memcmp(d.push.model, shadow_body_model, 16u * sizeof(float)) == 0);
    if (!in_merged_body) {
      shadow_wheel_slices.push_back(SliceT{d.first_index, d.index_count, d.vertex_offset, di});
    }
  }
}

}  // namespace carview
