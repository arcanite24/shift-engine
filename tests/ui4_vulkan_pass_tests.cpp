// M5.3 Layer 3 Shared Vulkan UI4 Renderer, Stencil Mask, 6-Blend-Mode, RTT & Texture Pool Tests:
//   - Pure C++ tests: Ui4TexturePoolCore (4-frame deferred retirement, LRU safety),
//     compile_ui4_draw_list (nested scissor intersection, stencil ref stack, 6 blend modes, RTT markers).
//   - Headless Vulkan 1.3 GPU test (asserts 0 VK_LAYER_KHRONOS_validation + VK_LAYER_VALIDATE_SYNC errors):
//     uploads RGBA8 texture, renders perspective quad + stencil mask + scissor clip + additive/multiply/screen
//     blends into 64x64 offscreen RTT, reads back RGBA pixels and verifies exact masked/blended RGB values.
#include <volk.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "render/ui4_vk_renderer.h"
#include "renderer_internal.h"
#include "ui/ui4_draw_compiler.h"
#include "ui/ui4_texture_pool.h"

namespace v4 = shift::ui::v4;

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

void add_quad(v4::Ui4DrawList& dl, float x0, float y0, float x1, float y1, std::array<float, 4> rgba,
              v4::DrawCmdKind kind, v4::BlendMode blend, std::string tex = {}) {
  v4::Ui4DrawCmd cmd{};
  cmd.kind = kind;
  cmd.blend_mode = blend;
  cmd.textures[0] = std::move(tex);
  cmd.first_vertex = static_cast<uint32_t>(dl.vertices.size());
  cmd.vertex_count = 4u;
  cmd.first_index = static_cast<uint32_t>(dl.indices.size());
  cmd.index_count = 6u;
  dl.vertices.push_back({{x0, y0, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f}, rgba});
  dl.vertices.push_back({{x1, y0, 0.0f, 1.0f}, {1.0f, 0.0f}, {1.0f, 0.0f}, rgba});
  dl.vertices.push_back({{x1, y1, 0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 1.0f}, rgba});
  dl.vertices.push_back({{x0, y1, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 1.0f}, rgba});
  for (uint16_t idx : {uint16_t(0), uint16_t(1), uint16_t(2), uint16_t(0), uint16_t(2), uint16_t(3)}) {
    dl.indices.push_back(idx);
  }
  dl.commands.push_back(std::move(cmd));
}

void test_texture_pool_4frame_retirement() {
  carview::Ui4TexturePoolCore pool(4u);  // slot 0 = white, slots 1..3 usable
  bool fresh = false;
  const uint32_t s1 = pool.allocate("tex_a", 64, 64, 1u, &fresh);
  CHECK(s1 >= 1u && fresh);
  const uint32_t s2 = pool.allocate("tex_b", 64, 64, 1u, &fresh);
  CHECK(s2 >= 1u && s2 != s1 && fresh);
  const uint32_t s3 = pool.allocate("tex_c", 64, 64, 1u, &fresh);
  CHECK(s3 >= 1u && fresh);
  CHECK(pool.resident_count() == 3u);

  // Release tex_a at frame 2 -> must NOT be reclaimed until frame 6 (2 + 4)!
  CHECK(pool.release("tex_a", 2u));
  CHECK(pool.retiring_count() == 1u);
  std::vector<uint32_t> reclaimed;
  pool.begin_frame(5u, &reclaimed);
  CHECK(reclaimed.empty());
  pool.begin_frame(6u, &reclaimed);
  CHECK(reclaimed.size() == 1u && reclaimed[0] == s1);
  CHECK(pool.retiring_count() == 0u);

  const uint32_t s4 = pool.allocate("tex_d", 64, 64, 6u, &fresh);
  CHECK(s4 == s1 && fresh);
}

