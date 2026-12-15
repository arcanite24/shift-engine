#include "ui/ui4_gpu_bridge.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

#include "shift/core/string_utils.h"
#include "titles/shared/forzatech_ui_codecs.h"

namespace carview {
namespace {

using shift::core::lower_ascii;
using shift::core::trim_ascii;

std::string basename_of(std::string_view p) {
  const size_t pos = p.find_last_of("/\\");
  return std::string(pos == std::string_view::npos ? p : p.substr(pos + 1));
}

std::string clean_texture_relpath(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  for (char ch : raw) {
    out.push_back(ch == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
  }
  if (out.size() >= 2 && std::isalpha(static_cast<unsigned char>(out[0])) && out[1] == ':') out.erase(0, 2);
  while (!out.empty() && out.front() == '/') out.erase(0, 1);
  while (out.size() >= 2 && out[0] == '.' && out[1] == '/') out.erase(0, 2);
  while (out.size() >= 3 && out[0] == '.' && out[1] == '.' && out[2] == '/') out.erase(0, 3);
  return out;
}

std::string replace_ext_xds(std::string_view p) {
  std::string out(p);
  const size_t slash = out.find_last_of("/\\");
  const size_t dot = out.rfind('.');
  if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) out.resize(dot);
  out += ".xds";
  return out;
}

void downsample_rgba_box(std::span<const uint8_t> src, uint32_t src_w, uint32_t src_h, uint32_t dst_w, uint32_t dst_h,
                         std::vector<uint8_t>& dst) {
  dst.resize(size_t(dst_w) * size_t(dst_h) * 4u);
  const double rx = double(src_w) / double(dst_w);
  const double ry = double(src_h) / double(dst_h);
  for (uint32_t y = 0; y < dst_h; ++y) {
    const uint32_t sy0 = std::min(src_h - 1u, uint32_t(std::floor(double(y) * ry)));
    const uint32_t sy1 = std::min(src_h, std::max(sy0 + 1u, uint32_t(std::ceil(double(y + 1u) * ry))));
    for (uint32_t x = 0; x < dst_w; ++x) {
      const uint32_t sx0 = std::min(src_w - 1u, uint32_t(std::floor(double(x) * rx)));
      const uint32_t sx1 = std::min(src_w, std::max(sx0 + 1u, uint32_t(std::ceil(double(x + 1u) * rx))));
      uint64_t sr = 0, sg = 0, sb = 0, sa = 0, count = 0;
      for (uint32_t sy = sy0; sy < sy1; ++sy) {
        const uint8_t* row = src.data() + size_t(sy) * size_t(src_w) * 4u;
        for (uint32_t sx = sx0; sx < sx1; ++sx) {
          const uint8_t* p = row + size_t(sx) * 4u;
          sr += p[0];
          sg += p[1];
          sb += p[2];
          sa += p[3];
          ++count;
        }
      }
      if (count == 0) count = 1;
      const uint64_t half = count / 2u;
      uint8_t* out = dst.data() + (size_t(y) * size_t(dst_w) + size_t(x)) * 4u;
      out[0] = uint8_t((sr + half) / count);
      out[1] = uint8_t((sg + half) / count);
      out[2] = uint8_t((sb + half) / count);
      out[3] = uint8_t((sa + half) / count);
    }
  }
}

std::vector<std::string> build_manufacturer_variants(std::string_view raw_make) {
  std::vector<std::string> base_names;
  auto push_unique = [](std::vector<std::string>& v, std::string s) {
    if (!s.empty() && std::find(v.begin(), v.end(), s) == v.end()) v.push_back(std::move(s));
  };
  const std::string trimmed = lower_ascii(trim_ascii(raw_make));
  if (trimmed.empty()) return {};
  push_unique(base_names, trimmed);
  const size_t dash = trimmed.find('-');
  if (dash != std::string::npos && dash > 1) push_unique(base_names, trimmed.substr(0, dash));

  std::vector<std::string> variants;
  for (const auto& name : base_names) {
    std::string under, stripped;
    bool prev_under = false;
    for (char ch : name) {
      const unsigned char uc = static_cast<unsigned char>(ch);
      if (std::isalnum(uc)) {
        under.push_back(ch);
        stripped.push_back(ch);
        prev_under = false;
      } else if ((ch == ' ' || ch == '-' || ch == '_' || ch == '/' || ch == '.') && !under.empty() && !prev_under) {
        under.push_back('_');
        prev_under = true;
      }
    }
    while (!under.empty() && under.back() == '_') under.pop_back();
    push_unique(variants, std::move(under));
    push_unique(variants, std::move(stripped));
  }
  return variants;
}

bool read_archive_texture_candidate(const shift::vfs::StreamingZipArchive& arc, const std::string& rel_orig,
                                    const std::string& rel_xds, const std::string& base_orig,
                                    const std::string& base_xds, std::vector<uint8_t>& raw) {
  std::string matched;
  if (!rel_orig.empty() && arc.has_member(rel_orig) && arc.read_member(rel_orig, raw, nullptr)) return true;
  if (!rel_xds.empty() && arc.has_member(rel_xds) && arc.read_member(rel_xds, raw, nullptr)) return true;
  if (!base_orig.empty() && arc.find_by_basename(base_orig, matched) && arc.read_member(matched, raw, nullptr)) {
    return true;
  }
  if (!base_xds.empty() && arc.find_by_basename(base_xds, matched) && arc.read_member(matched, raw, nullptr)) {
    return true;
  }
  return false;
}

}  // namespace

bool Ui4GpuBridge::find_cached_slot(Renderer* renderer, const std::string& key, Ui4AtlasSlot& out_slot) {
  auto it = slots_.find(key);
  if (it == slots_.end()) return false;
  if (!it->second.valid) {
    out_slot = {};
    return true;  // Preserve cached negative miss without retrying disk I/O.
  }
  if (renderer != nullptr) {
    std::array<float, 4> uv{};
    if (!ui::atlas_find("ui4bridge::" + key, uv)) {
      slots_.erase(it);  // Evicted from shared transient LRU band; re-upload on demand.
      return false;
    }
    it->second.uv = uv;
  }
  it->second.last_used_frame = atlas_frame_;
  out_slot = it->second;
  return true;
}

Ui4AtlasSlot Ui4GpuBridge::upload_rgba(Renderer* renderer, std::string_view key, uint32_t w, uint32_t h,
                                       std::span<const uint8_t> rgba, bool force_update, uint32_t max_dim) {
  if (w == 0 || h == 0 || rgba.size() < size_t(w) * size_t(h) * 4u) return {};
  const std::string k = lower_ascii(key);
  if (!force_update) {
    Ui4AtlasSlot cached{};
    if (find_cached_slot(renderer, k, cached) && cached.valid) return cached;
  }

  const uint32_t atlas_dim =
      (renderer != nullptr) ? std::max<uint32_t>(512u, ui::atlas_stats().atlas_size) : uint32_t(Renderer::kUiAtlas);
  const uint32_t max_pack_dim =
      (renderer != nullptr) ? std::min<uint32_t>(kRegionSize - 4u, atlas_dim / 2u - 4u) : (kRegionSize - 4u);
  const uint32_t limit = (max_dim > 0u) ? std::min(max_dim, max_pack_dim) : max_pack_dim;
  uint32_t dst_w = w, dst_h = h;
  std::vector<uint8_t> downsampled;
  std::span<const uint8_t> upload_pixels = rgba;
  if (std::max(w, h) > limit) {
    const double scale = double(limit) / double(std::max(w, h));
    dst_w = std::clamp<uint32_t>(uint32_t(std::lround(double(w) * scale)), 1u, limit);
    dst_h = std::clamp<uint32_t>(uint32_t(std::lround(double(h) * scale)), 1u, limit);
    downsample_rgba_box(rgba, w, h, dst_w, dst_h, downsampled);
    upload_pixels = downsampled;
  }

  // Live GPU path: coordinate every upload through carview::ui's single transient LRU allocator
  // so thumbnails/sprites never collide with world-map tiles in Renderer::ui_atlas_.
  if (renderer != nullptr) {
    const std::string akey = "ui4bridge::" + k;
    std::array<float, 4> uv{};
    bool ok = false;
    if (force_update && ui::atlas_find(akey, uv)) {
      ok = ui::atlas_update(akey, dst_w, dst_h, upload_pixels, uv);
    } else {
      ok = ui::atlas_image(akey, dst_w, dst_h, upload_pixels, uv, /*transient=*/true);
    }
    if (!ok) return {};
    Ui4AtlasSlot slot{};
    slot.x = uint32_t(std::lround(uv[0] * float(atlas_dim)));
    slot.y = uint32_t(std::lround(uv[1] * float(atlas_dim)));
    slot.w = dst_w;
    slot.h = dst_h;
    slot.uv = uv;
    slot.last_used_frame = atlas_frame_;
    slot.valid = true;
    slots_[k] = slot;
    return slot;
  }

  auto existing = slots_.find(k);
  if (existing != slots_.end() && existing->second.valid && existing->second.w == dst_w &&
      existing->second.h == dst_h) {
    existing->second.last_used_frame = atlas_frame_;
    return existing->second;
  }

  if (cursor_x_ + dst_w + 2u > kRegionX0 + kRegionSize) {
    cursor_x_ = kRegionX0;
    cursor_y_ += shelf_h_ + 2u;
    shelf_h_ = 0;
  }
  if (cursor_y_ + dst_h + 2u > kRegionY0 + kRegionSize) {
    // Wrapping to region origin invalidates all previously packed coordinates in this region.
    for (auto sit = slots_.begin(); sit != slots_.end();) {
      sit = sit->second.valid ? slots_.erase(sit) : std::next(sit);
    }
    cursor_x_ = kRegionX0;
    cursor_y_ = kRegionY0;
    shelf_h_ = 0;
  }
  if (cursor_y_ + dst_h + 2u > kRegionY0 + kRegionSize) return {};

  Ui4AtlasSlot slot;
  slot.x = cursor_x_;
  slot.y = cursor_y_;
  slot.w = dst_w;
  slot.h = dst_h;
  const float inv = 1.0f / float(Renderer::kUiAtlas);
  slot.uv = {(float(slot.x) + 0.5f) * inv, (float(slot.y) + 0.5f) * inv, (float(slot.x + slot.w) - 0.5f) * inv,
             (float(slot.y + slot.h) - 0.5f) * inv};
  slot.last_used_frame = atlas_frame_;
  slot.valid = true;
  cursor_x_ += dst_w + 2u;
  shelf_h_ = std::max(shelf_h_, dst_h);
  slots_[k] = slot;
  return slot;
}

const shift::vfs::StreamingZipArchive* Ui4GpuBridge::get_cached_archive(const shift::vfs::VirtualFileSystem& vfs,
                                                                        std::string_view archive_vpath) {
  if (cached_vfs_ != &vfs) {
    archive_cache_.clear();
    mfr_logo_index_built_ = false;
    mfr_logo_members_.clear();
    cached_vfs_ = &vfs;
  }
  const std::string norm = shift::vfs::normalize_vpath(archive_vpath);
  if (norm.empty()) return nullptr;
  if (auto it = archive_cache_.find(norm); it != archive_cache_.end()) {
    return (it->second && it->second->is_open()) ? it->second.get() : nullptr;
  }
  auto arc = std::make_unique<shift::vfs::StreamingZipArchive>();
  (void)arc->open(vfs, norm, nullptr);
  shift::vfs::StreamingZipArchive* raw_ptr = arc.get();
  archive_cache_.emplace(norm, std::move(arc));
  return raw_ptr->is_open() ? raw_ptr : nullptr;
}

Ui4AtlasSlot Ui4GpuBridge::lookup_cached_slot(std::string_view archive_vpath, std::string_view tex_path) const {
  if (tex_path.empty()) return {};
  const std::string scoped = lower_ascii(archive_vpath) + "::" + lower_ascii(tex_path);
  if (auto it = slots_.find(scoped); it != slots_.end()) return it->second;
  if (auto it = slots_.find(lower_ascii(tex_path)); it != slots_.end()) return it->second;
  return {};
}

Ui4AtlasSlot Ui4GpuBridge::decode_and_upload_xds(Renderer* renderer, std::string_view cache_key,
                                                 std::span<const uint8_t> raw, uint32_t max_dim) {
  const std::string k = lower_ascii(cache_key);
  uint32_t w = 0, h = 0;
  std::vector<uint8_t> rgba;
  if (!decode_forzatech_xds_base(raw, w, h, rgba)) {
    slots_[k] = Ui4AtlasSlot{};
    return {};
  }
  return upload_rgba(renderer, k, w, h, rgba, /*force_update=*/false, max_dim);
}

Ui4AtlasSlot Ui4GpuBridge::resolve_texture(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                                           std::string_view archive_vpath, std::string_view tex_path,
                                           uint32_t max_dim) {
  if (tex_path.empty()) return {};
  const std::string key = lower_ascii(archive_vpath) + "::" + lower_ascii(tex_path);
  Ui4AtlasSlot cached{};
  if (find_cached_slot(renderer, key, cached)) return cached;
  if (find_cached_slot(renderer, lower_ascii(tex_path), cached) && cached.valid) return cached;

  const std::string rel_orig = clean_texture_relpath(tex_path);
  const std::string rel_xds = replace_ext_xds(rel_orig);
  const std::string base_orig = basename_of(rel_orig);
  const std::string base_xds = replace_ext_xds(base_orig);

  std::vector<std::string> archives;
  auto push_archive = [&](std::string_view avp) {
    const std::string norm = shift::vfs::normalize_vpath(avp);
    if (!norm.empty() && std::find(archives.begin(), archives.end(), norm) == archives.end()) archives.push_back(norm);
  };
  push_archive(archive_vpath);
  push_archive("media/ui/textures/horizon.zip");
  push_archive("media/ui/textures.zip");
  push_archive("media/ui.zip");

  std::vector<uint8_t> raw;
  bool ok = false;
  for (const auto& avp : archives) {
    const auto* arc = get_cached_archive(vfs, avp);
    if (arc && read_archive_texture_candidate(*arc, rel_orig, rel_xds, base_orig, base_xds, raw)) {
      ok = true;
      break;
    }
  }
  if (!ok) {
    ok = (!rel_orig.empty() && vfs.read_file(rel_orig, raw, nullptr)) ||
         (!rel_xds.empty() && vfs.read_file(rel_xds, raw, nullptr)) ||
         (!base_xds.empty() && vfs.read_file("media/ui/textures/" + base_xds, raw, nullptr)) ||
         (!base_xds.empty() && vfs.read_file("media/ui/" + base_xds, raw, nullptr));
  }
  if (!ok) {
    slots_[key] = Ui4AtlasSlot{};
    return {};
  }
  return decode_and_upload_xds(renderer, key, raw, max_dim);
}

Ui4AtlasSlot Ui4GpuBridge::resolve_car_thumbnail(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                                                 int32_t car_ordinal, std::string_view media_name, uint32_t max_dim) {
  const std::string key = "__car_thumb::" + std::to_string(car_ordinal) + "::" + lower_ascii(media_name);
  Ui4AtlasSlot cached{};
  if (find_cached_slot(renderer, key, cached)) return cached;

  std::vector<std::string> candidates;
  if (car_ordinal > 0) {
    const std::string ord = std::to_string(car_ordinal);
    candidates.push_back("thumbnails/thumbnail_" + ord + ".xds");
    candidates.push_back("thumbnail_" + ord + ".xds");
  }
  if (!media_name.empty()) {
    const std::string mn = lower_ascii(media_name);
    candidates.push_back("thumbnails/" + mn + ".xds");
    candidates.push_back("thumbnails/thumbnail_" + mn + ".xds");
    candidates.push_back(mn + ".xds");
  }

  std::vector<uint8_t> raw;
  bool ok = false;
  for (const char* avp : {"media/ui/textures.zip", "media/ui/textures/horizon.zip"}) {
    const auto* arc = get_cached_archive(vfs, avp);
    if (!arc) continue;
    for (const auto& cand : candidates) {
      std::string matched;
      if ((arc->has_member(cand) && arc->read_member(cand, raw, nullptr)) ||
          (arc->find_by_basename(basename_of(cand), matched) && arc->read_member(matched, raw, nullptr))) {
        ok = true;
        break;
      }
    }
    if (ok) break;
  }
  if (!ok) {
    for (const auto& cand : candidates) {
      if (vfs.read_file("media/ui/textures/" + cand, raw, nullptr) || vfs.read_file("media/ui/" + cand, raw, nullptr)) {
        ok = true;
        break;
      }
    }
  }
  if (!ok) {
    slots_[key] = Ui4AtlasSlot{};
    return {};
  }
  if (car_ordinal > 0) {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!decode_forzatech_xds_base(raw, w, h, rgba)) {
      slots_[key] = Ui4AtlasSlot{};
      return {};
    }
    // Retail 768x288 hero thumbnails pack the 608x288 3/4 shot on the left with 160px X360 tile padding.
    // Crop to 608x288 BEFORE uploading so the hero preview stays 1:1 native resolution with zero downscale blur.
    if (w >= 640u && h > 0u && float(w) >= float(h) * 2.0f) {
      const uint32_t cw = std::min(w, (w * 608u + 384u) / 768u);
      std::vector<uint8_t> cropped(size_t(cw) * size_t(h) * 4u);
      for (uint32_t y = 0; y < h; ++y) {
        std::copy_n(rgba.data() + size_t(y) * size_t(w) * 4u, size_t(cw) * 4u,
                    cropped.data() + size_t(y) * size_t(cw) * 4u);
      }
      return upload_rgba(renderer, key, cw, h, cropped, false, std::max<uint32_t>(max_dim, 608u));
    }
    return upload_rgba(renderer, key, w, h, rgba, false, std::max<uint32_t>(max_dim, 608u));
  }
  return decode_and_upload_xds(renderer, key, raw, max_dim);
}

