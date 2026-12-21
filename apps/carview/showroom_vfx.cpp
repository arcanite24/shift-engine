#include "showroom_internal.h"

#include "particle_frag_spv.h"
#include "particle_vert_spv.h"
#include "render/particle_gpu_pool.h"
#include "render/particle_native_textures.h"
#include "skid_frag_spv.h"
#include "skid_vert_spv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <unordered_set>

#include "cars/mods.h"
#include "fh1data/archive.h"
#include "fh1data/xds.h"

namespace carview {

std::filesystem::path resolve_world_game_root(const void* host_key);

namespace {

bool load_retail_treadmark(const std::filesystem::path& game_root, fh1::RgbaImage& out) {
  if (game_root.empty()) return false;
  std::error_code ec;
  const std::filesystem::path loose_cands[] = {
      game_root / "media" / "tracks" / "treadmark.xds",
      game_root / "media" / "tracks" / "Treadmark.xds",
      game_root / "Media" / "Tracks" / "treadmark.xds",
  };
  for (const auto& p : loose_cands) {
    if (!std::filesystem::exists(p, ec)) continue;
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) continue;
    const auto sz = f.tellg();
    if (sz <= 0 || sz > 16 * 1024 * 1024) continue;
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(bytes.data()), sz)) continue;
    const auto dec = fh1::decode_xds(bytes, false);
    if ((dec.status == fh1::XdsStatus::kOk || dec.status == fh1::XdsStatus::kBaseOnly) && !dec.levels.empty() &&
        dec.levels[0].width >= 32 && dec.levels[0].height >= 32) {
      out = dec.levels[0];
      return true;
    }
  }
  // Fallback search inside media/cars/Shared.zip if present there.
  const auto shared_zip = game_root / "media" / "cars" / "Shared.zip";
  if (std::filesystem::exists(shared_zip, ec)) {
    if (auto ar = fh1::Archive::open(shared_zip, nullptr)) {
      for (const auto& m : ar->members()) {
        if (lower(m.name).find("treadmark.xds") != std::string::npos) {
          const auto rd = ar->read(m);
          if (rd.ok() && !rd.data.empty()) {
            const auto dec = fh1::decode_xds(rd.data, false);
            if ((dec.status == fh1::XdsStatus::kOk || dec.status == fh1::XdsStatus::kBaseOnly) &&
                !dec.levels.empty() && dec.levels[0].width >= 32 && dec.levels[0].height >= 32) {
              out = dec.levels[0];
              return true;
            }
          }
        }
      }
    }
  }
  return false;
}

std::vector<uint8_t> crop_rgba_band(const fh1::RgbaImage& src, uint32_t x0, uint32_t w) {
  std::vector<uint8_t> out(size_t(w) * src.height * 4, 0);
  for (uint32_t y = 0; y < src.height; ++y) {
    const uint8_t* s = src.rgba.data() + (size_t(y) * src.width + x0) * 4;
    uint8_t* d = out.data() + size_t(y) * w * 4;
    std::memcpy(d, s, size_t(w) * 4);
  }
  return out;
}

uint32_t full_mip_count(uint32_t w, uint32_t h) {
  uint32_t m = 1;
  uint32_t d = std::min(w, h);
  while (d > 1u) {
    d /= 2u;
    ++m;
  }
  return m;
}

std::vector<uint8_t> make_skid_texture(uint32_t sz, bool is_rut) {
  std::vector<uint8_t> rgba(size_t(sz) * sz * 4, 0);
  auto hash2 = [](int x, int y) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
  };
  for (uint32_t y = 0; y < sz; ++y) {
    const float v = float(y) / float(sz);
    for (uint32_t x = 0; x < sz; ++x) {
      const float u = float(x) / float(sz);
      const float edge = std::sin(std::clamp(u, 0.0f, 1.0f) * 3.14159265f);
      const float n = hash2(int(x / 2), int(y / 2)) * 0.35f + hash2(int(x), int(y)) * 0.15f;
      uint8_t* o = rgba.data() + (size_t(y) * sz + size_t(x)) * 4;
      if (!is_rut) {
        // Asphalt rubber: 4 longitudinal tyre-tread ribs with feathered edges.
        const float ribs = 0.65f + 0.35f * std::pow(std::fabs(std::sin(u * 4.0f * 3.14159265f)), 0.45f);
        const float streak = 0.85f + 0.15f * std::sin(v * 12.566f + u * 25.0f);
        const float a = std::clamp(std::pow(edge, 0.45f) * ribs * streak * (0.85f + 0.2f * n), 0.0f, 1.0f);
        o[0] = 28;
        o[1] = 28;
        o[2] = 30;
        o[3] = uint8_t(a * 240.0f);
      } else {
        // Dirt/gravel rut: darker depressed centre + pale dusty shoulder ridges + tread chevrons.
        const float chev = 0.80f + 0.20f * std::sin((v * 14.0f + std::fabs(u - 0.5f) * 8.0f) * 6.28318f);
        const float ridge = std::exp(-std::pow((std::fabs(u - 0.5f) - 0.38f) / 0.12f, 2.0f));
        const float shade = std::clamp(0.62f + 0.32f * ridge + 0.12f * n, 0.0f, 1.0f) * chev;
        const float a = std::clamp(std::pow(edge, 0.55f) * (0.78f + 0.22f * ridge) * (0.82f + 0.25f * n), 0.0f, 1.0f);
        o[0] = uint8_t(std::clamp(shade * 235.0f, 0.0f, 255.0f));
        o[1] = uint8_t(std::clamp(shade * 212.0f, 0.0f, 255.0f));
        o[2] = uint8_t(std::clamp(shade * 180.0f, 0.0f, 255.0f));
        o[3] = uint8_t(a * 225.0f);
      }
    }
  }
  return rgba;
}

}  // namespace

