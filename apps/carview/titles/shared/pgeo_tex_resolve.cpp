// Retail texture key selection and off-thread decoding for kind-4 animated `.pgeo` props
// (100% VFS first for ISO/STFS/loose mounts, with host-FS fallback for standalone tools).
#include "titles/shared/pgeo_tex_resolve.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "cars/mods.h"
#include "fh1data/archive.h"
#include "fh1data/placements.h"
#include "fh1data/world_texture.h"
#include "fh1data/xds.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview::pgeo_tex_resolve {
namespace {

constexpr std::string_view kWorldPvsPrefix = "world_pvs:";

struct WorldPvsCacheEntry {
  bool loaded = false;
  fh1::PvsObjectTable pvs;
  std::shared_ptr<fh1::Archive> bin_zip;
};

struct VfsPgeoCache {
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  std::string world_name;
  bool anim_zip_tried = false;
  std::shared_ptr<shift::vfs::StreamingZipArchive> anim_zip;
  bool pvs_tried = false;
  fh1::PvsObjectTable pvs;
  std::shared_ptr<shift::vfs::StreamingZipArchive> bin_zip;
};

std::mutex g_pvs_mu;
std::atomic<bool> g_has_vfs{false};
std::unordered_map<std::string, std::shared_ptr<WorldPvsCacheEntry>> g_pvs_cache;
VfsPgeoCache g_vfs_cache;

bool copy_wt_to_bake(fh1::WorldTexture& wt, cars::bake::Texture& out) {
  if (wt.width == 0u || wt.height == 0u || wt.blocks.levels.empty()) return false;
  out = cars::bake::Texture{};
  out.format = cars::bake::TextureFormat(uint32_t(wt.blocks.format));
  out.swizzle = wt.blocks.swizzle;
  out.levels.reserve(wt.blocks.levels.size());
  for (auto& lvl : wt.blocks.levels) {
    if (lvl.width == 0u || lvl.height == 0u || lvl.blocks.empty()) break;
    out.levels.push_back({lvl.width, lvl.height, std::move(lvl.blocks)});
  }
  return !out.levels.empty();
}

bool decode_xds_to_rgba_bake(const std::vector<uint8_t>& raw, cars::bake::Texture& out) {
  if (raw.empty()) return false;
  auto xr = fh1::decode_xds(raw, false);
  if (xr.levels.empty() || xr.levels[0].width == 0u || xr.levels[0].height == 0u ||
      xr.levels[0].rgba.size() != size_t(xr.levels[0].width) * xr.levels[0].height * 4u) {
    return false;
  }
  out = cars::bake::Texture{};
  out.format = cars::bake::TextureFormat::kRgba8;
  out.levels.push_back({xr.levels[0].width, xr.levels[0].height, std::move(xr.levels[0].rgba)});
  return true;
}

bool decode_world_pvs_texture_vfs(uint32_t rec_id, cars::bake::Texture& out) {
  std::shared_ptr<shift::vfs::StreamingZipArchive> bin_zip;
  uint32_t hex_id = 0u;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  std::string wn;
  bool need_load = false;
  {
    std::lock_guard<std::mutex> lock(g_pvs_mu);
    if (!g_vfs_cache.vfs || g_vfs_cache.world_name.empty()) return false;
    if (g_vfs_cache.pvs_tried) {
      if (!g_vfs_cache.bin_zip || rec_id >= g_vfs_cache.pvs.textures.size()) return false;
      hex_id = g_vfs_cache.pvs.textures[rec_id].id;
      bin_zip = g_vfs_cache.bin_zip;
    } else {
      vfs = g_vfs_cache.vfs;
      wn = g_vfs_cache.world_name;
      need_load = true;
    }
  }
  if (need_load) {
    fh1::PvsObjectTable loaded_pvs;
    const std::string rdir = "media/tracks/" + wn + "/ribbon_00";
    std::vector<uint8_t> pvs_bytes;
    for (const auto& vp : vfs->list_files(rdir)) {
      if (shift::core::iends_with_ascii(vp, ".pvs") && vfs->read_file(vp, pvs_bytes, nullptr) && !pvs_bytes.empty()) {
        if (fh1::parse_object_table(pvs_bytes, loaded_pvs, nullptr) && !loaded_pvs.textures.empty()) break;
      }
    }
    auto loaded_zip = std::make_shared<shift::vfs::StreamingZipArchive>();
    if (!loaded_zip->open(*vfs, "media/tracks/" + wn + "/bin.zip", nullptr)) loaded_zip.reset();
    std::lock_guard<std::mutex> lock(g_pvs_mu);
    if (g_vfs_cache.vfs == vfs && g_vfs_cache.world_name == wn && !g_vfs_cache.pvs_tried) {
      g_vfs_cache.pvs_tried = true;
      g_vfs_cache.pvs = std::move(loaded_pvs);
      g_vfs_cache.bin_zip = std::move(loaded_zip);
    }
    if (!g_vfs_cache.bin_zip || rec_id >= g_vfs_cache.pvs.textures.size()) return false;
    hex_id = g_vfs_cache.pvs.textures[rec_id].id;
    bin_zip = g_vfs_cache.bin_zip;
  }

  char name_bix[32], name_base[32], name_bin[32];
  std::snprintf(name_bix, sizeof(name_bix), "_0x%08x.bix", hex_id);
  std::snprintf(name_base, sizeof(name_base), "_0x%08x_b.bix", hex_id);
  std::snprintf(name_bin, sizeof(name_bin), "_0x%08x.bin", hex_id);

  fh1::WorldTexture wt{};
  bool ok = false;
  std::string member;
  std::vector<uint8_t> bytes;
  if (bin_zip->find_by_basename(name_bix, member) && bin_zip->read_member(member, bytes, nullptr) && !bytes.empty()) {
    std::vector<uint8_t> base_bytes;
    std::string bmem;
    if (bin_zip->find_by_basename(name_base, bmem)) (void)bin_zip->read_member(bmem, base_bytes, nullptr);
    ok = fh1::decode_bix(bytes, base_bytes, wt, nullptr);
  } else if (bin_zip->find_by_basename(name_bin, member) && bin_zip->read_member(member, bytes, nullptr) &&
             !bytes.empty()) {
    ok = fh1::decode_caff(bytes, wt, nullptr);
  }
  return ok && copy_wt_to_bake(wt, out);
}

bool decode_anim_zip_xds_vfs(const std::string& name, cars::bake::Texture& out) {
  std::shared_ptr<shift::vfs::StreamingZipArchive> anim_zip;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  bool need_load = false;
  {
    std::lock_guard<std::mutex> lock(g_pvs_mu);
    if (!g_vfs_cache.vfs) return false;
    if (g_vfs_cache.anim_zip_tried) {
      anim_zip = g_vfs_cache.anim_zip;
    } else {
      vfs = g_vfs_cache.vfs;
      need_load = true;
    }
  }
  if (need_load) {
    auto loaded_zip = std::make_shared<shift::vfs::StreamingZipArchive>();
    if (!loaded_zip->open(*vfs, "media/animatedobjects.zip", nullptr)) loaded_zip.reset();
    std::lock_guard<std::mutex> lock(g_pvs_mu);
    if (g_vfs_cache.vfs == vfs && !g_vfs_cache.anim_zip_tried) {
      g_vfs_cache.anim_zip_tried = true;
      g_vfs_cache.anim_zip = std::move(loaded_zip);
    }
    anim_zip = g_vfs_cache.anim_zip;
  }
  if (!anim_zip) return false;
  const size_t slash = name.find_last_of("/\\");
  std::string key = shift::core::lower_ascii(slash == std::string::npos ? name : name.substr(slash + 1u));
  if (!shift::core::iends_with_ascii(key, ".xds")) key += ".xds";
  std::string member;
  std::vector<uint8_t> bytes;
  if (anim_zip->find_by_basename(key, member) && anim_zip->read_member(member, bytes, nullptr)) {
    return decode_xds_to_rgba_bake(bytes, out);
  }
  if (anim_zip->read_member("Textures/" + key, bytes, nullptr)) return decode_xds_to_rgba_bake(bytes, out);
  return false;
}

std::shared_ptr<WorldPvsCacheEntry> get_world_pvs_cache(const std::filesystem::path& game_root) {
  const std::string rkey = shift::core::lower_ascii(game_root.generic_string());
  {
    std::lock_guard<std::mutex> lock(g_pvs_mu);
    if (const auto it = g_pvs_cache.find(rkey); it != g_pvs_cache.end()) return it->second;
  }
  auto entry = std::make_shared<WorldPvsCacheEntry>();
  const auto pvs_path =
      cars::mods::resolve(game_root / "media" / "tracks" / "colorado" / "Ribbon_00" / "Colorado_00.pvs");
  const auto bin_path = cars::mods::resolve(game_root / "media" / "tracks" / "colorado" / "bin.zip");
  std::vector<uint8_t> pvs_bytes;
  std::string err;
  if (shift::core::read_binary_file(pvs_path, pvs_bytes) && fh1::parse_object_table(pvs_bytes, entry->pvs, &err)) {
    entry->bin_zip = fh1::Archive::open_shared(bin_path, &err);
    entry->loaded = (entry->bin_zip != nullptr && !entry->pvs.textures.empty());
  }
  std::lock_guard<std::mutex> lock(g_pvs_mu);
  auto [it, _] = g_pvs_cache.emplace(rkey, std::move(entry));
  return it->second;
}

bool decode_world_pvs_texture(const std::filesystem::path& game_root, uint32_t rec_id, cars::bake::Texture& out) {
  if (decode_world_pvs_texture_vfs(rec_id, out)) return true;
  if (game_root.empty()) return false;
  const auto cache = get_world_pvs_cache(game_root);
  if (!cache || !cache->loaded || !cache->bin_zip || rec_id >= cache->pvs.textures.size()) return false;
  const uint32_t hex_id = cache->pvs.textures[rec_id].id;
  char name_bix[32], name_base[32], name_bin[32];
  std::snprintf(name_bix, sizeof(name_bix), "_0x%08x.bix", hex_id);
  std::snprintf(name_base, sizeof(name_base), "_0x%08x_b.bix", hex_id);
  std::snprintf(name_bin, sizeof(name_bin), "_0x%08x.bin", hex_id);

  fh1::WorldTexture wt{};
  bool ok = false;
  const auto idx = cache->bin_zip->base_name_index();
  if (const auto it = idx->by_name.find(name_bix); it != idx->by_name.end()) {
    const auto rd_bix = cache->bin_zip->read(*it->second);
    if (rd_bix.ok() && !rd_bix.data.empty()) {
      std::vector<uint8_t> base_bytes;
      if (const auto bit = idx->by_name.find(name_base); bit != idx->by_name.end()) {
        const auto rd_base = cache->bin_zip->read(*bit->second);
        if (rd_base.ok()) base_bytes = rd_base.data;
      }
      ok = fh1::decode_bix(rd_bix.data, base_bytes, wt, nullptr);
    }
  } else if (const auto it = idx->by_name.find(name_bin); it != idx->by_name.end()) {
    const auto rd_bin = cache->bin_zip->read(*it->second);
    if (rd_bin.ok() && !rd_bin.data.empty()) ok = fh1::decode_caff(rd_bin.data, wt, nullptr);
  }
  return ok && copy_wt_to_bake(wt, out);
}

bool decode_anim_zip_xds(const std::filesystem::path& game_root, const std::string& name, cars::bake::Texture& out) {
  if (decode_anim_zip_xds_vfs(name, out)) return true;
  if (game_root.empty()) return false;
  const auto zip_path = cars::mods::resolve(game_root / "media" / "animatedobjects.zip");
  std::error_code ec;
  std::string aerr;
  auto arc = std::filesystem::exists(zip_path, ec) ? fh1::Archive::open_shared(zip_path, &aerr) : nullptr;
  if (!arc) return false;
  const size_t slash = name.find_last_of("/\\");
  std::string key = shift::core::lower_ascii(slash == std::string::npos ? name : name.substr(slash + 1u));
  if (!shift::core::iends_with_ascii(key, ".xds")) key += ".xds";
  const auto bidx = arc->base_name_index();
  const auto bit = bidx->by_name.find(key);
  const auto rd = (bit != bidx->by_name.end()) ? arc->read(*bit->second) : arc->read("Textures/" + key);
  return rd.ok() && decode_xds_to_rgba_bake(rd.data, out);
}

}  // namespace

