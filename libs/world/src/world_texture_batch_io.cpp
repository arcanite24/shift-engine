// Snapshot-level deduplicated batched world texture I/O (.bix + _b.bix + .bin + .xds)
// followed by parallel CPU decode — collapses hundreds of random pread()s into sorted
// 4 MiB sequential windows on slow microSD / Android FUSE storage.
#include "world/world_backend.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "fh1data/worker_pool.h"
#include "world_backend_lod.h"

namespace world {
namespace {

bool is_placeholder_texture_id(uint32_t id) {
  return id == 0u || id == 0x00002CA5u || id == 0x00002CA6u || id == 0x00002CA7u || id == 0x00002CA9u;
}

enum class BatchTexKind : uint8_t { kFallback = 0, kBix = 1, kBin = 2, kXds = 3 };

struct ResolvedTexPlan {
  BatchTexKind kind = BatchTexKind::kFallback;
  size_t primary_slot = SIZE_MAX;
  size_t base_slot = SIZE_MAX;
};

bool decode_xds_to_world_tex(std::span<const uint8_t> xds_bytes, ft360::WorldTexture& out) {
  fh1::XdsBlocks blocks;
  if (!fh1::extract_xds_blocks(xds_bytes, blocks, nullptr)) return false;
  out.width = blocks.header.width;
  out.height = blocks.header.height;
  out.levels = blocks.header.levels;
  out.format.format = blocks.header.format;
  out.format.endian = blocks.header.endian;
  out.format.tiled = blocks.header.tiled;
  out.format.gamma = blocks.header.gamma;
  out.format.sign = blocks.header.sign;
  out.blocks = std::move(blocks);
  return out.width > 0 && out.height > 0 && !out.blocks.levels.empty();
}

bool resolve_zip_member(const shift::vfs::StreamingZipArchive& zip, std::string_view name, std::string& out_resolved) {
  if (name.empty()) return false;
  if (zip.has_member(name)) {
    out_resolved = shift::vfs::normalize_vpath(name);
    return true;
  }
  return zip.find_by_basename(name, out_resolved);
}

bool resolve_tex_member_in_zip(const shift::vfs::StreamingZipArchive& zip, const fh1::PvsObjectTable& pvs_table,
                               const std::unordered_map<uint32_t, std::string>& zip_tex_map, uint32_t tex_record_id,
                               std::string_view member_hint, std::string& out_resolved) {
  if (!member_hint.empty()) {
    if (member_hint.find("::") != std::string_view::npos || member_hint.rfind("__bundle", 0) == 0) return false;
    if (resolve_zip_member(zip, member_hint, out_resolved)) return true;
  }
  auto try_hex = [&](uint32_t hex_id) -> bool {
    if (hex_id == 0u || is_placeholder_texture_id(hex_id)) return false;
    if (const auto it = zip_tex_map.find(hex_id);
        it != zip_tex_map.end() && resolve_zip_member(zip, it->second, out_resolved)) {
      return true;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "_0x%08x.bix", hex_id);
    if (resolve_zip_member(zip, buf, out_resolved)) return true;
    std::snprintf(buf, sizeof(buf), "_0x%08x.bin", hex_id);
    return resolve_zip_member(zip, buf, out_resolved);
  };
  if (tex_record_id != 0u && try_hex(tex_record_id)) return true;
  if (tex_record_id < pvs_table.textures.size() && try_hex(pvs_table.textures[tex_record_id].id)) return true;
  return false;
}

}  // namespace

void IWorldBackend::read_world_textures_batched(std::span<const std::pair<uint32_t, std::string_view>> reqs,
                                                std::vector<ft360::WorldTexture>& out,
                                                std::vector<uint8_t>& out_ok) const {
  out.assign(reqs.size(), {});
  out_ok.assign(reqs.size(), 0u);
  if (reqs.empty()) return;
  fh1::parallel_for(reqs.size(), [&](size_t i) {
    if (read_world_texture(reqs[i].first, reqs[i].second, out[i], nullptr) && !out[i].blocks.levels.empty()) {
      out_ok[i] = 1u;
    }
  });
}

void CircuitTrackBackend::read_world_textures_batched(std::span<const std::pair<uint32_t, std::string_view>> reqs,
                                                      std::vector<ft360::WorldTexture>& out,
                                                      std::vector<uint8_t>& out_ok) const {
  IWorldBackend::read_world_textures_batched(reqs, out, out_ok);
}

void OpenWorldBackend::read_world_textures_batched(std::span<const std::pair<uint32_t, std::string_view>> reqs,
                                                   std::vector<ft360::WorldTexture>& out,
                                                   std::vector<uint8_t>& out_ok) const {
  out.assign(reqs.size(), {});
  out_ok.assign(reqs.size(), 0u);
  if (reqs.empty()) return;
  if (!bin_zip_ || !bin_zip_->is_open() || reqs.size() < 2u) {
    IWorldBackend::read_world_textures_batched(reqs, out, out_ok);
    return;
  }

  std::vector<std::string> unique_members;
  unique_members.reserve(reqs.size() * 2u);
  std::unordered_map<std::string, size_t> member_slot;
  member_slot.reserve(reqs.size() * 2u);
  auto intern = [&](std::string mem) -> size_t {
    if (const auto it = member_slot.find(mem); it != member_slot.end()) return it->second;
    const size_t idx = unique_members.size();
    member_slot.emplace(mem, idx);
    unique_members.push_back(std::move(mem));
    return idx;
  };

  std::vector<ResolvedTexPlan> plans(reqs.size());
  for (size_t i = 0u; i < reqs.size(); ++i) {
    std::string resolved;
    if (!resolve_tex_member_in_zip(*bin_zip_, pvs_table_, zip_tex_map_, reqs[i].first, reqs[i].second, resolved)) {
      continue;
    }
    if (resolved.ends_with(".bix")) {
      std::string header_mem = resolved;
      std::string base_mem;
      if (resolved.ends_with("_b.bix")) {
        base_mem = resolved;
        header_mem = resolved.substr(0, resolved.size() - 6u) + ".bix";
      } else {
        base_mem = resolved.substr(0, resolved.size() - 4u) + "_b.bix";
      }
      std::string hdr_res;
      if (!resolve_zip_member(*bin_zip_, header_mem, hdr_res)) continue;
      plans[i].kind = BatchTexKind::kBix;
      plans[i].primary_slot = intern(std::move(hdr_res));
      std::string base_res;
      if (resolve_zip_member(*bin_zip_, base_mem, base_res)) {
        plans[i].base_slot = intern(std::move(base_res));
      }
    } else if (resolved.ends_with(".bin")) {
      plans[i].kind = BatchTexKind::kBin;
      plans[i].primary_slot = intern(std::move(resolved));
    } else if (resolved.ends_with(".xds")) {
      plans[i].kind = BatchTexKind::kXds;
      plans[i].primary_slot = intern(std::move(resolved));
    }
  }

  std::vector<std::vector<uint8_t>> raw_bufs;
  std::vector<uint8_t> raw_ok;
  if (!unique_members.empty()) {
    std::vector<std::string_view> views;
    views.reserve(unique_members.size());
    for (const auto& m : unique_members) views.push_back(m);
    (void)bin_zip_->read_members_batched(views, raw_bufs, raw_ok, /*max_window_bytes=*/4u << 20,
                                         /*max_read_amplification=*/2.5);
  }

  fh1::parallel_for(reqs.size(), [&](size_t i) {
    const auto& pl = plans[i];
    if (pl.kind == BatchTexKind::kBix && pl.primary_slot < raw_ok.size() && raw_ok[pl.primary_slot]) {
      const std::span<const uint8_t> base_sp = (pl.base_slot < raw_ok.size() && raw_ok[pl.base_slot])
                                                   ? std::span<const uint8_t>(raw_bufs[pl.base_slot])
                                                   : std::span<const uint8_t>{};
      if (decode_bix_safe(raw_bufs[pl.primary_slot], base_sp, out[i], nullptr) && !out[i].blocks.levels.empty()) {
        out_ok[i] = 1u;
        return;
      }
    } else if (pl.kind == BatchTexKind::kBin && pl.primary_slot < raw_ok.size() && raw_ok[pl.primary_slot]) {
      if (fh1::decode_caff(raw_bufs[pl.primary_slot], out[i], nullptr) && !out[i].blocks.levels.empty()) {
        out_ok[i] = 1u;
        return;
      }
    } else if (pl.kind == BatchTexKind::kXds && pl.primary_slot < raw_ok.size() && raw_ok[pl.primary_slot]) {
      if (decode_xds_to_world_tex(raw_bufs[pl.primary_slot], out[i])) {
        out_ok[i] = 1u;
        return;
      }
    }
    if (read_world_texture(reqs[i].first, reqs[i].second, out[i], nullptr) && !out[i].blocks.levels.empty()) {
      out_ok[i] = 1u;
    }
  });
}

}  // namespace world
