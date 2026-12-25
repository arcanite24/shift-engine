#include "showroom_internal.h"

#include "render/world_material_residency.h"
#include "render/world_stream_metrics.h"
#include "render/world_table_cache.h"
#include "render/world_texture_batch_vk.h"
#include "render/world_upload_scheduler.h"
#include "world_gpu_logic.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_set>

namespace carview {

namespace {
// Per-prop-instance index spans recorded off-thread in stage_world() for surgical smash hiding.
std::mutex g_smash_hide_mutex;
std::unordered_map<const Showroom*, gpuworld::SmashHideTracker> g_smash_hide;
std::unordered_map<const Showroom*, world_table_cache::TreeCache> g_tree_table_caches;
std::unordered_map<const Showroom*, uint64_t> g_tree_table_gens;
}  // namespace

bool Showroom::begin_world_texture(const WorldTextureData& t, VkBuffer texels, VkDeviceSize offset, uint32_t levels,
                                   uint32_t skip, VkCommandBuffer cmd, Renderer::Image* made, std::string& error) {
  if (t.is_cubemap) return upload_world_cubemap_if_needed(t, cmd);
  GpuTexture image;
  if (made && made->image) {
    image = *made;
    *made = {};
  } else if (!create_texture_image(t.texture, t.srgb, levels, image, error, skip)) {
    r_.destroy_image(image);
    return false;
  }
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (!gpu_world_) {
    const bool is_cut = (t.cutout_alpha > 0);
    if (!create_world_single_set(image.view, set, error, is_cut)) {
      r_.destroy_image(image);
      return false;
    }
  }
  if (gpu_world_ && gpu_world_->add_texture(t.record, image.view) == WorldGpu::kDefaultWhite) {
    world_material_residency::record_descriptor_exhausted(this, t.record);
    r_.destroy_image(image);
    error = "bindless texture slots exhausted";
    return false;
  }
  record_texture_copy(cmd, texels, offset, t.texture, levels, image.image, skip);
  if (t.cutout_alpha >= 0) {
    std::lock_guard<std::mutex> clock(cutout_cache_mutex_);
    cutout_cache_[t.record] = (t.cutout_alpha != 0);
  }
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    world_textures_[t.record] = image;
    if (set) world_sets_[t.record] = set;
    ++world_upload_gen_, world_lru_.insert(t.record, image.bytes, world_frame_);
  }
  world_material_residency::set_state(this, t.record, TextureResidencyState::kSampleable);
  return true;
}

bool Showroom::allocate_world_set(VkDescriptorSet& out, std::string& error) {
  std::lock_guard<std::mutex> plock(world_pool_mutex_);
  if (!free_world_sets_.empty()) {
    out = free_world_sets_.back();
    free_world_sets_.pop_back();
    return true;
  }
  if (world_pool_left_ == 0) {
    constexpr uint32_t kSets = 256;
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSets * 8};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                    nullptr,
                                    VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
                                    kSets,
                                    1,
                                    &size};
    VkDescriptorPool created = VK_NULL_HANDLE;
    VK_TRY(vkCreateDescriptorPool(r_.device_, &pool, nullptr, &created), "world descriptor pool");
    world_pools_.push_back(created), world_pool_left_ = kSets;
  }
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, world_pools_.back(), 1,
                                    &world_material_layout_};
  VK_TRY(vkAllocateDescriptorSets(r_.device_, &alloc, &out), "world material set");
  --world_pool_left_, ++world_sets_allocated_;
  return true;
}

bool Showroom::create_world_single_set(VkImageView view, VkDescriptorSet& out, std::string& error, bool is_cutout) {
  if (gpu_textures_.size() < 2) return error = "no built-in white/black texture", false;
  if (!allocate_world_set(out, error)) return false;
  const VkImageView white = gpu_textures_[0].view, black = gpu_textures_[1].view;
  const VkImageView flat_n = flat_normal_tex_.view ? flat_normal_tex_.view : white;
  const VkImageView views[8] = {view, white, white, black, flat_n, white, white, white};
  VkDescriptorImageInfo images[8];
  VkWriteDescriptorSet writes[8];
  const VkSampler macro_samp = r_.sampler_ ? r_.sampler_ : sampler_;
  const VkSampler clamp_samp = world_clamp_sampler_ ? world_clamp_sampler_ : macro_samp;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
  // Alpha-cutout foliage/trees/fences and billboards are vertical/random cards where 4x-16x aniso
  // multiplies TMU taps on heavy overdraw with little gain on mobile TBDR / WebGPU; keep full
  // anisotropy on desktop/macOS (where cutout_alpha also catches grazing signs, dirt shoulder
  // strips, and shadow_cutout_ casters) as well as all roads, terrain, buildings, decals, and cars.
  const VkSampler albedo_samp = is_cutout ? macro_samp : sampler_;
#else
  (void)is_cutout;
  const VkSampler albedo_samp = sampler_;
#endif
  for (uint32_t b = 0; b < 8; ++b) {
    const VkSampler samp = (b == 3 || b == 5) ? clamp_samp : (b == 2 ? macro_samp : (b == 0 ? albedo_samp : sampler_));
    images[b] = {samp, views[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr,    out,     b,      0, 1,
                 VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &images[b], nullptr, nullptr};
  }
  vkUpdateDescriptorSets(r_.device_, 8, writes, 0, nullptr);
  return true;
}

bool Showroom::upload_world_textures(const std::vector<std::shared_ptr<const WorldTextureData>>& textures,
                                     std::string& error) {
  if (!world_white_set_ && gpu_textures_.empty()) return error = "no built-in white texture", false;
  if (!world_white_set_ && !create_world_single_set(gpu_textures_[0].view, world_white_set_, error)) return false;
  world_texture_batch::UploadHooks<GpuTexture, Renderer::Buffer> h;
  h.tex_cap = texture_cap(), h.is_resident = [this](uint32_t rec) { return has_world_texture(rec); };
  h.create_image = [this](const bake::Texture& t, bool s, uint32_t l, GpuTexture& o, std::string& e, uint32_t k) {
    return create_texture_image(t, s, l, o, e, k);
  };
  h.note = [this](auto& n) { add_note(n); }, h.destroy_image = [this](GpuTexture& i) { r_.destroy_image(i); };
  h.calc_chain = [this](const bake::Texture& t, VkDeviceSize& sz) { return texture_chain(t, sz); };
  h.stage_buf = [this](VkDeviceSize sz, const std::function<void(uint8_t*)>& fill, Renderer::Buffer& b) {
    void* m = nullptr;
    if (!r_.create_buffer(sz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b))
      return false;
    if (vmaMapMemory(r_.allocator_, b.allocation, &m) != VK_SUCCESS) return r_.destroy_buffer(b), false;
    return fill(static_cast<uint8_t*>(m)), vmaUnmapMemory(r_.allocator_, b.allocation), true;
  };
  h.destroy_staging = [this](Renderer::Buffer& b) { r_.destroy_buffer(b); };
  h.submit_once = [this](const std::function<void(VkCommandBuffer)>& fn) { return r_.submit_once(fn); };
  h.upload_cube = [this](const WorldTextureData& t, VkCommandBuffer c) { (void)upload_world_cubemap_if_needed(t, c); };
  h.register_tex = [this](const WorldTextureData& t, const GpuTexture& img, std::string& err) {
    VkDescriptorSet set = VK_NULL_HANDLE;
    GpuTexture drop = img;
    if (!gpu_world_ && !create_world_single_set(img.view, set, err, t.cutout_alpha > 0))
      return r_.destroy_image(drop), false;
    if (gpu_world_ && gpu_world_->add_texture(t.record, img.view) == WorldGpu::kDefaultWhite)
      return world_material_residency::record_descriptor_exhausted(this, t.record), r_.destroy_image(drop), true;
    if (t.cutout_alpha >= 0) {
      std::lock_guard<std::mutex> clk(cutout_cache_mutex_);
      cutout_cache_[t.record] = (t.cutout_alpha != 0);
    }
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    world_textures_[t.record] = img, (set ? (world_sets_[t.record] = set) : set), ++world_upload_gen_;
    world_lru_.insert(t.record, img.bytes, world_frame_);
    return world_material_residency::set_state(this, t.record, TextureResidencyState::kSampleable), true;
  };
  return world_texture_batch::upload_all(textures, h, error);
}

size_t Showroom::world_texture_count() const {
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  return world_textures_.size();
}

bool Showroom::has_world_texture(uint32_t record) const {
  if (record == kNoWorldTexture) return false;
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  return world_textures_.count(record) != 0;
}

bool Showroom::ensure_world_texture(const std::shared_ptr<const WorldTextureData>& tex, std::string& error) {
  if (!tex) return false;
  std::vector<std::shared_ptr<const WorldTextureData>> one{tex};
  return upload_world_textures(one, error);
}

bool Showroom::replace_world_texture(uint32_t record, const bake::Texture& texture, bool srgb, std::string& error) {
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    if (!world_textures_.count(record)) return false;
  }
  GpuTexture image;
  if (!upload_texture(&texture, srgb, image, error)) {
    r_.destroy_image(image);
    return false;
  }
  r_.wait_idle();
  GpuTexture old;
  std::vector<std::pair<VkDescriptorSet, uint32_t>> bindings;  // set, binding
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    auto it = world_textures_.find(record);
    if (it == world_textures_.end()) {
      r_.destroy_image(image);
      return false;
    }
    old = it->second;
    it->second = image;
    if (auto s = world_sets_.find(record); s != world_sets_.end()) bindings.emplace_back(s->second, 0);
    for (const auto& [key, set] : world_layer_sets_)
      for (uint32_t b = 0; b < 8; ++b)
        if (key[b] == record) bindings.emplace_back(set, b);
    world_lru_.insert(record, image.bytes, world_frame_);
  }
  const VkSampler macro_samp = r_.sampler_ ? r_.sampler_ : sampler_;
  const VkSampler clamp_samp = world_clamp_sampler_ ? world_clamp_sampler_ : macro_samp;
  const VkDescriptorImageInfo info_aniso{sampler_, image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkDescriptorImageInfo info_macro{macro_samp, image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkDescriptorImageInfo info_clamp{clamp_samp, image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  std::vector<VkWriteDescriptorSet> writes;
  for (const auto& [set, b] : bindings) {
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set;
    w.dstBinding = b;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = (b == 3 || b == 5) ? &info_clamp : (b == 2 ? &info_macro : &info_aniso);
    writes.push_back(w);
  }
  if (!writes.empty()) vkUpdateDescriptorSets(r_.device_, uint32_t(writes.size()), writes.data(), 0, nullptr);
  if (gpu_world_) gpu_world_->update_texture(record, image.view);
  r_.destroy_image(old);
  return true;
}

void Showroom::set_world_texture_budget(const WorldTextureBudget& budget) {
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    world_budget_explicit_ = true;
    world_lru_.set_budget(budget.max_bytes, budget.max_count);
  }
  if (r_.device_) evict_world_textures();
}

WorldTextureBudget Showroom::world_texture_budget() const {
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  return world_lru_.budget();
}

Showroom::WorldTextureStats Showroom::world_texture_stats() const {
  WorldTextureStats s;
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    s.resident_count = world_textures_.size();
    s.resident_bytes = world_lru_.total_bytes();
    s.uploads = world_lru_.uploads();
    s.evictions = world_lru_.evictions();
    s.reuploads = world_lru_.reuploads();
  }
  {
    std::lock_guard<std::mutex> plock(world_pool_mutex_);
    s.retired_pending = retired_sets_.size() + retired_pool_sets_.size();
    s.descriptor_sets_allocated = world_sets_allocated_;
    s.descriptor_sets_free = free_world_sets_.size();
    s.descriptor_pools = world_pools_.size();
  }
  {
    std::lock_guard<std::mutex> rlock(retired_mutex_);
    s.retired_pending += retired_.size();
  }
  return s;
}

