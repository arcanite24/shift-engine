#pragma once

#include <volk.h>

#include <array>
#include <cstdint>
#include <deque>
#include <string>

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace carview {

// Parameters for a real-time GPU Kawase backdrop blur composite behind active UI4 menus.
struct Ui4BackdropBlurRequest {
  bool active = false;
  float alpha = 0.0f;       // [0..1] smooth transition blend alpha (0 = disabled)
  float radius_px = 14.0f;  // target perceptual blur radius in 720p reference pixels
  float desat = 0.22f;      // subtle color desaturation [0..1] for frosted glass readability
  std::array<float, 3> tint{0.58f, 0.62f, 0.68f};
};

// Title-agnostic Vulkan 1.3 Dual-Kawase GPU Backdrop Blur Pass (Q015).
// Downsamples the live 3D framebuffer via hardware linear blit -> 3 ping-pong Kawase passes
// at 1/2 and 1/4 resolution -> alpha-blended frosted-glass composite back onto final_image.
class Ui4BackdropBlur {
 public:
  static constexpr uint32_t kRetireFrames = 4u;

  Ui4BackdropBlur() = default;
  ~Ui4BackdropBlur();

  Ui4BackdropBlur(const Ui4BackdropBlur&) = delete;
  Ui4BackdropBlur& operator=(const Ui4BackdropBlur&) = delete;

  bool init(VkDevice device, VmaAllocator_T* allocator, VkFormat primary_format, std::string& error);
  void shutdown();
  bool is_initialized() const { return initialized_; }

  void begin_frame(uint64_t frame_index);

  // Records the full Dual-Kawase blur + frosted composite onto `final_image`.
  // `final_format` selects the matching alpha-blended composite pipeline.
  bool record(VkCommandBuffer cmd, VkImage final_image, VkImageView final_view, VkFormat final_format,
              VkImageLayout& layout, VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t width,
              uint32_t height, uint64_t frame_index, const Ui4BackdropBlurRequest& req);

 private:
  struct Target {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    VkDescriptorSet desc_set = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 access = VK_ACCESS_2_NONE;
    uint32_t width = 0;
    uint32_t height = 0;
  };

  struct RetiredImage {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation_T* alloc = nullptr;
    uint64_t retire_frame = 0;
  };

  struct PushData {
    float inv_tex_w = 0.0f;
    float inv_tex_h = 0.0f;
    float offset_px = 1.0f;
    float alpha = -1.0f;
    float tint_r = 1.0f;
    float tint_g = 1.0f;
    float tint_b = 1.0f;
    float desat = 0.0f;
  };

  bool create_pipeline(VkFormat format, bool blend, VkPipeline& out_pipe, std::string& error);
  VkPipeline composite_pipeline_for(VkFormat format);
  bool ensure_targets(uint32_t width, uint32_t height, uint64_t frame_index);
  bool allocate_target(Target& t, uint32_t w, uint32_t h, uint64_t frame_index);
  void record_blur_step(VkCommandBuffer cmd, Target& src, Target& dst, float offset_px);

  bool initialized_ = false;
  VkDevice device_ = VK_NULL_HANDLE;
  VmaAllocator_T* allocator_ = nullptr;
  VkSampler sampler_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout desc_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool desc_pool_ = VK_NULL_HANDLE;
  VkPipelineLayout pipe_layout_ = VK_NULL_HANDLE;
  VkShaderModule vert_mod_ = VK_NULL_HANDLE;
  VkShaderModule frag_mod_ = VK_NULL_HANDLE;

  VkPipeline pipe_intermediate_ = VK_NULL_HANDLE;
  VkFormat primary_format_ = VK_FORMAT_UNDEFINED;
  VkPipeline pipe_composite_primary_ = VK_NULL_HANDLE;
  VkFormat alt_format_ = VK_FORMAT_UNDEFINED;
  VkPipeline pipe_composite_alt_ = VK_NULL_HANDLE;

  Target half_a_{};
  Target quarter_{};
  Target half_b_{};
  uint32_t cached_w_ = 0;
  uint32_t cached_h_ = 0;
  std::deque<RetiredImage> retired_;
};

}  // namespace carview
