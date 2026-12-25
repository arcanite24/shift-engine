// Vulkan batched world texture staging/copy helper (keeps Showroom monoliths at +0 LOC).
#pragma once

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "cars/texture_mods.h"
#include "render/world_texture_batch.h"
#include "showroom_internal.h"

namespace carview::world_texture_batch {

template <typename ImageT>
struct PreparedItem {
  std::shared_ptr<const WorldTextureData> data;
  bake::Texture replaced;
  const bake::Texture* tex = nullptr;
  ImageT image{};
  uint32_t levels = 0u;
  uint32_t skip = 0u;
  uint64_t bytes = 0u;
  VkDeviceSize offset = 0u;
};

template <typename ImageT, typename BufferT>
struct UploadHooks {
  std::function<bool(uint32_t)> is_resident;
  std::function<bool(const bake::Texture&, bool, uint32_t, ImageT&, std::string&, uint32_t)> create_image;
  std::function<void(ImageT&)> destroy_image;
  std::function<uint32_t(const bake::Texture&, VkDeviceSize&)> calc_chain;
  std::function<bool(VkDeviceSize, const std::function<void(uint8_t*)>&, BufferT&)> stage_buf;
  std::function<void(BufferT&)> destroy_staging;
  std::function<bool(const std::function<void(VkCommandBuffer)>&)> submit_once;
  std::function<void(const WorldTextureData&, VkCommandBuffer)> upload_cube;
  std::function<bool(const WorldTextureData&, const ImageT&, std::string&)> register_tex;
  std::function<void(const std::string&)> note;
  modern::TextureCap tex_cap = modern::TextureCap::kFull;
};

template <typename ImageT>
inline void record_chunk_copies(VkCommandBuffer cmd, VkBuffer staging_buf,
                                const std::vector<PreparedItem<ImageT>>& items, const BatchChunkRange& ch) {
  std::vector<VkImageMemoryBarrier2> pre, post;
  pre.reserve(ch.end - ch.begin);
  post.reserve(ch.end - ch.begin);
  for (size_t i = ch.begin; i < ch.end; ++i) {
    const auto& p = items[i];
    const uint32_t kept = p.levels - p.skip;
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_NONE;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = p.image.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, kept, 0u, 1u};
    pre.push_back(b);
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    post.push_back(b);
  }
  VkDependencyInfo pre_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  pre_dep.imageMemoryBarrierCount = uint32_t(pre.size());
  pre_dep.pImageMemoryBarriers = pre.data();
  vkCmdPipelineBarrier2(cmd, &pre_dep);
  std::vector<VkBufferImageCopy> copies;
  for (size_t i = ch.begin; i < ch.end; ++i) {
    const auto& p = items[i];
    copies.clear();
    VkDeviceSize off = p.offset;
    for (uint32_t l = p.skip; l < p.levels; ++l) {
      const auto& lvl = p.tex->levels[l];
      VkBufferImageCopy c{};
      c.bufferOffset = off;
      c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l - p.skip, 0u, 1u};
      c.imageExtent = {lvl.width, lvl.height, 1u};
      copies.push_back(c);
      off += lvl.data.size();
    }
    vkCmdCopyBufferToImage(cmd, staging_buf, p.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           uint32_t(copies.size()), copies.data());
  }
  VkDependencyInfo post_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  post_dep.imageMemoryBarrierCount = uint32_t(post.size());
  post_dep.pImageMemoryBarriers = post.data();
  vkCmdPipelineBarrier2(cmd, &post_dep);
}

template <typename ImageT, typename BufferT>
inline void destroy_range(const UploadHooks<ImageT, BufferT>& hooks, std::vector<PreparedItem<ImageT>>& items,
                          const BatchChunkRange& ch) {
  for (size_t i = ch.begin; i < ch.end; ++i) hooks.destroy_image(items[i].image);
}

