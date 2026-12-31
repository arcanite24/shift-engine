// Side-table caches for ShiftFixedFuncUiExecutor (eliminates per-draw descriptor churn,
// double string-normalized .xds lookups, per-frame Loop-Blinn text re-tessellation, and
// redundant mid-pass RGBA upload breaks).
#include "render/ui4_ff_exec_cache.h"

#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace carview::ui4_ff_exec_cache {
namespace {

constexpr uint32_t kMaxSlots = 9u;
constexpr size_t kMaxTextEntries = 256u;
constexpr size_t kMaxRawXdsEntries = 2048u;

uint64_t fnv1a_bytes(const void* data, size_t len, uint64_t h = 14695981039346656037ull) {
  const auto* p = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < len; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
  return h;
}

void hash_mix(uint64_t& h, uint64_t v) {
  h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
}

struct FfDescKey {
  VkBuffer ubo = VK_NULL_HANDLE;
  VkImageView v0 = VK_NULL_HANDLE;
  VkImageView v1 = VK_NULL_HANDLE;
  VkImageView v2 = VK_NULL_HANDLE;
  uint8_t repeat_mask = 0u;
  bool operator==(const FfDescKey&) const = default;
};

struct FfDescKeyHash {
  size_t operator()(const FfDescKey& k) const {
    uint64_t h = 0x517cc1b727220a95ull;
    hash_mix(h, reinterpret_cast<uintptr_t>(k.ubo));
    hash_mix(h, reinterpret_cast<uintptr_t>(k.v0));
    hash_mix(h, reinterpret_cast<uintptr_t>(k.v1));
    hash_mix(h, reinterpret_cast<uintptr_t>(k.v2));
    hash_mix(h, k.repeat_mask);
    return size_t(h);
  }
};

struct OvDescKey {
  VkBuffer ubo = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  bool operator==(const OvDescKey&) const = default;
};

struct OvDescKeyHash {
  size_t operator()(const OvDescKey& k) const {
    uint64_t h = 0x9e3779b97f4a7c15ull;
    hash_mix(h, reinterpret_cast<uintptr_t>(k.ubo));
    hash_mix(h, reinterpret_cast<uintptr_t>(k.view));
    return size_t(h);
  }
};

struct SampDescKey {
  VkSampler sampler = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  bool operator==(const SampDescKey&) const = default;
};

struct SampDescKeyHash {
  size_t operator()(const SampDescKey& k) const {
    uint64_t h = 0xa0761d6478bd642full;
    hash_mix(h, reinterpret_cast<uintptr_t>(k.sampler));
    hash_mix(h, reinterpret_cast<uintptr_t>(k.view));
    return size_t(h);
  }
};

struct RawXdsEntry {
  std::string raw_path;
  RawXdsHit hit{};
};

struct TextMeshKey {
  uint64_t hash = 0u;
  uint64_t font_gen = 0u;
  uint32_t color_argb = 0u;
  float size_px = 0.0f;
  float leading = 0.0f;
  float tracking = 0.0f;
  float explicit_w = 0.0f;
  float explicit_h = 0.0f;
  float scroll_h = 0.0f;
  int32_t box_w = 0;
  int32_t box_h = 0;
  int32_t xy0 = 0;
  int32_t xy1 = 0;
  uint32_t box_mode = 0u;
  uint32_t horz_align = 0u;
  uint32_t vert_align = 0u;
  uint8_t flags = 0u;  // bit0=gamma2, bit1=y_up, bit2=fm3_origin
  ShiftUi4TextEffects effects{};
  std::string font_name;
  std::vector<uint16_t> utf16;