bool Showroom::reserve_world_texture(uint32_t record) {
  if (record == kNoWorldTexture) return false;
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  if (!world_textures_.count(record)) return false;
  ++prepare_pins_[record];
  return true;
}

void Showroom::pin_prepare_records(const std::vector<uint32_t>& records) {
  if (records.empty()) return;
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  for (uint32_t record : records) {
    if (record != kNoWorldTexture) ++prepare_pins_[record];
  }
}

void Showroom::release_prepare_pins(const std::vector<uint32_t>& records) {
  if (records.empty()) return;
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  for (uint32_t record : records) {
    auto it = prepare_pins_.find(record);
    if (it == prepare_pins_.end()) continue;
    if (it->second <= 1) prepare_pins_.erase(it);
    else --it->second;
  }
}

void Showroom::evict_world_textures() {
  std::vector<GpuTexture> evicted_images;
  std::vector<VkDescriptorSet> evicted_sets;
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    const auto b = world_lru_.budget();
    if (b.max_bytes == 0 && b.max_count == 0) return;
    if ((b.max_bytes == 0 || world_lru_.total_bytes() <= b.max_bytes) &&
        (b.max_count == 0 || world_lru_.count() <= b.max_count))
      return;
    const uint64_t epoch = world_lru_.begin_pin_epoch();
    auto pin_draw = [&](const WorldGeometry::Draw& d) {
      if (d.texture != kNoWorldTexture) world_lru_.pin(d.texture, epoch);
      if (d.texture_b != kNoWorldTexture) world_lru_.pin(d.texture_b, epoch);
      if (d.splat != kNoWorldTexture) world_lru_.pin(d.splat, epoch);
      if (d.light_map != kNoWorldTexture) world_lru_.pin(d.light_map, epoch);
      if (d.normal_map != kNoWorldTexture) world_lru_.pin(d.normal_map, epoch);
      if (d.ao_map != kNoWorldTexture) world_lru_.pin(d.ao_map, epoch);
      if (d.layer_c != kNoWorldTexture) world_lru_.pin(d.layer_c, epoch);
      if (d.spec_map != kNoWorldTexture) world_lru_.pin(d.spec_map, epoch);
    };
    const bool gpu_covered = arena_on() && !active_gpu_table_records_.empty();
    for (const auto& d : world_draws_)
      if (!gpu_covered || !d.gpu) pin_draw(d);
    if (!gpu_covered) {
      uint32_t last_t = kNoWorldTexture;
      for (const auto& t : world_trees_)
        if (t.texture != kNoWorldTexture && t.texture != last_t) world_lru_.pin(last_t = t.texture, epoch);
    }
    for (uint32_t record : active_gpu_table_records_)
      if (record != kNoWorldTexture) world_lru_.pin(record, epoch);
    if (fading_on_)
      for (const auto& d : fading_.draws) pin_draw(d);
    if (pending_world_) {
      for (const auto& d : pending_world_->staged.draws) pin_draw(d);
      uint32_t last_pt = kNoWorldTexture;
      for (const auto& t : pending_world_->staged.trees)
        if (t.texture != kNoWorldTexture && t.texture != last_pt) world_lru_.pin(last_pt = t.texture, epoch);
      for (const auto& t : pending_world_->staged.textures)
        if (t) world_lru_.pin(t->record, epoch);
    }
    {
      std::lock_guard<std::mutex> qlock(deferred_uploads_mutex_);
      for (const auto& t : deferred_world_textures_)
        if (t.data) world_lru_.pin(t.data->record, epoch);
    }
    for (const auto& [record, count] : prepare_pins_)
      if (count > 0) world_lru_.pin(record, epoch);
    std::vector<uint32_t> victims;
    world_lru_.evict_unpinned(epoch, victims);
    if (victims.empty()) return;
    evicted_images.reserve(victims.size());
    std::unordered_set<uint32_t> victim_set;
    victim_set.reserve(victims.size() * 2 + 8);
    for (uint32_t record : victims) {
      victim_set.insert(record);
      if (gpu_world_) gpu_world_->remove_texture(record);
      if (auto it = world_textures_.find(record); it != world_textures_.end())
        evicted_images.push_back(it->second), world_textures_.erase(it);
      if (auto it = world_sets_.find(record); it != world_sets_.end())
        evicted_sets.push_back(it->second), world_sets_.erase(it), ++world_sets_gen_;
    }
    if (!world_layer_sets_.empty()) {
      for (auto it = world_layer_sets_.begin(); it != world_layer_sets_.end();) {
        const auto& k = it->first;
        bool match = false;
        for (uint32_t r_id : k) {
          if (r_id != kNoWorldTexture && victim_set.count(r_id)) {
            match = true;
            break;
          }
        }
        if (match) {
          evicted_sets.push_back(it->second);
          it = world_layer_sets_.erase(it);
          ++world_sets_gen_;
        } else {
          ++it;
        }
      }
    }
  }
  if (!evicted_images.empty()) {
    retire([this, imgs = std::move(evicted_images)]() mutable {
      for (auto& img : imgs) r_.destroy_image(img);
    });
  }
  if (!evicted_sets.empty()) {
    std::lock_guard<std::mutex> plock(world_pool_mutex_);
    retired_sets_.push_back({r_.frames_submitted(), std::move(evicted_sets)});
  }
}

void Showroom::flush_world_textures_for_cap() {
  // Evict all unpinned world textures so subsequent gathers re-upload at the new TextureCap.
  // Use a 1-byte temporary budget (since (0, 0) disables eviction as unlimited) under mutex.
  WorldTextureBudget prev{};
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    prev = world_lru_.budget();
    world_lru_.set_budget(1, 0);
  }
  evict_world_textures();
  {
    std::lock_guard<std::mutex> lock(world_textures_mutex_);
    world_lru_.set_budget(prev.max_bytes, prev.max_count);
  }
}