void set_vfs(const shift::vfs::VirtualFileSystem* vfs, std::string_view world_name) {
  std::lock_guard<std::mutex> lock(g_pvs_mu);
  const std::string wn = shift::core::lower_ascii(world_name);
  if (g_vfs_cache.vfs == vfs && g_vfs_cache.world_name == wn) return;
  g_vfs_cache = VfsPgeoCache{};
  g_vfs_cache.vfs = vfs;
  g_vfs_cache.world_name = wn;
  g_has_vfs.store(vfs != nullptr, std::memory_order_release);
}

bool has_vfs() {
  return g_has_vfs.load(std::memory_order_acquire);
}

std::string select_texture_key(const world::AnimatedPgeoInstance& inst, const world::AnimatedPgeoSubmesh& sm) {
  if (!inst.obj) return {};
  if (sm.tex_index >= 0 && static_cast<size_t>(sm.tex_index) < inst.obj->world_tex_ids.size()) {
    return std::string(kWorldPvsPrefix) + std::to_string(inst.obj->world_tex_ids[static_cast<size_t>(sm.tex_index)]);
  }
  if (sm.tex_index >= 0 && static_cast<size_t>(sm.tex_index) < inst.obj->textures.size()) {
    return inst.obj->textures[static_cast<size_t>(sm.tex_index)];
  }
  std::string fallback_tex;
  for (const auto& tn : inst.obj->textures) {
    const std::string lo = shift::core::lower_ascii(tn);
    if (lo.find("_diff") != std::string::npos || lo.find("balloon") != std::string::npos) return tn;
    if (fallback_tex.empty() && lo.find("_norm") == std::string::npos && lo.find("_nrm") == std::string::npos &&
        lo.find("_spec") == std::string::npos && lo.find("_emis") == std::string::npos) {
      fallback_tex = tn;
    }
  }
  if (!fallback_tex.empty()) return fallback_tex;
  return inst.obj->textures.empty() ? std::string{} : inst.obj->textures.front();
}

bool decode_texture(const std::filesystem::path& game_root, const std::string& key, cars::bake::Texture& out) {
  if (key.empty() || (game_root.empty() && !has_vfs())) return false;
  if (key.rfind(kWorldPvsPrefix, 0u) == 0u) {
    char* endp = nullptr;
    const unsigned long v = std::strtoul(key.c_str() + kWorldPvsPrefix.size(), &endp, 10);
    if (!endp || *endp != '\0') return false;
    return decode_world_pvs_texture(game_root, static_cast<uint32_t>(v), out);
  }
  return decode_anim_zip_xds(game_root, key, out);
}

}  // namespace carview::pgeo_tex_resolve