  bool matches(uint64_t fg, const ShiftUi4CmdDrawText& c, std::string_view fn, std::span<const uint16_t> u,
               uint8_t fl) const {
    return font_gen == fg && color_argb == c.color_argb && size_px == c.size_px && leading == c.leading &&
           tracking == c.tracking && explicit_w == c.explicit_w && explicit_h == c.explicit_h &&
           scroll_h == c.scroll_h && box_w == c.box_w && box_h == c.box_h && xy0 == c.xy_offset[0] &&
           xy1 == c.xy_offset[1] && box_mode == c.box_mode && horz_align == c.horz_align &&
           vert_align == c.vert_align && flags == fl && std::memcmp(&effects, &c.effects, sizeof(effects)) == 0 &&
           font_name == fn && utf16.size() == u.size() &&
           (u.empty() || std::memcmp(utf16.data(), u.data(), u.size() * sizeof(uint16_t)) == 0);
  }
};

uint64_t hash_text_key(uint64_t fg, const ShiftUi4CmdDrawText& c, std::string_view fn, std::span<const uint16_t> u,
                       uint8_t fl) {
  uint64_t h = fnv1a_bytes(fn.data(), fn.size());
  h = fnv1a_bytes(u.data(), u.size() * sizeof(uint16_t), h);
  hash_mix(h, fg);
  hash_mix(h, c.color_argb);
  uint32_t fb[6]{};
  std::memcpy(&fb[0], &c.size_px, 4u);
  std::memcpy(&fb[1], &c.leading, 4u);
  std::memcpy(&fb[2], &c.tracking, 4u);
  std::memcpy(&fb[3], &c.explicit_w, 4u);
  std::memcpy(&fb[4], &c.explicit_h, 4u);
  std::memcpy(&fb[5], &c.scroll_h, 4u);
  h = fnv1a_bytes(fb, sizeof(fb), h);
  const int32_t ib[4] = {c.box_w, c.box_h, c.xy_offset[0], c.xy_offset[1]};
  h = fnv1a_bytes(ib, sizeof(ib), h);
  hash_mix(h, uint64_t(c.box_mode) | (uint64_t(c.horz_align) << 8u) | (uint64_t(c.vert_align) << 16u) |
                  (uint64_t(fl) << 24u));
  h = fnv1a_bytes(&c.effects, sizeof(c.effects), h);
  return h;
}

struct TextMeshEntry {
  TextMeshKey key;
  Ui4VFontMeshBuild mesh;
  uint64_t last_use = 0u;
};

struct OwnerCache {
  VkPipelineCache pipe_cache = VK_NULL_HANDLE;
  std::array<std::unordered_map<FfDescKey, VkDescriptorSet, FfDescKeyHash>, kMaxSlots> ff_descs;
  std::array<std::unordered_map<OvDescKey, VkDescriptorSet, OvDescKeyHash>, kMaxSlots> ov_descs;
  std::array<std::unordered_map<SampDescKey, VkDescriptorSet, SampDescKeyHash>, kMaxSlots> samp_descs;
  std::unordered_map<uint64_t, std::vector<RawXdsEntry>> raw_xds;
  size_t raw_xds_count = 0u;
  std::unordered_map<uint64_t, std::vector<std::unique_ptr<TextMeshEntry>>> text_meshes;
  size_t text_mesh_count = 0u;
  uint64_t text_tick = 0u;
  std::vector<uint32_t> preuploaded_cmds;
  uint64_t desc_hits = 0u;
  uint64_t text_hits = 0u;
  uint64_t raw_xds_hits = 0u;
  bool async_xds_enabled = false;
  std::unique_ptr<Ui4XdsAsyncDecoder> async_xds;
  uint64_t async_xds_enqueued = 0u;
  uint64_t async_xds_drained = 0u;
};

std::mutex g_cache_mu;
std::unordered_map<const ShiftFixedFuncUiExecutor*, std::unique_ptr<OwnerCache>> g_caches;

OwnerCache* get_cache(const ShiftFixedFuncUiExecutor* owner, bool create) {
  if (!owner) return nullptr;
  std::lock_guard<std::mutex> lk(g_cache_mu);
  auto it = g_caches.find(owner);
  if (it != g_caches.end()) return it->second.get();
  if (!create) return nullptr;
  auto ptr = std::make_unique<OwnerCache>();
  OwnerCache* raw = ptr.get();
  g_caches.emplace(owner, std::move(ptr));
  return raw;
}

}  // namespace

