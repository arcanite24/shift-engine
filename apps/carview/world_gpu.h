// The GPU-driven world (Slice 11): the scenery's draws live in persistent
// vertex and index arenas, their textures in one bindless array, and a
// compute pass culls the table of draws + hardware-instanced tree sprites
// against frustum, LOD band, and reprojected Hi-Z depth into indirect draws.
#pragma once

#include <volk.h>

#include <array>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "render/world_pvs_gpu.h"
#include "renderer.h"
#include "world_gpu_logic.h"

namespace carview {

class WorldGpu {
 public:
#ifdef __ANDROID__
  static constexpr uint32_t kMaxTextures = 4096;
  static constexpr uint32_t kMaxPerBatch = 8192;  // indirect commands per batch
#else
  static constexpr uint32_t kMaxTextures = 8192;
  static constexpr uint32_t kMaxPerBatch = 32768;  // indirect commands per batch (dense foothills)
#endif
  static constexpr uint32_t kMaxTreeTemplates = kMaxTextures;  // at most one template row per bindless texture
  static constexpr uint32_t kMaxTableRows =
      gpuworld::kBatchCount * kMaxPerBatch + kMaxTreeTemplates;  // 32768 world draws + tree templates
  static constexpr uint32_t kMaxTrees = 131072;                  // max hardware-instanced tree sprites
  static constexpr uint32_t kHizWidth = 512;
  static constexpr uint32_t kHizHeight = 256;
  static constexpr uint32_t kHizMips = 10;  // 512x256 down to 1x1
  static constexpr uint32_t kDefaultWhite = 0, kDefaultBlack = 1, kDefaultFlatNormal = 2;

  explicit WorldGpu(Renderer& r) : r_(r) {}
  WorldGpu(const WorldGpu&) = delete;
  WorldGpu& operator=(const WorldGpu&) = delete;
  ~WorldGpu();

  struct Setup {
    VkDescriptorSetLayout frame_layout = VK_NULL_HANDLE;  // set 0, as the world's other pipelines use
    VkSampler sampler = VK_NULL_HANDLE;                   // the world's texture sampler
    VkImageView white = VK_NULL_HANDLE, black = VK_NULL_HANDLE, flat_normal = VK_NULL_HANDLE;
    // The arenas' size in vertices (48 bytes each) and indices.
    uint32_t vertex_capacity = 0, index_capacity = 0;
    // Retire: run once the frames submitted so far are done (Showroom::retire).
    std::function<void(std::function<void()>)> retire;
  };
  bool init(const Setup& setup, std::string& error);
  bool ready() const { return ready_; }

  // ---- the arenas (device-local, one buffer each) ----
  VkBuffer vertex_buffer() const { return vertices_.buffer; }
  VkBuffer index_buffer() const { return indices_.buffer; }
  VkDescriptorSetLayout bindless_layout() const { return bindless_layout_; }
  VkDescriptorSet bindless_set() const { return bindless_set_; }
  VkPipelineLayout pipeline_layout() const { return layout_; }
  bool has_active_indirect() const {
    return ready_ && active_gen_ >= 0 && slots_[recorded_slot_].used && table_gens_[size_t(active_gen_)].rows > 0u;
  }
  VkDescriptorSet active_table_set() const {
    return (active_gen_ >= 0) ? table_gens_[size_t(active_gen_)].set : VK_NULL_HANDLE;
  }
  VkDescriptorSet active_vis_set() const { return slots_[recorded_slot_].vis_set; }
  VkBuffer active_commands_buffer() const { return slots_[recorded_slot_].commands.buffer; }
  VkBuffer active_counts_buffer() const { return slots_[recorded_slot_].counts.buffer; }
  uint32_t active_batch_cap(uint32_t batch) const {
    if (active_gen_ < 0 || batch >= gpuworld::kBatchCount) return 0u;
    return std::min(table_gens_[size_t(active_gen_)].batch_rows[batch], kMaxPerBatch);
  }
  gpuworld::ResidentSet& resident() { return resident_; }
  struct Copy {
    VkDeviceSize src, dst, size;
  };
  void record_copies(VkCommandBuffer cmd, VkBuffer staged_vertices, const std::vector<Copy>& vertex_copies,
                     VkBuffer staged_indices, const std::vector<Copy>& index_copies);
  // Per-instance smashable prop hiding/restoration directly on the resident index arena
  // (flushed before env/mirror/world passes so reflections and main view never lag 1 frame).
  void queue_index_zero(uint32_t first_index, uint32_t count);
  void queue_index_restore(uint32_t first_index, std::vector<uint32_t> indices);
  void flush_index_patches(VkCommandBuffer cmd);

  // ---- bindless textures ----
  uint32_t texture_slot(uint32_t record) const;
  bool has_texture(uint32_t record) const;
  void snapshot_texture_slots(std::unordered_map<uint32_t, uint32_t>& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    out = texture_slots_;
  }
  uint32_t add_texture(uint32_t record, VkImageView view);
  void begin_texture_batch();
  void flush_texture_batch();
  bool update_texture(uint32_t record, VkImageView view);
  void remove_texture(uint32_t record);
  void reclaim_retired_slots();
  size_t texture_count() const { return texture_slots_.size(); }

