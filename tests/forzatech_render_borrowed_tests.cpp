// Standalone borrowed-VkDevice smoke test for shift_forzatech_render shared library.
#include <volk.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "shift/forzatech_render_api.h"
#include "shift/forzatech_ui4_stream_wire.h"

namespace {

struct HostVulkan {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t queue_family = 0;
  VkQueue queue0 = VK_NULL_HANDLE;
  VkQueue queue1 = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  uint32_t enabled_features = 0;
  std::mutex queue_mutex[2];

  void destroy() {
    if (device) {
      vkDeviceWaitIdle(device);
      if (pool) vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (instance) vkDestroyInstance(instance, nullptr);
    pool = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;
    instance = VK_NULL_HANDLE;
  }
};

void host_lock_queue(void* user, uint32_t idx) {
  auto* h = static_cast<HostVulkan*>(user);
  h->queue_mutex[idx ? 1 : 0].lock();
}

void host_unlock_queue(void* user, uint32_t idx) {
  auto* h = static_cast<HostVulkan*>(user);
  h->queue_mutex[idx ? 1 : 0].unlock();
}

uint32_t find_mem_type(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags want) {
  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
    if ((bits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & want) == want)) return i;
  }
  return UINT32_MAX;
}

bool init_host_vulkan(HostVulkan& h) {
  if (volkInitialize() != VK_SUCCESS) return false;
  VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  ai.pApplicationName = "forzatech_render_borrowed_tests";
  ai.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &ai;
  if (vkCreateInstance(&ici, nullptr, &h.instance) != VK_SUCCESS) return false;
  volkLoadInstanceOnly(h.instance);

  uint32_t dev_count = 0;
  vkEnumeratePhysicalDevices(h.instance, &dev_count, nullptr);
  if (dev_count == 0u) return false;
  std::vector<VkPhysicalDevice> devs(dev_count);
  vkEnumeratePhysicalDevices(h.instance, &dev_count, devs.data());
  for (VkPhysicalDevice d : devs) {
    VkPhysicalDeviceProperties p{};
    vkGetPhysicalDeviceProperties(d, &p);
    if (p.apiVersion < VK_API_VERSION_1_3) continue;
    uint32_t qcount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(d, &qcount, nullptr);
    std::vector<VkQueueFamilyProperties> qps(qcount);
    vkGetPhysicalDeviceQueueFamilyProperties(d, &qcount, qps.data());
    for (uint32_t qi = 0; qi < qcount; ++qi) {
      if ((qps[qi].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
          (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
        h.physical = d;
        h.queue_family = qi;
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) break;
      }
    }
    if (h.physical && p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) break;
  }
  if (!h.physical) return false;

  VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
  f12.pNext = &f13;
  VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
  f2.pNext = &f12;
  vkGetPhysicalDeviceFeatures2(h.physical, &f2);

  VkPhysicalDeviceVulkan13Features req13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  req13.dynamicRendering = VK_TRUE;
  req13.synchronization2 = VK_TRUE;
  VkPhysicalDeviceVulkan12Features req12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
  req12.pNext = &req13;
  VkPhysicalDeviceFeatures2 req2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
  req2.pNext = &req12;
  if (f2.features.samplerAnisotropy) {
    req2.features.samplerAnisotropy = VK_TRUE;
    h.enabled_features |= SHIFT_VK_FEAT_SAMPLER_ANISOTROPY;
  }
  if (f2.features.textureCompressionBC) {
    req2.features.textureCompressionBC = VK_TRUE;
    h.enabled_features |= SHIFT_VK_FEAT_BC_COMPRESSION;
  }
  if (f2.features.depthClamp) {
    req2.features.depthClamp = VK_TRUE;
    h.enabled_features |= SHIFT_VK_FEAT_DEPTH_CLAMP;
  }
  if (f2.features.multiDrawIndirect && f2.features.drawIndirectFirstInstance && f12.descriptorIndexing &&
      f12.runtimeDescriptorArray && f12.shaderSampledImageArrayNonUniformIndexing) {
    req2.features.multiDrawIndirect = VK_TRUE;
    req2.features.drawIndirectFirstInstance = VK_TRUE;
    req12.descriptorIndexing = VK_TRUE;
    req12.runtimeDescriptorArray = VK_TRUE;
    req12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    h.enabled_features |= SHIFT_VK_FEAT_GPU_DRIVEN;
    if (f12.drawIndirectCount) {
      req12.drawIndirectCount = VK_TRUE;
      h.enabled_features |= SHIFT_VK_FEAT_DRAW_INDIRECT_COUNT;
    }
  }

  uint32_t qf_count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(h.physical, &qf_count, nullptr);
  std::vector<VkQueueFamilyProperties> qps(qf_count);
  vkGetPhysicalDeviceQueueFamilyProperties(h.physical, &qf_count, qps.data());
  const uint32_t want_queues = (qps[h.queue_family].queueCount >= 2u) ? 2u : 1u;
  const float prios[2] = {1.0f, 0.5f};
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = h.queue_family;
  qci.queueCount = want_queues;
  qci.pQueuePriorities = prios;

  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.pNext = &req2;
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;
  if (vkCreateDevice(h.physical, &dci, nullptr, &h.device) != VK_SUCCESS) return false;
  volkLoadDevice(h.device);
  vkGetDeviceQueue(h.device, h.queue_family, 0, &h.queue0);
  if (want_queues > 1u) vkGetDeviceQueue(h.device, h.queue_family, 1, &h.queue1);

  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = h.queue_family;
  return vkCreateCommandPool(h.device, &pci, nullptr, &h.pool) == VK_SUCCESS;
}

void build_test_vp(double eye[3], double target[3], double aspect, double out_vp[16]) {
  const double fovy = 60.0 * 3.14159265358979323846 / 180.0;
  const double f = 1.0 / std::tan(fovy * 0.5);
  const double zn = 0.25;
  double fx = target[0] - eye[0], fy = target[1] - eye[1], fz = target[2] - eye[2];
  const double fl = std::sqrt(fx * fx + fy * fy + fz * fz);
  fx /= fl;
  fy /= fl;
  fz /= fl;
  double sx = -fz, sy = 0.0, sz = fx;
  const double sl = std::sqrt(sx * sx + sz * sz);
  sx /= sl;
  sz /= sl;
  const double ux = sy * fz - sz * fy;
  const double uy = sz * fx - sx * fz;
  const double uz = sx * fy - sy * fx;
  double v[16] = {
      sx,
      ux,
      -fx,
      0.0,
      sy,
      uy,
      -fy,
      0.0,
      sz,
      uz,
      -fz,
      0.0,
      -(sx * eye[0] + sy * eye[1] + sz * eye[2]),
      -(ux * eye[0] + uy * eye[1] + uz * eye[2]),
      (fx * eye[0] + fy * eye[1] + fz * eye[2]),
      1.0,
  };
  double p[16] = {};
  p[0] = f / aspect;
  p[5] = -f;
  p[10] = 0.0;  // Infinite reversed-Z
  p[11] = -1.0;
  p[14] = zn;
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      out_vp[c * 4 + r] = p[0 * 4 + r] * v[c * 4 + 0] + p[1 * 4 + r] * v[c * 4 + 1] + p[2 * 4 + r] * v[c * 4 + 2] +
                          p[3 * 4 + r] * v[c * 4 + 3];
    }
  }
}