void set_pipeline_cache(const ShiftFixedFuncUiExecutor* owner, VkPipelineCache cache) {
  if (auto* c = get_cache(owner, true)) c->pipe_cache = cache;
}

VkPipelineCache pipeline_cache(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c ? c->pipe_cache : VK_NULL_HANDLE;
}

void reset_slot_descriptors(const ShiftFixedFuncUiExecutor* owner, uint32_t slot) {
  auto* c = get_cache(owner, false);
  if (!c || slot >= kMaxSlots) return;
  c->ff_descs[slot].clear();
  c->ov_descs[slot].clear();
  c->samp_descs[slot].clear();
}

VkDescriptorSet find_ff_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo,
                             const std::array<VkImageView, 3>& views, uint8_t repeat_mask) {
  auto* c = get_cache(owner, false);
  if (!c || slot >= kMaxSlots) return VK_NULL_HANDLE;
  const FfDescKey k{ubo, views[0], views[1], views[2], repeat_mask};
  if (auto it = c->ff_descs[slot].find(k); it != c->ff_descs[slot].end()) {
    ++c->desc_hits;
    return it->second;
  }
  return VK_NULL_HANDLE;
}

void store_ff_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo,
                   const std::array<VkImageView, 3>& views, uint8_t repeat_mask, VkDescriptorSet set) {
  auto* c = get_cache(owner, true);
  if (!c || slot >= kMaxSlots || !set) return;
  c->ff_descs[slot].emplace(FfDescKey{ubo, views[0], views[1], views[2], repeat_mask}, set);
}

VkDescriptorSet find_ov_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo, VkImageView view) {
  auto* c = get_cache(owner, false);
  if (!c || slot >= kMaxSlots) return VK_NULL_HANDLE;
  if (auto it = c->ov_descs[slot].find(OvDescKey{ubo, view}); it != c->ov_descs[slot].end()) {
    ++c->desc_hits;
    return it->second;
  }
  return VK_NULL_HANDLE;
}

void store_ov_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkBuffer ubo, VkImageView view,
                   VkDescriptorSet set) {
  auto* c = get_cache(owner, true);
  if (!c || slot >= kMaxSlots || !set) return;
  c->ov_descs[slot].emplace(OvDescKey{ubo, view}, set);
}

VkDescriptorSet find_samp_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkSampler sampler,
                               VkImageView view) {
  auto* c = get_cache(owner, false);
  if (!c || slot >= kMaxSlots) return VK_NULL_HANDLE;
  if (auto it = c->samp_descs[slot].find(SampDescKey{sampler, view}); it != c->samp_descs[slot].end()) {
    ++c->desc_hits;
    return it->second;
  }
  return VK_NULL_HANDLE;
}

void store_samp_desc(const ShiftFixedFuncUiExecutor* owner, uint32_t slot, VkSampler sampler, VkImageView view,
                     VkDescriptorSet set) {
  auto* c = get_cache(owner, true);
  if (!c || slot >= kMaxSlots || !set) return;
  c->samp_descs[slot].emplace(SampDescKey{sampler, view}, set);
}

bool find_raw_xds(const ShiftFixedFuncUiExecutor* owner, std::string_view raw_path, RawXdsHit& out) {
  auto* c = get_cache(owner, false);
  if (!c || raw_path.empty()) return false;
  const uint64_t h = fnv1a_bytes(raw_path.data(), raw_path.size());
  const auto it = c->raw_xds.find(h);
  if (it == c->raw_xds.end()) return false;
  for (const auto& e : it->second) {
    if (e.raw_path == raw_path) {
      out = e.hit;
      ++c->raw_xds_hits;
      return true;
    }
  }
  return false;
}