  // ---- the table of draws and hardware-instanced tree sprites ----
  bool set_table(const std::vector<gpuworld::DrawGpu>& rows, std::string& error,
                 const std::vector<gpuworld::TreeInstanceGpu>& trees = {}, uint64_t trees_content_gen = 0u);
  void set_pvs_lods(const std::vector<DrawPvsLodGpu>& lods);
  uint32_t table_rows() const { return active_gen_ >= 0 ? table_gens_[size_t(active_gen_)].rows : 0u; }
  uint32_t tree_count() const { return active_gen_ >= 0 ? table_gens_[size_t(active_gen_)].trees_count : 0u; }

  // ---- per frame ----
  void record_cull(VkCommandBuffer cmd, const gpuworld::CullView& view);
  struct DrawParams {
    VkDescriptorSet frame_set = VK_NULL_HANDLE;
    float model[16];
    float sun[3];
    float up[4];        // xyz, w exposure
    float swap = 2.0f;  // the incoming draws' fade progress (2: none)
    float bias_sign = 1.0f;
    float decal_bias_constant = 64.0f, decal_bias_slope = 1.0f;
    bool depth_prepass = false;
    bool day_only = false;
    float time_sec = 0.0f;
    float wind_speed = 1.45f;
    float wind_amplitude = 0.20f;
  };
  void record_z_prepass(VkCommandBuffer cmd, const DrawParams& p);
  void record_draw(VkCommandBuffer cmd, const DrawParams& p);
  void record_hiz(VkCommandBuffer cmd, VkImageView depth_view, uint32_t depth_w, uint32_t depth_h, bool reverse_z);
  void invalidate_hiz() { hiz_valid_ = false; }
  bool hiz_valid() const { return hiz_valid_; }
  // Live-rebuilds graphics/compute pipelines (e.g. after Renderer::set_msaa()).
  bool rebuild_pipelines(std::string& error);
  // Live-updates the shared bindless sampler (e.g. after AF / mip-bias / max_lod change; caller must wait_idle first).
  void set_sampler(VkSampler sampler);
  void rebuild_clamp_sampler();
  // Updates world LOD fade bands (lod0, band, edge_start, edge_end, prop_reach) for GPU cull parity.
  void set_world_fade(float lod0, float band, float edge_start, float edge_end, float prop_reach = 40.0f);

  uint32_t last_tested() const { return last_tested_; }
  uint32_t last_drawn() const { return last_drawn_; }
  uint32_t last_hiz_culled() const { return last_hiz_culled_; }
  uint32_t last_trees_drawn() const { return last_trees_drawn_; }
  uint32_t resident_draws() const { return uint32_t(resident_.count()); }
  VkImageView hiz_image_view() const { return hiz_valid_ ? hiz_image_.view : VK_NULL_HANDLE; }
  VkImageView hiz_raw_view() const { return hiz_image_.view; }
  VkDeviceSize arena_bytes() const;

 private:
  bool create_pipelines(std::string& error);
  bool create_buffers(std::string& error);
  bool create_hiz(std::string& error);

  struct Generation {
    Renderer::Buffer table;
    Renderer::Buffer trees;
    Renderer::Buffer table_staging;
    Renderer::Buffer trees_staging;
    void* table_staging_mapped = nullptr;
    void* trees_staging_mapped = nullptr;
    VkDeviceSize table_cap = 0;
    VkDeviceSize trees_cap = 0;
    VkDeviceSize table_bytes = 0;
    VkDeviceSize trees_bytes = 0;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkBuffer bound_table = VK_NULL_HANDLE;
    VkBuffer bound_trees = VK_NULL_HANDLE;
    uint64_t table_buf_gen = 0, trees_buf_gen = 0;
    uint64_t bound_table_gen = 0, bound_trees_gen = 0;
    uint64_t trees_content_gen = 0;
    uint32_t rows = 0;
    uint32_t trees_count = 0;
    std::array<uint32_t, gpuworld::kBatchCount> batch_rows{};
    bool pending_upload = false;
    uint64_t retired_after_frame = 0;
  };
  void destroy_generation(Generation& g, bool lock_mutex = true);
  struct SlotBuffers {
    Renderer::Buffer commands, counts, stats, cull_ubo, tree_cull_ubo;
    Renderer::Buffer tree_vis, tree_cmd, tree_stats;
    void* stats_mapped = nullptr;
    void* tree_stats_mapped = nullptr;
    VkDescriptorPool pool = VK_NULL_HANDLE;          // persistent per-slot sets (zero per-frame reset/alloc)
    VkDescriptorSet cull_draw_set = VK_NULL_HANDLE;  // world_cull.comp descriptor set
    VkDescriptorSet cull_tree_set = VK_NULL_HANDLE;  // tree_cull.comp descriptor set
    std::array<VkDescriptorSet, 2> hiz_sets{};       // persistent 2-pass LDS SPD Hi-Z descriptor sets (mips 0..4, 5..9)
    VkBuffer bound_table_buf = VK_NULL_HANDLE;
    VkBuffer bound_trees_buf = VK_NULL_HANDLE;
    VkBuffer bound_pvs_lod_buf = VK_NULL_HANDLE;
    uint64_t bound_table_gen = 0, bound_trees_gen = 0, bound_pvs_lod_gen = 0;
    VkImageView bound_hiz_depth = VK_NULL_HANDLE;
    uint32_t bound_hiz_target_gen = 0;
    VkDescriptorSet vis_set = VK_NULL_HANDLE;  // set 3 (tree visible_indices)
    bool used = false;
  };