VkDescriptorSet Showroom::world_layer_set(const std::array<uint32_t, 8>& records) {
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  const auto it = world_layer_sets_.find(records);
  if (it != world_layer_sets_.end()) return it->second;
  if (gpu_textures_.size() < 2) return VK_NULL_HANDLE;
  const VkImageView white = gpu_textures_[0].view;
  const VkImageView black = gpu_textures_[1].view;
  const VkImageView flat_n = flat_normal_tex_.view ? flat_normal_tex_.view : white;
  const VkImageView defaults[8] = {white, white, white, black, flat_n, white, white, white};
  VkDescriptorImageInfo images[8];
  VkWriteDescriptorSet writes[8];
  for (uint32_t b = 0; b < 8; ++b) {
    VkImageView view = defaults[b];
    if (records[b] != kNoWorldTexture) {
      const auto t = world_textures_.find(records[b]);
      if (t == world_textures_.end()) {
        if (b < 3) return VK_NULL_HANDLE;
        // If an optional normal/AO/lightmap/layer_c/spec texture is still waiting in the deferred
        // upload queue, defer caching the layered set so it binds cleanly once uploaded instead
        // of permanently sticking to the default view.
        std::lock_guard<std::mutex> qlock(deferred_uploads_mutex_);
        if (queued_deferred_records_.count(records[b])) return VK_NULL_HANDLE;
      } else {
        view = t->second.view;
      }
    }
    const VkSampler macro_samp = r_.sampler_ ? r_.sampler_ : sampler_;
    const VkSampler clamp_samp = world_clamp_sampler_ ? world_clamp_sampler_ : macro_samp;
    const VkSampler samp = (b == 3 || b == 5) ? clamp_samp : (b == 2 ? macro_samp : sampler_);
    images[b] = {samp, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[b].descriptorCount = 1;
    writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[b].dstBinding = b;
    writes[b].pImageInfo = &images[b];
  }
  VkDescriptorSet set = VK_NULL_HANDLE;
  std::string error;
  if (!allocate_world_set(set, error)) return VK_NULL_HANDLE;
  for (auto& w : writes) w.dstSet = set;
  vkUpdateDescriptorSets(r_.device_, 8, writes, 0, nullptr);
  world_layer_sets_[records] = set;
  return set;
}

VkDescriptorSet Showroom::world_set(uint32_t record) {
  // Single lock scope protects world_sets_, world_textures_, and descriptor pool allocation.
  std::lock_guard<std::mutex> lock(world_textures_mutex_);
  if (auto it = world_sets_.find(record); it != world_sets_.end()) return it->second;
  auto tit = world_textures_.find(record);
  if (tit == world_textures_.end() || !tit->second.view) return VK_NULL_HANDLE;
  VkDescriptorSet set = VK_NULL_HANDLE;
  std::string err;
  bool is_cut = false;
  {
    std::lock_guard<std::mutex> clock(cutout_cache_mutex_);
    if (auto cit = cutout_cache_.find(record); cit != cutout_cache_.end()) is_cut = cit->second;
  }
  if (!create_world_single_set(tit->second.view, set, err, is_cut)) return VK_NULL_HANDLE;
  world_sets_[record] = set;
  return set;
}

bool Showroom::arena_on() const { return gpu_world_ && gpu_world_->ready(); }

void Showroom::world_bind_buffers(VkCommandBuffer cmd, bool fading) {
  VkDeviceSize zero = 0;
  if (arena_on() && (!fading || fading_.arena)) {
    VkBuffer vb = gpu_world_->vertex_buffer(), ib = gpu_world_->index_buffer();
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &zero);
    vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
    return;
  }
  const Renderer::Buffer& v = fading ? fading_.vertices : world_vertices_;
  const Renderer::Buffer& i = fading ? fading_.indices : world_indices_;
  vkCmdBindVertexBuffers(cmd, 0, 1, &v.buffer, &zero);
  vkCmdBindIndexBuffer(cmd, i.buffer, 0, VK_INDEX_TYPE_UINT32);
}

// A draw's model matrix: the scenery's transform with the draw's origin shift (a resident draw's positions are
// relative to the gather that made it) folded into the translation.
void Showroom::world_draw_model(const WorldGeometry::Draw& d, const float transform[16], float out[16]) const {
  std::memcpy(out, transform, 16 * sizeof(float));
  if (d.shift[0] == 0.0f && d.shift[1] == 0.0f) return;
  for (int r = 0; r < 4; ++r) out[12 + r] += transform[r] * d.shift[0] + transform[8 + r] * d.shift[1];
}

bool Showroom::arena_lookup_draw(uint64_t key, uint32_t& out_index_base) const {
  if (!arena_on()) return false;
  if (!arena_use_rt_resident_ && arena_lru_.vertex_capacity() > 0) {
    const auto* e = arena_lru_.find(key);
    if (!e) return false;
    out_index_base = e->index_base;
    return true;
  }
  const auto* rd = gpu_world_->resident().find(key);
  if (!rd) return false;
  out_index_base = rd->index_base;
  return true;
}

bool Showroom::arena_contains_draw(uint64_t key) const {
  if (!arena_on()) return false;
  if (!arena_use_rt_resident_ && arena_lru_.vertex_capacity() > 0) return arena_lru_.contains(key);
  return gpu_world_->resident().contains(key);
}

void Showroom::arena_mark_draw_valid(uint64_t key) {
  if (!arena_on()) return;
  if (!arena_use_rt_resident_ && arena_lru_.vertex_capacity() > 0) {
    arena_lru_.mark_valid(key);
    return;
  }
  gpu_world_->resident().mark_valid(key);
}

void Showroom::arena_release_draw(uint64_t key, uint64_t tag) {
  if (!arena_on()) return;
  if (!arena_use_rt_resident_ && arena_lru_.vertex_capacity() > 0) {
    arena_lru_.release(key, tag);
    return;
  }
  gpu_world_->resident().release(key, tag);
}

void Showroom::world_release_draws(std::vector<WorldGeometry::Draw>& draws) {
  if (!arena_on()) return;
  const uint64_t tag = r_.frames_submitted();
  for (auto& d : draws) {
    if (!d.resident) continue;
    arena_release_draw(d.key, tag);
    d.resident = false;
  }
  // Prune per-instance prop span metadata for draws no longer resident in the arena.
  auto pruned = std::make_shared<std::vector<std::vector<gpuworld::PropSpan>>>();
  {
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    if (auto it = g_smash_hide.find(this); it != g_smash_hide.end()) {
      it->second.prune_non_resident([this](uint64_t k) { return arena_contains_draw(k); }, pruned.get());
    }
  }
  if (!pruned->empty()) {
    reap([pruned = std::move(pruned)]() mutable { pruned.reset(); });
  }
}

