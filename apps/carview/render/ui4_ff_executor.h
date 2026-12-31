// Shared Vulkan 1.3 Fixed-Function UI4 Command Stream Executor (Wave P2-1: FH1/FH2 + FM3).
#pragma once

#include <volk.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "render/ui4_ff_vfont_gpu.h"
#include "render/ui4_rtt_pass.h"
#include "shift/forzatech_ui4_stream_wire.h"

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace shift::vfs {
class StreamingZipArchive;
class VirtualFileSystem;
}  // namespace shift::vfs

namespace carview {

struct Ui4FfExecStats {
  uint32_t passes_executed = 0;
  uint32_t rtt_passes = 0;
  uint32_t ff_mesh_draws = 0;
  uint32_t overlay_draws = 0;
  uint32_t text_draws = 0;
  uint32_t custom_map_draws = 0;
  uint32_t custom_movie_draws = 0;
  uint32_t custom_present_draws = 0;
  uint32_t unresolved_textures = 0;
  uint32_t unresolved_fonts = 0;
  uint32_t invalid_records = 0;
  uint32_t depth_clears = 0;
  float prep_ms = 0.0f, pso_ms = 0.0f, map_ms = 0.0f, draw_ms = 0.0f;
};

struct Ui4FfCustomCallbacks {
  std::function<void(VkCommandBuffer, const ShiftUi4CmdCustomMap&, uint32_t, uint32_t)> on_map;
  std::function<void(VkCommandBuffer, const ShiftUi4CmdCustomMovie&, uint32_t, uint32_t)> on_movie;
  std::function<void(VkCommandBuffer, const ShiftUi4CmdCustomPresent&, uint32_t, uint32_t)> on_present;
  std::function<void(VkCommandBuffer, const ShiftUi4CmdCustomMap&, const ShiftUi4CustomMapExt*, uint32_t, uint32_t)>
      on_map_ext;
  std::function<void(VkCommandBuffer, const ShiftUi4CmdCustomMovie&, const ShiftUi4CustomMovieExt*,
                     const ShiftUi4CustomMovieSyncExt*, uint32_t, uint32_t)>
      on_movie_ext;
  std::function<void(VkCommandBuffer, const ShiftUi4CmdCustomPresent&, const ShiftUi4CustomPresentExt*, uint32_t,
                     uint32_t)>
      on_present_ext;
};

struct Ui4QueueLockHooks {
  void* user = nullptr;
  void (*lock)(void* user, uint32_t queue_index) = nullptr;
  void (*unlock)(void* user, uint32_t queue_index) = nullptr;
};

struct Ui4FfPipelineKey {
  uint32_t kind = 0;  // 0=FF, 1=Overlay, 2=VFont
  VkFormat color_format = VK_FORMAT_R8G8B8A8_UNORM;
  VkFormat ds_format = VK_FORMAT_UNDEFINED;
  uint8_t blend_enable = 0;
  uint8_t src_blend = 6;  // X360 D3DBLEND_SRCALPHA
  uint8_t dst_blend = 7;  // X360 D3DBLEND_INVSRCALPHA
  uint8_t blend_op = 1;   // D3DBLENDOP_ADD
  uint8_t cull_mode = 1;  // D3DCULL_NONE
  uint8_t z_enable = 0;
  uint8_t z_write = 0;
  uint8_t z_func = 4;  // D3DCMP_LESSEQUAL
  uint8_t stencil_enable = 0;
  uint8_t stencil_func = 8;
  uint8_t stencil_pass = 1;
  uint8_t topology = 4;  // SHIFT_UI4_PRIM_TRIANGLELIST
  uint8_t has_depth_att = 0;
  uint8_t sample_count = 1;  // 1 (FH1/FH2/RTT) or 2 (FM3 2x MSAA main pass)
  bool operator==(const Ui4FfPipelineKey&) const = default;
};

struct Ui4FfPipelineKeyHash {
  size_t operator()(const Ui4FfPipelineKey& k) const;
};

class ShiftFixedFuncUiExecutor {
 public:
  static constexpr uint32_t kFrameSlots = 8u;
  static constexpr uint32_t kOracleSlot = kFrameSlots;
  static constexpr uint32_t kTotalSlots = kFrameSlots + 1u;