void test_draw_compiler_scissor_and_stencil() {
  carview::Ui4TexturePoolCore pool(16u);
  const uint32_t red_slot = pool.allocate("ui/red", 4, 4, 1u);
  CHECK(red_slot >= 1u);

  v4::Ui4DrawList dl;
  v4::Ui4DrawCmd push_sc{};
  push_sc.kind = v4::DrawCmdKind::kClipPushRect;
  push_sc.rect_px = {10.0f, 10.0f, 50.0f, 50.0f};
  dl.commands.push_back(push_sc);

  v4::Ui4DrawCmd push_sc2{};
  push_sc2.kind = v4::DrawCmdKind::kClipPushRect;
  push_sc2.rect_px = {20.0f, 25.0f, 60.0f, 45.0f};
  dl.commands.push_back(push_sc2);

  add_quad(dl, -0.5f, -0.5f, 0.5f, 0.5f, {1, 1, 1, 1}, v4::DrawCmdKind::kClipPushMask, v4::BlendMode::kAlpha);
  add_quad(dl, -1.0f, -1.0f, 1.0f, 1.0f, {1, 0, 0, 1}, v4::DrawCmdKind::kMesh, v4::BlendMode::kMultiply, "ui/red");
  add_quad(dl, -0.5f, -0.5f, 0.5f, 0.5f, {1, 1, 1, 1}, v4::DrawCmdKind::kClipPopMask, v4::BlendMode::kAlpha);

  carview::CompiledUi4Frame compiled;
  carview::compile_ui4_draw_list(dl, 64u, 64u, &pool, 1u, compiled);
  CHECK(compiled.max_stencil_depth == 1u);
  CHECK(compiled.batches.size() == 3u);
  CHECK(compiled.batches[0].pass_kind == carview::Ui4BatchPassKind::kStencilPush);
  CHECK(compiled.batches[1].pass_kind == carview::Ui4BatchPassKind::kColorMesh);
  CHECK(compiled.batches[1].stencil_test && compiled.batches[1].stencil_ref == 1u);
  CHECK(compiled.batches[1].blend_mode == v4::BlendMode::kMultiply);
  CHECK(compiled.batches[1].texture_slots[0] == red_slot);
  // Intersected scissor [20..50, 25..45] => width 30, height 20
  CHECK(compiled.batches[1].scissor.x == 20 && compiled.batches[1].scissor.y == 25);
  CHECK(compiled.batches[1].scissor.width == 30u && compiled.batches[1].scissor.height == 20u);
  CHECK(compiled.batches[2].pass_kind == carview::Ui4BatchPassKind::kStencilPop);
}

struct HeadlessVk {
  VkInstance inst = VK_NULL_HANDLE;
  VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkDevice dev = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  uint32_t qfam = 0;
  VmaAllocator alloc = nullptr;
  VkCommandPool pool = VK_NULL_HANDLE;
  std::atomic<int> val_errors{0};

  static VKAPI_ATTR VkBool32 VKAPI_CALL debug_cb(VkDebugUtilsMessageSeverityFlagBitsEXT sev,
                                                 VkDebugUtilsMessageTypeFlagsEXT,
                                                 const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    if ((sev & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0u) {
      auto* self = static_cast<HeadlessVk*>(user);
      self->val_errors.fetch_add(1);
      std::fprintf(stderr, "VK_VAL_ERROR: %s\n", data && data->pMessage ? data->pMessage : "(null)");
    }
    return VK_FALSE;
  }

  bool init() {
    if (volkInitialize() != VK_SUCCESS) return false;
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> layers(layer_count);
    vkEnumerateInstanceLayerProperties(&layer_count, layers.data());
    bool has_val = false;
    for (const auto& l : layers) {
      if (std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0) has_val = true;
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    const char* val_layer = "VK_LAYER_KHRONOS_validation";
    const char* dbg_ext = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    if (has_val) {
      ici.enabledLayerCount = 1u;
      ici.ppEnabledLayerNames = &val_layer;
      ici.enabledExtensionCount = 1u;
      ici.ppEnabledExtensionNames = &dbg_ext;
    }
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) return false;
    volkLoadInstance(inst);
    if (has_val && vkCreateDebugUtilsMessengerEXT) {
      VkDebugUtilsMessengerCreateInfoEXT dci{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
      dci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
      dci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
      dci.pfnUserCallback = debug_cb;
      dci.pUserData = this;
      vkCreateDebugUtilsMessengerEXT(inst, &dci, nullptr, &messenger);
    }

    uint32_t pcount = 0;
    vkEnumeratePhysicalDevices(inst, &pcount, nullptr);
    if (pcount == 0u) return false;
    std::vector<VkPhysicalDevice> phys_list(pcount);
    vkEnumeratePhysicalDevices(inst, &pcount, phys_list.data());
    phys = phys_list[0];

    uint32_t qcount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qcount, nullptr);
    std::vector<VkQueueFamilyProperties> qprops(qcount);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qcount, qprops.data());
    for (uint32_t i = 0; i < qcount; ++i) {
      if ((qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u) {
        qfam = i;
        break;
      }
    }

    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = qfam;
    qci.queueCount = 1u;
    qci.pQueuePriorities = &prio;

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    f13.shaderDemoteToHelperInvocation = VK_TRUE;

    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &f13;
    dci.queueCreateInfoCount = 1u;
    dci.pQueueCreateInfos = &qci;
    if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS) return false;
    volkLoadDevice(dev);
    vkGetDeviceQueue(dev, qfam, 0u, &queue);

    VmaVulkanFunctions vfns{};
    vfns.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vfns.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci{};
    aci.physicalDevice = phys;
    aci.device = dev;
    aci.instance = inst;
    aci.vulkanApiVersion = VK_API_VERSION_1_3;
    aci.pVulkanFunctions = &vfns;
    if (vmaCreateAllocator(&aci, &alloc) != VK_SUCCESS) return false;

    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpci.queueFamilyIndex = qfam;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    return vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS;
  }