bool Showroom::init_vfx(const world::ParticleLibrary* lib, std::string& error) {
  if (guest_ || !r_.device_) return true;
  if (vfx_ready_) return true;
  auto upload_rgba_image_mips = [&](const uint8_t* pixels, uint32_t w, uint32_t h, uint32_t mip_levels, bool srgb,
                                    GpuTexture& dst, const char* label) -> bool {
    mip_levels = std::max(1u, mip_levels);
    // Build sRGB-correct 2x2 box-filtered mip chain up to mip_levels (stops before cell boundaries merge).
    std::vector<std::vector<uint8_t>> mips(mip_levels);
    mips[0].assign(pixels, pixels + size_t(w) * h * 4);
    uint32_t mw = w, mh = h;
    auto u8_to_lin = [&](uint8_t v) -> float {
      const float c = float(v) / 255.0f;
      return srgb ? srgb_to_linear(c) : c;
    };
    auto lin_to_u8 = [&](float c) -> uint8_t {
      c = std::clamp(c, 0.0f, 1.0f);
      const float s = srgb ? (c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f) : c;
      return uint8_t(std::clamp(std::lround(double(s) * 255.0), 0l, 255l));
    };
    for (uint32_t lvl = 1; lvl < mip_levels; ++lvl) {
      const uint32_t nw = std::max(1u, mw / 2u);
      const uint32_t nh = std::max(1u, mh / 2u);
      mips[lvl].resize(size_t(nw) * nh * 4);
      const uint8_t* src = mips[lvl - 1].data();
      uint8_t* o = mips[lvl].data();
      for (uint32_t y = 0; y < nh; ++y) {
        const uint32_t sy0 = std::min(y * 2u, mh - 1u);
        const uint32_t sy1 = std::min(sy0 + 1u, mh - 1u);
        for (uint32_t x = 0; x < nw; ++x) {
          const uint32_t sx0 = std::min(x * 2u, mw - 1u);
          const uint32_t sx1 = std::min(sx0 + 1u, mw - 1u);
          const uint8_t* p00 = src + (size_t(sy0) * mw + sx0) * 4;
          const uint8_t* p10 = src + (size_t(sy0) * mw + sx1) * 4;
          const uint8_t* p01 = src + (size_t(sy1) * mw + sx0) * 4;
          const uint8_t* p11 = src + (size_t(sy1) * mw + sx1) * 4;
          uint8_t* d = o + (size_t(y) * nw + x) * 4;
          for (int c = 0; c < 3; ++c) {
            const float avg = 0.25f * (u8_to_lin(p00[c]) + u8_to_lin(p10[c]) + u8_to_lin(p01[c]) + u8_to_lin(p11[c]));
            d[c] = lin_to_u8(avg);
          }
          d[3] = uint8_t((uint32_t(p00[3]) + p10[3] + p01[3] + p11[3] + 2u) / 4u);
        }
      }
      mw = nw;
      mh = nh;
    }
    VkDeviceSize total_bytes = 0;
    std::vector<VkBufferImageCopy> copies(mip_levels);
    mw = w;
    mh = h;
    for (uint32_t lvl = 0; lvl < mip_levels; ++lvl) {
      copies[lvl] = {};
      copies[lvl].bufferOffset = total_bytes;
      copies[lvl].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, lvl, 0, 1};
      copies[lvl].imageExtent = {mw, mh, 1};
      total_bytes += mips[lvl].size();
      mw = std::max(1u, mw / 2u);
      mh = std::max(1u, mh / 2u);
    }
    Renderer::Buffer staging;
    if (!r_.create_buffer(total_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging)) {
      error = std::string(label) + " staging";
      return false;
    }
    void* mapped = nullptr;
    if (vmaMapMemory(r_.allocator_, staging.allocation, &mapped) != VK_SUCCESS) {
      r_.destroy_buffer(staging);
      error = std::string(label) + " map";
      return false;
    }
    auto* mp = static_cast<uint8_t*>(mapped);
    for (uint32_t lvl = 0; lvl < mip_levels; ++lvl) {
      std::memcpy(mp + copies[lvl].bufferOffset, mips[lvl].data(), mips[lvl].size());
    }
    vmaUnmapMemory(r_.allocator_, staging.allocation);
    const VkFormat fmt = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    if (!r_.create_image(w, h, mip_levels, fmt, VK_SAMPLE_COUNT_1_BIT,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                         dst)) {
      r_.destroy_buffer(staging);
      error = std::string(label) + " image";
      return false;
    }
    const bool ok = r_.submit_once([&](VkCommandBuffer cmd) {
      VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
      b.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
      b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
      b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
      b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.image = dst.image;
      b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mip_levels, 0, 1};
      VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
      dep.imageMemoryBarrierCount = 1;
      dep.pImageMemoryBarriers = &b;
      vkCmdPipelineBarrier2(cmd, &dep);
      vkCmdCopyBufferToImage(cmd, staging.buffer, dst.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             uint32_t(copies.size()), copies.data());
      b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
      b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
      b.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
      b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
      b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      vkCmdPipelineBarrier2(cmd, &dep);
    });
    r_.destroy_buffer(staging);
    if (!ok) error = std::string(label) + " upload";
    return ok;
  };
  // Load retail media/tracks/treadmark.xds (512x128 4-column strip: col 0 = asphalt rubber, col 1 = dirt/gravel rut),
  // falling back cleanly to procedural skid textures when unavailable.
  fh1::RgbaImage retail_tm;
  bool uploaded_retail_skids = false;
  if (load_retail_treadmark(!options_.game_root.empty() ? options_.game_root : resolve_world_game_root(nullptr),
                            retail_tm)) {
    if (retail_tm.width >= retail_tm.height * 4u) {
      const uint32_t col_w = retail_tm.width / 4u;
      const auto col0_band = crop_rgba_band(retail_tm, 0u, col_w);
      const auto col1_band = crop_rgba_band(retail_tm, col_w, col_w);
      const uint32_t mips = full_mip_count(col_w, retail_tm.height);
      if (upload_rgba_image_mips(col0_band.data(), col_w, retail_tm.height, mips, true, skid_asphalt_tex_,
                                 "skid asphalt") &&
          upload_rgba_image_mips(col1_band.data(), col_w, retail_tm.height, mips, true, skid_rut_tex_, "skid rut")) {
        uploaded_retail_skids = true;
      }
    } else {
      const uint32_t mips = full_mip_count(retail_tm.width, retail_tm.height);
      if (upload_rgba_image_mips(retail_tm.rgba.data(), retail_tm.width, retail_tm.height, mips, true,
                                 skid_asphalt_tex_, "skid asphalt") &&
          upload_rgba_image_mips(retail_tm.rgba.data(), retail_tm.width, retail_tm.height, mips, true, skid_rut_tex_,
                                 "skid rut")) {
        uploaded_retail_skids = true;
      }
    }
  }
  if (!uploaded_retail_skids) {
    const auto skid_asph = make_skid_texture(256, false);
    const auto skid_rut = make_skid_texture(256, true);
    if (!upload_rgba_image_mips(skid_asph.data(), 256, 256, 8u, true, skid_asphalt_tex_, "skid asphalt")) return false;
    if (!upload_rgba_image_mips(skid_rut.data(), 256, 256, 8u, true, skid_rut_tex_, "skid rut")) return false;
  }
  // 2. Samplers (trilinear mipmapping for particle atlas & skidmarks; dedicated NEAREST
  // clamp sampler for D32_SFLOAT scene_depth soft-particle reads to avoid silhouette halos, WLD-31).
  VkSamplerCreateInfo psamp{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  psamp.magFilter = psamp.minFilter = VK_FILTER_LINEAR;
  psamp.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
  psamp.minLod = 0.0f;
  psamp.maxLod = 12.0f;
  psamp.addressModeU = psamp.addressModeV = psamp.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VK_TRY(vkCreateSampler(r_.device_, &psamp, nullptr, &particle_sampler_), "particle sampler");
  VkSamplerCreateInfo pdsamp{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  pdsamp.magFilter = pdsamp.minFilter = VK_FILTER_NEAREST;
  pdsamp.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  pdsamp.minLod = 0.0f;
  pdsamp.maxLod = 0.0f;
  pdsamp.anisotropyEnable = VK_FALSE;
  pdsamp.maxAnisotropy = 1.0f;
  pdsamp.addressModeU = pdsamp.addressModeV = pdsamp.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VK_TRY(vkCreateSampler(r_.device_, &pdsamp, nullptr, &particle_depth_sampler_), "particle depth sampler");
  VkSamplerCreateInfo ssamp = psamp;
  ssamp.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  ssamp.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
  ssamp.maxLod = 12.0f;
  ssamp.anisotropyEnable = r_.sampler_anisotropy() > 1.0f ? VK_TRUE : VK_FALSE;
  ssamp.maxAnisotropy = r_.sampler_anisotropy();
  VK_TRY(vkCreateSampler(r_.device_, &ssamp, nullptr, &skid_sampler_), "skid sampler");
  // 3. Mapped host-visible dynamic buffers.
  if (!create_dyn_buffer(particle_buf_, VkDeviceSize(kMaxParticleGpu) * sizeof(ParticleGpu), error)) {
    error = "particle instance buffer";
    return false;
  }
#ifdef __ANDROID__
  const uint32_t debris_cap_verts = low_memory_mode_ ? 16384u : 32768u;
  const uint32_t spectator_cap_verts = 32768u;
#else
  const uint32_t debris_cap_verts = kMaxDebrisVerts;
  const uint32_t spectator_cap_verts = kMaxSpectatorVerts;
#endif
  if (!create_dyn_buffer(skid_asphalt_buf_, VkDeviceSize(kMaxSkidVerts) * sizeof(SkidGpuVertex), error) ||
      !create_dyn_buffer(skid_rut_buf_, VkDeviceSize(kMaxSkidVerts) * sizeof(SkidGpuVertex), error) ||
      !create_dyn_buffer(debris_buf_, VkDeviceSize(debris_cap_verts) * sizeof(WorldVertex), error) ||
      !create_dyn_buffer(showcase_buf_, VkDeviceSize(kMaxShowcaseVerts) * sizeof(WorldVertex), error) ||
      !create_dyn_buffer(driver_buf_, VkDeviceSize(kMaxDriverVerts) * sizeof(WorldVertex), error)) {
    error = "skidmark/debris/driver vertex buffers";
    return false;
  }
  if (!options_.game_root.empty()) {
    std::string spec_err;
    bool anim_ok = false;
    if (auto* shared_anim = world::AnimatedWorldSystem::shared()) {
      // Reuse the single DriveApp-initialized AnimatedWorldSystem (including real TrackPostConfig
      // crowd tints/LOD distances, parsed .pgeo objects, and active Colorado/Rally world state).
      spectator_anim_.share_from(*shared_anim);
      anim_ok = spectator_anim_.catalog().has_3d_spectators();
    } else if (!low_memory_mode_) {
      world::TrackPostConfig post_cfg{};
      post_cfg.load_file(options_.game_root / "media" / "tracks" / "colorado" / "TrackSettings.xml");
      anim_ok = spectator_anim_.init(options_.game_root / "media", post_cfg, &spec_err) &&
                spectator_anim_.catalog().has_3d_spectators();
    }
    if (anim_ok) {
      const auto& cat = spectator_anim_.catalog();
      if (!cat.atlas_rgba.empty() &&
          upload_rgba_image_mips(cat.atlas_rgba.data(), world::SpectatorCatalog::kAtlasSize,
                                 world::SpectatorCatalog::kAtlasSize, world::SpectatorCatalog::kAtlasMipLevels, true,
                                 spectator_atlas_, "spectator atlas") &&
          gpu_textures_.size() >= 2 && allocate_world_set(spectator_set_, spec_err) &&
          create_dyn_buffer(spectator_buf_, VkDeviceSize(spectator_cap_verts) * sizeof(WorldVertex), spec_err)) {
#ifdef __ANDROID__
        // Free the 16 MiB CPU-side 2048x2048 RGBA spectator atlas once uploaded to GPU.
        if (!r_.rt_supported()) {
          const_cast<world::SpectatorCatalog&>(cat).release_atlas_rgba();
        }
#endif
        // Bind spectator atlas to albedo (0) and light_map (3) for night stage light bounce.
        const VkImageView white = gpu_textures_[0].view;
        const VkImageView flat_n = flat_normal_tex_.view ? flat_normal_tex_.view : white;
        const VkImageView views[8] = {spectator_atlas_.view, white, white, spectator_atlas_.view,
                                      flat_n,                white, white, white};
        VkDescriptorImageInfo imgs[8];
        VkWriteDescriptorSet writes[8];
        for (uint32_t b = 0; b < 8; ++b) {
          imgs[b] = {sampler_, views[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
          writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
          writes[b].dstSet = spectator_set_;
          writes[b].dstBinding = b;
          writes[b].descriptorCount = 1;
          writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
          writes[b].pImageInfo = &imgs[b];
        }
        vkUpdateDescriptorSets(r_.device_, 8, writes, 0, nullptr);
        upload_spectator_sprites_tex(cat);
      }
    }
  }
  update_driver_mesh(driver_wheel_rad_);
  // 4. Descriptor sets & pipeline layouts (native-aspect retail .xds + scene depth + gradient).
  {
    const VkDescriptorSetLayoutBinding pb[3] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 3;
    dli.pBindings = pb;
    VK_TRY(vkCreateDescriptorSetLayout(r_.device_, &dli, nullptr, &particle_set_layout_), "particle set layout");
    const VkDescriptorSetLayout sets[2] = {frame_layout_, particle_set_layout_};
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 48};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 2;
    pli.pSetLayouts = sets;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pr;
    VK_TRY(vkCreatePipelineLayout(r_.device_, &pli, nullptr, &particle_pipe_layout_), "particle pipe layout");
    particle_gpu_pool_ = std::make_unique<ParticleGpuPool>();
    auto submit_fn = [this](std::function<void(VkCommandBuffer)> fn) { return r_.submit_once(std::move(fn)); };
    if (!particle_gpu_pool_->init(r_.device_, r_.allocator_, submit_fn, lib, gpu_textures_[0].view, particle_sampler_,
                                  particle_depth_sampler_, particle_set_layout_, error)) {
      return false;
    }
  }

  {
    const VkDescriptorSetLayoutBinding sb{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
                                          nullptr};
    VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 1;
    dli.pBindings = &sb;
    VK_TRY(vkCreateDescriptorSetLayout(r_.device_, &dli, nullptr, &skid_set_layout_), "skid set layout");

    const VkDescriptorSetLayout sets[2] = {frame_layout_, skid_set_layout_};
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 96};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 2;
    pli.pSetLayouts = sets;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pr;
    VK_TRY(vkCreatePipelineLayout(r_.device_, &pli, nullptr, &skid_pipe_layout_), "skid pipe layout");

    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 2;
    dpi.poolSizeCount = 1;
    dpi.pPoolSizes = &ps;
    VK_TRY(vkCreateDescriptorPool(r_.device_, &dpi, nullptr, &skid_pool_), "skid pool");

    const VkDescriptorSetLayout layouts[2] = {skid_set_layout_, skid_set_layout_};
    VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = skid_pool_;
    dai.descriptorSetCount = 2;
    dai.pSetLayouts = layouts;
    VK_TRY(vkAllocateDescriptorSets(r_.device_, &dai, skid_sets_), "skid sets");

    VkDescriptorImageInfo imgs[2] = {
        {skid_sampler_, skid_asphalt_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {skid_sampler_, skid_rut_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
    };
    VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    for (int i = 0; i < 2; ++i) {
      w[i].dstSet = skid_sets_[i];
      w[i].dstBinding = 0;
      w[i].descriptorCount = 1;
      w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      w[i].pImageInfo = &imgs[i];
    }
    vkUpdateDescriptorSets(r_.device_, 2, w, 0, nullptr);
  }

  // 5. Graphics pipelines (particle alpha + additive, and skidmark).
  auto make_mod = [&](const uint32_t* code, size_t bytes, VkShaderModule& m) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    return vkCreateShaderModule(r_.device_, &ci, nullptr, &m);
  };
  const VkBool32 spec_vals[2] = {r_.post() ? VK_TRUE : VK_FALSE, r_.reverse_z() ? VK_TRUE : VK_FALSE};
  const VkSpecializationMapEntry spec_map[2] = {{0, 0, sizeof(VkBool32)}, {1, sizeof(VkBool32), sizeof(VkBool32)}};
  VkSpecializationInfo spec{2, spec_map, sizeof(spec_vals), spec_vals};
  VkSpecializationInfo spec1{1, spec_map, sizeof(VkBool32), spec_vals};

  const VkFormat color_fmt = r_.scene_format();
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &color_fmt;
  rend.depthAttachmentFormat = r_.depth_format_;

  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = r_.samples_;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_TRUE;
  ds.depthWriteEnable = VK_FALSE;
  ds.depthCompareOp = r_.reverse_z() ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL;
  const VkDynamicState dyn_states[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                        VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0,
                                       r_.vrs_supported() ? 3u : 2u, dyn_states};

  {
    VkShaderModule pv = VK_NULL_HANDLE, pf = VK_NULL_HANDLE;
    VK_TRY(make_mod(kParticle_vert_spv, sizeof(kParticle_vert_spv), pv), "particle vert");
    VK_TRY(make_mod(kParticle_frag_spv, sizeof(kParticle_frag_spv), pf), "particle frag");
    const VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, pv, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, pf, "main",
         &spec},
    };
    const VkVertexInputBindingDescription bind{0, sizeof(ParticleGpu), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attrs[6] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},  {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48},
        {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 64}, {5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 80},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 6;
    vi.pVertexAttributeDescriptions = attrs;

    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    // Preserve hdr_.a (SSR surface gloss mask): smoke/dust/flames/skids must never
    // stamp their opacity into the SSR reflection gloss channel.
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;

    VkPipelineMultisampleStateCreateInfo pms = ms;
    // When MSAA depth resolve is supported, particles draw onto the resolved 1-sample target
    // so Pass 1 keeps MSAA color & depth 100% transient in TBDR GMEM (STORE_OP_DONT_CARE).
    if (r_.samples_ != VK_SAMPLE_COUNT_1_BIT && r_.depth_resolve_supported()) {
      pms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    }
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &pms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = particle_pipe_layout_;
    VkResult r1 =
        vkCreateGraphicsPipelines(r_.device_, r_.pipeline_cache(), 1, &gp, nullptr, &particle_alpha_pipe_);
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    VkResult r2 = vkCreateGraphicsPipelines(r_.device_, r_.pipeline_cache(), 1, &gp, nullptr, &particle_add_pipe_);
    vkDestroyShaderModule(r_.device_, pv, nullptr);
    vkDestroyShaderModule(r_.device_, pf, nullptr);
    VK_TRY(r1, "particle alpha pipeline");
    VK_TRY(r2, "particle additive pipeline");
  }

  {
    VkShaderModule sv = VK_NULL_HANDLE, sf = VK_NULL_HANDLE;
    VK_TRY(make_mod(kSkid_vert_spv, sizeof(kSkid_vert_spv), sv), "skid vert");
    VK_TRY(make_mod(kSkid_frag_spv, sizeof(kSkid_frag_spv), sf), "skid frag");
    const VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, sv, "main",
         nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, sf, "main",
         &spec1},
    };
    const VkVertexInputBindingDescription bind{0, sizeof(SkidGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attrs[4] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, 24},
        {3, 0, VK_FORMAT_R8G8B8A8_UNORM, 32},
    };
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 4;
    vi.pVertexAttributeDescriptions = attrs;

    VkPipelineRasterizationStateCreateInfo srs = rs;
    srs.depthBiasEnable = VK_TRUE;
    srs.depthBiasConstantFactor = r_.reverse_z() ? kDecalBiasConstant : -kDecalBiasConstant;
    srs.depthBiasSlopeFactor = r_.reverse_z() ? kDecalBiasSlope : -kDecalBiasSlope;

    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    // Preserve hdr_.a (SSR surface gloss mask): smoke/dust/flames/skids must never
    // stamp their opacity into the SSR reflection gloss channel.
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;

    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &srs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = skid_pipe_layout_;
    VkResult sr = vkCreateGraphicsPipelines(r_.device_, r_.pipeline_cache(), 1, &gp, nullptr, &skid_pipe_);
    vkDestroyShaderModule(r_.device_, sv, nullptr);
    vkDestroyShaderModule(r_.device_, sf, nullptr);
    VK_TRY(sr, "skid pipeline");
  }

  vfx_ready_ = true;
  return true;
}