Ui4AtlasSlot Ui4GpuBridge::resolve_manufacturer_logo(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                                                     std::string_view make_name, uint32_t max_dim) {
  if (make_name.empty()) return {};
  const std::string key = "__make_logo::" + lower_ascii(make_name);
  Ui4AtlasSlot cached{};
  if (find_cached_slot(renderer, key, cached)) return cached;

  const auto variants = build_manufacturer_variants(make_name);
  if (variants.empty()) {
    slots_[key] = Ui4AtlasSlot{};
    return {};
  }

  std::vector<uint8_t> raw;
  bool ok = false;
  if (const auto* tex_arc = get_cached_archive(vfs, "media/ui/textures.zip")) {
    for (const auto& v : variants) {
      const std::array<std::string, 4> exact_paths = {
          "ui4/logos/manufacturer_logos_sm/l_man_" + v + "_logo.xds",
          "ui4/logos/manufacturer_logos/l_man_" + v + "_logo.xds",
          "ui4/logos/manufacturer_logos_sm/l_man_" + v + ".xds",
          "ui4/logos/manufacturer_logos/l_man_" + v + ".xds",
      };
      for (const auto& p : exact_paths) {
        if (tex_arc->has_member(p) && tex_arc->read_member(p, raw, nullptr)) {
          ok = true;
          break;
        }
      }
      if (ok) break;
    }
    if (!ok) {
      if (!mfr_logo_index_built_) {
        mfr_logo_members_.clear();
        for (const auto& m : tex_arc->list_members_with_suffix(".xds")) {
          const std::string lo = lower_ascii(m);
          if (lo.find("l_man_") != std::string::npos) mfr_logo_members_.push_back(lo);
        }
        mfr_logo_index_built_ = true;
      }
      std::string best_member;
      int best_score = 0;
      for (const auto& member : mfr_logo_members_) {
        const std::string leaf = basename_of(member);
        for (const auto& v : variants) {
          const std::string needle = "l_man_" + v;
          if (leaf.find(needle) == std::string::npos) continue;
          int sc = 10 + (member.find("manufacturer_logos_sm/") != std::string::npos ? 5 : 0) +
                   ((leaf == needle + "_logo.xds" || leaf == needle + ".xds") ? 20 : 0);
          if (sc > best_score) {
            best_score = sc;
            best_member = member;
          }
        }
      }
      if (!best_member.empty() && tex_arc->read_member(best_member, raw, nullptr)) ok = true;
    }
  }
  if (!ok) {
    for (const auto& v : variants) {
      if (vfs.read_file("media/ui/textures/ui4/logos/manufacturer_logos_sm/l_man_" + v + "_logo.xds", raw, nullptr) ||
          vfs.read_file("media/ui/textures/ui4/logos/manufacturer_logos/l_man_" + v + "_logo.xds", raw, nullptr)) {
        ok = true;
        break;
      }
    }
  }
  if (!ok) {
    slots_[key] = Ui4AtlasSlot{};
    return {};
  }
  return decode_and_upload_xds(renderer, key, raw, max_dim);
}