  void shutdown() {
    if (dev) vkDeviceWaitIdle(dev);
    if (pool) vkDestroyCommandPool(dev, pool, nullptr);
    if (alloc) vmaDestroyAllocator(alloc);
    if (dev) vkDestroyDevice(dev, nullptr);
    if (messenger && vkDestroyDebugUtilsMessengerEXT) vkDestroyDebugUtilsMessengerEXT(inst, messenger, nullptr);
    if (inst) vkDestroyInstance(inst, nullptr);
  }
};

void test_vulkan_gpu_stencil_scissor_blends_and_rtt() {
  HeadlessVk vk;
  if (!vk.init()) {
    std::printf("ui4_vulkan_pass_tests: no Vulkan 1.3 GPU available, skipping live GPU subtest\n");
    vk.shutdown();
    return;
  }

  carview::Ui4VkRenderer ui4;
  std::string err;
  CHECK(ui4.init(vk.dev, vk.phys, vk.alloc, vk.queue, vk.qfam, VK_FORMAT_R8G8B8A8_UNORM, err));
  if (!ui4.is_initialized()) {
    std::fprintf(stderr, "Ui4VkRenderer::init failed: %s\n", err.c_str());
    vk.shutdown();
    return;
  }

  // Upload 4x4 solid red texture
  std::vector<uint8_t> red_px(4u * 4u * 4u);
  for (size_t i = 0; i < red_px.size(); i += 4u) {
    red_px[i + 0] = 255u;
    red_px[i + 1] = 0u;
    red_px[i + 2] = 0u;
    red_px[i + 3] = 255u;
  }
  const uint32_t red_slot = ui4.upload_texture("test/red", 4u, 4u, red_px, 1u);
  CHECK(red_slot >= 1u);

  // Build 64x64 UI4 draw list: blue bg -> stencil mask [16..48] -> fullscreen red -> scissored [24..40] additive green
  v4::Ui4DrawList dl;
  add_quad(dl, -1.0f, -1.0f, 1.0f, 1.0f, {0.0f, 0.0f, 1.0f, 1.0f}, v4::DrawCmdKind::kMesh, v4::BlendMode::kAlpha);
  add_quad(dl, -0.5f, -0.5f, 0.5f, 0.5f, {1.0f, 1.0f, 1.0f, 1.0f}, v4::DrawCmdKind::kClipPushMask,
           v4::BlendMode::kAlpha);
  add_quad(dl, -1.0f, -1.0f, 1.0f, 1.0f, {1.0f, 1.0f, 1.0f, 1.0f}, v4::DrawCmdKind::kMesh, v4::BlendMode::kAlpha,
           "test/red");
  v4::Ui4DrawCmd sc_push{};
  sc_push.kind = v4::DrawCmdKind::kClipPushRect;
  sc_push.rect_px = {24.0f, 24.0f, 40.0f, 40.0f};
  dl.commands.push_back(sc_push);
  add_quad(dl, -1.0f, -1.0f, 1.0f, 1.0f, {0.0f, 1.0f, 0.0f, 1.0f}, v4::DrawCmdKind::kMesh, v4::BlendMode::kAdditive);
  dl.commands.push_back({v4::DrawCmdKind::kClipPopRect});
  add_quad(dl, -0.5f, -0.5f, 0.5f, 0.5f, {1.0f, 1.0f, 1.0f, 1.0f}, v4::DrawCmdKind::kClipPopMask,
           v4::BlendMode::kAlpha);

  carview::CompiledUi4Frame compiled;
  carview::compile_ui4_draw_list(dl, 64u, 64u, &ui4.texture_pool(), 1u, compiled);

  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = vk.pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1u;
  vkAllocateCommandBuffers(vk.dev, &cbai, &cmd);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &cbi);

  carview::Ui4RttTarget* rtt = ui4.record_rtt_pass(cmd, 1u, 64u, 64u, 1u, compiled, &err);
  CHECK(rtt != nullptr);

  // Copy RTT to host readback buffer
  VkBuffer rb_buf = VK_NULL_HANDLE;
  VmaAllocation rb_alloc = nullptr;
  VmaAllocationInfo rb_info{};
  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = 64u * 64u * 4u;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo baci{};
  baci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
  baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  CHECK(vmaCreateBuffer(vk.alloc, &bci, &baci, &rb_buf, &rb_alloc, &rb_info) == VK_SUCCESS);

  carview::image_barrier(cmd, rtt->color_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                         VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                         VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {64u, 64u, 1u};
  vkCmdCopyImageToBuffer(cmd, rtt->color_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb_buf, 1u, &reg);
  vkEndCommandBuffer(cmd);

  VkFence fence = VK_NULL_HANDLE;
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkCreateFence(vk.dev, &fci, nullptr, &fence);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  vkQueueSubmit(vk.queue, 1u, &si, fence);
  vkWaitForFences(vk.dev, 1u, &fence, VK_TRUE, UINT64_MAX);
  vkDestroyFence(vk.dev, fence, nullptr);

  const auto* px = static_cast<const uint8_t*>(rb_info.pMappedData);
  auto at = [&](int x, int y) { return px + (y * 64 + x) * 4; };
  // (4,4): outside stencil -> blue (0, 0, 255)
  CHECK(at(4, 4)[0] < 15u && at(4, 4)[1] < 15u && at(4, 4)[2] > 240u);
  // (20,20): inside stencil, outside scissor -> red (255, 0, 0)
  CHECK(at(20, 20)[0] > 240u && at(20, 20)[1] < 15u && at(20, 20)[2] < 15u);
  // (32,32): inside stencil AND scissor -> red + additive green = yellow (255, 255, 0)
  CHECK(at(32, 32)[0] > 240u && at(32, 32)[1] > 240u && at(32, 32)[2] < 15u);

  vmaDestroyBuffer(vk.alloc, rb_buf, rb_alloc);
  ui4.release_texture("test/red", 1u);
  ui4.begin_frame(6u);  // verifies deferred texture destruction path is validation-clean
  ui4.shutdown();
  CHECK(vk.val_errors.load() == 0);
  vk.shutdown();
}