struct TargetObjects {
  VkImage color_img = VK_NULL_HANDLE;
  VkDeviceMemory color_mem = VK_NULL_HANDLE;
  VkImageView color_view = VK_NULL_HANDLE;
  VkBuffer readback = VK_NULL_HANDLE;
  VkDeviceMemory readback_mem = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;

  bool create(const HostVulkan& host, uint32_t w, uint32_t h, VkFormat fmt) {
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vkCreateImage(host.device, &ici, nullptr, &color_img) != VK_SUCCESS) return false;
    VkMemoryRequirements mr{};
    vkGetImageMemoryRequirements(host.device, color_img, &mr);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = find_mem_type(host.physical, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(host.device, &mai, nullptr, &color_mem) != VK_SUCCESS) return false;
    vkBindImageMemory(host.device, color_img, color_mem, 0);
    VkImageViewCreateInfo ivci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    ivci.image = color_img;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = fmt;
    ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(host.device, &ivci, nullptr, &color_view) != VK_SUCCESS) return false;

    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = VkDeviceSize(w) * h * 4u;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateBuffer(host.device, &bci, nullptr, &readback) != VK_SUCCESS) return false;
    VkMemoryRequirements bmr{};
    vkGetBufferMemoryRequirements(host.device, readback, &bmr);
    VkMemoryAllocateInfo bmai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    bmai.allocationSize = bmr.size;
    bmai.memoryTypeIndex = find_mem_type(host.physical, bmr.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (vkAllocateMemory(host.device, &bmai, nullptr, &readback_mem) != VK_SUCCESS) return false;
    vkBindBufferMemory(host.device, readback, readback_mem, 0);

    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbai.commandPool = host.pool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(host.device, &cbai, &cmd) != VK_SUCCESS) return false;
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    return vkCreateFence(host.device, &fci, nullptr, &fence) == VK_SUCCESS;
  }

  void destroy(VkDevice dev) {
    if (fence) vkDestroyFence(dev, fence, nullptr);
    if (readback) vkDestroyBuffer(dev, readback, nullptr);
    if (readback_mem) vkFreeMemory(dev, readback_mem, nullptr);
    if (color_view) vkDestroyImageView(dev, color_view, nullptr);
    if (color_img) vkDestroyImage(dev, color_img, nullptr);
    if (color_mem) vkFreeMemory(dev, color_mem, nullptr);
  }
};