// Gives each draw of a pending world its place in the arenas: found by key (a regather that left it as it was
// uploads nothing) or placed via O(1) LRU eviction + O(log F) coalescing free-block allocation without ever
// wiping the cached world or stalling on vkDeviceWaitIdle() during live driving.
bool Showroom::place_world_arena(StagedWorld& st, std::vector<WorldGpu::Copy>& vertex_copies,
                                 std::vector<WorldGpu::Copy>& index_copies, std::string& error,
                                 bool* deferred_busy, bool allow_blocking_reset) {
  if (deferred_busy) *deferred_busy = false;
  st.uploaded_keys.clear();
  auto& res = gpu_world_->resident();
  const uint32_t cap_v = res.vertex_capacity();
  const uint32_t cap_i = res.index_capacity();
  const bool want_rt = (r_.active_rt_mode() != rt::RtMode::kOff);
  constexpr VkDeviceSize kV = sizeof(WorldVertex), kI = sizeof(uint32_t);
  if (arena_lru_.vertex_capacity() != cap_v || arena_lru_.index_capacity() != cap_i) {
    arena_lru_.reset(cap_v, cap_i);
    arena_use_rt_resident_ = want_rt;
  } else if (want_rt != arena_use_rt_resident_) {
    if (world_draws_.empty() && arena_lru_.count() == 0 && res.count() == 0) {
      arena_use_rt_resident_ = want_rt;
    } else {
      // Live RT mode toggle: cleanly switch backing resident tracker once.
      r_.wait_idle();
      drop_fading_world(true);
      for (auto& d : world_draws_) d.resident = false;
      world_draws_.clear();
      world_trees_.clear();
      active_gpu_table_records_.clear();
      gpu_table_missing_textures_.clear();
      if (gpu_world_) {
        std::string clear_err;
        (void)gpu_world_->set_table({}, clear_err);
      }
      {
        std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
        if (auto it = g_smash_hide.find(this); it != g_smash_hide.end()) {
          it->second.by_draw_key.clear();
          it->second.draw_bounds.clear();
        }
      }
      release_retired();
      arena_lru_.reset(cap_v, cap_i);
      res.reset(cap_v, cap_i);
      arena_use_rt_resident_ = want_rt;
    }
  }
  thread_local std::vector<uint32_t> staged_first;
  staged_first.resize(st.draws.size());
  for (size_t i = 0; i < st.draws.size(); ++i) staged_first[i] = st.draws[i].first_index;
  const uint64_t generation = world_upload_scheduler::next_place_gen(this);
  size_t fail_idx = 0;
  if (fading_on_) drop_fading_world(false);
  if (!arena_use_rt_resident_) {
    thread_local std::vector<const WorldArenaLru::Entry*> placed;
    placed.assign(st.draws.size(), nullptr);
    bool did_reset = false;
    auto can_copy_staged = [&](const WorldGeometry::Draw& d, uint32_t fi) -> bool {
      if (d.vertex_begin == UINT32_MAX || fi == UINT32_MAX || !st.vertices || !st.indices) return false;
      const VkDeviceSize v_end = (VkDeviceSize(d.vertex_begin) + d.vertex_count) * sizeof(WorldVertex);
      return v_end <= st.vertices->size && (VkDeviceSize(fi) + d.index_count) * sizeof(uint32_t) <= st.indices->size;
    };
    auto attempt_lru = [&]() {
      vertex_copies.clear(), index_copies.clear(), st.uploaded_keys.clear();
      const size_t est = st.draws.size() / 4u + 64u;
      st.uploaded_keys.reserve(est), vertex_copies.reserve(est), index_copies.reserve(est);
      for (size_t i = 0; i < st.draws.size(); ++i) {
        auto& d = st.draws[i];
        placed[i] = nullptr;
        if (d.vertex_count == 0 || d.index_count == 0) continue;
        const WorldArenaLru::Entry* rd = arena_lru_.acquire(d.key, generation);
        const bool known = rd != nullptr;
        if (!known && can_copy_staged(d, staged_first[i]))
          rd = arena_lru_.place(d.key, d.vertex_count, d.index_count, st.origin_x, st.origin_z, generation,
                                r_.frames_done());
        if (!rd) {
          fail_idx = i, st.uploaded_keys.clear();
          for (size_t k = 0; k < i; ++k)
            if (placed[k]) arena_lru_.release(st.draws[k].key, 0);
          return false;
        }
        placed[i] = rd;
        if (!known) {
          st.uploaded_keys.insert(d.key);
          vertex_copies.push_back({d.vertex_begin * kV, rd->vertex_base * kV, d.vertex_count * kV});
          index_copies.push_back({staged_first[i] * kI, rd->index_base * kI, d.index_count * kI});
        }
      }
      return true;
    };
    if (!attempt_lru()) {
      bool has_omitted_draws = false;
      for (size_t i = 0; i < st.draws.size() && !has_omitted_draws; ++i)
        has_omitted_draws =
            st.draws[i].vertex_count && st.draws[i].index_count && !can_copy_staged(st.draws[i], staged_first[i]);
      if (!allow_blocking_reset || has_omitted_draws) {
        if (!has_omitted_draws && deferred_busy && arena_lru_.has_inflight_unreferenced(r_.frames_done())) {
          st.uploaded_keys.clear(), *deferred_busy = true;
          stream_metrics::record_arena_placement(this, 0, 0, vertex_copies, index_copies, true, false);
          return true;
        }
        st.uploaded_keys.clear();
        world_material_residency::record_arena_saturated_retained(this);
        error =
            has_omitted_draws ? "omitted delta cannot reset arena" : "arena capacity saturated; retaining active world";
        return false;
      }
      did_reset = true;
      r_.wait_idle();
      drop_fading_world(true);
      for (auto& d : world_draws_) d.resident = false;
      world_draws_.clear(), world_trees_.clear(), active_gpu_table_records_.clear(),
          gpu_table_missing_textures_.clear();
      if (gpu_world_) {
        std::string clear_err;
        (void)gpu_world_->set_table({}, clear_err);
      }
      {
        std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
        if (auto it = g_smash_hide.find(this); it != g_smash_hide.end())
          it->second.by_draw_key.clear(), it->second.draw_bounds.clear();
      }
      release_retired(), arena_lru_.reset(cap_v, cap_i);
      if (!attempt_lru()) {
        arena_lru_.reset(cap_v, cap_i);
        vertex_copies.clear(), index_copies.clear(), st.uploaded_keys.clear();
        std::fill(placed.begin(), placed.end(), nullptr);
        std::vector<size_t> order(st.draws.size());
        for (size_t i = 0; i < st.draws.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
          const auto &da = st.draws[a], &db = st.draws[b];
          const float ax = 0.5f * (da.box_min[0] + da.box_max[0]), az = 0.5f * (da.box_min[2] + da.box_max[2]);
          const float bx = 0.5f * (db.box_min[0] + db.box_max[0]), bz = 0.5f * (db.box_min[2] + db.box_max[2]);
          return (ax * ax + az * az) < (bx * bx + bz * bz);
        });
        size_t skipped = 0;
        for (size_t idx : order) {
          auto& d = st.draws[idx];
          if (d.vertex_count == 0 || d.index_count == 0) continue;
          const WorldArenaLru::Entry* rd = arena_lru_.acquire(d.key, generation);
          const bool known = rd != nullptr;
          if (!known && !can_copy_staged(d, staged_first[idx])) {
            d.vertex_count = 0, d.index_count = 0, d.resident = false, ++skipped;
            continue;
          }
          if (!rd)
            rd = arena_lru_.place(d.key, d.vertex_count, d.index_count, st.origin_x, st.origin_z, generation,
                                  r_.frames_done());
          if (!rd) {
            d.vertex_count = 0, d.index_count = 0, d.resident = false, ++skipped;
            continue;
          }
          placed[idx] = rd;
          if (!known) {
            st.uploaded_keys.insert(d.key);
            vertex_copies.push_back({d.vertex_begin * kV, rd->vertex_base * kV, d.vertex_count * kV});
            index_copies.push_back({staged_first[idx] * kI, rd->index_base * kI, d.index_count * kI});
          }
        }
        if (skipped > 0)
          std::fprintf(stderr, "carview: note: world arena tight (%llu/%u verts); skipped %zu distant draws\n",
                       (unsigned long long)arena_lru_.vertex_used(), arena_lru_.vertex_capacity(), skipped);
      }
    }
    uint32_t placed_count = 0;
    for (size_t i = 0; i < st.draws.size(); ++i) {
      auto& d = st.draws[i];
      const WorldArenaLru::Entry* rd = placed[i];
      if (!rd) continue;
      ++placed_count;
      d.first_index = rd->index_base;
      d.vertex_offset = int32_t(rd->vertex_base);
      d.shift[0] = float(rd->origin_x - st.origin_x), d.shift[1] = float(rd->origin_z - st.origin_z);
      d.resident = true;
    }
    const uint32_t uploaded = uint32_t(st.uploaded_keys.size());
    const uint32_t hits = placed_count >= uploaded ? placed_count - uploaded : 0u;
    stream_metrics::record_arena_placement(this, hits, uploaded, vertex_copies, index_copies, false, did_reset);
    return true;
  }
  // RT-mode path: keeps WorldGpu::resident() populated for RtScene BLAS lookups without premature thrash wipes.
  std::vector<const gpuworld::ResidentDraw*> placed(st.draws.size(), nullptr);
  auto attempt_rt = [&]() {
    vertex_copies.clear();
    index_copies.clear();
    st.uploaded_keys.clear();
    vertex_copies.reserve(st.draws.size());
    index_copies.reserve(st.draws.size());
    for (size_t i = 0; i < st.draws.size(); ++i) {
      auto& d = st.draws[i];
      placed[i] = nullptr;
      if (d.vertex_count == 0 || d.index_count == 0) continue;
      const gpuworld::ResidentDraw* rd = res.acquire(d.key, generation);
      const bool known = rd != nullptr;
      if (!rd)
        rd = res.place(d.key, d.vertex_count, d.index_count, st.origin_x, st.origin_z, generation, r_.frames_done());
      if (!rd) {
        fail_idx = i;
        st.uploaded_keys.clear();
        for (size_t k = 0; k < i; ++k)
          if (placed[k]) res.release(st.draws[k].key, 0);
        return false;
      }
      placed[i] = rd;
      if (!known) {
        st.uploaded_keys.insert(d.key);
        vertex_copies.push_back({d.vertex_begin * kV, rd->vertex_base * kV, d.vertex_count * kV});
        index_copies.push_back({staged_first[i] * kI, rd->index_base * kI, d.index_count * kI});
      }
    }
    return true;
  };
  if (!attempt_rt()) {
    if (!allow_blocking_reset && deferred_busy && res.count() > res.referenced() &&
        r_.frames_submitted() > r_.frames_done()) {
      st.uploaded_keys.clear();
      *deferred_busy = true;
      return true;
    }
    r_.wait_idle();
    drop_fading_world(true);
    for (auto& d : world_draws_) d.resident = false;
    world_draws_.clear();
    world_trees_.clear();
    active_gpu_table_records_.clear();
    gpu_table_missing_textures_.clear();
    if (gpu_world_) {
      std::string clear_err;
      (void)gpu_world_->set_table({}, clear_err);
    }
    {
      std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
      if (auto it = g_smash_hide.find(this); it != g_smash_hide.end()) {
          it->second.by_draw_key.clear();
          it->second.draw_bounds.clear();
        }
    }
    release_retired();
    res.reset(cap_v, cap_i);
    if (!attempt_rt()) {
      res.reset(cap_v, cap_i);
      vertex_copies.clear();
      index_copies.clear();
      st.uploaded_keys.clear();
      std::fill(placed.begin(), placed.end(), nullptr);
      std::vector<size_t> order(st.draws.size());
      for (size_t i = 0; i < st.draws.size(); ++i) order[i] = i;
      std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const auto& da = st.draws[a];
        const auto& db = st.draws[b];
        const float ax = 0.5f * (da.box_min[0] + da.box_max[0]);
        const float az = 0.5f * (da.box_min[2] + da.box_max[2]);
        const float bx = 0.5f * (db.box_min[0] + db.box_max[0]);
        const float bz = 0.5f * (db.box_min[2] + db.box_max[2]);
        return (ax * ax + az * az) < (bx * bx + bz * bz);
      });
      size_t skipped = 0;
      for (size_t idx : order) {
        auto& d = st.draws[idx];
        if (d.vertex_count == 0 || d.index_count == 0) continue;
        const gpuworld::ResidentDraw* rd = res.acquire(d.key, generation);
        const bool known = rd != nullptr;
        if (!rd)
          rd = res.place(d.key, d.vertex_count, d.index_count, st.origin_x, st.origin_z, generation, r_.frames_done());
        if (!rd) {
          d.vertex_count = 0;
          d.index_count = 0;
          d.resident = false;
          ++skipped;
          continue;
        }
        placed[idx] = rd;
        if (!known) {
          st.uploaded_keys.insert(d.key);
          vertex_copies.push_back({d.vertex_begin * kV, rd->vertex_base * kV, d.vertex_count * kV});
          index_copies.push_back({staged_first[idx] * kI, rd->index_base * kI, d.index_count * kI});
        }
      }
      if (skipped > 0) {
        std::fprintf(stderr, "carview: note: world arena tight (%llu/%u verts); skipped %zu distant draws\n",
                     (unsigned long long)res.vertex_used(), res.vertex_capacity(), skipped);
      }
    }
  }
  for (size_t i = 0; i < st.draws.size(); ++i) {
    auto& d = st.draws[i];
    const gpuworld::ResidentDraw* rd = placed[i];
    if (!rd) continue;
    d.first_index = rd->index_base;
    d.vertex_offset = int32_t(rd->vertex_base);
    d.shift[0] = float(rd->origin_x - st.origin_x);
    d.shift[1] = float(rd->origin_z - st.origin_z);
    d.resident = true;
  }
  return true;
}