bool Showroom::rebuild_vfx_msaa_pipelines(std::string& error) {
  if (!vfx_ready_ || !r_.device_ || !particle_pipe_layout_ || !skid_pipe_layout_) return true;
  if (particle_alpha_pipe_) { vkDestroyPipeline(r_.device_, particle_alpha_pipe_, nullptr); particle_alpha_pipe_ = VK_NULL_HANDLE; }
  if (particle_add_pipe_) { vkDestroyPipeline(r_.device_, particle_add_pipe_, nullptr); particle_add_pipe_ = VK_NULL_HANDLE; }
  if (skid_pipe_) { vkDestroyPipeline(r_.device_, skid_pipe_, nullptr); skid_pipe_ = VK_NULL_HANDLE; }
  if (particle_gpu_pool_) particle_gpu_pool_->invalidate_depth();

  auto make_mod = [&](const uint32_t* code, size_t bytes, VkShaderModule& m) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    return vkCreateShaderModule(r_.device_, &ci, nullptr, &m);
  };
  const VkBool32 spec_vals[2] = {r_.post() ? VK_TRUE : VK_FALSE, r_.reverse_z() ? VK_TRUE : VK_FALSE};
  const VkSpecializationMapEntry spec_map[2] = {{0, 0, sizeof(VkBool32)}, {1, sizeof(VkBool32), sizeof(VkBool32)}};
  VkSpecializationInfo spec{2, spec_map, sizeof(spec_vals), spec_vals};
  VkSpecializationInfo spec1{1, spec_map, sizeof(VkBool32), spec_vals};
  const VkFormat color_fmt = r_.scene_format();
  VkPipelineRenderingCreateInfo rend{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rend.colorAttachmentCount = 1;
  rend.pColorAttachmentFormats = &color_fmt;
  rend.depthAttachmentFormat = r_.depth_format_;
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = r_.samples_;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable = VK_TRUE;
  ds.depthWriteEnable = VK_FALSE;
  ds.depthCompareOp = r_.reverse_z() ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_LESS_OR_EQUAL;
  const VkDynamicState dyn_states[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                        VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR};
  VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0,
                                       r_.vrs_supported() ? 3u : 2u, dyn_states};
  {
    VkShaderModule pv = VK_NULL_HANDLE, pf = VK_NULL_HANDLE;
    VK_TRY(make_mod(kParticle_vert_spv, sizeof(kParticle_vert_spv), pv), "particle vert");
    VK_TRY(make_mod(kParticle_frag_spv, sizeof(kParticle_frag_spv), pf), "particle frag");
    const VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, pv, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, pf, "main", &spec}};
    const VkVertexInputBindingDescription bind{0, sizeof(ParticleGpu), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attrs[6] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},  {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48},
        {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 64}, {5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 80}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 6;
    vi.pVertexAttributeDescriptions = attrs;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkPipelineMultisampleStateCreateInfo pms = ms;
    if (r_.samples_ != VK_SAMPLE_COUNT_1_BIT && r_.depth_resolve_supported()) {
      pms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    }
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &pms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = particle_pipe_layout_;
    VkResult r1 = vkCreateGraphicsPipelines(r_.device_, r_.pipeline_cache(), 1, &gp, nullptr, &particle_alpha_pipe_);
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    VkResult r2 = vkCreateGraphicsPipelines(r_.device_, r_.pipeline_cache(), 1, &gp, nullptr, &particle_add_pipe_);
    vkDestroyShaderModule(r_.device_, pv, nullptr);
    vkDestroyShaderModule(r_.device_, pf, nullptr);
    VK_TRY(r1, "rebuild particle alpha pipeline");
    VK_TRY(r2, "rebuild particle additive pipeline");
  }
  {
    VkShaderModule sv = VK_NULL_HANDLE, sf = VK_NULL_HANDLE;
    VK_TRY(make_mod(kSkid_vert_spv, sizeof(kSkid_vert_spv), sv), "skid vert");
    VK_TRY(make_mod(kSkid_frag_spv, sizeof(kSkid_frag_spv), sf), "skid frag");
    const VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, sv, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, sf, "main", &spec1}};
    const VkVertexInputBindingDescription bind{0, sizeof(SkidGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attrs[4] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, 24},   {3, 0, VK_FORMAT_R8G8B8A8_UNORM, 32}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 4;
    vi.pVertexAttributeDescriptions = attrs;
    VkPipelineRasterizationStateCreateInfo srs = rs;
    srs.depthBiasEnable = VK_TRUE;
    srs.depthBiasConstantFactor = r_.reverse_z() ? kDecalBiasConstant : -kDecalBiasConstant;
    srs.depthBiasSlopeFactor = r_.reverse_z() ? kDecalBiasSlope : -kDecalBiasSlope;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &rend;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &srs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = skid_pipe_layout_;
    VkResult sr = vkCreateGraphicsPipelines(r_.device_, r_.pipeline_cache(), 1, &gp, nullptr, &skid_pipe_);
    vkDestroyShaderModule(r_.device_, sv, nullptr);
    vkDestroyShaderModule(r_.device_, sf, nullptr);
    VK_TRY(sr, "rebuild skid pipeline");
  }
  return true;
}

void Showroom::set_particles(const std::vector<world::ParticleSprite>& alpha,
                             const std::vector<world::ParticleSprite>& additive,
                             const std::vector<std::string>& used_textures, float near_plane, bool cockpit_camera) {
  particle_alpha_count_ = 0;
  particle_add_count_ = 0;
  particle_mirror_alpha_count_ = 0;
  particle_mirror_add_count_ = 0;
  particle_near_plane_ = std::max(near_plane, 0.05f);
  particle_cockpit_ = cockpit_camera;
  if (!vfx_ready_ || !particle_buf_.ready() || !particle_gpu_pool_) return;
  particle_gpu_pool_->clear_runs();

  const float* m = world_transform_;
  auto xform_pt = [&](const std::array<float, 3>& g) -> std::array<float, 3> {
    const float rx = float(double(g[0]) - world_origin_[0]);
    const float ry = g[1];
    const float rz = float(double(g[2]) - world_origin_[1]);
    return {
        m[0] * rx + m[4] * ry + m[8] * rz + m[12],
        m[1] * rx + m[5] * ry + m[9] * rz + m[13],
        m[2] * rx + m[6] * ry + m[10] * rz + m[14],
    };
  };
  auto xform_dir = [&](const std::array<float, 3>& v) -> std::array<float, 3> {
    return {
        m[0] * v[0] + m[4] * v[1] + m[8] * v[2],
        m[1] * v[0] + m[5] * v[1] + m[9] * v[2],
        m[2] * v[0] + m[6] * v[1] + m[10] * v[2],
    };
  };

  auto* dst = static_cast<ParticleGpu*>(particle_buf_.data());
  uint32_t out_n = 0;

  thread_local std::vector<uint16_t> resolved_tex_slots;
  resolved_tex_slots.resize(used_textures.size());
  for (size_t ti = 0; ti < used_textures.size(); ++ti) {
    resolved_tex_slots[ti] = particle_gpu_pool_->resolve_slot(used_textures[ti]);
  }
  auto emit_batch = [&](const std::vector<world::ParticleSprite>& list, bool is_additive,
                        uint32_t& out_mirror_count) -> uint32_t {
    uint32_t added = 0;
    out_mirror_count = 0;
    for (int pass = 0; pass < 2; ++pass) {
      const bool want_mirror = (pass == 0);
      for (const auto& sp : list) {
        if (sp.render_in_mirror != want_mirror) continue;
        if (out_n >= kMaxParticleGpu) break;
        const size_t t1 = size_t(sp.texture_slot - 1), t2 = size_t(sp.texture2_slot - 1);
        const uint16_t prim_slot =
            (sp.texture_slot > 0 && t1 < resolved_tex_slots.size()) ? resolved_tex_slots[t1] : 0u;
        const uint16_t grad_slot =
            (sp.use_gradient && sp.texture2_slot > 0 && t2 < resolved_tex_slots.size()) ? resolved_tex_slots[t2] : 0u;
        const auto [tw, th] = particle_gpu_pool_->texture_dims(prim_slot);
        const auto sub_uv = compute_native_particle_uv(tw, th, sp.frames_x, sp.frames_y, sp.frame_index);

        const auto rp = xform_pt(sp.pos);
        const auto rv = xform_dir(sp.vel);
        uint32_t flags = (sp.velocity_aligned ? 1u : 0u) | (sp.dynamic_lighting ? 2u : 0u) | (sp.additive ? 4u : 0u) |
                         ((sp.use_gradient && grad_slot > 0u) ? 8u : 0u);
        const uint32_t scr_byte = uint32_t(std::clamp(sp.max_screen_size * 100.0f, 4.0f, 95.0f));
        flags |= (scr_byte << 8u) | (uint32_t(std::clamp(sp.age_u * 255.0f, 0.0f, 255.0f)) << 16u);

        const uint32_t inst_idx = out_n++;
        ParticleGpu& g = dst[inst_idx];
        g.pos_sx[0] = rp[0];
        g.pos_sx[1] = rp[1];
        g.pos_sx[2] = rp[2];
        g.pos_sx[3] = sp.size_x;
        g.vel_sy[0] = rv[0];
        g.vel_sy[1] = rv[1];
        g.vel_sy[2] = rv[2];
        g.vel_sy[3] = sp.size_y;
        g.uv_rect[0] = sub_uv.u0;
        g.uv_rect[1] = sub_uv.v0;
        g.uv_rect[2] = sub_uv.su;
        g.uv_rect[3] = sub_uv.sv;
        for (int c = 0; c < 4; ++c) {
          g.color[c] = sp.rgba[c];
          g.light[c] = sp.light_influence[c];
        }
        g.extra[0] = sp.spin_rad;
        g.extra[1] = pack_particle_soft_and_grad(sp.soft_depth_m, sp.use_gradient && grad_slot > 0u, sp.gradient_row_v);
        g.extra[2] = sp.headlight_power;
        g.extra[3] = float(flags);
        particle_gpu_pool_->append_run(is_additive, false, inst_idx, 1u, prim_slot, grad_slot);
        if (want_mirror) {
          particle_gpu_pool_->append_run(is_additive, true, inst_idx, 1u, prim_slot, grad_slot);
          ++out_mirror_count;
        }
        ++added;
      }
    }
    return added;
  };

  particle_alpha_count_ = emit_batch(alpha, false, particle_mirror_alpha_count_);
  particle_add_count_ = emit_batch(additive, true, particle_mirror_add_count_);
  ++particle_buf_.ver;
}

