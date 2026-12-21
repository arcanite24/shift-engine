#include "render/particle_gpu_pool.h"

#include <vk_mem_alloc.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

#include "render/particle_native_textures.h"
#include "world/vfx.h"

namespace carview {
namespace {

constexpr uint32_t kMaxParticleDescriptorSets = 512u;

float srgb_u8_to_lin(uint8_t v) {
  const float c = float(v) / 255.0f;
  return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

uint8_t lin_to_srgb_u8(float c) {
  c = std::clamp(c, 0.0f, 1.0f);
  const float s = (c <= 0.0031308f) ? (c * 12.92f) : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
  return uint8_t(std::clamp(std::lround(double(s) * 255.0), 0l, 255l));
}

std::vector<uint8_t> make_soft_puff_rgba(uint32_t sz) {
  std::vector<uint8_t> rgba(size_t(sz) * sz * 4u, 0u);
  for (uint32_t y = 0u; y < sz; ++y) {
    const float ny = (float(y) + 0.5f) / float(sz) * 2.0f - 1.0f;
    for (uint32_t x = 0u; x < sz; ++x) {
      const float nx = (float(x) + 0.5f) / float(sz) * 2.0f - 1.0f;
      const float r = std::sqrt(nx * nx + ny * ny);
      const float ang = std::atan2(ny, nx);
      const float billow = 0.88f + 0.12f * std::sin(ang * 5.0f + r * 3.0f) * std::cos(ang * 3.0f - r * 2.0f);
      const float a = std::clamp(1.0f - r / billow, 0.0f, 1.0f);
      const float soft = a * a * (3.0f - 2.0f * a);
      const uint8_t shade = uint8_t(std::clamp(soft * 255.0f, 0.0f, 255.0f));
      uint8_t* o = rgba.data() + (size_t(y) * sz + x) * 4u;
      o[0] = shade;
      o[1] = shade;
      o[2] = shade;
      o[3] = uint8_t(std::clamp(soft * 245.0f, 0.0f, 255.0f));
    }
  }
  return rgba;
}

void destroy_tex_entry(VkDevice device, VmaAllocator allocator, VkImage& img, VkImageView& view, VmaAllocation& alloc) {
  if (view && device) vkDestroyImageView(device, view, nullptr);
  if (img && allocator) vmaDestroyImage(allocator, img, alloc);
  img = VK_NULL_HANDLE;
  view = VK_NULL_HANDLE;
  alloc = nullptr;
}

std::vector<std::vector<uint8_t>> build_mip_chain(const uint8_t* pixels, uint32_t w, uint32_t h, uint32_t mips,
                                                  bool srgb) {
  std::vector<std::vector<uint8_t>> chain(mips);
  chain[0].assign(pixels, pixels + size_t(w) * h * 4u);
  uint32_t mw = w, mh = h;
  for (uint32_t lvl = 1u; lvl < mips; ++lvl) {
    const uint32_t nw = std::max(1u, mw / 2u);
    const uint32_t nh = std::max(1u, mh / 2u);
    chain[lvl].resize(size_t(nw) * nh * 4u);
    const uint8_t* src = chain[lvl - 1u].data();
    uint8_t* out = chain[lvl].data();
    for (uint32_t y = 0u; y < nh; ++y) {
      const uint32_t sy0 = std::min(y * 2u, mh - 1u);
      const uint32_t sy1 = std::min(sy0 + 1u, mh - 1u);
      for (uint32_t x = 0u; x < nw; ++x) {
        const uint32_t sx0 = std::min(x * 2u, mw - 1u);
        const uint32_t sx1 = std::min(sx0 + 1u, mw - 1u);
        const uint8_t* p00 = src + (size_t(sy0) * mw + sx0) * 4u;
        const uint8_t* p10 = src + (size_t(sy0) * mw + sx1) * 4u;
        const uint8_t* p01 = src + (size_t(sy1) * mw + sx0) * 4u;
        const uint8_t* p11 = src + (size_t(sy1) * mw + sx1) * 4u;
        uint8_t* d = out + (size_t(y) * nw + x) * 4u;
        for (int c = 0; c < 3; ++c) {
          if (srgb) {
            const float avg = 0.25f * (srgb_u8_to_lin(p00[c]) + srgb_u8_to_lin(p10[c]) + srgb_u8_to_lin(p01[c]) +
                                       srgb_u8_to_lin(p11[c]));
            d[c] = lin_to_srgb_u8(avg);
          } else {
            d[c] = uint8_t((uint32_t(p00[c]) + p10[c] + p01[c] + p11[c] + 2u) / 4u);
          }
        }
        d[3] = uint8_t((uint32_t(p00[3]) + p10[3] + p01[3] + p11[3] + 2u) / 4u);
      }
    }
    mw = nw;
    mh = nh;
  }
  return chain;
}

struct PendingTexUpload {
  std::string name;
  uint32_t width = 1u;
  uint32_t height = 1u;
  uint32_t mips = 1u;
  bool is_white_grad = false;
  std::vector<std::vector<uint8_t>> chain;
  VkImage image = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  std::vector<VkBufferImageCopy> copies;
};

void record_batch_upload_cmds(VkCommandBuffer cmd, VkBuffer staging_buf, const std::vector<PendingTexUpload>& batch) {
  std::vector<VkImageMemoryBarrier2> bars(batch.size());
  for (size_t i = 0u; i < batch.size(); ++i) {
    auto& b = bars[i];
    b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = batch[i].image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, batch[i].mips, 0u, 1u};
  }
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = uint32_t(bars.size());
  dep.pImageMemoryBarriers = bars.data();
  vkCmdPipelineBarrier2(cmd, &dep);
  for (const auto& item : batch) {
    vkCmdCopyBufferToImage(cmd, staging_buf, item.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           uint32_t(item.copies.size()), item.copies.data());
  }
  for (size_t i = 0u; i < batch.size(); ++i) {
    auto& b = bars[i];
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }
  vkCmdPipelineBarrier2(cmd, &dep);
}

bool flush_batched_uploads(VkDevice device, VmaAllocator allocator, const ParticleGpuPool::ImmediateFn& immediate_fn,
                           std::vector<PendingTexUpload>& batch, std::string& error) {
  VkDeviceSize total_bytes = 0u;
  for (auto& item : batch) {
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_SRGB;
    ici.extent = {item.width, item.height, 1u};
    ici.mipLevels = item.mips;
    ici.arrayLayers = 1u;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(allocator, &ici, &aci, &item.image, &item.alloc, nullptr) != VK_SUCCESS) {
      error = "particle image alloc";
      return false;
    }
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = item.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R8G8B8A8_SRGB;
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, item.mips, 0u, 1u};
    if (vkCreateImageView(device, &vci, nullptr, &item.view) != VK_SUCCESS) {
      error = "particle image view";
      return false;
    }
    item.copies.resize(item.mips);
    uint32_t mw = item.width, mh = item.height;
    for (uint32_t lvl = 0u; lvl < item.mips; ++lvl) {
      total_bytes = (total_bytes + 15u) & ~VkDeviceSize(15u);
      item.copies[lvl] = {total_bytes, 0u, 0u, {VK_IMAGE_ASPECT_COLOR_BIT, lvl, 0u, 1u}, {0, 0, 0}, {mw, mh, 1u}};
      total_bytes += VkDeviceSize(item.chain[lvl].size());
      mw = std::max(1u, mw / 2u);
      mh = std::max(1u, mh / 2u);
    }
  }

  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = std::max<VkDeviceSize>(total_bytes, 64u);
  bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo st_aci{};
  st_aci.usage = VMA_MEMORY_USAGE_AUTO;
  st_aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VkBuffer staging_buf = VK_NULL_HANDLE;
  VmaAllocation staging_alloc = nullptr;
  VmaAllocationInfo st_info{};
  if (vmaCreateBuffer(allocator, &bci, &st_aci, &staging_buf, &staging_alloc, &st_info) != VK_SUCCESS) {
    error = "particle batch staging";
    return false;
  }
  auto* mapped = static_cast<uint8_t*>(st_info.pMappedData);
  for (const auto& item : batch) {
    for (uint32_t lvl = 0u; lvl < item.mips; ++lvl) {
      std::memcpy(mapped + item.copies[lvl].bufferOffset, item.chain[lvl].data(), item.chain[lvl].size());
    }
  }
  vmaFlushAllocation(allocator, staging_alloc, 0u, total_bytes);