void store_raw_xds(const ShiftFixedFuncUiExecutor* owner, std::string_view raw_path, VkImageView view, bool is_srgb,
                   bool missing) {
  auto* c = get_cache(owner, true);
  if (!c || raw_path.empty()) return;
  if (c->raw_xds_count >= kMaxRawXdsEntries) {
    c->raw_xds.clear();
    c->raw_xds_count = 0u;
  }
  const uint64_t h = fnv1a_bytes(raw_path.data(), raw_path.size());
  auto& bucket = c->raw_xds[h];
  for (auto& e : bucket) {
    if (e.raw_path == raw_path) {
      e.hit = {view, is_srgb, missing};
      return;
    }
  }
  bucket.push_back({std::string(raw_path), {view, is_srgb, missing}});
  ++c->raw_xds_count;
}

void clear_raw_xds(const ShiftFixedFuncUiExecutor* owner) {
  if (auto* c = get_cache(owner, false)) {
    c->raw_xds.clear();
    c->raw_xds_count = 0u;
  }
}

const Ui4VFontMeshBuild* get_or_build_text_mesh(const ShiftFixedFuncUiExecutor* owner, Ui4VFontGpuCache& vfont_cache,
                                                uint64_t font_gen, const ShiftUi4CmdDrawText& cmd,
                                                std::string_view font_name, std::span<const uint16_t> utf16,
                                                bool gamma2_encode, bool y_up, bool fm3_text_origin) {
  auto* c = get_cache(owner, true);
  if (!c) return nullptr;
  const uint8_t fl = (gamma2_encode ? 1u : 0u) | (y_up ? 2u : 0u) | (fm3_text_origin ? 4u : 0u);
  const uint64_t h = hash_text_key(font_gen, cmd, font_name, utf16, fl);
  if (auto it = c->text_meshes.find(h); it != c->text_meshes.end()) {
    for (auto& entry : it->second) {
      if (entry->key.matches(font_gen, cmd, font_name, utf16, fl)) {
        entry->last_use = ++c->text_tick;
        ++c->text_hits;
        return &entry->mesh;
      }
    }
  }

  Ui4VFontMeshBuild built{};
  if (!vfont_cache.build_text_mesh(cmd, font_name, utf16, gamma2_encode, built, y_up, fm3_text_origin)) {
    return nullptr;
  }
  if (c->text_mesh_count >= kMaxTextEntries) {
    c->text_meshes.clear();
    c->text_mesh_count = 0u;
  }
  auto entry = std::make_unique<TextMeshEntry>();
  entry->key = {h,
                font_gen,
                cmd.color_argb,
                cmd.size_px,
                cmd.leading,
                cmd.tracking,
                cmd.explicit_w,
                cmd.explicit_h,
                cmd.scroll_h,
                cmd.box_w,
                cmd.box_h,
                cmd.xy_offset[0],
                cmd.xy_offset[1],
                cmd.box_mode,
                cmd.horz_align,
                cmd.vert_align,
                fl,
                cmd.effects,
                std::string(font_name),
                std::vector<uint16_t>(utf16.begin(), utf16.end())};
  entry->mesh = std::move(built);
  entry->last_use = ++c->text_tick;
  const Ui4VFontMeshBuild* ptr = &entry->mesh;
  c->text_meshes[h].push_back(std::move(entry));
  ++c->text_mesh_count;
  return ptr;
}

void clear_text_meshes(const ShiftFixedFuncUiExecutor* owner) {
  if (auto* c = get_cache(owner, false)) {
    c->text_meshes.clear();
    c->text_mesh_count = 0u;
  }
}

void clear_preuploaded_uploads(const ShiftFixedFuncUiExecutor* owner) {
  if (auto* c = get_cache(owner, false)) c->preuploaded_cmds.clear();
}

void mark_preuploaded_upload(const ShiftFixedFuncUiExecutor* owner, uint32_t cmd_index) {
  if (auto* c = get_cache(owner, true)) c->preuploaded_cmds.push_back(cmd_index);
}

