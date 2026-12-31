// Side-table caches for ShiftFixedFuncUiExecutor: VkPipelineCache plumbing, per-slot dynamic-UBO
// descriptor set caching, zero-alloc raw .xds texture lookup, bounded text-mesh caching, and
// pre-uploaded inline RGBA command tracking.
#pragma once

#include <volk.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "render/ui4_ff_vfont_gpu.h"
#include "render/ui4_xds_async_decoder.h"
#include "shift/forzatech_ui4_stream_wire.h"

namespace carview {

class ShiftFixedFuncUiExecutor;

namespace ui4_ff_exec_cache {

#ifdef __ANDROID__
inline constexpr size_t kMinDynamicBufCapacity = 512u * 1024u;
#else
inline constexpr size_t kMinDynamicBufCapacity = 2u * 1024u * 1024u;
#endif

struct RawXdsHit {
  VkImageView view = VK_NULL_HANDLE;
  bool is_srgb = false;
  bool missing = false;
};

void set_pipeline_cache(const ShiftFixedFuncUiExecutor* owner, VkPipelineCache cache);
VkPipelineCache pipeline_cache(const ShiftFixedFuncUiExecutor* owner);

void reset_slot_descriptors(const ShiftFixedFuncUiExecutor* owner, uint32_t slot);
VkDescriptorSet find_ff_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo,
                             const std::array<VkImageView, 3>& views, uint8_t repeat_mask);
void store_ff_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo,
                   const std::array<VkImageView, 3>& views, uint8_t repeat_mask, VkDescriptorSet set);

VkDescriptorSet find_ov_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo, VkImageView view);
void store_ov_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo, VkImageView view,
                   VkDescriptorSet set);

VkDescriptorSet find_samp_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkSampler sampler,
                               VkImageView view);
void store_samp_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkSampler sampler, VkImageView view,
                     VkDescriptorSet set);

bool find_raw_xds(const ShiftFixedFuncUiExecutor* owner, std::string_view raw_path, RawXdsHit& out);
void store_raw_xds(const ShiftFixedFuncUiExecutor* owner, std::string_view raw_path, VkImageView view, bool is_srgb,
                   bool missing);
void clear_raw_xds(const ShiftFixedFuncUiExecutor* owner);

// Returns pointer to cached Ui4VFontMeshBuild (building & inserting on miss); returns nullptr only
// when font resolution fails (matching Ui4VFontGpuCache::build_text_mesh false return).
const Ui4VFontMeshBuild* get_or_build_text_mesh(const ShiftFixedFuncUiExecutor* owner, Ui4VFontGpuCache& vfont_cache,
                                                uint64_t font_gen, const ShiftUi4CmdDrawText& cmd,
                                                std::string_view font_name, std::span<const uint16_t> utf16,
                                                bool gamma2_encode, bool y_up, bool fm3_text_origin);
void clear_text_meshes(const ShiftFixedFuncUiExecutor* owner);

void clear_preuploaded_uploads(const ShiftFixedFuncUiExecutor* owner);
void mark_preuploaded_upload(const ShiftFixedFuncUiExecutor* owner, uint32_t cmd_index);
bool is_preuploaded_upload(const ShiftFixedFuncUiExecutor* owner, uint32_t cmd_index);

void set_async_xds_enabled(const ShiftFixedFuncUiExecutor* owner, bool enabled,
                           const shift::vfs::VirtualFileSystem* vfs, const Ui4AssetCodecs& codecs, bool bc_supported);
bool is_async_xds_enabled(const ShiftFixedFuncUiExecutor* owner);
void sync_async_xds_source(const ShiftFixedFuncUiExecutor* owner, const shift::vfs::VirtualFileSystem* vfs,
                           const Ui4AssetCodecs& codecs, bool bc_supported);
void stop_async_xds(const ShiftFixedFuncUiExecutor* owner);
void enqueue_async_xds(const ShiftFixedFuncUiExecutor* owner, std::string_view norm_path, std::string_view raw_path);
bool is_async_xds_pending(const ShiftFixedFuncUiExecutor* owner, std::string_view norm_path);
void drain_async_xds(const ShiftFixedFuncUiExecutor* owner, size_t max_count, size_t max_bytes,
                     std::vector<Ui4DecodedXdsResult>& out);

// Diagnostic counters for regression tests.
uint64_t desc_cache_hits(const ShiftFixedFuncUiExecutor* owner);
uint64_t text_cache_hits(const ShiftFixedFuncUiExecutor* owner);
uint64_t raw_xds_cache_hits(const ShiftFixedFuncUiExecutor* owner);
uint64_t async_xds_enqueued_count(const ShiftFixedFuncUiExecutor* owner);
uint64_t async_xds_drained_count(const ShiftFixedFuncUiExecutor* owner);

void erase_owner(const ShiftFixedFuncUiExecutor* owner);

}  // namespace ui4_ff_exec_cache
}  // namespace carview