ShiftBorrowedVulkanDesc make_borrowed_desc(HostVulkan& host) {
  ShiftBorrowedVulkanDesc desc{};
  desc.abi_version = SHIFT_FORZATECH_RENDER_ABI_VERSION;
  desc.instance = host.instance;
  desc.physical_device = host.physical;
  desc.device = host.device;
  desc.get_instance_proc_addr = reinterpret_cast<ShiftVkGetInstanceProcAddrFn>(vkGetInstanceProcAddr);
  desc.graphics_queue_family = host.queue_family;
  desc.graphics_queue = host.queue0;
  desc.transfer_queue = host.queue1;
  desc.queue_lock_user = &host;
  desc.lock_queue = host_lock_queue;
  desc.unlock_queue = host_unlock_queue;
  desc.enabled_features = host.enabled_features;
  desc.msaa = 1;
  desc.shadow_size = 1024;
  desc.shadow_cascades = 2;
  desc.anisotropy = 4.0f;
  desc.quality_preset = SHIFT_RENDER_QUALITY_LOW;
  desc.reverse_z = 1;
  return desc;
}

int check_player_motion_readback(VkDevice dev, VkDeviceMemory mv_mem, uint32_t w, uint32_t h) {
  void* mv_map = nullptr;
  vkMapMemory(dev, mv_mem, 0, VK_WHOLE_SIZE, 0, &mv_map);
  const auto* h16 = static_cast<const uint16_t*>(mv_map);
  uint32_t neg_a = 0u, pos_a = 0u;
  for (uint32_t i = 0; i < w * h; ++i) {
    const uint16_t a_bits = h16[i * 4u + 3u];
    if ((a_bits & 0x8000u) != 0u && (a_bits & 0x7FFFu) != 0u)
      ++neg_a;
    else if ((a_bits & 0x7FFFu) != 0u)
      ++pos_a;
  }
  const uint16_t center_a = h16[((h / 2u) * w + (w / 2u)) * 4u + 3u];
  const uint16_t under_a = h16[((h - 12u) * w + (w / 2u)) * 4u + 3u];
  const bool center_is_player = (center_a & 0x8000u) != 0u && (center_a & 0x7FFFu) != 0u;
  const bool under_is_world = (under_a & 0x8000u) == 0u && (under_a & 0x7FFFu) != 0u;
  vkUnmapMemory(dev, mv_mem);
  std::printf("player-motion GPU test: neg_a(player)=%u pos_a(world)=%u center_player=%d under_world=%d\n", neg_a,
              pos_a, int(center_is_player), int(under_is_world));
  if (neg_a < 10000u || !center_is_player || !under_is_world) {
    std::fprintf(stderr, "FAIL: PlayerMotionPass neg_a=%u center_player=%d under_world=%d\n", neg_a,
                 int(center_is_player), int(under_is_world));
    return 16;
  }
  return 0;
}

std::vector<uint8_t> build_smoke_ui4_overlay_stream() {
  std::vector<uint8_t> bytes;
  auto append_pod = [&](const auto& pod) {
    const auto* p = reinterpret_cast<const uint8_t*>(&pod);
    bytes.insert(bytes.end(), p, p + sizeof(pod));
  };
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.gamma2_encode = 1u;
  append_pod(bp);

  struct OvVert32 {
    float x, y, z;
    uint32_t argb;
    float u, v;
    uint32_t pad[2];
  };
  const OvVert32 verts[4] = {
      {0.0f, 0.0f, 0.0f, 0xFFFFFFFFu, 0.0f, 0.0f, {0u, 0u}},
      {64.0f, 0.0f, 0.0f, 0xFFFFFFFFu, 1.0f, 0.0f, {0u, 0u}},
      {0.0f, 64.0f, 0.0f, 0xFFFFFFFFu, 0.0f, 1.0f, {0u, 0u}},
      {64.0f, 64.0f, 0.0f, 0xFFFFFFFFu, 1.0f, 1.0f, {0u, 0u}},
  };
  ShiftUi4CmdDrawOverlay ov{};
  ov.hdr = {SHIFT_UI4_CMD_DRAW_OVERLAY, uint32_t(sizeof(ov) + sizeof(verts))};
  ov.prim_type = 1u;
  ov.vertex_count = 4u;
  ov.vertex_stride = sizeof(OvVert32);
  ov.transform[0] = ov.transform[5] = ov.transform[10] = ov.transform[15] = 1.0f;
  ov.uv_scale[0] = ov.uv_scale[1] = 1.0f;
  ov.diffuse_color[0] = ov.diffuse_color[1] = ov.diffuse_color[2] = ov.diffuse_color[3] = 1.0f;
  ov.diffuse_color_weight = 1.0f;
  ov.global_alpha = 1.0f;
  append_pod(ov);
  const auto* vp = reinterpret_cast<const uint8_t*>(verts);
  bytes.insert(bytes.end(), vp, vp + sizeof(verts));

  ShiftUi4CmdEndPass ep{};
  ep.hdr = {SHIFT_UI4_CMD_END_PASS, sizeof(ep)};
  append_pod(ep);
  return bytes;
}