bool is_preuploaded_upload(const ShiftFixedFuncUiExecutor* owner, uint32_t cmd_index) {
  auto* c = get_cache(owner, false);
  if (!c || c->preuploaded_cmds.empty()) return false;
  for (uint32_t idx : c->preuploaded_cmds) {
    if (idx == cmd_index) return true;
  }
  return false;
}

void set_async_xds_enabled(const ShiftFixedFuncUiExecutor* owner, bool enabled,
                           const shift::vfs::VirtualFileSystem* vfs, const Ui4AssetCodecs& codecs, bool bc_supported) {
  auto* c = get_cache(owner, enabled);
  if (!c) return;
  c->async_xds_enabled = enabled;
  if (!enabled) {
    if (c->async_xds) c->async_xds->stop();
    return;
  }
  if (!c->async_xds) c->async_xds = std::make_unique<Ui4XdsAsyncDecoder>();
  if (vfs) c->async_xds->start(vfs, codecs, bc_supported);
}

bool is_async_xds_enabled(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c && c->async_xds_enabled && c->async_xds && c->async_xds->running();
}

void sync_async_xds_source(const ShiftFixedFuncUiExecutor* owner, const shift::vfs::VirtualFileSystem* vfs,
                           const Ui4AssetCodecs& codecs, bool bc_supported) {
  auto* c = get_cache(owner, false);
  if (!c || !c->async_xds_enabled) return;
  if (!c->async_xds) c->async_xds = std::make_unique<Ui4XdsAsyncDecoder>();
  if (vfs) {
    c->async_xds->start(vfs, codecs, bc_supported);
  } else {
    c->async_xds->stop();
  }
}

void stop_async_xds(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  if (c && c->async_xds) c->async_xds->stop();
}

void enqueue_async_xds(const ShiftFixedFuncUiExecutor* owner, std::string_view norm_path, std::string_view raw_path) {
  auto* c = get_cache(owner, false);
  if (!c || !c->async_xds_enabled || !c->async_xds || !c->async_xds->running()) return;
  if (!c->async_xds->is_pending(norm_path)) ++c->async_xds_enqueued;
  c->async_xds->enqueue(norm_path, raw_path);
}

bool is_async_xds_pending(const ShiftFixedFuncUiExecutor* owner, std::string_view norm_path) {
  auto* c = get_cache(owner, false);
  return c && c->async_xds && c->async_xds->is_pending(norm_path);
}

void drain_async_xds(const ShiftFixedFuncUiExecutor* owner, size_t max_count, size_t max_bytes,
                     std::vector<Ui4DecodedXdsResult>& out) {
  out.clear();
  auto* c = get_cache(owner, false);
  if (!c || !c->async_xds) return;
  c->async_xds->drain_completed(max_count, max_bytes, out);
  c->async_xds_drained += out.size();
}

uint64_t desc_cache_hits(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c ? c->desc_hits : 0u;
}

uint64_t text_cache_hits(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c ? c->text_hits : 0u;
}

uint64_t raw_xds_cache_hits(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c ? c->raw_xds_hits : 0u;
}

uint64_t async_xds_enqueued_count(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c ? c->async_xds_enqueued : 0u;
}

uint64_t async_xds_drained_count(const ShiftFixedFuncUiExecutor* owner) {
  auto* c = get_cache(owner, false);
  return c ? c->async_xds_drained : 0u;
}

void erase_owner(const ShiftFixedFuncUiExecutor* owner) {
  std::unique_ptr<OwnerCache> doomed;
  {
    std::lock_guard<std::mutex> lk(g_cache_mu);
    if (auto it = g_caches.find(owner); it != g_caches.end()) {
      doomed = std::move(it->second);
      g_caches.erase(it);
    }
  }
  doomed.reset();
}

}  // namespace carview::ui4_ff_exec_cache