void Showroom::set_skidmarks(const std::vector<world::SkidVertex>& asphalt_tris,
                             const std::vector<world::SkidVertex>& rut_tris) {
  skid_asphalt_count_ = 0;
  skid_rut_count_ = 0;
  if (!vfx_ready_ || !skid_asphalt_buf_.ready() || !skid_rut_buf_.ready()) return;

  auto pack = [&](const std::vector<world::SkidVertex>& src, void* mapped) -> uint32_t {
    const uint32_t n = uint32_t(std::min(src.size(), size_t(kMaxSkidVerts)));
    auto* dst = static_cast<SkidGpuVertex*>(mapped);
    for (uint32_t i = 0; i < n; ++i) {
      const auto& v = src[i];
      dst[i].pos[0] = float(double(v.pos[0]) - world_origin_[0]);
      dst[i].pos[1] = v.pos[1];
      dst[i].pos[2] = float(double(v.pos[2]) - world_origin_[1]);
      dst[i].normal[0] = v.normal[0];
      dst[i].normal[1] = v.normal[1];
      dst[i].normal[2] = v.normal[2];
      dst[i].uv[0] = v.uv[0];
      dst[i].uv[1] = v.uv[1];
      for (int c = 0; c < 4; ++c) dst[i].rgba[c] = v.rgba[c];
    }
    return n;
  };
  skid_asphalt_count_ = pack(asphalt_tris, skid_asphalt_buf_.data());
  skid_rut_count_ = pack(rut_tris, skid_rut_buf_.data());
  ++skid_asphalt_buf_.ver;
  ++skid_rut_buf_.ver;
}

void Showroom::set_debris_mesh(const std::vector<world::DebrisVertex>& tris) {
  debris_count_ = 0;
  debris_batches_.clear();
  if (!vfx_ready_ || !debris_buf_.ready() || tris.empty()) return;
  // Keep vertex count a multiple of 3 (complete triangles).
  const uint32_t max_debris = uint32_t(debris_buf_.cap / sizeof(WorldVertex));
  const uint32_t max_in = uint32_t(std::min(tris.size(), size_t(max_debris)) / 3u) * 3u;
  if (max_in == 0) return;

  // Smooth near-camera lens fade (0.45..1.20 m from cam_eye) replaces the old 2.15 m
  // per-triangle cut so debris tumbling over the hood/windshield never rips holes in cockpit view.
  const auto cam_eye = eye_in_scenery(world_transform_);
  const bool have_cam_eye =
      std::isfinite(cam_eye[0]) && std::isfinite(cam_eye[1]) && std::isfinite(cam_eye[2]);
  constexpr float kLensNearCullM = 0.45f;
  constexpr float kLensFadeEndM = 1.20f;

  auto* dst = static_cast<WorldVertex*>(debris_buf_.data());
  auto fast_snorm8 = [](float x) noexcept -> int8_t {
    const int v = int(x * 127.0f + (x >= 0.0f ? 0.5f : -0.5f));
    return int8_t(v < -127 ? -127 : (v > 127 ? 127 : v));
  };
  uint32_t out_n = 0;
  const float ox_f = float(world_origin_[0]);
  const float oz_f = float(world_origin_[1]);
  for (uint32_t i = 0; i < max_in; i += 3u) {
    float p[3][3];
    bool bad = false;
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    for (int k = 0; k < 3; ++k) {
      const auto& v = tris[i + uint32_t(k)];
      p[k][0] = v.pos[0] - ox_f;
      p[k][1] = v.pos[1];
      p[k][2] = v.pos[2] - oz_f;
      if (!std::isfinite(p[k][0]) || !std::isfinite(p[k][1]) || !std::isfinite(p[k][2])) {
        bad = true;
        break;
      }
      cx += p[k][0];
      cy += p[k][1];
      cz += p[k][2];
    }
    if (bad) continue;
    float near_fade = 1.0f;
    if (have_cam_eye) {
      const float dx = cx * (1.0f / 3.0f) - cam_eye[0];
      const float dy = cy * (1.0f / 3.0f) - cam_eye[1];
      const float dz = cz * (1.0f / 3.0f) - cam_eye[2];
      const float cd = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (cd < kLensNearCullM) continue;
      if (cd < kLensFadeEndM) {
        near_fade = std::clamp((cd - kLensNearCullM) / (kLensFadeEndM - kLensNearCullM), 0.0f, 1.0f);
      }
    }

    const uint32_t first_v = out_n;
    uint8_t min_alpha = 255;
    for (int k = 0; k < 3; ++k) {
      const auto& v = tris[i + uint32_t(k)];
      WorldVertex& o = dst[out_n++];
      o.position[0] = p[k][0];
      o.position[1] = p[k][1];
      o.position[2] = p[k][2];
      o.normal[0] = fast_snorm8(v.normal[0]);
      o.normal[1] = fast_snorm8(v.normal[1]);
      o.normal[2] = fast_snorm8(v.normal[2]);
      o.normal[3] = 0;
      o.uv0[0] = v.uv[0];
      o.uv0[1] = v.uv[1];
      o.uv1[0] = 0.0f;
      o.uv1[1] = 0.0f;
      o.colour[0] = v.rgba[0];
      o.colour[1] = v.rgba[1];
      o.colour[2] = v.rgba[2];
      const uint8_t eff_a = uint8_t(std::clamp(int(float(v.rgba[3]) * near_fade + 0.5f), 0, 255));
      o.colour[3] = eff_a;
      min_alpha = std::min(min_alpha, eff_a);
      o.centre[0] = o.centre[1] = o.centre[2] = o.centre[3] = 0;
      o.uv2[0] = 0;
      o.uv2[1] = 0;
    }
    const uint32_t tex = tris[i].texture_record;
    const uint8_t cut = tris[i].cutout;
    const uint8_t fad = (min_alpha < 252) ? 1u : 0u;
    if (!debris_batches_.empty() && debris_batches_.back().texture_record == tex &&
        debris_batches_.back().cutout == cut && debris_batches_.back().fading == fad) {
      debris_batches_.back().vertex_count += 3u;
    } else {
      const std::array<uint8_t, 3> fb{
          uint8_t(std::clamp(int(tris[i].rgba[0]) * 4 / 10, 44, 108)),
          uint8_t(std::clamp(int(tris[i].rgba[1]) * 4 / 10, 44, 104)),
          uint8_t(std::clamp(int(tris[i].rgba[2]) * 4 / 10, 40, 98)),
      };
      debris_batches_.push_back({first_v, 3u, tex, cut, fad, fb});
    }
  }
  debris_count_ = out_n;
  ++debris_buf_.ver;
}

