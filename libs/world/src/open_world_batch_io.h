// Coalesced batch prefetch helpers for OpenWorldStreamCache (.fiz, .pvsz, .pgeo).
// Turns hundreds of random per-member pread() syscalls into sorted sequential windows
// followed by parallel CPU parsing — critical for microSD / Android FUSE storage.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "fh1data/bytes.h"
#include "fh1data/worker_pool.h"
#include "shift/vfs/vfs.h"

namespace world::batch_io {

inline void read_u32_vec(fh1::BeReader& r, std::vector<uint32_t>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining() / 4u) throw fh1::FormatError("u32 section overflow");
  dst.resize(n);
  for (uint32_t& v : dst) v = r.u32();
}

inline void read_u16_vec(fh1::BeReader& r, std::vector<uint16_t>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining() / 2u) throw fh1::FormatError("u16 section overflow");
  dst.resize(n);
  for (uint16_t& v : dst) v = r.u16();
}

inline void read_u8_vec(fh1::BeReader& r, std::vector<uint8_t>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining()) throw fh1::FormatError("u8 section overflow");
  const auto sp = r.raw(n);
  dst.assign(sp.begin(), sp.end());
}

inline void read_ext_vec(fh1::BeReader& r, std::vector<fh1data::PvszExternalRef>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining() / 16u) throw fh1::FormatError("ext section overflow");
  dst.resize(n);
  for (auto& ref : dst) {
    ref.resource_id = r.u32();
    ref.param = r.u32();
    ref.type = r.u32();
    ref.filename_map_index = r.u32();
  }
}

template <typename CacheT, typename RecordT>
void prefetch_missing_fiz_batch(const shift::vfs::StreamingZipArchive& bin_zip, std::span<const RecordT> records,
                                CacheT& fiz_cache, std::atomic<uint64_t>& fiz_misses) {
  std::vector<uint32_t> miss_ids;
  std::vector<std::string> miss_names;
  miss_ids.reserve(records.size());
  miss_names.reserve(records.size());
  std::shared_ptr<const ft360::FizTile> probe;
  for (const auto& rec : records) {
    if (fiz_cache.try_get(rec.tile, probe)) continue;
    const std::string direct = std::to_string(rec.tile) + ".fiz";
    std::string resolved;
    if (bin_zip.has_member(direct)) {
      resolved = direct;
    } else if (!bin_zip.find_by_basename(direct, resolved)) {
      fiz_misses.fetch_add(1u, std::memory_order_relaxed);
      fiz_cache.put(rec.tile, nullptr);
      continue;
    }
    miss_ids.push_back(rec.tile);
    miss_names.push_back(std::move(resolved));
  }
  if (miss_names.size() < 2u) return;

  std::vector<std::string_view> views;
  views.reserve(miss_names.size());
  for (const auto& s : miss_names) views.push_back(s);
  std::vector<std::vector<uint8_t>> bufs;
  std::vector<uint8_t> ok;
  bin_zip.read_members_batched(views, bufs, ok, 4u << 20, 2.5);

  std::vector<std::shared_ptr<const ft360::FizTile>> parsed(miss_ids.size());
  fh1::parallel_for(miss_ids.size(), [&](size_t i) {
    if (!ok[i] || bufs[i].empty()) return;
    auto ft = std::make_shared<ft360::FizTile>();
    if (fh1::parse_fiz(bufs[i], *ft, nullptr)) parsed[i] = std::move(ft);
  });
  for (size_t i = 0; i < miss_ids.size(); ++i) {
    fiz_misses.fetch_add(1u, std::memory_order_relaxed);
    fiz_cache.put(miss_ids[i], std::move(parsed[i]));
  }
}