  ShiftFixedFuncUiExecutor();
  ~ShiftFixedFuncUiExecutor();
  ShiftFixedFuncUiExecutor(const ShiftFixedFuncUiExecutor&) = delete;
  ShiftFixedFuncUiExecutor& operator=(const ShiftFixedFuncUiExecutor&) = delete;
  bool init(VkDevice device, VkPhysicalDevice phys, VmaAllocator_T* allocator, VkQueue queue, uint32_t queue_family,
            VkFormat default_color_format, std::string& error, std::mutex* queue_mutex = nullptr);
  void shutdown();
  bool is_initialized() const { return initialized_; }
  void set_vfs(const shift::vfs::VirtualFileSystem* vfs);
  void set_asset_codecs(Ui4AssetCodecs codecs);
  void set_queue_lock_hooks(Ui4QueueLockHooks hooks) { queue_hooks_ = hooks; }
  void set_pipeline_cache(VkPipelineCache cache);
  void set_async_xds_decode(bool enable);
  void prewarm_common_pipelines(VkFormat main_color_format);
  void set_fm4_alpha_sq(bool enable) { fm4_alpha_sq_ = enable; }
  bool fm4_alpha_sq() const { return fm4_alpha_sq_; }
  void set_vfont_straight_grad_clamp(bool enable) { vfont_straight_grad_clamp_ = enable; }
  bool vfont_straight_grad_clamp() const { return vfont_straight_grad_clamp_; }
  void set_inline_custom_map_quad(VkImageView view, float x, float y, float w, float h, float alpha = 1.0f);
  void set_custom_callbacks(Ui4FfCustomCallbacks cbs) { custom_cbs_ = std::move(cbs); }
  Ui4VFontGpuCache& vfont_cache() { return vfont_cache_; }
  const Ui4FfExecStats& last_stats() const { return stats_; }
  uint64_t oneshot_submit_count() const { return oneshot_submits_; }
  uint64_t inband_rgba_upload_count() const { return inband_rgba_uploads_; }
  size_t retired_texture_count() const;

  // Registers an external VkImageView (RTT presentation, livery, thumbnail, movie, map) for ShiftUi4TextureRef.
  void register_external_texture(uint64_t stable_id, VkImageView view);
  void unregister_external_texture(uint64_t stable_id);
  bool register_raw_rgba_texture(uint64_t stable_id, uint32_t width, uint32_t height, std::span<const uint8_t> rgba);
  bool upload_external_rgba(uint64_t stable_id, uint32_t width, uint32_t height, std::span<const uint8_t> rgba,
                            VkImageView* out_view = nullptr);
  bool upload_external_rgba_cmd(VkCommandBuffer cmd, uint64_t stable_id, uint32_t width, uint32_t height,
                                std::span<const uint8_t> rgba, VkImageView* out_view = nullptr, bool is_srgb = false);
  bool upload_external_rgba_subrect_cmd(VkCommandBuffer cmd, uint64_t stable_id, uint32_t canvas_w, uint32_t canvas_h,
                                        uint32_t dst_x, uint32_t dst_y, uint32_t sub_w, uint32_t sub_h,
                                        std::span<const uint8_t> sub_rgba, VkImageView* out_view = nullptr,
                                        bool is_srgb = false);
  void set_active_custom_view(uint8_t kind, VkImageView view);
  void set_persistent_custom_view(uint8_t kind, VkImageView view);
  Ui4RttTarget* acquire_rtt_target(uint64_t stable_id, uint32_t width, uint32_t height, std::string* error = nullptr);
  void begin_rtt_target(VkCommandBuffer cmd, Ui4RttTarget& target, bool clear_color = true);
  void end_rtt_target(VkCommandBuffer cmd, Ui4RttTarget& target);
  uint64_t last_digital_gauge_rtt_id() const { return last_digital_gauge_rtt_id_; }
  bool stream_has_map_pass() const { return stream_has_map_pass_; }
  bool execute_stream(VkCommandBuffer cmd, VkImage main_image, VkImageView main_view, VkFormat main_format,
                      VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access,
                      uint32_t target_w, uint32_t target_h, uint64_t frame_index,
                      const ShiftUi4FixedFuncCommandStream& stream, bool default_gamma2, bool default_fm3_snap,
                      std::string* error = nullptr);
  const Ui4RttTarget* find_rtt_target(uint64_t rt_target_id) const;
  bool readback_target_rgba(VkImage src_image, VkImageLayout src_layout, uint32_t width, uint32_t height,
                            std::vector<uint8_t>& out_rgba, std::string* error = nullptr);
  bool dump_ui4_oracle_rgba(const std::filesystem::path& path, VkImage src_image, VkImageLayout src_layout,
                            uint32_t width, uint32_t height, std::string* error = nullptr);
  bool dump_stream_oracle_frame(const std::filesystem::path& out_dir, uint64_t frame_index,
                                const ShiftUi4FixedFuncCommandStream& stream, bool default_gamma2,
                                bool default_fm3_snap, std::string* error = nullptr);