void Showroom::set_pgeo_instances(const std::vector<world::AnimatedPgeoInstance>& instances) {
  pgeo_active_draws_.clear();
  if (!vfx_ready_ || instances.empty()) return;
  auto fast_snorm8 = [](float x) noexcept -> int8_t {
    const int v = int(x * 127.0f + (x >= 0.0f ? 0.5f : -0.5f));
    return int8_t(v < -127 ? -127 : (v > 127 ? 127 : v));
  };
  constexpr float kPi = 3.14159265f;
  pgeo_active_draws_.reserve(instances.size());
  int new_pgeo_uploads = 0;
  for (const auto& inst : instances) {
    if (!inst.obj || inst.submesh_index >= inst.obj->submeshes.size()) continue;
    auto it = pgeo_gpu_meshes_.find(inst.variant_key);
    if (it == pgeo_gpu_meshes_.end()) {
      if (++new_pgeo_uploads > 8) continue;
      const auto& sm = inst.obj->submeshes[inst.submesh_index];
      const size_t tri_count = sm.indices.size() / 3u;
      if (tri_count == 0) continue;
      const float b_cx = inst.bounds_center[0], b_cy = inst.bounds_center[1], b_cz = inst.bounds_center[2];
      const float b_h = std::max(inst.bounds_height, 1.0f), b_min_y = sm.box_min[1];
      const bool is_beam = inst.is_stage_light_beam || (inst.category == world::AnimatedPgeoCategory::kStageLight &&
                                                        inst.obj->submeshes.size() == 1u);
      const bool want_tex = true;
      const auto pgeo_root = !options_.game_root.empty() ? options_.game_root : resolve_world_game_root(nullptr);
      VkDescriptorSet pgeo_tex_set = VK_NULL_HANDLE;
      if (sm.has_uvs && !inst.is_balloon_flame && !is_beam && !pgeo_root.empty() && want_tex) {
        std::vector<std::string> tex_cands;
        std::string fallback_tex;
        for (const auto& tn : inst.obj->textures) {
          const std::string lo = lower(tn);
          if (lo.find("_diff") != std::string::npos || lo.find("balloon") != std::string::npos) {
            tex_cands.push_back(tn);
          } else if (fallback_tex.empty() && lo.find("_norm") == std::string::npos &&
                     lo.find("_nrm") == std::string::npos && lo.find("_spec") == std::string::npos &&
                     lo.find("_emis") == std::string::npos) {
            fallback_tex = tn;
          }
        }
        if (tex_cands.empty() && !fallback_tex.empty()) tex_cands.push_back(fallback_tex);
        if (tex_cands.empty() && !inst.obj->textures.empty()) tex_cands.push_back(inst.obj->textures.front());
        if (tex_cands.empty() && inst.category == world::AnimatedPgeoCategory::kFerrisWheel) {
          std::string stem = lower(inst.obj->name);
          if (const auto p = stem.find("-anim"); p != std::string::npos) stem.resize(p);
          if (!stem.empty()) tex_cands.push_back(stem + "_diff");
        }
        const std::string chosen = (sm.tex_index >= 0 && static_cast<size_t>(sm.tex_index) < inst.obj->textures.size())
                                       ? inst.obj->textures[static_cast<size_t>(sm.tex_index)]
                                       : (tex_cands.empty() ? std::string{} : tex_cands.front());
        auto sit = chosen.empty() ? pgeo_tex_sets_.end() : pgeo_tex_sets_.find(chosen);
        if (sit != pgeo_tex_sets_.end()) {
          pgeo_tex_set = sit->second;
        } else if (!chosen.empty()) {
          pgeo_tex_sets_[chosen] = VK_NULL_HANDLE;
          const auto zip_path = cars::mods::resolve(pgeo_root / "media" / "animatedobjects.zip");
          std::error_code ec;
          std::string aerr;
          if (auto arc = std::filesystem::exists(zip_path, ec) ? fh1::Archive::open_shared(zip_path, &aerr) : nullptr) {
            const size_t slash = chosen.find_last_of("/\\");
            std::string key = lower(slash == std::string::npos ? chosen : chosen.substr(slash + 1u));
            if (!ends_with(key, ".xds")) key += ".xds";
            const auto bidx = arc->base_name_index();
            const auto bit = bidx->by_name.find(key);
            const auto rd = (bit != bidx->by_name.end()) ? arc->read(*bit->second) : arc->read("Textures/" + key);
            auto xr = (rd.ok() && !rd.data.empty()) ? fh1::decode_xds(rd.data, false) : fh1::XdsResult{};
            if (!xr.levels.empty() && xr.levels[0].width > 0 && xr.levels[0].height > 0 &&
                xr.levels[0].rgba.size() == size_t(xr.levels[0].width) * xr.levels[0].height * 4u) {
              bake::Texture bt;
              bt.format = bake::TextureFormat::kRgba8;
              bt.levels.push_back({xr.levels[0].width, xr.levels[0].height, std::move(xr.levels[0].rgba)});
              GpuTexture gt{};
              std::string terr;
              VkDescriptorSet ds = VK_NULL_HANDLE;
              if (upload_texture(&bt, true, gt, terr) && create_world_single_set(gt.view, ds, terr)) {
                pgeo_textures_[chosen] = gt;
                pgeo_tex_sets_[chosen] = ds;
                pgeo_tex_set = ds;
              } else {
                r_.destroy_image(gt);
              }
            }
          }
        }
      }

      std::vector<WorldVertex> verts(sm.vertices.size());
      float max_r2 = 0.25f;
      for (size_t vi = 0; vi < sm.vertices.size(); ++vi) {
        const auto& sv = sm.vertices[vi];
        const float px = sv.pos[0] - b_cx, py = sv.pos[1] - b_cy, pz = sv.pos[2] - b_cz;
        max_r2 = std::max(max_r2, px * px + py * py + pz * pz);
        const float v_h = std::clamp((sv.pos[1] - b_min_y) / b_h, 0.0f, 1.0f);
        const float v_ang = std::atan2(pz, px);
        const int band = int(std::floor((v_ang + kPi) / (2.0f * kPi) * 12.0f)) + int(v_h * 4.0f);
        std::array<uint8_t, 4> rgba{220, 220, 220, 255};
        if (pgeo_tex_set != VK_NULL_HANDLE) {
          rgba = {255, 255, 255, 255};
        } else if (inst.is_balloon_flame) {
          rgba = {255, 180, 52, 170};
        } else if (inst.is_balloon_basket) {
          rgba = (v_h < 0.11f) ? std::array<uint8_t, 4>{154, 108, 62, 255} : std::array<uint8_t, 4>{76, 70, 64, 255};
        } else if (is_beam) {
          rgba = {inst.primary_rgb[0], inst.primary_rgb[1], inst.primary_rgb[2], 48};
        } else {
          const auto& col =
              (v_h < 0.14f && inst.category == world::AnimatedPgeoCategory::kBalloon)
                  ? std::array<uint8_t, 3>{152, 108, 64}
                  : ((band % 3 == 0) ? inst.primary_rgb : ((band % 3 == 1) ? inst.secondary_rgb : inst.accent_rgb));
          rgba = {col[0], col[1], col[2], 255};
        }
        WorldVertex& o = verts[vi];
        o.position[0] = px, o.position[1] = py, o.position[2] = pz;
        o.normal[0] = fast_snorm8(sv.normal[0]);
        o.normal[1] = fast_snorm8(sv.normal[1]);
        o.normal[2] = fast_snorm8(sv.normal[2]);
        o.uv0[0] = sv.uv[0], o.uv0[1] = sv.uv[1];
        o.colour[0] = rgba[0], o.colour[1] = rgba[1], o.colour[2] = rgba[2], o.colour[3] = rgba[3];
      }
      std::vector<uint16_t> idxs;
      idxs.reserve(tri_count * 3u);
      for (size_t t = 0; t < tri_count; ++t) {
        const uint16_t i0 = sm.indices[t * 3u + 0u];
        const uint16_t i1 = sm.indices[t * 3u + 1u];
        const uint16_t i2 = sm.indices[t * 3u + 2u];
        if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
        idxs.push_back(i0);
        idxs.push_back(i1);
        idxs.push_back(i2);
      }
      if (verts.empty() || idxs.empty()) continue;
      StaticPgeoGpuMesh gpu_mesh{};
      gpu_mesh.vertex_count = uint32_t(verts.size()), gpu_mesh.index_count = uint32_t(idxs.size());
      gpu_mesh.bounds_radius = std::sqrt(max_r2) + 0.5f,
      gpu_mesh.alpha_blend = inst.is_balloon_flame || is_beam || sm.alpha_blend;
      gpu_mesh.is_balloon_flame = inst.is_balloon_flame, gpu_mesh.is_stage_light_beam = is_beam,
      gpu_mesh.tex_set = pgeo_tex_set;
      auto upload_pgeo_buf = [&](const void* src, VkDeviceSize bytes, VkBufferUsageFlags usage, auto& dst) -> bool {
        void* p = nullptr;
        if (!r_.create_buffer(bytes, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              dst) ||
            vmaMapMemory(r_.allocator_, dst.allocation, &p) != VK_SUCCESS)
          return false;
        std::memcpy(p, src, size_t(bytes)), vmaUnmapMemory(r_.allocator_, dst.allocation);
        return true;
      };
      if (!upload_pgeo_buf(verts.data(), verts.size() * sizeof(WorldVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                           gpu_mesh.vb) ||
          !upload_pgeo_buf(idxs.data(), idxs.size() * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                           gpu_mesh.ib)) {
        r_.destroy_buffer(gpu_mesh.vb), r_.destroy_buffer(gpu_mesh.ib);
        continue;
      }
      it = pgeo_gpu_meshes_.emplace(inst.variant_key, std::move(gpu_mesh)).first;
    }
    ActivePgeoDraw ad{};
    ad.mesh = &it->second, ad.pulse = inst.pulse;
    std::memcpy(ad.model, inst.model, sizeof ad.model);
    pgeo_active_draws_.push_back(ad);
  }
}

void Showroom::prepare_spectators() {
  if (!vfx_ready_ || !spectator_set_ || !spectator_buf_.ready() || !spectator_anim_.catalog().has_3d_spectators()) {
    return;
  }
  const auto eye = eye_in_scenery(world_transform_);
  const double eye_gx = world_origin_[0] + double(eye[0]);
  const double eye_gy = double(eye[1]);
  const double eye_gz = world_origin_[1] + double(eye[2]);
  const float night_f = tod_active_ ? std::clamp(tod_state_.switch_on_lights, 0.0f, 1.0f) : 0.0f;

  // Extract 5 normalized scenery-space frustum planes (left, right, bottom, top, in-front)
  // from view_projection * world_transform_ for tight cluster & spectator frustum culling.
  world::SpectatorFrustum frustum{};
  frustum.origin_x = world_origin_[0];
  frustum.origin_z = world_origin_[1];
  float clip[16];
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      float s = 0.0f;
      for (int k = 0; k < 4; ++k) s += frame_.view_projection[k * 4 + r] * world_transform_[c * 4 + k];
      clip[c * 4 + r] = s;
    }
  }
  for (int c = 0; c < 4; ++c) {
    const float x = clip[c * 4 + 0], y = clip[c * 4 + 1], w = clip[c * 4 + 3];
    frustum.planes[0][size_t(c)] = w + x;
    frustum.planes[1][size_t(c)] = w - x;
    frustum.planes[2][size_t(c)] = w + y;
    frustum.planes[3][size_t(c)] = w - y;
    frustum.planes[4][size_t(c)] = w;
  }
  bool frustum_ok = true;
  for (auto& pl : frustum.planes) {
    const float len = std::sqrt(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2]);
    if (len > 1e-6f) {
      const float inv = 1.0f / len;
      pl[0] *= inv;
      pl[1] *= inv;
      pl[2] *= inv;
      pl[3] *= inv;
    } else {
      frustum_ok = false;
    }
  }
  frustum.active = frustum_ok && world_cull_;
  const std::array<float, 3> cam_fwd = frustum_ok
      ? std::array<float, 3>{frustum.planes[4][0], frustum.planes[4][1], frustum.planes[4][2]}
      : std::array<float, 3>{0.0f, 0.0f, 1.0f};

  auto& cache = spectator_anim_.frame_cache();
  const double cdx = eye_gx - cache.eye_x;
  const double cdy = eye_gy - cache.eye_y;
  const double cdz = eye_gz - cache.eye_z;
  const double cam_move2 = cdx * cdx + cdy * cdy + cdz * cdz;
  const float fwd_dot =
      cam_fwd[0] * cache.cam_fwd[0] + cam_fwd[1] * cache.cam_fwd[1] + cam_fwd[2] * cache.cam_fwd[2];
  const float dt_anim = std::fabs(tod_real_time_ - cache.time_sec);
  // Throttle animated crowd rebuilds cleanly: 60 Hz close-up (<= 40 m), 25 Hz distant (> 40 m),
  // and skip completely when paused (dt_anim == 0) with stationary camera/world!
  // Add 1e-4f tolerance so float32 rounding at e.g. 11.0f + 1/60 doesn't alias to alternating 30 Hz spikes.
#ifdef __ANDROID__
  // Throttle animated crowd CPU skinning on mobile so passing Festival stands never spike pose_cull_ms.
  const float min_interval = (cache.nearest_dist > 30.0f) ? (1.0f / 15.0f) : (1.0f / 30.0f);
  const bool need_rebuild = !cache.valid || cache.world_gen != world_generation_ ||
                            cache.origin_x != world_origin_[0] || cache.origin_z != world_origin_[1] ||
                            std::fabs(night_f - cache.night_f) > 0.04f || cam_move2 > (12.0 * 12.0) ||
                            fwd_dot < 0.90f || (dt_anim + 1e-4f) >= min_interval;
#elif defined(__APPLE__)
  const float min_interval = (cache.nearest_dist > 40.0f) ? (1.0f / 25.0f) : (1.0f / 60.0f);
  const bool need_rebuild = !cache.valid || cache.world_gen != world_generation_ ||
                            cache.origin_x != world_origin_[0] || cache.origin_z != world_origin_[1] ||
                            std::fabs(night_f - cache.night_f) > 0.04f || cam_move2 > (6.0 * 6.0) ||
                            fwd_dot < 0.94f || (dt_anim + 1e-4f) >= min_interval;
#else
  const float min_interval = (cache.nearest_dist > 40.0f) ? (1.0f / 25.0f) : (1.0f / 60.0f);
  const bool need_rebuild = !cache.valid || cache.world_gen != world_generation_ ||
                            cache.origin_x != world_origin_[0] || cache.origin_z != world_origin_[1] ||
                            std::fabs(night_f - cache.night_f) > 0.04f || cam_move2 > (2.5 * 2.5) ||
                            fwd_dot < 0.96f || (dt_anim + 1e-4f) >= min_interval;