int verify_deferred_3d_init_phase1_hud_then_3d(HostVulkan& host, uint32_t w, uint32_t h, VkFormat fmt) {
  char err[512]{};
  ShiftBorrowedVulkanDesc desc = make_borrowed_desc(host);
  desc.enabled_features |= SHIFT_VK_FEAT_DEFER_3D_INIT;
  ShiftRenderContext* dctx = nullptr;
  if (shift_render_create(&desc, &dctx, err, sizeof(err)) != 0 || !dctx) {
    std::fprintf(stderr, "FAIL: SHIFT_VK_FEAT_DEFER_3D_INIT create failed: %s\n", err);
    return 20;
  }
  TargetObjects dtgt{};
  if (!dtgt.create(host, w, h, fmt)) {
    shift_render_destroy(dctx);
    return 21;
  }
  const std::vector<uint8_t> ui4_bytes = build_smoke_ui4_overlay_stream();
  std::atomic<bool> phase2_done{false};
  std::atomic<int32_t> phase2_rc{0};
  std::string phase2_err;
  // Replicate early opening_movie.user_skipped: Phase-2 prewarm_ex runs concurrently on a background
  // thread while the swap thread submits real UI4 streams + hud_only_diff_mode=1 frames on the same ctx.
  std::thread phase2_thread([&]() {
    char perr[512]{};
    const int32_t rc = shift_render_prewarm_ex(dctx, w, h, uint32_t(fmt), 1u, perr, sizeof(perr));
    phase2_err = perr;
    phase2_rc.store(rc, std::memory_order_release);
    phase2_done.store(true, std::memory_order_release);
  });

  int32_t ui4_fail = 0;
  uint64_t frames_run = 0u;
  const auto t0 = std::chrono::steady_clock::now();
  while (!phase2_done.load(std::memory_order_acquire) || frames_run < 4u) {
    if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(20)) {
      ui4_fail = 24;
      break;
    }
    ShiftUi4FixedFuncCommandStream stream{};
    stream.abi_version = SHIFT_UI4_STREAM_ABI_VERSION;
    stream.frame_index = frames_run + 1u;
    stream.canvas_width = w;
    stream.canvas_height = h;
    stream.command_count = 3u;
    stream.command_bytes = ui4_bytes.data();
    stream.command_bytes_size = uint32_t(ui4_bytes.size());
    if (shift_render_submit_ui4_stream(dctx, &stream, err, sizeof(err)) != 0) {
      ui4_fail = 22;
      break;
    }
    vkResetCommandBuffer(dtgt.cmd, 0);
    vkResetFences(host.device, 1, &dtgt.fence);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(dtgt.cmd, &bi);
    ShiftFrameDesc f1{};
    f1.frame_seq = frames_run + 1u;
    f1.hud_only_diff_mode = 1u;
    f1.dt_sec = 0.016f;
    ShiftRenderTargetDesc rt{};
    rt.cmd = dtgt.cmd;
    rt.color_image = reinterpret_cast<ShiftVkObject>(dtgt.color_img);
    rt.color_view = reinterpret_cast<ShiftVkObject>(dtgt.color_view);
    rt.color_format = uint32_t(fmt);
    rt.color_final_layout = uint32_t(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    rt.width = w, rt.height = h;
    ShiftRenderFrameOutput out{};
    const int32_t rc1 = shift_render_record_frame(dctx, &f1, &rt, &out, err, sizeof(err));
    vkEndCommandBuffer(dtgt.cmd);
    if (rc1 != 0) {
      ui4_fail = 22;
      break;
    }
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &dtgt.cmd;
    {
      std::lock_guard<std::mutex> ql(host.queue_mutex[0]);
      if (vkQueueSubmit(host.queue0, 1, &si, dtgt.fence) != VK_SUCCESS) {
        ui4_fail = 25;
        break;
      }
    }
    vkWaitForFences(host.device, 1, &dtgt.fence, VK_TRUE, UINT64_MAX);
    ++frames_run;
    if (frames_run >= 64u && phase2_done.load(std::memory_order_acquire)) break;
  }
  phase2_thread.join();
  {
    std::lock_guard<std::mutex> ql(host.queue_mutex[0]);
    vkQueueWaitIdle(host.queue0);
  }
  dtgt.destroy(host.device);
  shift_render_destroy(dctx);
  if (ui4_fail != 0) {
    std::fprintf(stderr, "FAIL: Concurrent Phase-1 UI4 failed (rc=%d): %s\n", ui4_fail, err);
    return ui4_fail;
  }
  if (phase2_rc.load(std::memory_order_acquire) != 0) {
    std::fprintf(stderr, "FAIL: Concurrent Phase-2 prewarm failed: %s\n", phase2_err.c_str());
    return 23;
  }
  std::printf("deferred-3d-init GPU test: concurrent Phase-1 UI4 (%llu frames) + Phase-2 prewarm PASS\n",
              static_cast<unsigned long long>(frames_run));
  return 0;
}

