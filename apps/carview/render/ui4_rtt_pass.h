#pragma once

#include <volk.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace carview {

struct Ui4RttTarget {
  uint32_t group_id = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  VkFormat color_format = VK_FORMAT_R8G8B8A8_UNORM;
  VkFormat stencil_format = VK_FORMAT_UNDEFINED;
  VkImage color_image = VK_NULL_HANDLE;
  VkImageView color_view = VK_NULL_HANDLE;
  VmaAllocation_T* color_alloc = nullptr;
  VkImageLayout color_layout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkImage stencil_image = VK_NULL_HANDLE;
  VkImageView stencil_view = VK_NULL_HANDLE;
  VmaAllocation_T* stencil_alloc = nullptr;
  VkImageLayout stencil_layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

// Pooled offscreen Vulkan 1.3 Render-to-Texture (RTT) pass for UI4:
// powers FM3/FM4 DigitalGauges, nested group opacity, and per-panel blurred glass.
class Ui4RttPass {
 public:
  Ui4RttPass() = default;
  ~Ui4RttPass();

  Ui4RttPass(const Ui4RttPass&) = delete;
  Ui4RttPass& operator=(const Ui4RttPass&) = delete;

  void init(VkDevice device, VmaAllocator_T* allocator, VkFormat stencil_format);
  void shutdown();

  static constexpr uint32_t kRetireSlots = 9u;
  static constexpr uint32_t kRingSlots = 4u;

  // Acquires or resizes a ring-buffered offscreen RGBA8 (+ stencil) RTT target per frame slot
  // to prevent cross-frame Write-After-Read hazards on multi-frame-in-flight GPUs.
  Ui4RttTarget* acquire(uint32_t group_id, uint32_t width, uint32_t height, std::string* error = nullptr,
                        uint32_t retire_slot = 0u);
  void drain_retired(uint32_t slot);
  const Ui4RttTarget* find(uint32_t group_id) const;

  // Transitions an RTT target into COLOR_ATTACHMENT_OPTIMAL and begins dynamic rendering.
  void begin_target(VkCommandBuffer cmd, Ui4RttTarget& target, bool clear_color = true);

  // Ends dynamic rendering and transitions color image cleanly into SHADER_READ_ONLY_OPTIMAL.
  void end_target(VkCommandBuffer cmd, Ui4RttTarget& target);

  size_t target_count() const { return groups_.size(); }

 private:
  struct RttGroup {
    uint32_t group_id = 0u;
    uint32_t active_slot = 0u;
    std::array<Ui4RttTarget, kRingSlots> ring{};
  };

  void destroy_target(Ui4RttTarget& t);

  VkDevice device_ = VK_NULL_HANDLE;
  VmaAllocator_T* allocator_ = nullptr;
  VkFormat stencil_format_ = VK_FORMAT_UNDEFINED;
  std::vector<RttGroup> groups_;
  std::array<std::vector<Ui4RttTarget>, kRetireSlots> retired_;
};

}  // namespace carview