#endif
  if (!need_rebuild) return;

  const drive::Ground* active_ground = world_ground_ ? world_ground_ : world::AnimatedWorldSystem::last_ground();
  spectator_cpu_.clear();
  cache.shadow_discs.clear();
  float nearest_dist = 1e6f;
  spectator_anim_.build_spectator_mesh(eye_gx, eye_gy, eye_gz, tod_real_time_, active_ground, spectator_cpu_,
                                       &cache.shadow_discs, &frustum, &nearest_dist);
  uint32_t shadow_verts = 0u;
  const uint32_t n =
      pack_spectator_buffer(spectator_cpu_, cache.shadow_discs, night_f, spectator_solid_count_, shadow_verts);
  spectator_shadow_count_ = shadow_verts;

  cache.valid = true;
  cache.world_gen = world_generation_;
  cache.origin_x = world_origin_[0];
  cache.origin_z = world_origin_[1];
  cache.eye_x = eye_gx;
  cache.eye_y = eye_gy;
  cache.eye_z = eye_gz;
  cache.cam_fwd = cam_fwd;
  cache.time_sec = tod_real_time_;
  cache.night_f = night_f;
  cache.nearest_dist = nearest_dist;
  cache.spec_verts = n;
  cache.shadow_verts = shadow_verts;
}

void Showroom::record_debris_opaque(VkCommandBuffer cmd) {
  record_debris_pass(cmd, false);
}

void Showroom::record_debris_blended(VkCommandBuffer cmd) {
  record_debris_pass(cmd, true);
}

void Showroom::record_debris_pass(VkCommandBuffer cmd, bool blended) {
  if (!vfx_ready_ || !world_opaque_) return;
  const bool draw_debris = debris_count_ > 0 && world_white_set_;
  const bool draw_pgeo = !pgeo_active_draws_.empty() && world_white_set_;
  const bool draw_spectators = spectator_set_ && spectator_buf_.ready() &&
                               (external_spectators_active_ || spectator_anim_.catalog().has_3d_spectators());
  if (!draw_debris && !draw_pgeo && !draw_spectators) return;

  const bool day_only =
      !(vol_beam_count_ > 0u && vol_night_factor_ > 0.015f) &&
      (frame_.dyn_light_meta[0] < 0.5f) && (frame_.ground_color[3] >= -0.5f);
  const VkPipeline op_pipe = (day_only && world_opaque_day_) ? world_opaque_day_ : world_opaque_;
  const VkPipeline cov_pipe =
      (day_only && world_coverage_day_) ? world_coverage_day_ : (world_coverage_ ? world_coverage_ : op_pipe);
  const VkPipeline alpha_pipe = (day_only && world_alpha_day_) ? world_alpha_day_ : world_alpha_;

  VkPipeline bound_pipe = VK_NULL_HANDLE;
  auto bind_pipe = [&](VkPipeline p) {
    if (p != bound_pipe) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound_pipe = p);
      vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
      r_.apply_vrs(cmd);
    }
  };

  ShowroomPush pc{};
  std::memcpy(pc.model, world_transform_, sizeof pc.model);
  for (int i = 0; i < 3; ++i) {
    pc.uv0[i] = world_sun_[i];
    pc.uv1[i] = world_up_[i];
  }
  pc.uv0[3] = 2.0f;  // swap = none
  pc.uv1[3] = world_up_[3];
  pc.tint[0] = pc.tint[1] = pc.tint[2] = pc.tint[3] = 1.0f;
  pc.params[0] = 0.0f;  // kOpaque
  pc.params[2] = 0.0f;
  pc.params[3] = 1.0f;

  if (draw_debris) {
    bool has_any = false;
    for (const auto& b : debris_batches_) {
      if (b.vertex_count > 0 && (b.fading != 0) == blended) {
        has_any = true;
        break;
      }
    }
    if (has_any) {
      const VkDeviceSize at = dyn_sync(debris_buf_, VkDeviceSize(debris_count_) * sizeof(WorldVertex));
      vkCmdBindVertexBuffers(cmd, 0, 1, &debris_buf_.buf.buffer, &at);
      const bool single_sample = r_.samples_ == VK_SAMPLE_COUNT_1_BIT;
      const bool want_fade = blended;
      for (const auto& b : debris_batches_) {
        if (b.vertex_count == 0 || (b.fading != 0) != want_fade) continue;
        VkDescriptorSet tex_set =
            (b.texture_record != kNoWorldTexture) ? world_set(b.texture_record) : VK_NULL_HANDLE;
        const bool use_alpha = want_fade && alpha_pipe != VK_NULL_HANDLE;
        // params[3] = 0.5f identifies debris so world_vert.glsl's daylight laser-beam cull
        // (params.w > 0.75) never collapses fading untextured debris in daylight.
        pc.params[3] = 0.5f;
        if (tex_set != VK_NULL_HANDLE) {
          bind_pipe(use_alpha ? alpha_pipe : (b.cutout ? cov_pipe : op_pipe));
          const VkDescriptorSet sets[2] = {frame_set_, tex_set};
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);
          uint32_t fl = 1u;  // kFlagTextured
          if (b.cutout && (single_sample || use_alpha)) fl |= 64u;  // kFlagAlphaTest
          pc.tint[0] = pc.tint[1] = pc.tint[2] = pc.tint[3] = 1.0f;
          pc.params[0] = use_alpha ? 2.0f : (b.cutout ? 1.0f : 0.0f);
          pc.params[1] = float(fl);
          vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof pc, &pc);
          vkCmdDraw(cmd, b.vertex_count, 1, b.first_vertex, 0);
        } else {
          bind_pipe(use_alpha ? alpha_pipe : op_pipe);
          const VkDescriptorSet sets[2] = {frame_set_, world_white_set_};
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);
          if (b.texture_record != kNoWorldTexture && (b.fallback_rgb[0] | b.fallback_rgb[1] | b.fallback_rgb[2]) != 0) {
            pc.tint[0] = float(b.fallback_rgb[0]) / 255.0f, pc.tint[1] = float(b.fallback_rgb[1]) / 255.0f;
            pc.tint[2] = float(b.fallback_rgb[2]) / 255.0f, pc.tint[3] = 1.0f;
          } else {
            pc.tint[0] = pc.tint[1] = pc.tint[2] = (b.texture_record != kNoWorldTexture) ? 0.62f : 1.0f;
            pc.tint[3] = 1.0f;
          }
          pc.params[0] = use_alpha ? 2.0f : 0.0f;
          pc.params[1] = (b.texture_record != kNoWorldTexture) ? 0.0f : 65536.0f;  // flat tint if tex pending
          vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof pc, &pc);
          vkCmdDraw(cmd, b.vertex_count, 1, b.first_vertex, 0);
        }
      }
      pc.tint[0] = pc.tint[1] = pc.tint[2] = pc.tint[3] = 1.0f;
      pc.params[3] = 1.0f;
    }
  }

  if (draw_pgeo) {
    VkDescriptorSet bound_pgeo_set = VK_NULL_HANDLE;
    auto bind_pgeo_set = [&](VkDescriptorSet s) {
      if (s == bound_pgeo_set) return;
      bound_pgeo_set = s;
      const VkDescriptorSet sets[2] = {frame_set_, s};
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);
    };
    auto mul4 = [](const float a[16], const float b[16], float out[16]) {
      for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
          out[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1] +
                           a[2 * 4 + r] * b[c * 4 + 2] + a[3 * 4 + r] * b[c * 4 + 3];
        }
      }
    };
    const float ox_f = float(world_origin_[0]);
    const float oz_f = float(world_origin_[1]);
    // Extract 5 render-space frustum planes (L/R/T/B + near) to skip offscreen/behind-camera .pgeo props.
    float p_planes[5][4];
    float p_plane_len[5];
    const float* vp = frame_.view_projection;
    const bool rev_z = r_.reverse_z();
    for (int c = 0; c < 4; ++c) {
      const float x = vp[c * 4 + 0], y = vp[c * 4 + 1], z = vp[c * 4 + 2], wv = vp[c * 4 + 3];
      p_planes[0][c] = wv + x;
      p_planes[1][c] = wv - x;
      p_planes[2][c] = wv + y;
      p_planes[3][c] = wv - y;
      p_planes[4][c] = rev_z ? (wv - z) : z;
    }
    for (int pi = 0; pi < 5; ++pi) {
      p_plane_len[pi] = std::sqrt(p_planes[pi][0] * p_planes[pi][0] + p_planes[pi][1] * p_planes[pi][1] +
                                  p_planes[pi][2] * p_planes[pi][2]);
    }
    const bool hide_day_beams = frame_.sky_color[3] < 0.08f;
    ShowroomPush ppc = pc;
    for (const auto& ad : pgeo_active_draws_) {
      if (!ad.mesh || ad.mesh->index_count == 0) continue;
      if (hide_day_beams && ad.mesh->is_stage_light_beam) continue;
      const bool use_alpha = ad.mesh->alpha_blend && alpha_pipe;
      // WLD-05: Opaque rigid .pgeo props render pre-sky; alpha-blended balloon flames and
      // festival searchlights render post-sky so the opaque sky pass never overwrites them.
      if (use_alpha != blended) continue;
      float sc_model[16];
      std::memcpy(sc_model, ad.model, sizeof sc_model);
      sc_model[12] -= ox_f;
      sc_model[14] -= oz_f;
      mul4(world_transform_, sc_model, ppc.model);
      const float sx2 = ppc.model[0] * ppc.model[0] + ppc.model[1] * ppc.model[1] + ppc.model[2] * ppc.model[2];
      const float sy2 = ppc.model[4] * ppc.model[4] + ppc.model[5] * ppc.model[5] + ppc.model[6] * ppc.model[6];
      const float sz2 = ppc.model[8] * ppc.model[8] + ppc.model[9] * ppc.model[9] + ppc.model[10] * ppc.model[10];
      const float rad = std::max(ad.mesh->bounds_radius * std::sqrt(std::max({sx2, sy2, sz2, 1.0f})),
                                 ad.mesh->is_stage_light_beam ? 160.0f : 0.0f);
      bool vis = true;
      for (int pi = 0; pi < 5; ++pi) {
        if (p_planes[pi][0] * ppc.model[12] + p_planes[pi][1] * ppc.model[13] + p_planes[pi][2] * ppc.model[14] +
                p_planes[pi][3] + p_plane_len[pi] * rad <
            0.0f) {
          vis = false;
          break;
        }
      }
      if (!vis) continue;
      const bool is_beam = ad.mesh->is_stage_light_beam;
      bind_pipe(use_alpha ? alpha_pipe : op_pipe);
      const bool has_tex = ad.mesh->tex_set != VK_NULL_HANDLE;
      bind_pgeo_set(has_tex ? ad.mesh->tex_set : world_white_set_);
      ppc.params[0] = is_beam ? 3.0f : (use_alpha ? 2.0f : 0.0f);  // kAdditive beams, kAlpha flames, kOpaque props
      ppc.params[1] = has_tex ? 1.0f : 65536.0f;
      ppc.uv0[3] =
          is_beam ? (pc.uv0[3] * std::clamp((frame_.sky_color[3] - 0.08f) / 0.28f, 0.0f, 1.0f) * ad.pulse) : pc.uv0[3];
      if (ad.mesh->is_balloon_flame) {
        ppc.tint[0] = ppc.tint[1] = ad.pulse, ppc.tint[2] = ppc.tint[3] = 1.0f;
      } else if (is_beam) {
        ppc.tint[0] = ppc.tint[1] = ppc.tint[2] = ppc.tint[3] = 1.0f;
      } else {
        ppc.tint[0] = ppc.tint[1] = ppc.tint[2] = has_tex ? 1.0f : 0.32f, ppc.tint[3] = 1.0f;
      }
      const VkDeviceSize vb_off = 0;
      vkCmdBindVertexBuffers(cmd, 0, 1, &ad.mesh->vb.buffer, &vb_off);
      vkCmdBindIndexBuffer(cmd, ad.mesh->ib.buffer, 0, VK_INDEX_TYPE_UINT16);
      vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof ppc, &ppc);
      vkCmdDrawIndexed(cmd, ad.mesh->index_count, 1, 0, 0, 0);
    }
  }

  if (draw_spectators) {
    if (!blended && !external_spectators_active_) prepare_spectators();
    const auto& cache = spectator_anim_.frame_cache();
    const uint32_t n = external_spectators_active_ ? spectator_count_ : cache.spec_verts;
    const uint32_t solid_n = std::min(spectator_solid_count_, n);
    const uint32_t shadow_verts = external_spectators_active_ ? spectator_shadow_count_ : cache.shadow_verts;
    if (!blended && !external_spectators_active_) spectator_count_ = n;
    if (n > 0) {
      if (!blended) {
        VkDeviceSize at = dyn_sync(spectator_buf_, VkDeviceSize(n + shadow_verts) * sizeof(WorldVertex));
        vkCmdBindVertexBuffers(cmd, 0, 1, &spectator_buf_.buf.buffer, &at);
        if (solid_n > 0) {
          bind_pipe(op_pipe);
          const VkDescriptorSet sets[2] = {frame_set_, spectator_set_};
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);
          pc.params[0] = 0.0f;               // kOpaque
          pc.params[1] = float(1u | 2048u);  // kFlagTextured | kFlagLightMap
          pc.params[3] = 1.0f;
          vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof pc, &pc);
          vkCmdDraw(cmd, solid_n, 1, 0, 0);
        }
        if (n > solid_n && spectator_sprites_set_) {
          bind_pipe(cov_pipe);
          const VkDescriptorSet isets[2] = {frame_set_, spectator_sprites_set_};
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, isets, 0,
                                  nullptr);
          pc.params[0] = 1.0f;                     // kCoverage
          pc.params[1] = float(1u | 64u | 2048u);  // kFlagTextured | kFlagAlphaTest | kFlagLightMap
          pc.params[3] = 1.0f;
          vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             sizeof pc, &pc);
          vkCmdDraw(cmd, n - solid_n, 1, solid_n, 0);
        }
      } else if (shadow_verts > 0 && alpha_pipe) {
        VkDeviceSize at = dyn_sync(spectator_buf_, VkDeviceSize(n + shadow_verts) * sizeof(WorldVertex));
        vkCmdBindVertexBuffers(cmd, 0, 1, &spectator_buf_.buf.buffer, &at);
        bind_pipe(alpha_pipe);
        const VkDescriptorSet ssets[2] = {frame_set_, spectator_has_shadow_tex_ ? spectator_set_ : world_white_set_};
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, ssets, 0, nullptr);
        pc.params[0] = 2.0f;  // kAlpha
        pc.params[1] = spectator_has_shadow_tex_ ? float(1u | 1024u) : 1024.0f;
        pc.params[3] = 1.0f;
        vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof pc, &pc);
        vkCmdDraw(cmd, shadow_verts, 1, n, 0);
      }
    }
  }
}