 private:
  struct GpuBuf {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    void* mapped = nullptr;
    size_t capacity = 0;
    size_t used = 0;
  };

  struct GpuTex {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    bool is_srgb = false;
  };

  struct PassState {
    bool active = false;
    bool is_rtt = false;
    uint64_t rt_target_id = 0;
    Ui4RttTarget* rtt = nullptr;
    VkFormat color_format = VK_FORMAT_R8G8B8A8_UNORM;
    VkFormat ds_format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t canvas_w = 0;
    uint32_t canvas_h = 0;
    uint8_t projection_mode = 0;
    bool gamma2_encode = true;
    bool fm3_pixel_snap = false;
    bool fm3_revz = false;
    bool stream_has_z_enable = false;
    bool stream_has_z_write = false;
    uint8_t sample_count = 1;
  };

  bool execute_stream_slot(VkCommandBuffer cmd, uint32_t slot, VkImage main_image, VkImageView main_view,
                           VkFormat main_format, VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                           VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h,
                           const ShiftUi4FixedFuncCommandStream& stream, bool default_gamma2, bool default_fm3_snap,
                           std::string* error);
  bool ensure_oracle_target(uint32_t w, uint32_t h);
  bool init_layouts_and_shaders(std::string& error);
  VkPipeline get_or_create_pipeline(const Ui4FfPipelineKey& key);
  bool ensure_buf_space(uint32_t slot, GpuBuf& b, size_t add_bytes, VkBufferUsageFlags usage, size_t align,
                        size_t& out_offset);
  void destroy_buf(GpuBuf& b);
  void destroy_tex(GpuTex& t);
  void retire_tex(uint32_t slot, GpuTex& t);
  bool create_sampled_image(uint32_t w, uint32_t h, VkFormat fmt, GpuTex& out);
  bool upload_rgba_image(uint32_t w, uint32_t h, std::span<const uint8_t> rgba, VkFormat fmt, GpuTex& out);
  bool upload_rgba_image_inband(VkCommandBuffer cmd, uint32_t w, uint32_t h, std::span<const uint8_t> rgba,
                                VkFormat fmt, GpuTex& out);
  bool upload_xds_blocks_tex(const Ui4XdsBlocks& blocks, GpuTex& out);
  void drain_async_xds_uploads();
  VkImageView resolve_vfs_xds_miss(std::string_view raw_path, const std::string& norm, bool pass_gamma2,
                                   bool* out_is_pwl_srgb);
  void preupload_stream_textures(VkCommandBuffer cmd, const ShiftUi4FixedFuncCommandStream& stream);
  bool ensure_depth_stencil(uint32_t ds_idx, uint32_t w, uint32_t h,
                            VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
  void destroy_depth_stencil(uint32_t ds_idx);
  bool ensure_msaa_color(uint32_t slot, uint32_t w, uint32_t h, VkFormat fmt);
  bool ensure_msaa_bg(uint32_t slot, uint32_t w, uint32_t h, VkFormat fmt);
  void destroy_msaa_slot(uint32_t slot);
  void prepare_msaa_bg_copy(VkCommandBuffer cmd, uint32_t slot, VkImage main_image, VkImageLayout& main_layout,
                            VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t w, uint32_t h);
  void blit_msaa_bg_quad(VkCommandBuffer cmd, uint32_t slot, const PassState& ps, VkImageView bg_view);
  void sync_cjk_atlas_gpu();
  void ensure_ui_tex_zips_loaded();
  bool read_ui_tex_from_zips(std::string_view norm, std::vector<uint8_t>& out);
  VkImageView resolve_texture_view(const ShiftUi4TextureRef& ref, std::string_view inline_path,
                                   bool pass_gamma2 = false, bool* out_is_pwl_srgb = nullptr);
  VkDescriptorSet alloc_ff_desc_set(uint32_t slot, VkBuffer ubo, VkDeviceSize ubo_off, VkDeviceSize ubo_sz,
                                    const std::array<VkImageView, 3>& stage_views,
                                    const std::array<bool, 3>& stage_repeat);
  VkDescriptorSet alloc_overlay_desc_set(uint32_t slot, VkBuffer ubo, VkDeviceSize ubo_off, VkDeviceSize ubo_sz,
                                         VkImageView tex_view);
  VkDescriptorSet alloc_vfont_desc_set(uint32_t slot, VkImageView cjk_view);
  bool apply_dynamic_viewport_scissor(VkCommandBuffer cmd, const ShiftUi4RenderState& rs, const PassState& ps) const;
  void end_active_pass(VkCommandBuffer cmd, PassState& ps);
  void begin_main_pass(VkCommandBuffer cmd, uint32_t ds_idx, VkImage main_image, VkImageView main_view,
                       VkFormat main_format, VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                       VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h, uint32_t canvas_w,
                       uint32_t canvas_h, uint32_t clear_flags, uint32_t clear_argb, uint8_t proj_mode, bool gamma2,
                       bool fm3_snap, bool fm3_revz, bool has_z_en, bool has_z_wr, bool preserve_depth, PassState& ps);

  void exec_begin_pass_cmd(VkCommandBuffer cmd, uint32_t slot, uint32_t ds_idx, VkImage main_image,
                           VkImageView main_view, VkFormat main_format, VkImageLayout& main_layout,
                           VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t target_w,
                           uint32_t target_h, uint32_t stream_cw, uint32_t stream_ch, bool stream_has_z, bool has_z_en,
                           bool has_z_wr, const uint8_t* rec, PassState& ps, std::string* error);
  void exec_upload_rgba_cmd(VkCommandBuffer cmd, uint32_t ds_idx, VkImage main_image, VkImageView main_view,
                            VkFormat main_format, VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                            VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h, const uint8_t* rec,
                            uint32_t rec_bytes, PassState& ps);
  void exec_draw_ff_mesh(VkCommandBuffer cmd, uint32_t slot, const PassState& ps,
                         const ShiftUi4FixedFuncCommandStream& stream, const uint8_t* rec, uint32_t rec_bytes);
  void exec_draw_overlay(VkCommandBuffer cmd, uint32_t slot, const PassState& ps, const uint8_t* rec,
                         uint32_t rec_bytes);
  void exec_draw_text(VkCommandBuffer cmd, uint32_t slot, const PassState& ps, const uint8_t* rec, uint32_t rec_bytes);
  void exec_custom_cmd(VkCommandBuffer cmd, PassState& ps, uint32_t target_w, uint32_t target_h, uint32_t opcode,
                       const uint8_t* rec, uint32_t rec_bytes, std::string* error);
  void exec_upload_rgba_tex(VkCommandBuffer cmd, const uint8_t* rec, uint32_t rec_bytes);
  void exec_clear_depth(VkCommandBuffer cmd, const PassState& ps, const uint8_t* rec, uint32_t rec_bytes);
  bool init_map_pass(std::string& error);
  void destroy_map_pass();
  VkPipeline get_or_create_map_pipeline(VkFormat color_fmt, VkFormat ds_fmt, uint8_t blend_mode);
  VkSampler get_or_create_map_sampler(float mip_lod_bias);
  void exec_map_pass_begin(VkCommandBuffer cmd, uint32_t slot, uint32_t ds_idx, VkImage main_image,
                           VkImageView main_view, VkFormat main_format, VkImageLayout& main_layout,
                           VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t target_w,
                           uint32_t target_h, uint32_t stream_cw, uint32_t stream_ch, PassState& ps, const uint8_t* rec,
                           uint32_t rec_bytes, std::string* error);
  void exec_map_draw(VkCommandBuffer cmd, uint32_t slot, const PassState& ps, const uint8_t* rec, uint32_t rec_bytes);
  void exec_map_pass_end(VkCommandBuffer cmd, PassState& ps, const uint8_t* rec, uint32_t rec_bytes);
  void composite_inline_custom_map(VkCommandBuffer cmd, uint32_t slot, uint32_t ds_idx, VkImage main_image,
                                   VkImageView main_view, VkFormat main_format, VkImageLayout& main_layout,
                                   VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t target_w,
                                   uint32_t target_h, uint32_t stream_cw, uint32_t stream_ch, const PassState& saved,
                                   bool default_gamma2, bool default_fm3_snap, bool stream_has_z, bool has_z_en,
                                   bool has_z_wr, bool preserve_depth, PassState& ps);
  bool initialized_ = false;
  VkDevice device_ = VK_NULL_HANDLE;
  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VmaAllocator_T* allocator_ = nullptr;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t queue_family_ = 0;
  std::mutex* queue_mutex_ = nullptr;
  Ui4QueueLockHooks queue_hooks_{};
  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  VkCommandPool upload_pool_ = VK_NULL_HANDLE;
  VkSampler sampler_linear_ = VK_NULL_HANDLE;
  VkSampler sampler_repeat_ = VK_NULL_HANDLE;
  VkFormat ds_format_ = VK_FORMAT_UNDEFINED;
  VkDeviceSize ubo_align_ = 256u;
  bool msaa2_supported_ = false;
  bool bc_supported_ = false;
  bool fm4_alpha_sq_ = false;
  bool vfont_straight_grad_clamp_ = false;
  VkShaderModule ff_vert_ = VK_NULL_HANDLE;
  VkShaderModule ff_frag_ = VK_NULL_HANDLE;
  VkShaderModule ov_vert_ = VK_NULL_HANDLE;
  VkShaderModule ov_frag_ = VK_NULL_HANDLE;
  VkShaderModule vf_vert_ = VK_NULL_HANDLE;
  VkShaderModule vf_frag_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout ff_dsl_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout ov_dsl_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout vf_dsl_ = VK_NULL_HANDLE;
  VkPipelineLayout ff_layout_ = VK_NULL_HANDLE;
  VkPipelineLayout ov_layout_ = VK_NULL_HANDLE;
  VkPipelineLayout vf_layout_ = VK_NULL_HANDLE;
  VkShaderModule map_vert_ = VK_NULL_HANDLE;
  VkShaderModule map_frag_ = VK_NULL_HANDLE;
  VkPipelineLayout map_layout_ = VK_NULL_HANDLE;
  VkSampler map_sampler_ = VK_NULL_HANDLE;
  std::unordered_map<int32_t, VkSampler> map_bias_samplers_;
  std::unordered_map<uint64_t, VkPipeline> map_pipelines_;
  std::array<float, 16> active_map_view_proj_{};
  std::array<float, 6> active_map_viewport_{};
  uint64_t active_map_rtt_id_ = 0u;
  Ui4RttTarget* active_map_rtt_ = nullptr;
  bool active_map_inline_ = false;
  bool stream_has_map_pass_ = false;
  VkImageView inline_custom_map_view_ = VK_NULL_HANDLE;
  std::array<float, 4> inline_custom_map_rect_{};
  float inline_custom_map_alpha_ = 1.0f;

  std::array<VkDescriptorPool, kTotalSlots> desc_pools_{};
  std::array<GpuBuf, kTotalSlots> vbs_{};
  std::array<GpuBuf, kTotalSlots> ibs_{};
  std::array<GpuBuf, kTotalSlots> ubos_{};
  std::array<GpuBuf, kTotalSlots> staging_{};
  std::array<std::vector<GpuBuf>, kTotalSlots> retired_bufs_{};
  std::array<std::vector<GpuTex>, kTotalSlots> retired_texs_{};
  struct DynamicRingTex {
    std::array<GpuTex, kFrameSlots> slots{};
    std::array<VkImageLayout, kFrameSlots> layouts{};
    std::array<std::array<uint32_t, 4>, kFrameSlots> subrects{};
    uint32_t cursor = 0u;
    bool is_srgb = false;
  };
  std::unordered_map<uint64_t, DynamicRingTex> dynamic_textures_;
  uint32_t active_slot_ = 0u;
  uint32_t exec_slot_ = kTotalSlots;
  VkCommandBuffer preupload_cmd_ = VK_NULL_HANDLE;
  bool in_render_pass_ = false;
  uint64_t oneshot_submits_ = 0u;
  uint64_t inband_rgba_uploads_ = 0u;

  std::unordered_map<Ui4FfPipelineKey, VkPipeline, Ui4FfPipelineKeyHash> pipelines_;
  GpuTex white_tex_{};
  GpuTex transparent_tex_{};
  GpuTex cjk_tex_{};
  GpuTex oracle_tex_{};
  struct DepthStencilTex {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    uint32_t width = 0;
    uint32_t height = 0;
  };
  struct MsaaColorTex {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
  };
  std::array<DepthStencilTex, kTotalSlots> ds_{};
  std::array<MsaaColorTex, kTotalSlots> msaa_color_{};
  std::array<MsaaColorTex, kTotalSlots> msaa_bg_{};
  struct UiTexZipMount {
    std::string mount_prefix;
    std::unique_ptr<shift::vfs::StreamingZipArchive> zip;
  };
  std::vector<UiTexZipMount> ui_tex_zips_;
  bool ui_tex_zips_checked_ = false;
  std::unordered_map<uint64_t, GpuTex> cached_textures_;
  std::unordered_map<std::string, GpuTex> vfs_textures_;
  std::unordered_map<std::string, bool> missing_vfs_textures_;
  std::unordered_map<uint64_t, VkImageView> external_textures_;
  std::array<VkImageView, 8> active_custom_views_{};
  std::array<VkImageView, 8> persistent_custom_views_{};
  uint64_t last_digital_gauge_rtt_id_ = 0u;
  std::unordered_map<uint64_t, uint32_t> rtt_group_map_;
  uint32_t next_rtt_group_id_ = 100u;
  Ui4RttPass rtt_;
  Ui4AssetCodecs asset_codecs_{};
  Ui4VFontGpuCache vfont_cache_;
  Ui4FfCustomCallbacks custom_cbs_{};
  Ui4FfExecStats stats_{};
};

}  // namespace carview