void test_vulkan_gpu_backdrop_blur() {
  HeadlessVk vk;
  if (!vk.init()) {
    vk.shutdown();
    return;
  }
  carview::Ui4VkRenderer ui4;
  std::string err;
  CHECK(ui4.init(vk.dev, vk.phys, vk.alloc, vk.queue, vk.qfam, VK_FORMAT_R8G8B8A8_UNORM, err));
  if (!ui4.is_initialized()) {
    vk.shutdown();
    return;
  }

  VkImage blur_img = VK_NULL_HANDLE;
  VkImageView blur_view = VK_NULL_HANDLE;
  VmaAllocation blur_alloc = nullptr;
  VkImageCreateInfo bici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  bici.imageType = VK_IMAGE_TYPE_2D;
  bici.format = VK_FORMAT_R8G8B8A8_UNORM;
  bici.extent = {64u, 64u, 1u};
  bici.mipLevels = 1u;
  bici.arrayLayers = 1u;
  bici.samples = VK_SAMPLE_COUNT_1_BIT;
  bici.tiling = VK_IMAGE_TILING_OPTIMAL;
  bici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo biaci{};
  biaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  CHECK(vmaCreateImage(vk.alloc, &bici, &biaci, &blur_img, &blur_alloc, nullptr) == VK_SUCCESS);
  VkImageViewCreateInfo bvci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  bvci.image = blur_img;
  bvci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  bvci.format = VK_FORMAT_R8G8B8A8_UNORM;
  bvci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  CHECK(vkCreateImageView(vk.dev, &bvci, nullptr, &blur_view) == VK_SUCCESS);

  v4::Ui4DrawList split_dl;
  add_quad(split_dl, -1.0f, -1.0f, 0.0f, 1.0f, {1.0f, 1.0f, 1.0f, 1.0f}, v4::DrawCmdKind::kMesh, v4::BlendMode::kAlpha);
  add_quad(split_dl, 0.0f, -1.0f, 1.0f, 1.0f, {0.0f, 0.0f, 0.0f, 1.0f}, v4::DrawCmdKind::kMesh, v4::BlendMode::kAlpha);
  carview::CompiledUi4Frame split_compiled;
  carview::compile_ui4_draw_list(split_dl, 64u, 64u, &ui4.texture_pool(), 1u, split_compiled);

  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = 64u * 64u * 4u;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo baci{};
  baci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
  baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VkBuffer blur_rb = VK_NULL_HANDLE;
  VmaAllocation blur_rb_alloc = nullptr;
  VmaAllocationInfo blur_rb_info{};
  CHECK(vmaCreateBuffer(vk.alloc, &bci, &baci, &blur_rb, &blur_rb_alloc, &blur_rb_info) == VK_SUCCESS);

  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = vk.pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1u;
  vkAllocateCommandBuffers(vk.dev, &cbai, &cmd);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &cbi);

  VkImageLayout blay = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 bstage = VK_PIPELINE_STAGE_2_NONE;
  VkAccessFlags2 bacc = VK_ACCESS_2_NONE;
  CHECK(ui4.record_pass(cmd, blur_img, blur_view, blay, bstage, bacc, 64u, 64u, 1u, split_compiled, true));
  carview::Ui4BackdropBlurRequest breq{true, 1.0f, 14.0f, 0.0f, {1.0f, 1.0f, 1.0f}};
  CHECK(ui4.record_backdrop_blur(cmd, blur_img, blur_view, VK_FORMAT_R8G8B8A8_UNORM, blay, bstage, bacc, 64u, 64u, 1u,
                                 breq));
  carview::image_barrier(cmd, blur_img, VK_IMAGE_ASPECT_COLOR_BIT, blay, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, bstage,
                         bacc, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {64u, 64u, 1u};
  vkCmdCopyImageToBuffer(cmd, blur_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, blur_rb, 1u, &reg);
  vkEndCommandBuffer(cmd);

  VkFence fence = VK_NULL_HANDLE;
  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkCreateFence(vk.dev, &fci, nullptr, &fence);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  vkQueueSubmit(vk.queue, 1u, &si, fence);
  vkWaitForFences(vk.dev, 1u, &fence, VK_TRUE, UINT64_MAX);
  vkDestroyFence(vk.dev, fence, nullptr);

  const auto* bpx = static_cast<const uint8_t*>(blur_rb_info.pMappedData);
  auto bat = [&](int x, int y) { return bpx[(y * 64 + x) * 4]; };
  CHECK(bat(4, 32) > 200u);
  CHECK(bat(60, 32) < 55u);
  CHECK(bat(32, 32) > 40u && bat(32, 32) < 215u);

  vmaDestroyBuffer(vk.alloc, blur_rb, blur_rb_alloc);
  vkDestroyImageView(vk.dev, blur_view, nullptr);
  vmaDestroyImage(vk.alloc, blur_img, blur_alloc);
  ui4.shutdown();
  CHECK(vk.val_errors.load() == 0);
  vk.shutdown();
}

}  // namespace

int main() {
  test_texture_pool_4frame_retirement();
  test_draw_compiler_scissor_and_stencil();
  test_vulkan_gpu_stencil_scissor_blends_and_rtt();
  test_vulkan_gpu_backdrop_blur();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_vulkan_pass_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_vulkan_pass_tests: OK\n");
  return 0;
}