void Showroom::record_skidmarks_draw(VkCommandBuffer cmd) {
  if (!vfx_ready_ || !skid_pipe_ || (skid_asphalt_count_ == 0 && skid_rut_count_ == 0)) return;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skid_pipe_);
  struct SkidPush {
    float model[16];
    float sun_dir[4];
    float up_dir[4];
  } pc{};
  std::memcpy(pc.model, world_transform_, sizeof pc.model);
  for (int i = 0; i < 3; ++i) {
    pc.sun_dir[i] = world_sun_[i];
    pc.up_dir[i] = world_up_[i];
  }
  pc.sun_dir[3] = world_up_[3];

  if (skid_asphalt_count_ > 0) {
    pc.up_dir[3] = 0.0f;
    const VkDescriptorSet sets[2] = {frame_set_, skid_sets_[0]};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skid_pipe_layout_, 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, skid_pipe_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof pc, &pc);
    VkDeviceSize at = dyn_sync(skid_asphalt_buf_, VkDeviceSize(skid_asphalt_count_) * sizeof(SkidGpuVertex));
    vkCmdBindVertexBuffers(cmd, 0, 1, &skid_asphalt_buf_.buf.buffer, &at);
    vkCmdDraw(cmd, skid_asphalt_count_, 1, 0, 0);
  }
  if (skid_rut_count_ > 0) {
    pc.up_dir[3] = 1.0f;
    const VkDescriptorSet sets[2] = {frame_set_, skid_sets_[1]};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skid_pipe_layout_, 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, skid_pipe_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof pc, &pc);
    VkDeviceSize at = dyn_sync(skid_rut_buf_, VkDeviceSize(skid_rut_count_) * sizeof(SkidGpuVertex));
    vkCmdBindVertexBuffers(cmd, 0, 1, &skid_rut_buf_.buf.buffer, &at);
    vkCmdDraw(cmd, skid_rut_count_, 1, 0, 0);
  }
}

bool Showroom::compute_particle_render_area(uint32_t rw, uint32_t rh, VkRect2D& out) const {
  out = {{0, 0}, {rw, rh}};
  const uint32_t total = particle_alpha_count_ + particle_add_count_;
  if (!vfx_ready_ || total == 0 || !particle_buf_.ready() || rw == 0 || rh == 0) return false;
  const auto* src = reinterpret_cast<const ParticleGpu*>(particle_buf_.cpu.data());
  const float* vp = frame_.view_projection;
  const float fx = std::sqrt(vp[0] * vp[0] + vp[4] * vp[4] + vp[8] * vp[8]);
  const float fy = std::sqrt(vp[1] * vp[1] + vp[5] * vp[5] + vp[9] * vp[9]);
  float min_x = 1.0f, max_x = -1.0f, min_y = 1.0f, max_y = -1.0f;
  bool any = false;
  for (uint32_t i = 0; i < total; ++i) {
    const ParticleGpu& g = src[i];
    if (g.color[3] <= 0.002f) continue;
    const float px = g.pos_sx[0], py = g.pos_sx[1], pz = g.pos_sx[2];
    const float dx = frame_.eye[0] - px;
    const float dy = frame_.eye[1] - py;
    const float dz = frame_.eye[2] - pz;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist < 0.08f) continue;
    const uint32_t fl = uint32_t(g.extra[3] + 0.5f);
    const float max_scr = std::clamp(float((fl >> 8u) & 0xFFu) * 0.01f, 0.22f, 0.95f);
    const float max_world = std::max(dist * max_scr * 2.4f, 0.25f);
    const float sx = std::min(std::max(g.pos_sx[3], 0.01f), max_world);
    const float sy = std::min(std::max(g.vel_sy[3], 0.01f), max_world);
    const float rad = 0.75f * std::max(sx, sy);
    const float cx = vp[0] * px + vp[4] * py + vp[8] * pz + vp[12];
    const float cy = vp[1] * px + vp[5] * py + vp[9] * pz + vp[13];
    const float cw = vp[3] * px + vp[7] * py + vp[11] * pz + vp[15];
    if (cw + rad <= 0.0f) continue;
    // Clamp near-plane straddling particles to a safe positive w instead of expanding to full viewport.
    const float eff_w = std::max(cw, 0.25f);
    const float inv_w = 1.0f / eff_w;
    const float nx = cx * inv_w;
    const float ny = cy * inv_w;
    const float rx = rad * fx * inv_w;
    const float ry = rad * fy * inv_w;
    if (nx + rx < -1.0f || nx - rx > 1.0f || ny + ry < -1.0f || ny - ry > 1.0f) continue;
    min_x = std::min(min_x, nx - rx);
    max_x = std::max(max_x, nx + rx);
    min_y = std::min(min_y, ny - ry);
    max_y = std::max(max_y, ny + ry);
    any = true;
  }
  if (!any) return false;
  const int32_t x0 = std::max<int32_t>(0, int32_t(std::floor((min_x * 0.5f + 0.5f) * float(rw))) - 16);
  const int32_t y0 = std::max<int32_t>(0, int32_t(std::floor((min_y * 0.5f + 0.5f) * float(rh))) - 16);
  const int32_t x1 = std::min<int32_t>(int32_t(rw), int32_t(std::ceil((max_x * 0.5f + 0.5f) * float(rw))) + 16);
  const int32_t y1 = std::min<int32_t>(int32_t(rh), int32_t(std::ceil((max_y * 0.5f + 0.5f) * float(rh))) + 16);
  if (x1 <= x0 || y1 <= y0) return false;
  // Align to 32 px tile boundaries for optimal Adreno GMEM bin coverage.
  const int32_t ax0 = x0 & ~31;
  const int32_t ay0 = y0 & ~31;
  const int32_t ax1 = std::min<int32_t>(int32_t(rw), (x1 + 31) & ~31);
  const int32_t ay1 = std::min<int32_t>(int32_t(rh), (y1 + 31) & ~31);
  out.offset = {ax0, ay0};
  out.extent = {uint32_t(ax1 - ax0), uint32_t(ay1 - ay0)};
  return true;
}

void Showroom::record_particles_draw(VkCommandBuffer cmd) {
  if (!vfx_ready_ || !particle_gpu_pool_ || (particle_alpha_count_ == 0 && particle_add_count_ == 0)) return;
  struct ParticlePush {
    float viewport_near[4];
    float sun_dir[4];
    float up_dir[4];
  } pc{};
  const uint32_t w = std::max(1u, r_.render_width());
  const uint32_t h = std::max(1u, r_.render_height());
  pc.viewport_near[0] = 1.0f / float(w);
  pc.viewport_near[1] = 1.0f / float(h);
  pc.viewport_near[2] = particle_near_plane_;
  pc.viewport_near[3] = particle_cockpit_ ? 1.85f : 0.0f;
  for (int i = 0; i < 3; ++i) {
    pc.sun_dir[i] = world_sun_[i];
    pc.up_dir[i] = world_up_[i];
  }
  pc.sun_dir[3] = world_up_[3];
  pc.up_dir[3] = particle_gpu_pool_->has_scene_depth() ? 1.0f : 0.0f;
  const VkDeviceSize at =
      dyn_sync(particle_buf_, VkDeviceSize(particle_alpha_count_ + particle_add_count_) * sizeof(ParticleGpu));
  particle_gpu_pool_->record_runs(r_.device_, cmd, particle_alpha_pipe_, particle_pipe_layout_, frame_set_,
                                  particle_buf_.buf.buffer, at, &pc, sizeof pc, false, false);
  particle_gpu_pool_->record_runs(r_.device_, cmd, particle_add_pipe_, particle_pipe_layout_, frame_set_,
                                  particle_buf_.buf.buffer, at, &pc, sizeof pc, true, false);
}

