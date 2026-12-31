#pragma once

#include <volk.h>

#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "render/ui4_backdrop_blur.h"
#include "render/ui4_rtt_pass.h"
#include "ui/ui4_draw_compiler.h"
#include "ui/ui4_texture_pool.h"

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace carview {

// Title-agnostic Layer 3 Vulkan 1.3 UI4 Mesh, Perspective Quad, Stencil Mask,
// 6-Blend-Mode & Offscreen RTT Renderer (M5.3).
class Ui4VkRenderer {
 public:
  static constexpr uint32_t kFrameSlots = 4u;
  static constexpr uint32_t kBlendPipelineCount = 6u;

  Ui4VkRenderer() = default;
  ~Ui4VkRenderer();

  Ui4VkRenderer(const Ui4VkRenderer&) = delete;
  Ui4VkRenderer& operator=(const Ui4VkRenderer&) = delete;

  bool init(VkDevice device, VkPhysicalDevice phys, VmaAllocator_T* allocator, VkQueue queue, uint32_t queue_family,
            VkFormat color_format, std::string& error, std::mutex* queue_mutex = nullptr,
            const class Renderer* renderer_key = nullptr);
  void shutdown();
  bool is_initialized() const { return initialized_; }

  // Frame lifecycle: reclaims GPU textures & dynamic buffers retired >= 4 frames ago.
  void begin_frame(uint64_t frame_index);

  // Uploads an RGBA8 texture into the isolated UI4 texture pool (returns slot index).
  uint32_t upload_texture(std::string_view key, uint32_t width, uint32_t height, std::span<const uint8_t> rgba,
                          uint64_t frame_index);
  void release_texture(std::string_view key, uint64_t frame_index);

  Ui4TexturePoolCore& texture_pool() { return pool_core_; }
  Ui4RttPass& rtt_pass() { return rtt_; }
  VkFormat stencil_format() const { return stencil_format_; }

  // Records a compiled UI4 frame onto an already-allocated target image using Vulkan 1.3
  // dynamic rendering (color LOAD/STORE + dedicated 8-bit stencil attachment).
  bool record_pass(VkCommandBuffer cmd, VkImage color_image, VkImageView color_view, VkImageLayout& color_layout,
                   VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t width, uint32_t height,
                   uint64_t frame_index, const CompiledUi4Frame& frame, bool clear_color = false);

  // Renders a compiled UI4 frame into a pooled offscreen RTT target (for FM3/FM4 DigitalGauges
  // or group opacity compositing) and transitions the RTT color image to SHADER_READ_ONLY_OPTIMAL.
  Ui4RttTarget* record_rtt_pass(VkCommandBuffer cmd, uint32_t group_id, uint32_t width, uint32_t height,
                                uint64_t frame_index, const CompiledUi4Frame& frame, std::string* error = nullptr);

  // Records the GPU Dual-Kawase backdrop blur pass onto an active color target.
  bool record_backdrop_blur(VkCommandBuffer cmd, VkImage color_image, VkImageView color_view, VkFormat color_format,
                            VkImageLayout& color_layout, VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access,
                            uint32_t width, uint32_t height, uint64_t frame_index, const Ui4BackdropBlurRequest& req);

  // Per-Renderer bridge hooks (zero monolith growth on renderer.h).
  static Ui4VkRenderer* for_renderer(const class Renderer* r);
  static void set_pending_draw_list(const class Renderer* r, shift::ui::v4::Ui4DrawList draw_list);
  static void clear_pending_draw_list(const class Renderer* r);
  static void set_pending_backdrop_blur(const class Renderer* r, const Ui4BackdropBlurRequest& req);
  static void clear_pending_backdrop_blur(const class Renderer* r);

 private:
  struct GpuBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    void* mapped = nullptr;
    size_t capacity = 0;
  };

  struct GpuTexture {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    VkDescriptorSet desc_set = VK_NULL_HANDLE;
  };

  struct RetiredBuffer {
    GpuBuffer buf;
    uint64_t retire_frame = 0;
  };

  struct RetiredTexture {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    uint64_t retire_frame = 0;
  };

  struct PendingImageUpload {
    GpuBuffer staging;
    VkImage dst_image = VK_NULL_HANDLE;
    uint32_t width = 0u;
    uint32_t height = 0u;
  };

  struct ComboDesc {
    uint32_t slots[3] = {UINT32_MAX, UINT32_MAX, UINT32_MAX};
    uint64_t last_use = 0;
    VkDescriptorSet set = VK_NULL_HANDLE;
  };

  bool create_pipelines(VkFormat color_format, std::string& error);
  bool ensure_stencil_attachment(uint32_t width, uint32_t height, uint64_t frame_index);
  bool append_frame_geometry(uint32_t slot, uint64_t frame_index, const CompiledUi4Frame& frame,
                             VkDeviceSize& out_vb_off, VkDeviceSize& out_ib_off);
  bool upload_image_immediate(uint32_t width, uint32_t height, std::span<const uint8_t> rgba, VkImage& out_img,
                              VkImageView& out_view, VmaAllocation_T*& out_alloc);
  bool stage_image_upload_inband(uint32_t width, uint32_t height, std::span<const uint8_t> rgba, VkImage& out_img,
                                 VkImageView& out_view, VmaAllocation_T*& out_alloc);
  void flush_pending_uploads(VkCommandBuffer cmd, uint64_t frame_index);
  void update_slot_descriptor(uint32_t slot);
  VkDescriptorSet resolve_batch_descriptor(const std::array<uint32_t, 3>& slots, uint64_t frame_index);
  void record_batches_in_pass(VkCommandBuffer cmd, uint32_t frame_slot, uint32_t width, uint32_t height,
                              uint64_t frame_index, const CompiledUi4Frame& frame, VkDeviceSize vb_off,
                              VkDeviceSize ib_off, size_t start_batch, size_t end_batch, bool skip_rtt_blocks);
  void destroy_buffer(GpuBuffer& b);

  bool initialized_ = false;
  VkDevice device_ = VK_NULL_HANDLE;
  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VmaAllocator_T* allocator_ = nullptr;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t queue_family_ = 0;
  std::mutex* queue_mutex_ = nullptr;
  const class Renderer* renderer_key_ = nullptr;
  VkCommandPool upload_pool_ = VK_NULL_HANDLE;

  VkFormat color_format_ = VK_FORMAT_R8G8B8A8_UNORM;
  VkFormat stencil_format_ = VK_FORMAT_UNDEFINED;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout desc_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool desc_pool_ = VK_NULL_HANDLE;
  VkPipelineLayout pipe_layout_ = VK_NULL_HANDLE;
  std::array<VkPipeline, kBlendPipelineCount> blend_pipes_{};
  std::array<VkPipeline, kBlendPipelineCount> blend_stencil_pipes_{};
  VkPipeline stencil_push_pipe_ = VK_NULL_HANDLE;
  VkPipeline stencil_pop_pipe_ = VK_NULL_HANDLE;

  VkImage stencil_image_ = VK_NULL_HANDLE;
  VkImageView stencil_view_ = VK_NULL_HANDLE;
  VmaAllocation_T* stencil_alloc_ = nullptr;
  VkImageLayout stencil_layout_ = VK_IMAGE_LAYOUT_UNDEFINED;
  uint32_t stencil_w_ = 0;
  uint32_t stencil_h_ = 0;

  std::array<GpuBuffer, kFrameSlots> vbs_{};
  std::array<GpuBuffer, kFrameSlots> ibs_{};
  std::array<size_t, kFrameSlots> vb_used_{};
  std::array<size_t, kFrameSlots> ib_used_{};
  std::array<uint64_t, kFrameSlots> slot_frame_idx_{};
  std::deque<RetiredBuffer> retired_bufs_;
  std::deque<RetiredTexture> retired_texs_;
  std::vector<PendingImageUpload> pending_uploads_;

  Ui4TexturePoolCore pool_core_{Ui4TexturePoolCore::kDefaultCapacity};
  std::vector<GpuTexture> gpu_textures_;
  std::vector<ComboDesc> combo_descs_;
  Ui4RttPass rtt_;
  Ui4BackdropBlur backdrop_blur_;
};

}  // namespace carview