  const bool ok =
      immediate_fn([staging_buf, &batch](VkCommandBuffer cmd) { record_batch_upload_cmds(cmd, staging_buf, batch); });
  vmaDestroyBuffer(allocator, staging_buf, staging_alloc);
  if (!ok) error = "particle batch upload failed";
  return ok;
}

}  // namespace

bool ParticleGpuPool::upload_rgba_mips(VkDevice, VmaAllocator, const ImmediateFn&, const uint8_t*, uint32_t, uint32_t,
                                       uint32_t, bool, NativeTexEntry&, const char*, std::string&) {
  return false;
}

bool ParticleGpuPool::init(VkDevice device, VmaAllocator allocator, const ImmediateFn& immediate_fn,
                           const world::ParticleLibrary* lib, VkImageView fallback_depth_view, VkSampler tex_sampler,
                           VkSampler depth_sampler, VkDescriptorSetLayout set_layout, std::string& error) {
  destroy(device, allocator);
  tex_sampler_ = tex_sampler;
  depth_sampler_ = depth_sampler;
  set_layout_ = set_layout;
  fallback_depth_ = fallback_depth_view;

  VkSamplerCreateInfo gs{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  gs.magFilter = gs.minFilter = VK_FILTER_LINEAR;
  gs.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  gs.minLod = 0.0f;
  gs.maxLod = 0.0f;
  gs.addressModeU = gs.addressModeV = gs.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  if (vkCreateSampler(device, &gs, nullptr, &grad_sampler_) != VK_SUCCESS) {
    error = "particle gradient sampler";
    return false;
  }

  std::vector<PendingTexUpload> batch;
  batch.reserve(80u);
  auto enqueue = [&](const std::string& name, const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t mips,
                     bool is_white_grad) {
    PendingTexUpload u{};
    u.name = name;
    u.width = w;
    u.height = h;
    u.mips = std::max(1u, mips);
    u.is_white_grad = is_white_grad;
    u.chain = build_mip_chain(rgba, w, h, u.mips, true);
    batch.push_back(std::move(u));
  };

  const auto puff = make_soft_puff_rgba(64u);
  enqueue("", puff.data(), 64u, 64u, compute_native_particle_mips(64u, 64u), false);
  const std::vector<uint8_t> white4(4u * 4u * 4u, 255u);
  enqueue("", white4.data(), 4u, 4u, 1u, true);

  if (lib) {
    std::unordered_set<std::string> grad_names;
    for (const auto& [ename, def] : lib->effects()) {
      (void)ename;
      if (!def.texture2_name.empty()) grad_names.insert(def.texture2_name);
    }
    for (const auto& xname : lib->xds_names()) {
      if (xname.find("_grad") != std::string::npos) grad_names.insert(xname);
    }
    std::unordered_set<std::string> seen;
    auto collect_one = [&](const std::string& tname) {
      if (tname.empty() || !seen.insert(tname).second) return;
      fh1::RgbaImage img{};
      if (!lib->decode_texture(tname, img)) return;
      const bool is_grad = grad_names.count(tname) != 0u;
      if (!prepare_native_particle_image(img.rgba.data(), img.rgba.size(), img.width, img.height, is_grad)) return;
      const uint32_t mips = is_grad ? 1u : compute_native_particle_mips(img.width, img.height);
      enqueue(tname, img.rgba.data(), img.width, img.height, mips, false);
    };
    for (const auto& [ename, def] : lib->effects()) {
      (void)ename;
      collect_one(def.texture_name);
      collect_one(def.texture2_name);
    }
    for (const auto& xname : lib->xds_names()) collect_one(xname);
  }

  if (!flush_batched_uploads(device, allocator, immediate_fn, batch, error)) {
    for (auto& item : batch) destroy_tex_entry(device, allocator, item.image, item.view, item.alloc);
    destroy(device, allocator);
    return false;
  }

  for (auto& item : batch) {
    NativeTexEntry ent{item.image, item.view, item.alloc, item.width, item.height};
    if (item.is_white_grad) {
      white_grad_ = ent;
    } else {
      if (!item.name.empty()) name_to_slot_[item.name] = uint16_t(textures_.size());
      textures_.push_back(ent);
    }
  }

  VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMaxParticleDescriptorSets * 3u};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets = kMaxParticleDescriptorSets;
  dpi.poolSizeCount = 1u;
  dpi.pPoolSizes = &ps;
  if (vkCreateDescriptorPool(device, &dpi, nullptr, &pool_) != VK_SUCCESS) {
    error = "particle descriptor pool";
    destroy(device, allocator);
    return false;
  }
  (void)get_or_create_set(device, 0u, 0u);
  return true;
}