namespace {

struct DetachedCarPartBody {
  int part_kind = 0;  // 0=front bumper, 1=rear bumper, 2=left mirror, 3=right mirror, 4=rear wing
  std::array<float, 16> car_m0{};   // car model-to-world matrix at exact detachment instant
  std::array<float, 3> pivot_w0{};  // part centroid in world space at detachment instant
  std::array<float, 3> pos{};       // current centroid position in world space
  std::array<float, 3> vel{};
  drive::Quat delta_rot{0.0, 0.0, 0.0, 1.0};  // world-space tumble rotation since detachment
  std::array<float, 3> omega{};
  float ground_radius = 0.12f;
  float age = 0.0f;
};

std::mutex g_detached_parts_mutex;
std::unordered_map<const void*, std::vector<DetachedCarPartBody>> g_detached_parts_by_owner;

void mul4x4_col(const float a[16], const float b[16], float out[16]) {
  float r[16];
  for (int c = 0; c < 4; ++c) {
    for (int row = 0; row < 4; ++row) {
      r[c * 4 + row] = a[0 * 4 + row] * b[c * 4 + 0] + a[1 * 4 + row] * b[c * 4 + 1] +
                       a[2 * 4 + row] * b[c * 4 + 2] + a[3 * 4 + row] * b[c * 4 + 3];
    }
  }
  std::memcpy(out, r, sizeof(r));
}

bool invert_rigid_or_affine(const float m[16], float out[16]) {
  const double a = m[0], b = m[4], c = m[8];
  const double d = m[1], e = m[5], f = m[9];
  const double g = m[2], h = m[6], k = m[10];
  const double det = a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g);
  if (std::fabs(det) < 1e-12) return false;
  const double id = 1.0 / det;
  const double inv[9] = {
      (e * k - f * h) * id, (c * h - b * k) * id, (b * f - c * e) * id,
      (f * g - d * k) * id, (a * k - c * g) * id, (c * d - a * f) * id,
      (d * h - e * g) * id, (b * g - a * h) * id, (a * e - b * d) * id,
  };
  std::memset(out, 0, sizeof(float) * 16);
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col) out[col * 4 + row] = float(inv[row * 3 + col]);
  for (int row = 0; row < 3; ++row) {
    out[12 + row] = float(-(inv[row * 3 + 0] * m[12] + inv[row * 3 + 1] * m[13] + inv[row * 3 + 2] * m[14]));
  }
  out[15] = 1.0f;
  return true;
}

void build_part_world_delta(const DetachedCarPartBody& b, float scale, float out[16]) {
  const drive::Vec3 rx = drive::rotate(b.delta_rot, {double(scale), 0.0, 0.0});
  const drive::Vec3 ry = drive::rotate(b.delta_rot, {0.0, double(scale), 0.0});
  const drive::Vec3 rz = drive::rotate(b.delta_rot, {0.0, 0.0, double(scale)});
  // D(v) = pos + R(delta_rot) * scale * (v - pivot_w0)
  out[0] = float(rx.x); out[1] = float(rx.y); out[2] = float(rx.z); out[3] = 0.0f;
  out[4] = float(ry.x); out[5] = float(ry.y); out[6] = float(ry.z); out[7] = 0.0f;
  out[8] = float(rz.x); out[9] = float(rz.y); out[10] = float(rz.z); out[11] = 0.0f;
  const double px = b.pivot_w0[0], py = b.pivot_w0[1], pz = b.pivot_w0[2];
  out[12] = float(double(b.pos[0]) - (rx.x * px + ry.x * py + rz.x * pz));
  out[13] = float(double(b.pos[1]) - (rx.y * px + ry.y * py + rz.y * pz));
  out[14] = float(double(b.pos[2]) - (rx.z * px + ry.z * py + rz.z * pz));
  out[15] = 1.0f;
}

}  // namespace

void spawn_detached_car_part(const void* owner_key, int part_kind, const float car_model_to_world[16],
                             const std::array<float, 3>& part_center_model,
                             const std::array<float, 3>& part_half_extents,
                             const std::array<float, 3>& car_vel, const std::array<float, 3>& car_fwd,
                             const std::array<float, 3>& car_right, const std::array<float, 3>& car_up) {
  if (!owner_key || !car_model_to_world || part_kind < 0 || part_kind >= 5) return;
  DetachedCarPartBody b{};
  b.part_kind = part_kind;
  std::memcpy(b.car_m0.data(), car_model_to_world, sizeof(float) * 16);
  const float cx = part_center_model[0], cy = part_center_model[1], cz = part_center_model[2];
  b.pivot_w0 = {
      car_model_to_world[0] * cx + car_model_to_world[4] * cy + car_model_to_world[8] * cz + car_model_to_world[12],
      car_model_to_world[1] * cx + car_model_to_world[5] * cy + car_model_to_world[9] * cz + car_model_to_world[13],
      car_model_to_world[2] * cx + car_model_to_world[6] * cy + car_model_to_world[10] * cz + car_model_to_world[14],
  };
  b.pos = b.pivot_w0;
  b.delta_rot = {0.0, 0.0, 0.0, 1.0};
  b.ground_radius = std::clamp(std::min({part_half_extents[0], part_half_extents[1], part_half_extents[2]}), 0.06f, 0.28f);

  // Deterministic tumble impulse tuned per detached component so the car's actual baked
  // bumper/mirror/wing detaches cleanly from its exact mounting pose and tumbles down the road.
  float fwd_kick = 0.0f, right_kick = 0.0f, up_kick = 2.4f;
  switch (part_kind) {
    case 0:  // front bumper
      fwd_kick = 3.0f;
      right_kick = 1.5f;
      up_kick = 2.2f;
      b.omega = {4.0f, 2.6f, -1.8f};
      break;
    case 1:  // rear bumper
      fwd_kick = -3.6f;
      right_kick = -1.4f;
      up_kick = 2.1f;
      b.omega = {-4.4f, 2.2f, 2.0f};
      break;
    case 2:  // left mirror
      fwd_kick = -1.2f;
      right_kick = -4.0f;
      up_kick = 3.4f;
      b.omega = {8.0f, -6.0f, 8.5f};
      break;
    case 3:  // right mirror
      fwd_kick = -1.2f;
      right_kick = 4.0f;
      up_kick = 3.4f;
      b.omega = {-8.0f, 6.2f, -8.5f};
      break;
    default:  // rear wing (4)
      fwd_kick = -4.2f;
      right_kick = 0.9f;
      up_kick = 4.2f;
      b.omega = {-6.5f, 1.8f, 3.2f};
      break;
  }

  for (int k = 0; k < 3; ++k) {
    b.vel[size_t(k)] = car_vel[size_t(k)] * 0.78f + car_fwd[size_t(k)] * fwd_kick +
                       car_right[size_t(k)] * right_kick + car_up[size_t(k)] * up_kick;
  }

  std::lock_guard<std::mutex> lock(g_detached_parts_mutex);
  auto& pool = g_detached_parts_by_owner[owner_key];
  pool.erase(std::remove_if(pool.begin(), pool.end(),
                            [&](const DetachedCarPartBody& existing) { return existing.part_kind == part_kind; }),
             pool.end());
  pool.push_back(b);
}

void clear_detached_car_parts(const void* owner_key) {
  std::lock_guard<std::mutex> lock(g_detached_parts_mutex);
  if (!owner_key) {
    g_detached_parts_by_owner.clear();
  } else {
    g_detached_parts_by_owner.erase(owner_key);
  }
}

void step_detached_car_parts(const void* owner_key, float dt, const drive::Ground* ground,
                             const float car_model_to_world_now[16], Showroom& showroom) {
  if (!owner_key || !car_model_to_world_now) return;
  constexpr float kMaxAge = 6.0f;
  const float step_dt = std::clamp(dt, 0.0f, 0.05f);

  float world_to_car_now[16];
  if (!invert_rigid_or_affine(car_model_to_world_now, world_to_car_now)) return;

  bool active_mask[5] = {false, false, false, false, false};
  float xforms[5][16]{};

  {
    std::lock_guard<std::mutex> lock(g_detached_parts_mutex);
    auto it = g_detached_parts_by_owner.find(owner_key);
    if (it != g_detached_parts_by_owner.end() && !it->second.empty()) {
      auto& pool = it->second;
      size_t write = 0;
      for (size_t i = 0; i < pool.size(); ++i) {
        DetachedCarPartBody& b = pool[i];
        b.age += step_dt;
        if (b.age >= kMaxAge) continue;

        if (step_dt > 0.0f) {
          const float prev_y = b.pos[1];
          b.vel[1] -= 9.81f * step_dt;
          const float air_drag = std::exp(-0.42f * step_dt);
          b.vel[0] *= air_drag;
          b.vel[2] *= air_drag;
          b.pos[0] += b.vel[0] * step_dt;
          b.pos[1] += b.vel[1] * step_dt;
          b.pos[2] += b.vel[2] * step_dt;

          const double wx = b.omega[0], wy = b.omega[1], wz = b.omega[2];
          const double half_dt = 0.5 * double(step_dt);
          const drive::Quat q = b.delta_rot;
          drive::Quat nq{
              q.x + half_dt * (wx * q.w + wy * q.z - wz * q.y),
              q.y + half_dt * (wy * q.w + wz * q.x - wx * q.z),
              q.z + half_dt * (wz * q.w + wx * q.y - wy * q.x),
              q.w + half_dt * (-wx * q.x - wy * q.y - wz * q.z),
          };
          const double qn = std::sqrt(nq.x * nq.x + nq.y * nq.y + nq.z * nq.z + nq.w * nq.w);
          if (qn > 1e-8) {
            nq.x /= qn;
            nq.y /= qn;
            nq.z /= qn;
            nq.w /= qn;
            b.delta_rot = nq;
          }

          if (ground) {
            drive::Hit hit{};
            // Probe from just above the part (0.35 m) and require an upward-facing walkable
            // surface at or below prev_y + 0.35 m so broken car parts never ratchet upward
            // onto walls, guardrails, overhangs, or invisible race barriers and float.
            const double probe_y = double(prev_y) + 0.35;
            if (ground->raycast({double(b.pos[0]), probe_y, double(b.pos[2])}, {0.0, -1.0, 0.0}, 10.0, hit) &&
                hit.normal.y >= 0.55) {
              const float gnd_y = float(probe_y - hit.distance);
              const float r_gnd = std::max(b.ground_radius, 0.075f);
              if (gnd_y <= prev_y + 0.35f && b.pos[1] - r_gnd < gnd_y) {
                b.pos[1] = gnd_y + r_gnd;
                if (b.vel[1] < -0.65f) {
                  b.vel[1] = -b.vel[1] * 0.36f;
                  b.vel[0] *= 0.74f;
                  b.vel[2] *= 0.74f;
                  b.omega[0] *= 0.78f;
                  b.omega[1] *= 0.78f;
                  b.omega[2] *= 0.78f;
                } else {
                  b.vel[1] = 0.0f;
                  const float fric = std::exp(-4.2f * step_dt);
                  b.vel[0] *= fric;
                  b.vel[2] *= fric;
                  const float ang_damp = std::exp(-5.0f * step_dt);
                  b.omega[0] *= ang_damp;
                  b.omega[1] *= ang_damp;
                  b.omega[2] *= ang_damp;
                }
              }
            }
          }
        }

        const float fade = (b.age > kMaxAge - 1.2f) ? std::clamp((kMaxAge - b.age) / 1.2f, 0.0f, 1.0f) : 1.0f;
        if (fade > 0.02f && b.part_kind >= 0 && b.part_kind < 5) {
          float delta_w[16], part_w[16], part_in_car[16];
          build_part_world_delta(b, fade, delta_w);
          mul4x4_col(delta_w, b.car_m0.data(), part_w);
          mul4x4_col(world_to_car_now, part_w, part_in_car);
          active_mask[b.part_kind] = true;
          std::memcpy(xforms[b.part_kind], part_in_car, sizeof(part_in_car));
        }

        if (write != i) pool[write] = b;
        ++write;
      }
      pool.resize(write);
      if (pool.empty()) g_detached_parts_by_owner.erase(it);
    }
  }

  for (int pk = 0; pk < 5; ++pk) {
    showroom.set_detached_part_transform(pk, active_mask[pk], active_mask[pk] ? xforms[pk] : nullptr);
  }
}

}  // namespace carview