template <typename CacheT, typename EntryT, typename ParseFn>
void prefetch_missing_named_batch(const shift::vfs::StreamingZipArchive& bin_zip,
                                  const std::vector<std::string>& candidate_members, CacheT& cache,
                                  std::atomic<uint64_t>& misses, ParseFn&& parse_fn) {
  std::vector<std::string> miss_names;
  std::unordered_set<std::string> seen;
  miss_names.reserve(candidate_members.size());
  std::shared_ptr<const EntryT> probe;
  for (const auto& mem : candidate_members) {
    if (mem.empty() || !seen.insert(mem).second) continue;
    if (cache.try_get(mem, probe)) continue;
    miss_names.push_back(mem);
  }
  if (miss_names.size() < 2u) return;

  std::vector<std::string_view> views;
  views.reserve(miss_names.size());
  for (const auto& s : miss_names) views.push_back(s);
  std::vector<std::vector<uint8_t>> bufs;
  std::vector<uint8_t> ok;
  bin_zip.read_members_batched(views, bufs, ok, 4u << 20, 2.5);

  std::vector<std::shared_ptr<const EntryT>> parsed(miss_names.size());
  fh1::parallel_for(miss_names.size(), [&](size_t i) {
    auto entry = std::make_shared<EntryT>();
    if (ok[i] && !bufs[i].empty()) parse_fn(bufs[i], *entry);
    parsed[i] = std::move(entry);
  });
  for (size_t i = 0; i < miss_names.size(); ++i) {
    misses.fetch_add(1u, std::memory_order_relaxed);
    cache.put(miss_names[i], std::move(parsed[i]));
  }
}

template <typename ZoneRingT, typename PvszCacheT, typename PgeoCacheT, typename PvszEntryT, typename PgeoEntryT,
          typename GetPvszFn, typename ParsePvszFn>
std::vector<std::pair<ZoneRingT, std::string>> prefetch_hex_pvs_and_pgeo(
    const shift::vfs::StreamingZipArchive& bin_zip, const std::vector<ZoneRingT>& zones,
    const ft360::PvszLookup& pvsz_lookup, const ft360::FilenameMap& filename_map, bool has_pvs_objects,
    PvszCacheT& pvsz_cache, std::atomic<uint64_t>& pvsz_misses, PgeoCacheT& pgeo_cache,
    std::atomic<uint64_t>& pgeo_misses, GetPvszFn&& get_pvsz, ParsePvszFn&& parse_pvsz) {
  std::vector<std::pair<ZoneRingT, std::string>> resolved_zones;
  resolved_zones.reserve(zones.size());
  std::vector<std::string> pvsz_cands;
  pvsz_cands.reserve(zones.size());
  for (const auto& rz : zones) {
    std::string pvsz_name = (!pvsz_lookup.empty() && !filename_map.empty())
                                ? pvsz_lookup.zone_filename(static_cast<uint32_t>(rz.zid), filename_map)
                                : std::string();
    if (pvsz_name.empty()) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "__r00z%05u.pvsz", static_cast<unsigned>(rz.zid));
      pvsz_name = buf;
    }
    std::string resolved;
    if (!bin_zip.find_by_basename(pvsz_name, resolved)) continue;
    pvsz_cands.push_back(resolved);
    resolved_zones.emplace_back(rz, std::move(resolved));
  }
  prefetch_missing_named_batch<PvszCacheT, PvszEntryT>(bin_zip, pvsz_cands, pvsz_cache, pvsz_misses, parse_pvsz);
  if (!filename_map.empty() && has_pvs_objects) {
    std::vector<std::string> pgeo_cands;
    auto collect_refs = [&](const auto& refs) {
      for (const auto& ext : refs) {
        if (ext.type != 2u && ext.type != 9u) continue;
        const std::string_view pgeo_name = filename_map.at(ext.filename_map_index);
        std::string pgeo_mem;
        if (!pgeo_name.empty() && bin_zip.find_by_basename(pgeo_name, pgeo_mem))
          pgeo_cands.push_back(std::move(pgeo_mem));
      }
    };
    for (const auto& [rz, resolved] : resolved_zones) {
      auto cz = get_pvsz(resolved);
      if (!cz || !cz->valid || cz->is_legacy) continue;
      collect_refs(cz->zone.primary_external_refs);
      if (rz.ring <= 5u) collect_refs(cz->zone.secondary_external_refs);
    }
    prefetch_missing_named_batch<PgeoCacheT, PgeoEntryT>(bin_zip, pgeo_cands, pgeo_cache, pgeo_misses,
                                                         [](const std::vector<uint8_t>& bytes, PgeoEntryT& entry) {
                                                           if (fh1::parse_pgeo_any(bytes, entry.tile, nullptr))
                                                             entry.valid = true;
                                                         });
  }
  return resolved_zones;
}

}  // namespace world::batch_io