Ui4AtlasSlot Ui4GpuBridge::resolve_horizon_sprite(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                                                  std::string_view rel_path, uint32_t max_dim) {
  if (rel_path.empty()) return {};
  const std::string key = "__horizon_sprite::" + lower_ascii(rel_path);
  Ui4AtlasSlot cached{};
  if (find_cached_slot(renderer, key, cached)) return cached;

  const std::string rel_orig = clean_texture_relpath(rel_path);
  const std::string rel_xds = replace_ext_xds(rel_orig);
  const std::string base_orig = basename_of(rel_orig);
  const std::string base_xds = replace_ext_xds(base_orig);

  std::vector<uint8_t> raw;
  bool ok = false;
  for (const char* avp : {"media/ui/textures/horizon.zip", "media/ui/textures.zip", "media/ui.zip"}) {
    const auto* arc = get_cached_archive(vfs, avp);
    if (arc && read_archive_texture_candidate(*arc, rel_orig, rel_xds, base_orig, base_xds, raw)) {
      ok = true;
      break;
    }
  }
  if (!ok) {
    ok = (!rel_orig.empty() && vfs.read_file(rel_orig, raw, nullptr)) ||
         (!rel_xds.empty() && vfs.read_file(rel_xds, raw, nullptr)) ||
         (!rel_xds.empty() && vfs.read_file("media/ui/textures/horizon/" + rel_xds, raw, nullptr)) ||
         (!rel_xds.empty() && vfs.read_file("media/ui/textures/" + rel_xds, raw, nullptr));
  }
  if (!ok) {
    slots_[key] = Ui4AtlasSlot{};
    return {};
  }
  return decode_and_upload_xds(renderer, key, raw, max_dim);
}

}  // namespace carview