void Showroom::install_world_prop_spans(StagedWorld& st) {
  if (st.prop_spans.empty() && st.uploaded_keys.empty()) return;
  auto pruned = std::make_shared<std::vector<std::vector<gpuworld::PropSpan>>>();
  {
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    auto& state = g_smash_hide[this];
    if (arena_on()) {
      state.install_spans(
          st.prop_spans, st.uploaded_keys,
          [this](uint64_t key) { return arena_contains_draw(key); },
          [this](uint64_t key, uint32_t& base) { return arena_lookup_draw(key, base); },
          [this](uint32_t first, uint32_t count) { gpu_world_->queue_index_zero(first, count); },
          pruned.get());
      st.uploaded_keys.clear();
    } else {
      // Non-arena CPU direct world path (macOS MoltenVK / Android): track live keys across
      // world_draws_ and fading_.draws and queue GPU index-buffer zero fills on world_indices_.
      std::unordered_map<uint64_t, std::pair<VkBuffer, uint32_t>> live_draws;
      live_draws.reserve(world_draws_.size() + (fading_on_ ? fading_.draws.size() : 0) + 16);
      for (const auto& d : world_draws_) {
        if (d.key != 0 && d.index_count > 0 && world_indices_.buffer) {
          live_draws[d.key] = {world_indices_.buffer, d.first_index};
        }
      }
      if (fading_on_ && fading_.indices.buffer) {
        for (const auto& d : fading_.draws) {
          if (d.key != 0 && d.index_count > 0) {
            live_draws[d.key] = {fading_.indices.buffer, d.first_index};
          }
        }
      }
      std::unordered_set<uint64_t> fresh_keys;
      fresh_keys.reserve(st.prop_spans.size() * 2 + 8);
      for (const auto& [k, _] : st.prop_spans) fresh_keys.insert(k);
      VkBuffer active_buf = VK_NULL_HANDLE;
      state.install_spans(
          st.prop_spans, fresh_keys,
          [&](uint64_t key) { return live_draws.count(key) != 0; },
          [&](uint64_t key, uint32_t& base) {
            auto it = live_draws.find(key);
            if (it == live_draws.end()) return false;
            active_buf = it->second.first;
            base = it->second.second;
            return true;
          },
          [&](uint32_t first, uint32_t count) {
            if (!active_buf || count == 0) return;
            std::lock_guard<std::mutex> plock(cpu_index_patches_mutex_);
            pending_cpu_index_patches_.push_back({active_buf, first, count, {}});
          },
          pruned.get());
      st.uploaded_keys.clear();
    }
  }
  if (!pruned->empty()) {
    // Destroy evicted PropSpan / saved_indices vectors off the main thread.
    reap([pruned = std::move(pruned)]() mutable { pruned.reset(); });
  }
}

void Showroom::clear_smash_hide_state() {
  std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
  g_smash_hide.erase(this);
  g_tree_table_caches.erase(this);
  g_tree_table_gens.erase(this);
}

