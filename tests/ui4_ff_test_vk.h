// Minimal headless Vulkan 1.3 + VMA + validation helper for UI4 fixed-function executor tests.
#pragma once

#include <volk.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui4_test {

inline bool near_f(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}
inline void append_bytes(std::vector<uint8_t>& dst, const void* src, size_t n) {
  const auto* p = static_cast<const uint8_t*>(src);
  dst.insert(dst.end(), p, p + n);
}
inline void pad4(std::vector<uint8_t>& dst) {
  while ((dst.size() & 3u) != 0u) dst.push_back(0u);
}
inline void set_id4(float m[16]) {
  std::memset(m, 0, 64u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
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
      static_cast<HeadlessVk*>(user)->val_errors.fetch_add(1);
      std::fprintf(stderr, "[vk-val ERROR] %s\n", data ? data->pMessage : "(null)");
    }
    return VK_FALSE;
  }

  bool init() {
    if (volkInitialize() != VK_SUCCESS) return false;
    uint32_t lc = 0;
    vkEnumerateInstanceLayerProperties(&lc, nullptr);
    std::vector<VkLayerProperties> lp(lc);
    vkEnumerateInstanceLayerProperties(&lc, lp.data());
    bool has_val = false;
    for (const auto& l : lp)
      if (std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0) has_val = true;

    std::vector<const char*> layers, exts;
    if (has_val) {
      layers.push_back("VK_LAYER_KHRONOS_validation");
      exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledLayerCount = uint32_t(layers.size());
    ici.ppEnabledLayerNames = layers.data();
    ici.enabledExtensionCount = uint32_t(exts.size());
    ici.ppEnabledExtensionNames = exts.data();
    if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) return false;
    volkLoadInstance(inst);
    if (has_val && vkCreateDebugUtilsMessengerEXT) {
      VkDebugUtilsMessengerCreateInfoEXT dci{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
      dci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
      dci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
      dci.pfnUserCallback = debug_cb;
      dci.pUserData = this;
      vkCreateDebugUtilsMessengerEXT(inst, &dci, nullptr, &messenger);
    }
    uint32_t pc = 0;
    vkEnumeratePhysicalDevices(inst, &pc, nullptr);
    if (pc == 0u) return false;
    std::vector<VkPhysicalDevice> pds(pc);
    vkEnumeratePhysicalDevices(inst, &pc, pds.data());
    for (VkPhysicalDevice pd : pds) {
      VkPhysicalDeviceProperties props{};
      vkGetPhysicalDeviceProperties(pd, &props);
      if (props.apiVersion < VK_API_VERSION_1_3) continue;
      uint32_t qc = 0;
      vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, nullptr);
      std::vector<VkQueueFamilyProperties> qps(qc);
      vkGetPhysicalDeviceQueueFamilyProperties(pd, &qc, qps.data());
      for (uint32_t i = 0; i < qc; ++i) {
        if ((qps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u) {
          phys = pd;
          qfam = i;
          break;
        }
      }
      if (phys) break;
    }
    if (!phys) return false;
    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = qfam;
    qci.queueCount = 1u;
    qci.pQueuePriorities = &prio;
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    f13.shaderDemoteToHelperInvocation = VK_TRUE;
    VkPhysicalDeviceFeatures supported_feats{};
    vkGetPhysicalDeviceFeatures(phys, &supported_feats);
    VkPhysicalDeviceFeatures enabled_feats{};
    if (supported_feats.samplerAnisotropy) enabled_feats.samplerAnisotropy = VK_TRUE;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &f13;
    dci.queueCreateInfoCount = 1u;
    dci.pQueueCreateInfos = &qci;
    dci.pEnabledFeatures = &enabled_feats;
    if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS) return false;
    volkLoadDevice(dev);
    vkGetDeviceQueue(dev, qfam, 0u, &queue);
    VmaVulkanFunctions vf{};
    vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci{};
    aci.physicalDevice = phys;
    aci.device = dev;
    aci.instance = inst;
    aci.vulkanApiVersion = VK_API_VERSION_1_3;
    aci.pVulkanFunctions = &vf;
    if (vmaCreateAllocator(&aci, &alloc) != VK_SUCCESS) return false;
    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = qfam;
    return vkCreateCommandPool(dev, &cpci, nullptr, &pool) == VK_SUCCESS;
  }

  void shutdown() {
    if (dev) vkDeviceWaitIdle(dev);
    if (pool && dev) vkDestroyCommandPool(dev, pool, nullptr);
    if (alloc) vmaDestroyAllocator(alloc);
    if (dev) vkDestroyDevice(dev, nullptr);
    if (messenger && inst && vkDestroyDebugUtilsMessengerEXT) vkDestroyDebugUtilsMessengerEXT(inst, messenger, nullptr);
    if (inst) vkDestroyInstance(inst, nullptr);
    inst = VK_NULL_HANDLE, messenger = VK_NULL_HANDLE, phys = VK_NULL_HANDLE, dev = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE, alloc = nullptr, pool = VK_NULL_HANDLE;
  }
};

}  // namespace ui4_test