  Renderer& r_;
  Setup setup_;
  bool ready_ = false;
  Renderer::Buffer vertices_, indices_, empty_ssbo_;
  WorldPvsLodGpuBuffer pvs_lod_buf_;
  uint64_t next_buf_gen_ = 1;
  gpuworld::ResidentSet resident_;
  VkDescriptorSetLayout bindless_layout_ = VK_NULL_HANDLE, table_layout_ = VK_NULL_HANDLE, vis_layout_ = VK_NULL_HANDLE,
                        cull_layout_ = VK_NULL_HANDLE, hiz_set_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool bindless_pool_ = VK_NULL_HANDLE, table_pool_ = VK_NULL_HANDLE, vis_pool_ = VK_NULL_HANDLE;
  VkDescriptorSet bindless_set_ = VK_NULL_HANDLE;
  std::unordered_map<uint32_t, uint32_t> texture_slots_;
  static constexpr size_t kSlotBitWords = (kMaxTextures + 63u) / 64u;
  std::array<uint64_t, kSlotBitWords> active_table_slots_{};
  bool slot_active(uint32_t s) const {
    return s < kMaxTextures && ((active_table_slots_[s >> 6u] >> (s & 63u)) & 1ull) != 0ull;
  }
  std::vector<uint32_t> held_evicted_slots_;
  std::vector<std::pair<uint64_t, uint32_t>> retiring_slots_;
  std::vector<uint32_t> free_slots_;
  struct PendingTexWrite {
    uint32_t slot = 0u;
    VkImageView view = VK_NULL_HANDLE;
  };
  struct RetiredTableBuf {
    uint64_t retire_after_frame = 0u;
    Renderer::Buffer device_buf{};
    Renderer::Buffer staging_buf{};
    void* staging_mapped = nullptr;
  };
  std::vector<PendingTexWrite> pending_tex_writes_;
  std::vector<RetiredTableBuf> retired_table_bufs_;
  bool batching_tex_writes_ = false;
  uint32_t next_slot_ = 3;
  void reclaim_retired_slots_locked();
  VkPipelineLayout layout_ = VK_NULL_HANDLE, cull_pipeline_layout_ = VK_NULL_HANDLE,
                   hiz_pipeline_layout_ = VK_NULL_HANDLE;
  VkPipeline opaque_ = VK_NULL_HANDLE, opaque_after_z_ = VK_NULL_HANDLE, opaque_dither_ = VK_NULL_HANDLE,
             z_prepass_ = VK_NULL_HANDLE, coverage_ = VK_NULL_HANDLE, tree_coverage_ = VK_NULL_HANDLE,
             opaque_day_ = VK_NULL_HANDLE, opaque_after_z_day_ = VK_NULL_HANDLE, opaque_dither_day_ = VK_NULL_HANDLE,
             coverage_day_ = VK_NULL_HANDLE, tree_coverage_day_ = VK_NULL_HANDLE, cull_ = VK_NULL_HANDLE,
             tree_cull_ = VK_NULL_HANDLE, hiz_gen_ = VK_NULL_HANDLE;
  Renderer::Image hiz_image_;
  std::array<VkImageView, kHizMips> hiz_mip_views_{};
  VkSampler hiz_sampler_ = VK_NULL_HANDLE;
  VkSampler clamp_sampler_ = VK_NULL_HANDLE;
  float world_fade_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  float prop_reach_ = 40.0f;
  bool has_world_fade_ = false;
  bool hiz_valid_ = false;
  uint32_t hiz_target_gen_ = 0;
  std::vector<Generation> table_gens_;
  int active_gen_ = -1;
  SlotBuffers slots_[Renderer::kFramesInFlight];
  uint32_t last_tested_ = 0, last_drawn_ = 0, last_hiz_culled_ = 0, last_trees_drawn_ = 0;
  uint32_t recorded_slot_ = 0;
  struct IndexPatch {
    uint32_t first_index = 0;
    uint32_t count = 0;
    std::vector<uint32_t> data;  // empty => zero fill (hide); non-empty => restore original indices (Rewind)
  };
  std::vector<IndexPatch> pending_index_patches_;
  mutable std::mutex mutex_;
};

}  // namespace carview