int verify_player_motion_pass_gpu(HostVulkan& host, uint32_t w, uint32_t h, VkFormat fmt) {
  const std::filesystem::path fh1_root =
      std::getenv("SHIFT_TEST_FH1_GAME_ROOT")
          ? std::filesystem::path(std::getenv("SHIFT_TEST_FH1_GAME_ROOT"))
          : std::filesystem::path("C:/Users/neri/code/horizon1-recomp/.local/game/base");
  if (!std::filesystem::exists(fh1_root / "media" / "cars" / "MAZ_MX5SL_10.zip")) return 0;

  char err[512]{};
  ShiftBorrowedVulkanDesc pm_desc = make_borrowed_desc(host);
  pm_desc.msaa = 4;
  pm_desc.quality_preset = SHIFT_RENDER_QUALITY_ULTRA;
  ShiftRenderContext* pm_ctx = nullptr;
  if (shift_render_create(&pm_desc, &pm_ctx, err, sizeof(err)) != 0 || !pm_ctx) return 11;
  ShiftContentMountDesc mount{};
  const std::string root_s = fh1_root.string();
  mount.game_root = root_s.c_str();
  mount.game_id = "fh1";
  TargetObjects pm_tgt{};
  if (shift_render_mount_content(pm_ctx, &mount, err, sizeof(err)) != 0 ||
      shift_render_prewarm_ex(pm_ctx, w, h, uint32_t(fmt), 1, err, sizeof(err)) != 0 ||
      !pm_tgt.create(host, w, h, fmt)) {
    pm_tgt.destroy(host.device);
    shift_render_destroy(pm_ctx);
    return 12;
  }

  VkBuffer mv_rb = VK_NULL_HANDLE;
  VkDeviceMemory mv_mem = VK_NULL_HANDLE;
  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = VkDeviceSize(w) * h * 8u;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  vkCreateBuffer(host.device, &bci, nullptr, &mv_rb);
  VkMemoryRequirements bmr{};
  vkGetBufferMemoryRequirements(host.device, mv_rb, &bmr);
  VkMemoryAllocateInfo bmai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  bmai.allocationSize = bmr.size;
  bmai.memoryTypeIndex = find_mem_type(host.physical, bmr.memoryTypeBits,
                                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  vkAllocateMemory(host.device, &bmai, nullptr, &mv_mem);
  vkBindBufferMemory(host.device, mv_rb, mv_mem, 0);

  ShiftCarState pm_car{};
  pm_car.stable_id = 42;
  std::snprintf(pm_car.media_name, sizeof(pm_car.media_name), "MAZ_MX5SL_10");
  pm_car.orientation_quat[3] = 1.0f;
  pm_car.paint_rgb[0] = 0.85f, pm_car.paint_rgb[1] = 0.12f, pm_car.paint_rgb[2] = 0.12f;
  pm_car.is_player = 1, pm_car.fade_alpha = 1.0f, pm_car.speed_mps = 35.0f;
  shift_render_prewarm_car(pm_ctx, 0, "MAZ_MX5SL_10", 42);

  ShiftRenderFrameOutput pm_out{};
  uint64_t ready_frames = 0;
  for (uint64_t f = 0; f < 120 && ready_frames < 3; ++f) {
    if (shift_render_has_car_asset(pm_ctx, 42) == 0 && f > 0)
      std::this_thread::sleep_for(std::chrono::milliseconds(15));
    if (shift_render_has_car_asset(pm_ctx, 42) != 0) ++ready_frames;
    vkResetCommandBuffer(pm_tgt.cmd, 0);
    vkResetFences(host.device, 1, &pm_tgt.fence);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(pm_tgt.cmd, &bi);

    pm_car.position[2] = double(f) * 0.6;
    ShiftFrameDesc fr{};
    fr.frame_seq = f + 1;
    double eye[3] = {0.0, 1.4, pm_car.position[2] - 4.2};
    double tgt_pt[3] = {0.0, 0.7, pm_car.position[2]};
    build_test_vp(eye, tgt_pt, double(w) / double(h), fr.view_proj_d);
    std::memcpy(fr.eye_d, eye, sizeof(eye));
    fr.near_plane = 0.25f, fr.far_plane = 4000.0f;
    fr.proj00 = float(1.0 / (std::tan(30.0 * 3.14159265 / 180.0) * (double(w) / double(h))));
    fr.proj11 = -float(1.0 / std::tan(30.0 * 3.14159265 / 180.0));
    fr.time_of_day_sec = 45000.0f, fr.real_time_sec = float(f) * 0.016f, fr.dt_sec = 0.016f;
    fr.car_count = 1, fr.cars = &pm_car;

    ShiftRenderTargetDesc rt{};
    rt.cmd = pm_tgt.cmd;
    rt.color_image = reinterpret_cast<ShiftVkObject>(pm_tgt.color_img);
    rt.color_view = reinterpret_cast<ShiftVkObject>(pm_tgt.color_view);
    rt.color_format = uint32_t(fmt), rt.color_final_layout = uint32_t(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    rt.width = w, rt.height = h;
    if (shift_render_record_frame(pm_ctx, &fr, &rt, &pm_out, err, sizeof(err)) != 0) return 14;
    if (ready_frames == 3 && pm_out.motion_image != 0u) {
      auto mv_img = reinterpret_cast<VkImage>(pm_out.motion_image);
      VkImageMemoryBarrier2 b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
      b1.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
      b1.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
      b1.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT, b1.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
      b1.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      b1.srcQueueFamilyIndex = b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b1.image = mv_img, b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
      d1.imageMemoryBarrierCount = 1, d1.pImageMemoryBarriers = &b1;
      vkCmdPipelineBarrier2(pm_tgt.cmd, &d1);
      VkBufferImageCopy cp{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
      vkCmdCopyImageToBuffer(pm_tgt.cmd, mv_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, mv_rb, 1, &cp);
    }
    vkEndCommandBuffer(pm_tgt.cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &pm_tgt.cmd;
    vkQueueSubmit(host.queue0, 1, &si, pm_tgt.fence);
    vkWaitForFences(host.device, 1, &pm_tgt.fence, VK_TRUE, UINT64_MAX);
  }
  const int rc = check_player_motion_readback(host.device, mv_mem, w, h);
  vkDestroyBuffer(host.device, mv_rb, nullptr);
  vkFreeMemory(host.device, mv_mem, nullptr);
  pm_tgt.destroy(host.device);
  shift_render_destroy(pm_ctx);
  if (vkQueueWaitIdle(host.queue0) != VK_SUCCESS) return 15;
  return rc;
}

int verify_temporal_upscaler_motion_targets_stable(HostVulkan& host, VkFormat fmt) {
  // Regression test for Astra SGSR2 80% per-frame wait_idle()+create_targets() loop:
  // prewarm at 1024x576, resize to 960x540 with want_motion_vectors=1 and
  // SHIFT_POST_FX_TEMPORAL_UPSCALER (16u, which blocks post motion_blur), and verify
  // motion_view is non-null and handle-stable across 5 consecutive frames.
  ShiftBorrowedVulkanDesc desc = make_borrowed_desc(host);
  desc.quality_preset = SHIFT_RENDER_QUALITY_ULTRA;
  ShiftRenderContext* ctx = nullptr;
  char err[512]{};
  if (shift_render_create(&desc, &ctx, err, sizeof(err)) != 0 || !ctx) return 30;
  if (shift_render_prewarm_ex(ctx, 1024u, 576u, uint32_t(fmt), 1u, err, sizeof(err)) != 0) {
    shift_render_destroy(ctx);
    return 31;
  }
  constexpr uint32_t kW = 960u, kH = 540u;
  TargetObjects tgt{};
  if (!tgt.create(host, kW, kH, fmt)) {
    shift_render_destroy(ctx);
    return 32;
  }
  ShiftCarState car{};
  car.stable_id = 77;
  std::snprintf(car.media_name, sizeof(car.media_name), "test_sgsr2_car");
  car.orientation_quat[3] = 1.0f;
  car.is_player = 1;
  car.fade_alpha = 1.0f;
  ShiftVkObject stable_mv = 0u, stable_depth = 0u;
  int rc = 0;
  for (uint64_t f = 0; f < 5u; ++f) {
    vkResetCommandBuffer(tgt.cmd, 0);
    vkResetFences(host.device, 1, &tgt.fence);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(tgt.cmd, &bi);
    ShiftFrameDesc frame{};
    frame.frame_seq = f + 1u;
    double eye[3] = {0.0, 2.2, -6.5 + double(f) * 0.25};
    double tgt_pt[3] = {0.0, 0.8, double(f) * 0.25};
    build_test_vp(eye, tgt_pt, double(kW) / double(kH), frame.view_proj_d);
    std::memcpy(frame.eye_d, eye, sizeof(eye));
    frame.near_plane = 0.25f;
    frame.far_plane = 4000.0f;
    frame.proj00 = float(1.0 / (std::tan(30.0 * 3.14159265 / 180.0) * (double(kW) / double(kH))));
    frame.proj11 = -float(1.0 / std::tan(30.0 * 3.14159265 / 180.0));
    frame.time_of_day_sec = 45000.0f;
    frame.real_time_sec = float(f) * 0.016f;
    frame.dt_sec = 0.016f;
    frame.post_fx_flags = 16u;  // SHIFT_POST_FX_TEMPORAL_UPSCALER -> ps.motion_blur = false
    frame.want_motion_vectors = 1u;
    frame.car_count = 1u;
    frame.cars = &car;
    ShiftRenderTargetDesc target{};
    target.cmd = tgt.cmd;
    target.color_image = reinterpret_cast<ShiftVkObject>(tgt.color_img);
    target.color_view = reinterpret_cast<ShiftVkObject>(tgt.color_view);
    target.color_format = uint32_t(fmt);
    target.color_final_layout = uint32_t(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    target.width = kW;
    target.height = kH;
    ShiftRenderFrameOutput out{};
    if (shift_render_record_frame(ctx, &frame, &target, &out, err, sizeof(err)) != 0) {
      rc = 33;
      break;
    }
    vkEndCommandBuffer(tgt.cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1u;
    si.pCommandBuffers = &tgt.cmd;
    if (vkQueueSubmit(host.queue0, 1u, &si, tgt.fence) != VK_SUCCESS ||
        vkWaitForFences(host.device, 1u, &tgt.fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
      rc = 34;
      break;
    }
    if (out.motion_view == 0u || out.motion_width != kW || out.motion_height != kH || out.depth_view == 0u) {
      std::fprintf(stderr, "sgsr2 motion test f=%llu missing targets mv=%llu (%ux%u) depth=%llu\n",
                   static_cast<unsigned long long>(f), static_cast<unsigned long long>(out.motion_view),
                   out.motion_width, out.motion_height, static_cast<unsigned long long>(out.depth_view));
      rc = 35;
      break;
    }
    if (f == 0u) {
      stable_mv = out.motion_view;
      stable_depth = out.depth_view;
    } else if (out.motion_view != stable_mv || out.depth_view != stable_depth) {
      std::fprintf(stderr, "sgsr2 motion test f=%llu recreated targets (mv %llu->%llu depth %llu->%llu)\n",
                   static_cast<unsigned long long>(f), static_cast<unsigned long long>(stable_mv),
                   static_cast<unsigned long long>(out.motion_view), static_cast<unsigned long long>(stable_depth),
                   static_cast<unsigned long long>(out.depth_view));
      rc = 36;
      break;
    }
  }
  tgt.destroy(host.device);
  shift_render_destroy(ctx);
  if (vkQueueWaitIdle(host.queue0) != VK_SUCCESS) return 37;
  return rc;
}

}  // namespace

int main() {
  HostVulkan host{};
  if (!init_host_vulkan(host)) {
    std::fprintf(stderr, "forzatech_render_borrowed_tests: no Vulkan 1.3 device (skipping)\n");
    return 77;
  }

  const ShiftBorrowedVulkanDesc desc = make_borrowed_desc(host);

  char err[512]{};
  ShiftRenderContext* ctx = nullptr;
  if (shift_render_create(&desc, &ctx, err, sizeof(err)) != 0 || !ctx) {
    std::fprintf(stderr, "shift_render_create failed: %s\n", err);
    host.destroy();
    return 1;
  }

  constexpr uint32_t kW = 640, kH = 360;
  const VkFormat kFmt = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  TargetObjects tgt{};
  if (shift_render_prewarm(ctx, kW, kH, uint32_t(kFmt), err, sizeof(err)) != 0 || !tgt.create(host, kW, kH, kFmt)) {
    std::fprintf(stderr, "prewarm/target setup failed: %s\n", err);
    tgt.destroy(host.device);
    shift_render_destroy(ctx);
    host.destroy();
    return 2;
  }

  ShiftCarState car{};
  car.stable_id = 1;
  std::snprintf(car.media_name, sizeof(car.media_name), "test_car");
  car.orientation_quat[3] = 1.0f;
  car.paint_rgb[0] = 0.85f;
  car.paint_rgb[1] = 0.12f;
  car.paint_rgb[2] = 0.12f;
  car.is_player = 1;
  car.fade_alpha = 1.0f;

  ShiftRenderFrameOutput out{};
  for (uint64_t f = 0; f < 2; ++f) {
    vkResetCommandBuffer(tgt.cmd, 0);
    vkResetFences(host.device, 1, &tgt.fence);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(tgt.cmd, &bi);

    ShiftFrameDesc frame{};
    frame.frame_seq = f + 1;
    double eye[3] = {0.0, 2.2, -6.5};
    double tgt_pt[3] = {0.0, 0.8, 0.0};
    build_test_vp(eye, tgt_pt, double(kW) / double(kH), frame.view_proj_d);
    std::memcpy(frame.eye_d, eye, sizeof(eye));
    frame.near_plane = 0.25f;
    frame.far_plane = 4000.0f;
    frame.proj00 = float(1.0 / (std::tan(30.0 * 3.14159265 / 180.0) * (double(kW) / double(kH))));
    frame.proj11 = -float(1.0 / std::tan(30.0 * 3.14159265 / 180.0));
    frame.time_of_day_sec = 45000.0f;
    frame.real_time_sec = float(f) * 0.016f;
    frame.dt_sec = 0.016f;
    frame.car_count = 1;
    frame.cars = &car;

    ShiftRenderTargetDesc target{};
    target.cmd = tgt.cmd;
    target.color_image = reinterpret_cast<ShiftVkObject>(tgt.color_img);
    target.color_view = reinterpret_cast<ShiftVkObject>(tgt.color_view);
    target.color_format = uint32_t(kFmt);
    target.color_final_layout = uint32_t(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    target.width = kW;
    target.height = kH;

    if (shift_render_record_frame(ctx, &frame, &target, &out, err, sizeof(err)) != 0) {
      std::fprintf(stderr, "shift_render_record_frame failed: %s\n", err);
      return 6;
    }
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {kW, kH, 1};
    vkCmdCopyImageToBuffer(tgt.cmd, tgt.color_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, tgt.readback, 1, &copy);
    vkEndCommandBuffer(tgt.cmd);

    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &tgt.cmd;
    if (vkQueueSubmit(host.queue0, 1, &si, tgt.fence) != VK_SUCCESS) return 7;
    if (vkWaitForFences(host.device, 1, &tgt.fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) return 8;
  }

  void* mapped = nullptr;
  vkMapMemory(host.device, tgt.readback_mem, 0, VK_WHOLE_SIZE, 0, &mapped);
  const auto* px = static_cast<const uint32_t*>(mapped);
  uint32_t non_zero = 0;
  for (uint32_t i = 0; i < kW * kH; ++i) {
    if ((px[i] & 0x3FFFFFFFu) != 0u) ++non_zero;
  }
  vkUnmapMemory(host.device, tgt.readback_mem);
  std::printf("forzatech_render_borrowed_tests: non_zero=%u/%u lum=%.4f depth=%llu\n", non_zero, kW * kH,
              out.adapted_luminance, static_cast<unsigned long long>(out.depth_image));

  shift_render_destroy(ctx);
  if (vkQueueWaitIdle(host.queue0) != VK_SUCCESS) return 9;
  tgt.destroy(host.device);
  const int pm_rc = verify_player_motion_pass_gpu(host, kW, kH, kFmt);
  const int d3_rc = (pm_rc == 0) ? verify_deferred_3d_init_phase1_hud_then_3d(host, kW, kH, kFmt) : pm_rc;
  const int sg_rc = (d3_rc == 0) ? verify_temporal_upscaler_motion_targets_stable(host, kFmt) : d3_rc;
  host.destroy();
  if (sg_rc != 0) return sg_rc;
  return (non_zero > (kW * kH) / 4u && out.depth_image != 0u && out.output_is_pre_gamma_sqrt == 1u) ? 0 : 10;
}