void Showroom::flush_world_index_patches(VkCommandBuffer cmd) {
  if (arena_on() && gpu_world_) {
    gpu_world_->flush_index_patches(cmd);
  }
  std::vector<CpuIndexPatch> patches;
  {
    std::lock_guard<std::mutex> lock(cpu_index_patches_mutex_);
    patches.swap(pending_cpu_index_patches_);
  }
  if (patches.empty()) return;
  auto buffer_size_of = [&](VkBuffer buf) -> VkDeviceSize {
    if (buf == world_indices_.buffer) return world_indices_.size;
    if (fading_on_ && buf == fading_.indices.buffer) return fading_.indices.size;
    return 0;
  };
  VkBuffer touched[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  uint32_t touched_n = 0;
  for (const auto& pt : patches) {
    if (!pt.buffer || pt.count == 0) continue;
    const VkDeviceSize max_bytes = buffer_size_of(pt.buffer);
    if (max_bytes == 0) continue;
    bool seen = false;
    for (uint32_t i = 0; i < touched_n; ++i) {
      if (touched[i] == pt.buffer) seen = true;
    }
    if (!seen && touched_n < 2) touched[touched_n++] = pt.buffer;
  }
  if (touched_n == 0) return;
  VkBufferMemoryBarrier2 pre[2]{};
  for (uint32_t i = 0; i < touched_n; ++i) {
    pre[i] = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    pre[i].srcStageMask = VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
    pre[i].srcAccessMask = VK_ACCESS_2_INDEX_READ_BIT;
    pre[i].dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    pre[i].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    pre[i].srcQueueFamilyIndex = pre[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    pre[i].buffer = touched[i];
    pre[i].size = VK_WHOLE_SIZE;
  }
  VkDependencyInfo pre_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  pre_dep.bufferMemoryBarrierCount = touched_n;
  pre_dep.pBufferMemoryBarriers = pre;
  vkCmdPipelineBarrier2(cmd, &pre_dep);
  for (const auto& pt : patches) {
    if (!pt.buffer || pt.count == 0) continue;
    const VkDeviceSize max_bytes = buffer_size_of(pt.buffer);
    if (max_bytes == 0) continue;
    const VkDeviceSize byte_off = VkDeviceSize(pt.first_index) * sizeof(uint32_t);
    const VkDeviceSize byte_len = VkDeviceSize(pt.count) * sizeof(uint32_t);
    if (byte_off >= max_bytes || byte_len > max_bytes - byte_off) continue;
    if (pt.data.empty()) {
      vkCmdFillBuffer(cmd, pt.buffer, byte_off, byte_len, 0u);
    } else {
      const size_t total_u32 = std::min<size_t>(pt.count, pt.data.size());
      for (size_t done = 0; done < total_u32; done += 16384u) {
        const size_t chunk = std::min<size_t>(16384u, total_u32 - done);
        vkCmdUpdateBuffer(cmd, pt.buffer, byte_off + VkDeviceSize(done) * sizeof(uint32_t),
                          VkDeviceSize(chunk) * sizeof(uint32_t), pt.data.data() + done);
      }
    }
  }
  VkBufferMemoryBarrier2 post[2]{};
  for (uint32_t i = 0; i < touched_n; ++i) {
    post[i] = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    post[i].srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    post[i].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    post[i].dstStageMask = VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
    post[i].dstAccessMask = VK_ACCESS_2_INDEX_READ_BIT;
    post[i].srcQueueFamilyIndex = post[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    post[i].buffer = touched[i];
    post[i].size = VK_WHOLE_SIZE;
  }
  VkDependencyInfo post_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  post_dep.bufferMemoryBarrierCount = touched_n;
  post_dep.pBufferMemoryBarriers = post;
  vkCmdPipelineBarrier2(cmd, &post_dep);
}

// The table the culling pass reads: one row per resident opaque or cut-out draw,
// plus template rows for hardware-instanced tree sprites.
bool Showroom::is_smashable_prop_draw(uint32_t flags, uint8_t decal, float ex, float ey, float ez) {
  // Never hide sky dome (2), tree sprites (32), water (32768), roads (1048576),
  // non-prop terrain layers (4, 8, 16384 when fade == 0), or world-space road decals (fade == 0).
  constexpr uint32_t kAlwaysNonPropMask = 2u | 32u | 32768u | 1048576u;
  constexpr uint32_t kTerrainLayerMask = 4u | 8u | 16384u;
  constexpr uint32_t kPropFadeMask = 128u | 256u | 512u;
  if ((flags & kAlwaysNonPropMask) != 0u) return false;
  const bool has_prop_fade = (flags & kPropFadeMask) != 0u;
  if (!has_prop_fade && (flags & kTerrainLayerMask) != 0u) return false;
  if (decal != 0u && !has_prop_fade) return false;
  // Compact individual props only (signs, bollards, mailboxes, small posts).
  // Never allow draw-level hiding to wipe out merged 64 m roadside fence batches (whose static
  // .fiz collision would remain as an invisible wall).
  if (ex <= 6.0f && ez <= 6.0f && ey <= 16.0f) return true;
  return false;
}

static void collect_live_cpu_draws(const std::vector<WorldGeometry::Draw>& draws, VkBuffer buf, bool fading_on,
                                   const std::vector<WorldGeometry::Draw>& fade_draws, VkBuffer fade_buf,
                                   std::vector<uint64_t>& live_keys,
                                   std::unordered_map<uint64_t, std::pair<VkBuffer, uint32_t>>& live_draws) {
  auto add = [&](const std::vector<WorldGeometry::Draw>& list, VkBuffer b) {
    if (!b) return;
    for (const auto& d : list)
      if (d.key != 0 && d.index_count > 0 && d.cull) {
        live_keys.push_back(d.key);
        live_draws[d.key] = {b, d.first_index};
      }
  };
  const size_t n = draws.size() + (fading_on ? fade_draws.size() : 0);
  live_keys.reserve(n);
  live_draws.reserve(n + 16);
  add(draws, buf);
  if (fading_on) add(fade_draws, fade_buf);
}

static std::vector<uint64_t> collect_arena_keys_near(const std::vector<WorldGeometry::Draw>& draws, double ox,
                                                     double oz, bool fading_on,
                                                     const std::vector<WorldGeometry::Draw>& fade_draws, double fox,
                                                     double foz, const std::array<float, 3>* pos, float pad) {
  std::vector<uint64_t> keys;
  keys.reserve(pos ? 64u : (draws.size() + (fading_on ? fade_draws.size() : 0u)));
  auto add = [&](const std::vector<WorldGeometry::Draw>& list, double x0, double z0) {
    const float sx = pos ? float(double((*pos)[0]) - x0) : 0.0f;
    const float sz = pos ? float(double((*pos)[2]) - z0) : 0.0f;
    for (const auto& d : list) {
      if (!d.resident || d.index_count == 0 || !d.cull) continue;
      if (pos &&
          (d.box_max[0] < sx - pad || d.box_min[0] > sx + pad || d.box_max[2] < sz - pad || d.box_min[2] > sz + pad))
        continue;
      keys.push_back(d.key);
    }
  };
  add(draws, ox, oz);
  if (fading_on) add(fade_draws, fox, foz);
  return keys;
}

size_t Showroom::set_guest_hidden_world_oids(const std::vector<uint32_t>& sorted_oids) {
  size_t changed = 0;
  if (arena_on()) {
    const auto keys = collect_arena_keys_near(world_draws_, world_origin_[0], world_origin_[1], fading_on_,
                                              fading_.draws, fading_.origin[0], fading_.origin[1], nullptr, 0.0f);
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    changed = g_smash_hide[this].sync_hidden_oids(
        sorted_oids, keys, [this](uint64_t k, uint32_t& b) { return arena_lookup_draw(k, b); },
        [this](uint32_t f, uint32_t c) { gpu_world_->queue_index_zero(f, c); },
        [this](uint32_t f, const std::vector<uint32_t>& i) { gpu_world_->queue_index_restore(f, i); });
  } else {
    std::vector<uint64_t> keys;
    std::unordered_map<uint64_t, std::pair<VkBuffer, uint32_t>> live_draws;
    collect_live_cpu_draws(world_draws_, world_indices_.buffer, fading_on_, fading_.draws, fading_.indices.buffer, keys,
                           live_draws);
    VkBuffer active_buf = VK_NULL_HANDLE;
    auto lkp = [&](uint64_t k, uint32_t& b) {
      auto it = live_draws.find(k);
      if (it == live_draws.end()) return false;
      active_buf = it->second.first, b = it->second.second;
      return true;
    };
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    changed = g_smash_hide[this].sync_hidden_oids(
        sorted_oids, keys, lkp,
        [&](uint32_t f, uint32_t c) {
          if (!active_buf || c == 0) return;
          std::lock_guard<std::mutex> plock(cpu_index_patches_mutex_);
          pending_cpu_index_patches_.push_back({active_buf, f, c, {}});
        },
        [&](uint32_t f, const std::vector<uint32_t>& i) {
          if (!active_buf || i.empty()) return;
          std::lock_guard<std::mutex> plock(cpu_index_patches_mutex_);
          pending_cpu_index_patches_.push_back({active_buf, f, uint32_t(i.size()), i});
        });
  }
  if (changed > 0) ++world_smash_patch_gen_;
  return changed;
}

size_t Showroom::hide_world_props_near(const std::array<float, 3>& game_pos, float radius_m, bool persistent,
                                       bool wide_origin, int32_t rmb_member_filter) {
  if (radius_m <= 0.0f) return 0;
  const float r = std::max(0.5f, radius_m);
  size_t hidden_spans = 0;
  if (arena_on()) {
    const auto keys =
        collect_arena_keys_near(world_draws_, world_origin_[0], world_origin_[1], fading_on_, fading_.draws,
                                fading_.origin[0], fading_.origin[1], &game_pos, std::max(r, 4.0f) + 20.0f);
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    hidden_spans = g_smash_hide[this].hide_near(
        game_pos, r, persistent, keys, [this](uint64_t k, uint32_t& b) { return arena_lookup_draw(k, b); },
        [this](uint32_t f, uint32_t c) { gpu_world_->queue_index_zero(f, c); }, wide_origin, rmb_member_filter);
  } else {
    std::vector<uint64_t> live_keys;
    std::unordered_map<uint64_t, std::pair<VkBuffer, uint32_t>> live_draws;
    collect_live_cpu_draws(world_draws_, world_indices_.buffer, fading_on_, fading_.draws, fading_.indices.buffer,
                           live_keys, live_draws);
    VkBuffer active_buf = VK_NULL_HANDLE;
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    hidden_spans = g_smash_hide[this].hide_near(
        game_pos, r, persistent, live_keys,
        [&](uint64_t k, uint32_t& b) {
          auto it = live_draws.find(k);
          if (it == live_draws.end()) return false;
          active_buf = it->second.first, b = it->second.second;
          return true;
        },
        [&](uint32_t f, uint32_t c) {
          if (!active_buf || c == 0) return;
          std::lock_guard<std::mutex> plock(cpu_index_patches_mutex_);
          pending_cpu_index_patches_.push_back({active_buf, f, c, {}});
        },
        wide_origin, rmb_member_filter);
  }
  if (world_draws_.empty() || rmb_member_filter != -1) return hidden_spans;
  size_t hidden_draws = 0;
  auto hide_draw_list = [&](std::vector<WorldGeometry::Draw>& draws, double ox, double oz) {
    const float sx = float(double(game_pos[0]) - ox), sy = game_pos[1], sz = float(double(game_pos[2]) - oz);
    for (auto& d : draws) {
      if (d.index_count == 0 || !d.cull) continue;
      const float dx = sx - std::clamp(sx, d.box_min[0], d.box_max[0]);
      const float dy = sy - std::clamp(sy, d.box_min[1], d.box_max[1]);
      const float dz = sz - std::clamp(sz, d.box_min[2], d.box_max[2]);
      if (dx * dx + dz * dz > r * r || std::fabs(dy) > r + 1.5f) continue;
      const uint32_t flags = uint32_t(std::lround(d.push.params[1]));
      if (!is_smashable_prop_draw(flags, d.decal, d.box_max[0] - d.box_min[0], d.box_max[1] - d.box_min[1],
                                  d.box_max[2] - d.box_min[2]))
        continue;
      if (d.key != 0) {
        std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
        auto it = g_smash_hide.find(this);
        if (it != g_smash_hide.end() && it->second.by_draw_key.count(d.key)) continue;
      }
      d.hidden_index_count = d.index_count, d.index_count = 0, ++hidden_draws;
    }
  };
  hide_draw_list(world_draws_, world_origin_[0], world_origin_[1]);
  if (fading_on_) hide_draw_list(fading_.draws, fading_.origin[0], fading_.origin[1]);
  if (hidden_draws > 0 && arena_on()) gpu_table_dirty_ = true;
  if (hidden_spans > 0 || hidden_draws > 0) {
    ++world_smash_patch_gen_;
    const auto cx = uint32_t(int32_t(std::floor(double(game_pos[0]) / 128.0))),
               cz = uint32_t(int32_t(std::floor(double(game_pos[2]) / 128.0)));
    world_smash_cell_epoch_[(uint64_t(cx) << 32) | uint64_t(cz)] = world_smash_patch_gen_;
  }
  return hidden_spans + hidden_draws;
}

size_t Showroom::unhide_world_props_near(const std::array<float, 3>& game_pos, float radius_m, bool include_persistent,
                                         int32_t rmb_member_filter) {
  if (radius_m <= 0.0f) return 0;
  const float r = std::max(0.5f, radius_m);
  size_t restored_spans = 0;
  if (arena_on()) {
    const auto keys =
        collect_arena_keys_near(world_draws_, world_origin_[0], world_origin_[1], fading_on_, fading_.draws,
                                fading_.origin[0], fading_.origin[1], &game_pos, std::max(r, 4.0f) + 20.0f);
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    if (auto sit = g_smash_hide.find(this); sit != g_smash_hide.end())
      restored_spans = sit->second.unhide_near(
          game_pos, r, keys, [this](uint64_t k, uint32_t& b) { return arena_lookup_draw(k, b); },
          [this](uint32_t f, const std::vector<uint32_t>& idx) { gpu_world_->queue_index_restore(f, idx); },
          include_persistent, rmb_member_filter);
  } else {
    std::vector<uint64_t> live_keys;
    std::unordered_map<uint64_t, std::pair<VkBuffer, uint32_t>> live_draws;
    collect_live_cpu_draws(world_draws_, world_indices_.buffer, fading_on_, fading_.draws, fading_.indices.buffer,
                           live_keys, live_draws);
    VkBuffer active_buf = VK_NULL_HANDLE;
    std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
    if (auto sit = g_smash_hide.find(this); sit != g_smash_hide.end())
      restored_spans = sit->second.unhide_near(
          game_pos, r, live_keys,
          [&](uint64_t k, uint32_t& b) {
            auto it = live_draws.find(k);
            if (it == live_draws.end()) return false;
            active_buf = it->second.first, b = it->second.second;
            return true;
          },
          [&](uint32_t f, const std::vector<uint32_t>& idx) {
            if (!active_buf || idx.empty()) return;
            std::lock_guard<std::mutex> plock(cpu_index_patches_mutex_);
            pending_cpu_index_patches_.push_back({active_buf, f, uint32_t(idx.size()), idx});
          },
          include_persistent, rmb_member_filter);
  }
  if (world_draws_.empty() || rmb_member_filter != -1) return restored_spans;
  size_t restored_draws = 0;
  auto restore_draw_list = [&](std::vector<WorldGeometry::Draw>& draws, double ox, double oz) {
    const float sx = float(double(game_pos[0]) - ox), sy = game_pos[1], sz = float(double(game_pos[2]) - oz);
    for (auto& d : draws) {
      if (d.index_count != 0 || d.hidden_index_count == 0 || !d.cull) continue;
      const float dx = sx - std::clamp(sx, d.box_min[0], d.box_max[0]),
                  dy = sy - std::clamp(sy, d.box_min[1], d.box_max[1]),
                  dz = sz - std::clamp(sz, d.box_min[2], d.box_max[2]);
      if (dx * dx + dz * dz > r * r || std::fabs(dy) > r + 1.5f) continue;
      if (!include_persistent) {
        std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
        auto sit = g_smash_hide.find(this);
        if (sit != g_smash_hide.end() && sit->second.box_overlaps_persistent_sphere(d.box_min, d.box_max, ox, oz))
          continue;
      }
      d.index_count = d.hidden_index_count, d.hidden_index_count = 0, ++restored_draws;
    }
  };
  restore_draw_list(world_draws_, world_origin_[0], world_origin_[1]);
  if (fading_on_) restore_draw_list(fading_.draws, fading_.origin[0], fading_.origin[1]);
  if (restored_draws > 0 && arena_on()) gpu_table_dirty_ = true;
  if (restored_spans > 0 || restored_draws > 0) {
    ++world_smash_patch_gen_;
    const auto cx = uint32_t(int32_t(std::floor(double(game_pos[0]) / 128.0))),
               cz = uint32_t(int32_t(std::floor(double(game_pos[2]) / 128.0)));
    world_smash_cell_epoch_[(uint64_t(cx) << 32) | uint64_t(cz)] = world_smash_patch_gen_;
  }
  return restored_spans + restored_draws;
}

bool Showroom::is_world_glow_hidden(const std::array<float, 3>& scenery_pos) const {
  std::lock_guard<std::mutex> lock(g_smash_hide_mutex);
  const auto sit = g_smash_hide.find(this);
  if (sit == g_smash_hide.end() || (sit->second.active_spheres.empty() && sit->second.hidden_oid_origins.empty()))
    return false;
  const float gx = float(double(scenery_pos[0]) + world_origin_[0]);
  const float gy = scenery_pos[1];
  const float gz = float(double(scenery_pos[2]) + world_origin_[1]);
  return sit->second.point_hidden_xz(gx, gy, gz, 2.2f);
}

bool Showroom::build_gpu_table(std::string& error) {
  const auto tbl_t0 = std::chrono::steady_clock::now();
  world_cpu_list_valid_ = false, gpu_table_white_ = 0, gpu_table_layer_fallback_ = 0;
  bool any_unplaced = false;
  for (auto& d : world_draws_) {
    d.gpu = false;
    if (!any_unplaced && !d.resident && (d.index_count > 0u || d.hidden_index_count > 0u) && d.key != 0u)
      any_unplaced = true;
  }
  active_gpu_table_records_.clear(), gpu_table_missing_textures_.clear();
  if (!arena_on()) return true;
  if (auto old = any_unplaced ? world_upload_scheduler::sync_live_keys(
                                    this, world_draws_, [this](uint64_t k) { return arena_contains_draw(k); })
                              : world_upload_scheduler::clear_live_keys(this))
    reap([old = std::move(old)]() mutable { old.reset(); });
  thread_local std::vector<gpuworld::DrawGpu> rows;
  rows.clear();
  if (rows.capacity() < world_draws_.size()) rows.reserve(world_draws_.size());
  uint32_t per_batch[gpuworld::kBatchCount] = {};
  const bool single_sample = r_.samples_ == VK_SAMPLE_COUNT_1_BIT;
  const bool instanced_trees = !world_trees_.empty();
  thread_local std::unordered_map<uint32_t, uint32_t> slot_snap;
  thread_local gpuworld::FlatSlotCache slot_cache;
  gpu_world_->snapshot_texture_slots(slot_snap);
  slot_cache.begin(slot_snap);
  active_gpu_table_records_.reserve(slot_snap.size() + 64);
  gpu_world_->begin_texture_batch();
  uint32_t last_res_rec = UINT32_MAX, last_res_slot = WorldGpu::kDefaultWhite;
  bool last_res_present = false;
  auto resolve_slot = [&](uint32_t record, bool& present) -> uint32_t {
    if (record == kNoWorldTexture) return present = true, WorldGpu::kDefaultWhite;
    if (record == last_res_rec) return present = last_res_present, last_res_slot;
    uint32_t s = UINT32_MAX;
    if (!slot_cache.find(record, s)) {
      VkImageView view = VK_NULL_HANDLE;
      {
        std::lock_guard<std::mutex> lock(world_textures_mutex_);
        if (auto it = world_textures_.find(record); it != world_textures_.end()) view = it->second.view;
      }
      if (view) {
        const uint32_t added = gpu_world_->add_texture(record, view);
        if (added != WorldGpu::kDefaultWhite) s = added;
      }
      slot_cache.store(record, s);
    }
    present = (s != UINT32_MAX);
    const uint32_t out = present ? (slot_cache.mark_active(record, active_gpu_table_records_), s)
                                 : (gpu_table_missing_textures_.insert(record), WorldGpu::kDefaultWhite);
    last_res_rec = record, last_res_slot = out, last_res_present = present;
    return out;
  };
  thread_local std::vector<DrawPvsLodGpu> pvs_lods;
  pvs_lods.clear();
  pvs_lods.emplace_back();
  for (auto& d : world_draws_) {
    if (!d.resident || !d.cull || d.index_count == 0 || !gpuworld::in_gpu_batches(d.blend)) continue;
    uint32_t flags = d.flags_u32;
    if ((flags & 2u) != 0) continue;  // sky dome
    if (instanced_trees && (flags & 32u) != 0 && (flags & 262144u) == 0) {
      d.gpu = true;
      continue;
    }
    const bool opaque_dither = (d.blend == 0) && ((flags & (128u | 256u | 512u | 1024u)) != 0u);
    const gpuworld::Batch batch = gpuworld::batch_of(d.blend, d.decal != 0, opaque_dither, d.push.params[2] >= 0.5f);
    if (per_batch[batch] >= WorldGpu::kMaxPerBatch || rows.size() >= WorldGpu::kMaxTableRows) continue;  // left to the CPU loop
    bool has_tex0 = false, has_texb = false, has_splat = false, has_lmap = false;
    bool has_nmap = false, has_ao = false, has_layc = false, has_spec = false;
    const uint32_t s_tex0 = resolve_slot(d.texture, has_tex0), s_texb = resolve_slot(d.texture_b, has_texb);
    const uint32_t s_splat = resolve_slot(d.splat, has_splat), s_lmap = resolve_slot(d.light_map, has_lmap);
    const uint32_t s_nmap = resolve_slot(d.normal_map, has_nmap), s_ao = resolve_slot(d.ao_map, has_ao);
    const uint32_t s_layc = resolve_slot(d.layer_c, has_layc), s_spec = resolve_slot(d.spec_map, has_spec);

    gpuworld::DrawGpu row{};
    for (int k = 0; k < 4; ++k) row.tint[k] = d.push.tint[k];

    // A texture that did not upload: clear only the flags whose textures are missing.
    // Never draw a cutout/alpha/billboard without its texture (would render as a solid opaque card).
    if (!has_tex0) {
      if (d.blend >= 1 || (flags & 32u) != 0u) {
        d.gpu = true;  // suppress fallback CPU draw as well
        continue;
      }
      if (d.texture != kNoWorldTexture) ++gpu_table_white_;
      if ((flags & 1u) != 0u) {
        constexpr uint32_t kAnyTexMask = 1u | 4u | 8u | 16384u | 2048u | 4096u | 8192u | 524288u | 2097152u |
                                         4194304u | 8388608u;
        const bool is_road = (flags & 1048576u) != 0u;
        flags &= ~kAnyTexMask;
        row.tint[0] = is_road ? 0.055f : 0.13f, row.tint[1] = is_road ? 0.054f : 0.11f;
        row.tint[2] = is_road ? 0.052f : 0.085f, row.tint[3] = 1.0f;
      }
    } else {
      if ((flags & 4u) != 0u && (d.texture_b == kNoWorldTexture || !has_texb))
        flags &= ~4u, ++gpu_table_layer_fallback_;
      if ((flags & 8u) != 0u &&
          (d.texture_b == kNoWorldTexture || !has_texb || d.splat == kNoWorldTexture || !has_splat))
        flags &= ~(8u | 16384u), ++gpu_table_layer_fallback_;
      if ((flags & 16384u) != 0u && (d.layer_c == kNoWorldTexture || !has_layc))
        flags &= ~16384u, ++gpu_table_layer_fallback_;
      if ((flags & 2048u) != 0u && (flags & 8388608u) != 0u) {
        if (d.light_map == kNoWorldTexture || !has_lmap) flags &= ~2048u;
        if (d.layer_c == kNoWorldTexture || !has_layc) flags &= ~8388608u;
      } else if ((flags & (2048u | 8388608u)) != 0u && (d.light_map == kNoWorldTexture || !has_lmap)) {
        flags &= ~(2048u | 8388608u);
      }
      if (d.normal_map == kNoWorldTexture || !has_nmap) flags &= ~4096u;
      if (d.ao_map == kNoWorldTexture || !has_ao) flags &= ~8192u;
      if ((flags & 2097152u) != 0u && (d.splat == kNoWorldTexture || !has_splat)) flags &= ~2097152u;
      if (d.spec_map == kNoWorldTexture || !has_spec) flags &= ~524288u;
    }
    if (d.blend == 1 && single_sample) flags |= 64u;  // cut-outs without MSAA: world.frag's alpha test
    row.params[0] = d.push.params[0];
    row.params[1] = float(flags);
    row.params[2] = d.push.params[2];
    row.params[3] = d.push.params[3];
    row.tex0[0] = (d.texture != kNoWorldTexture && has_tex0) ? s_tex0 : WorldGpu::kDefaultWhite;
    row.tex0[1] = (d.texture_b != kNoWorldTexture && has_texb)
                      ? s_texb
                      : ((flags & 32768u) != 0u ? WorldGpu::kDefaultFlatNormal : WorldGpu::kDefaultWhite);
    row.tex0[2] = (d.splat != kNoWorldTexture && has_splat) ? s_splat : WorldGpu::kDefaultWhite;
    const bool dual_em_fb = (d.light_map == kNoWorldTexture || !has_lmap) && (flags & 8388608u) != 0u &&
                            (flags & 2048u) == 0u && d.layer_c != kNoWorldTexture && has_layc;
    row.tex0[3] =
        dual_em_fb ? s_layc : ((d.light_map != kNoWorldTexture && has_lmap) ? s_lmap : WorldGpu::kDefaultBlack);
    row.tex1[0] = (d.normal_map != kNoWorldTexture && has_nmap) ? s_nmap : WorldGpu::kDefaultFlatNormal;
    row.tex1[1] = (d.ao_map != kNoWorldTexture && has_ao) ? s_ao : WorldGpu::kDefaultWhite;
    row.tex1[2] = (d.layer_c != kNoWorldTexture && has_layc) ? s_layc : WorldGpu::kDefaultWhite;
    const uint32_t spec_slot = (d.spec_map != kNoWorldTexture && has_spec) ? s_spec : WorldGpu::kDefaultWhite;
    row.tex1[3] = (spec_slot << 1u) | (d.fade_in ? 1u : 0u);
    for (int k = 0; k < 3; ++k) row.box_min[k] = d.box_min[k], row.box_max[k] = d.box_max[k];
    if (d.mat_id == 0u) d.mat_id = intern_world_material(d.mat_consts, d.cubemap, 1.40f, 0.05f);
    std::memcpy(&row.box_min[3], &d.mat_id, sizeof(uint32_t));
    if (d.pvs_lod.valid()) {
      const uint32_t lid = uint32_t(pvs_lods.size());
      pvs_lods.push_back(pack_draw_pvs_lod(d.pvs_lod, world_origin_[0], world_origin_[1]));
      std::memcpy(&row.box_max[3], &lid, sizeof(uint32_t));
    }
    if (flags & 32768u) std::memcpy(&d.push.tint[3], &d.mat_id, sizeof(uint32_t));
    row.draw[0] = d.index_count, row.draw[1] = d.first_index;
    std::memcpy(&row.draw[2], &d.vertex_offset, sizeof(int32_t));
    row.draw[3] = batch;
    row.shift[0] = d.shift[0], row.shift[2] = d.shift[1];
    row.shift[3] = gpuworld::stable_emissive_thresh(d.box_min, d.box_max, world_origin_[0], world_origin_[1]);
    rows.push_back(row);
    ++per_batch[batch];
    d.gpu = true;
  }
  const auto tbl_t1 = std::chrono::steady_clock::now();
  gpuworld::sort_draw_table(rows);
  const auto tbl_t2 = std::chrono::steady_clock::now();
  world_table_cache::TreeCache* tree_cache = nullptr;
  uint64_t trees_gen = 0u;
  {
    std::lock_guard<std::mutex> tlock(g_smash_hide_mutex);
    tree_cache = &g_tree_table_caches[this];
    trees_gen = g_tree_table_gens[this];
  }
  const bool trees_reused = instanced_trees
                                ? tree_cache->build_or_reuse(world_trees_, kNoWorldTexture, WorldGpu::kDefaultWhite,
                                                             WorldGpu::kDefaultFlatNormal, WorldGpu::kDefaultBlack,
                                                             WorldGpu::kMaxTableRows, single_sample, rows, resolve_slot)
                                : (tree_cache->reset(), true);
  if (instanced_trees && !trees_reused) {
    std::lock_guard<std::mutex> tlock(g_smash_hide_mutex);
    trees_gen = ++g_tree_table_gens[this];
  }
  gpu_world_->flush_texture_batch();
  gpu_world_->set_pvs_lods(pvs_lods);
  static const std::vector<gpuworld::TreeInstanceGpu> kEmptyTrees;
  const auto& trees_ref = instanced_trees ? tree_cache->gpu_trees : kEmptyTrees;
  const auto tbl_t3 = std::chrono::steady_clock::now();
  const bool ok = gpu_world_->set_table(rows, error, trees_ref, instanced_trees ? trees_gen : 0u);
  const auto tbl_t4 = std::chrono::steady_clock::now();
  const double tbl_ms = std::chrono::duration<double, std::milli>(tbl_t4 - tbl_t0).count();
  if (tbl_ms >= 5.0) {
    char nb[128];
    std::snprintf(nb, sizeof(nb), "slow build_gpu_table %.2fms [r=%.2f s=%.2f tf=%.2f st=%.2f n=%zu t=%zu]", tbl_ms,
                  std::chrono::duration<double, std::milli>(tbl_t1 - tbl_t0).count(),
                  std::chrono::duration<double, std::milli>(tbl_t2 - tbl_t1).count(),
                  std::chrono::duration<double, std::milli>(tbl_t3 - tbl_t2).count(),
                  std::chrono::duration<double, std::milli>(tbl_t4 - tbl_t3).count(), rows.size(), trees_ref.size());
    add_note(nb), std::fprintf(stderr, "carview: %s\n", nb);
  }
  const auto vs = r_.vram_stats();
  stream_metrics::record_table_build(this, tbl_ms, gpu_table_white_, uint32_t(gpu_table_missing_textures_.size()),
                                     uint32_t(rows.size()), uint32_t(trees_ref.size()), vs.allocation_bytes,
                                     vs.device_local_usage);
  return ok;
}

// Before the scene: the culling pass over the table, with the view's side planes in the scenery's frame.
void Showroom::record_world_cull(VkCommandBuffer cmd) {
  sync_motion_scene();
  if (!arena_on()) return;
  if (gpu_table_dirty_) {
    gpu_table_dirty_ = false;
    std::string table_err;
    if (!build_gpu_table(table_err)) add_note("world draw table: " + table_err);
  }
  gpuworld::CullView view;
  float clip[16];
  for (int col = 0; col < 4; ++col)
    for (int row = 0; row < 4; ++row) {
      float s = 0;
      for (int k = 0; k < 4; ++k) s += frame_.view_projection[k * 4 + row] * world_transform_[col * 4 + k];
      clip[col * 4 + row] = s;
    }
  for (int col = 0; col < 4; ++col) {
    const float x = clip[col * 4 + 0], y = clip[col * 4 + 1], w = clip[col * 4 + 3];
    view.planes[0][col] = w + x, view.planes[1][col] = w - x, view.planes[2][col] = w + y, view.planes[3][col] = w - y;
  }
  const auto eye = eye_in_scenery(world_transform_);
  for (int k = 0; k < 3; ++k) view.eye[k] = eye[size_t(k)];
  view.lod_reach = world_fade_[1] > 0 ? world_fade_[0] + world_fade_[1] + effective_near_prop_reach() : 0.0f;
  view.frustum = world_cull_, view.hiz = hiz_enabled_ && have_prev_vp_ && gpu_world_->hiz_valid();
  view.reverse_z = r_.reverse_z(), view.hiz_width = WorldGpu::kHizWidth, view.hiz_height = WorldGpu::kHizHeight;
  std::memcpy(view.prev_vp, prev_vp_, sizeof prev_vp_);
  gpu_world_->set_world_fade(world_fade_[0], world_fade_[1], world_fade_[2], world_fade_[3],
                             effective_near_prop_reach());
  gpu_world_->record_cull(cmd, view);
  r_.mark(cmd, "hiz_cull");
  std::memcpy(prev_vp_, clip, sizeof prev_vp_);
  have_prev_vp_ = true;
}
}  // namespace carview