void ParticleGpuPool::destroy(VkDevice device, VmaAllocator allocator) {
  if (device) {
    if (pool_) vkDestroyDescriptorPool(device, pool_, nullptr);
    if (grad_sampler_) vkDestroySampler(device, grad_sampler_, nullptr);
  }
  pool_ = VK_NULL_HANDLE;
  grad_sampler_ = VK_NULL_HANDLE;
  for (auto& t : textures_) destroy_tex_entry(device, allocator, t.image, t.view, t.alloc);
  textures_.clear();
  name_to_slot_.clear();
  destroy_tex_entry(device, allocator, white_grad_.image, white_grad_.view, white_grad_.alloc);
  pair_sets_.clear();
  bound_depth_ = VK_NULL_HANDLE;
  bound_target_gen_ = 0u;
  clear_runs();
}

void ParticleGpuPool::sync_depth_view(VkDevice device, VkImageView depth_view, uint32_t target_gen) {
  if (!device || !depth_view || !pool_) return;
  if (depth_view == bound_depth_ && target_gen == bound_target_gen_) return;
  bound_depth_ = depth_view;
  bound_target_gen_ = target_gen;
  VkDescriptorImageInfo depth_info{depth_sampler_ ? depth_sampler_ : tex_sampler_, bound_depth_,
                                   VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  for (const auto& [key, set] : pair_sets_) {
    (void)key;
    VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wd.dstSet = set;
    wd.dstBinding = 1u;
    wd.descriptorCount = 1u;
    wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wd.pImageInfo = &depth_info;
    vkUpdateDescriptorSets(device, 1u, &wd, 0u, nullptr);
  }
}

uint16_t ParticleGpuPool::resolve_slot(const std::string& tex_name) const {
  const auto it = name_to_slot_.find(tex_name);
  return (it != name_to_slot_.end()) ? it->second : uint16_t(0u);
}

std::pair<uint32_t, uint32_t> ParticleGpuPool::texture_dims(uint16_t slot) const {
  if (slot < textures_.size()) return {textures_[slot].width, textures_[slot].height};
  return {64u, 64u};
}

void ParticleGpuPool::clear_runs() {
  main_alpha_runs_.clear();
  main_add_runs_.clear();
  mirror_alpha_runs_.clear();
  mirror_add_runs_.clear();
}

void ParticleGpuPool::append_run(bool additive, bool mirror, uint32_t first_instance, uint32_t count,
                                 uint16_t prim_slot, uint16_t grad_slot) {
  if (count == 0u) return;
  auto& vec =
      additive ? (mirror ? mirror_add_runs_ : main_add_runs_) : (mirror ? mirror_alpha_runs_ : main_alpha_runs_);
  if (!vec.empty() && vec.back().prim_slot == prim_slot && vec.back().grad_slot == grad_slot &&
      vec.back().first_instance + vec.back().instance_count == first_instance) {
    vec.back().instance_count += count;
    return;
  }
  vec.push_back({first_instance, count, prim_slot, grad_slot});
}

VkDescriptorSet ParticleGpuPool::get_or_create_set(VkDevice device, uint16_t prim_slot, uint16_t grad_slot) {
  const uint16_t p = (prim_slot < textures_.size()) ? prim_slot : uint16_t(0u);
  const uint16_t g = (grad_slot < textures_.size()) ? grad_slot : uint16_t(0u);
  const uint32_t key = (uint32_t(p) << 16u) | uint32_t(g);
  if (const auto it = pair_sets_.find(key); it != pair_sets_.end()) return it->second;
  if (!pool_ || !set_layout_ || pair_sets_.size() >= kMaxParticleDescriptorSets) {
    const auto fb = pair_sets_.find(0u);
    return (fb != pair_sets_.end()) ? fb->second : VK_NULL_HANDLE;
  }
  VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dai.descriptorPool = pool_;
  dai.descriptorSetCount = 1u;
  dai.pSetLayouts = &set_layout_;
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(device, &dai, &set) != VK_SUCCESS) {
    const auto fb = pair_sets_.find(0u);
    return (fb != pair_sets_.end()) ? fb->second : VK_NULL_HANDLE;
  }
  VkDescriptorImageInfo prim_info{tex_sampler_, textures_[p].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkImageView dview = bound_depth_ ? bound_depth_ : fallback_depth_;
  const VkImageLayout dlay =
      bound_depth_ ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkDescriptorImageInfo depth_info{depth_sampler_ ? depth_sampler_ : tex_sampler_, dview, dlay};
  VkDescriptorImageInfo grad_info{grad_sampler_, (g > 0u) ? textures_[g].view : white_grad_.view,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                               {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                               {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
  w[0].dstSet = set;
  w[0].dstBinding = 0u;
  w[0].descriptorCount = 1u;
  w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w[0].pImageInfo = &prim_info;
  w[1].dstSet = set;
  w[1].dstBinding = 1u;
  w[1].descriptorCount = 1u;
  w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w[1].pImageInfo = &depth_info;
  w[2].dstSet = set;
  w[2].dstBinding = 2u;
  w[2].descriptorCount = 1u;
  w[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w[2].pImageInfo = &grad_info;
  vkUpdateDescriptorSets(device, 3u, w, 0u, nullptr);
  pair_sets_.emplace(key, set);
  return set;
}

void ParticleGpuPool::record_runs(VkDevice device, VkCommandBuffer cmd, VkPipeline pipe, VkPipelineLayout layout,
                                  VkDescriptorSet frame_set, VkBuffer vb, VkDeviceSize vb_offset, const void* push_data,
                                  uint32_t push_bytes, bool additive, bool mirror) {
  if (!pipe || !layout || !frame_set) return;
  const auto& runs =
      additive ? (mirror ? mirror_add_runs_ : main_add_runs_) : (mirror ? mirror_alpha_runs_ : main_alpha_runs_);
  if (runs.empty()) return;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, push_bytes, push_data);
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vb, &vb_offset);
  VkDescriptorSet last_set = VK_NULL_HANDLE;
  for (const auto& run : runs) {
    const VkDescriptorSet pset = get_or_create_set(device, run.prim_slot, run.grad_slot);
    if (!pset) continue;
    if (pset != last_set) {
      const VkDescriptorSet sets[2] = {frame_set, pset};
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0u, 2u, sets, 0u, nullptr);
      last_set = pset;
    }
    vkCmdDraw(cmd, 6u, run.instance_count, 0u, run.first_instance);
  }
}

}  // namespace carview