template <typename ImageT, typename BufferT>
inline bool submit_chunk(const UploadHooks<ImageT, BufferT>& hooks, std::vector<PreparedItem<ImageT>>& items,
                         const BatchChunkRange& ch, const std::function<void(VkCommandBuffer)>& extra_cmd,
                         std::string& error) {
  if (ch.bytes == 0u) return destroy_range(hooks, items, ch), true;
  VkDeviceSize off = 0u;
  for (size_t i = ch.begin; i < ch.end; ++i) {
    items[i].offset = off;
    off += align_size(items[i].bytes);
  }
  BufferT staging{};
  auto fill = [&](uint8_t* mapped) {
    for (size_t i = ch.begin; i < ch.end; ++i) {
      VkDeviceSize dst = items[i].offset;
      for (uint32_t l = items[i].skip; l < items[i].levels; ++l) {
        const auto& d = items[i].tex->levels[l].data;
        if (!d.empty()) std::memcpy(mapped + dst, d.data(), d.size());
        dst += d.size();
      }
    }
  };
  if (!hooks.stage_buf(off, fill, staging)) {
    destroy_range(hooks, items, ch);
    error = "world texture batch staging buffer";
    return false;
  }
  const bool ok = hooks.submit_once([&](VkCommandBuffer cmd) {
    if (extra_cmd) extra_cmd(cmd);
    record_chunk_copies(cmd, staging.buffer, items, ch);
  });
  hooks.destroy_staging(staging);
  if (!ok) {
    destroy_range(hooks, items, ch);
    error = "world texture batch submit";
    return false;
  }
  return true;
}

template <typename ImageT, typename BufferT>
inline bool upload_all(const std::vector<std::shared_ptr<const WorldTextureData>>& textures,
                       const UploadHooks<ImageT, BufferT>& hooks, std::string& error) {
  const auto t0 = std::chrono::steady_clock::now();
  std::unordered_set<uint32_t> seen;
  seen.reserve(textures.size() * 2u + 8u);
  std::vector<std::shared_ptr<const WorldTextureData>> cubes;
  std::vector<PreparedItem<ImageT>> prepared;
  std::vector<uint64_t> sizes;
  prepared.reserve(textures.size());
  sizes.reserve(textures.size());
  for (const auto& t : textures) {
    if (!t || !seen.insert(t->record).second) continue;
    if (t->is_cubemap) {
      cubes.push_back(t);
      continue;
    }
    if (hooks.is_resident(t->record)) continue;
    PreparedItem<ImageT> item;
    item.data = t;
    item.tex = &t->texture;
    std::string why;
    if (cars::texture_mods::any() && cars::texture_mods::substitute(t->texture, item.replaced, &why))
      item.tex = &item.replaced;
    else if (!why.empty())
      hooks.note("replacement texture " + why);
    VkDeviceSize raw_total = 0u;
    item.levels = hooks.calc_chain(*item.tex, raw_total);
    if (!item.levels) {
      hooks.note("world texture " + item.tex->name + ": level 0 has the wrong size");
      continue;
    }
    item.skip = modern::texture_levels_to_skip(item.tex->levels[0].width, item.tex->levels[0].height, item.levels,
                                               hooks.tex_cap);
    for (uint32_t l = item.skip; l < item.levels; ++l) item.bytes += item.tex->levels[l].data.size();
    if (!hooks.create_image(*item.tex, t->srgb, item.levels, item.image, why, item.skip)) {
      hooks.destroy_image(item.image);
      hooks.note("world texture " + item.tex->name + ": " + why);
      continue;
    }
    sizes.push_back(item.bytes);
    prepared.push_back(std::move(item));
  }
  auto upload_cubes = [&](VkCommandBuffer cmd) {
    for (const auto& c : cubes) hooks.upload_cube(*c, cmd);
  };
  const auto chunks = plan_chunks(sizes);
  uint64_t total_bytes = 0u;
  if (chunks.empty() && !cubes.empty()) {
    (void)hooks.submit_once(upload_cubes);
  }
  for (size_t ci = 0u; ci < chunks.size(); ++ci) {
    const auto& ch = chunks[ci];
    std::string batch_err;
    const auto cube_fn = (ci == 0u && !cubes.empty()) ? std::function<void(VkCommandBuffer)>(upload_cubes) : nullptr;
    if (!submit_chunk(hooks, prepared, ch, cube_fn, batch_err)) {
      hooks.note("world texture batch: " + batch_err);
      continue;
    }
    total_bytes += ch.bytes;
    for (size_t i = ch.begin; i < ch.end; ++i) {
      if (hooks.register_tex(*prepared[i].data, prepared[i].image, error)) continue;
      for (size_t k = i + 1u; k < prepared.size(); ++k) hooks.destroy_image(prepared[k].image);
      return false;
    }
  }
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  if (should_log_slow_batch(ms, prepared.size(), cubes.size()))
    std::fprintf(stderr, "carview: slow upload_world_textures %.2fms [tex=%zu cubes=%zu chunks=%zu bytes=%.2fMB]\n", ms,
                 prepared.size(), cubes.size(), chunks.size(), double(total_bytes) / 1048576.0);
  return true;
}

}  // namespace carview::world_texture_batch
