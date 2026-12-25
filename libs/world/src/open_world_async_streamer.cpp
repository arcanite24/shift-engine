#include "world/open_world_async_streamer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <list>
#include <mutex>
#include <type_traits>
#include <unordered_set>

#include "fh1data/bytes.h"
#include "fh1data/worker_pool.h"
#include "fh2_pgeo_billboards.h"
#include "pgeo_anim_bridge.h"
#include "shift/vfs/range_read_probe.h"
#include "world/collision_trace.h"
#include "world/streaming_policy.h"
#include "world_backend_lod.h"
#include "world_collision_filter.h"

namespace world {
namespace {

template <typename Key, typename ValuePtr>
class BoundedLruCache {
 public:
  BoundedLruCache(size_t max_entries, size_t max_bytes = 0u) : max_entries_(max_entries), max_bytes_(max_bytes) {}

  void clear() {
    std::lock_guard<std::mutex> lock(mu_);
    order_.clear();
    map_.clear();
    total_bytes_ = 0u;
  }

  bool try_get(const Key& key, ValuePtr& out) {
    std::lock_guard<std::mutex> lock(mu_);
    auto it = map_.find(key);
    if (it == map_.end()) return false;
    order_.splice(order_.begin(), order_, it->second);
    out = it->second->value;
    return true;
  }

  void put(const Key& key, ValuePtr value, size_t approx_bytes = 0u) {
    std::lock_guard<std::mutex> lock(mu_);
    auto it = map_.find(key);
    if (it != map_.end()) {
      total_bytes_ -= it->second->bytes;
      it->second->value = std::move(value);
      it->second->bytes = approx_bytes;
      total_bytes_ += approx_bytes;
      order_.splice(order_.begin(), order_, it->second);
    } else {
      order_.push_front(Node{key, std::move(value), approx_bytes});
      map_[key] = order_.begin();
      total_bytes_ += approx_bytes;
    }
    evict_locked();
  }

 private:
  struct Node {
    Key key;
    ValuePtr value;
    size_t bytes = 0u;
  };

  void evict_locked() {
    while (order_.size() > max_entries_ || (max_bytes_ > 0u && total_bytes_ > max_bytes_ && order_.size() > 1u)) {
      const auto& tail = order_.back();
      if constexpr (std::is_same_v<ValuePtr, std::shared_ptr<const ft360::FizTile>>)
        collision_trace::cache_evict(tail.key);
      total_bytes_ -= tail.bytes;
      map_.erase(tail.key);
      order_.pop_back();
    }
  }

  size_t max_entries_ = 64u;
  size_t max_bytes_ = 0u;
  size_t total_bytes_ = 0u;
  std::mutex mu_;
  std::list<Node> order_;
  std::unordered_map<Key, typename std::list<Node>::iterator> map_;
};

struct CachedPvszData {
  fh1data::PvszZone zone;
  bool has_placements = false;
  // Un-truncated 16-bit route IDs parallel to zone.placements (empty when !has_extra or no routes).
  std::vector<std::vector<uint16_t>> placement_routes_u16;
  bool is_legacy = false;
  fh1::PvszZone legacy_zone;
  bool valid = false;
};

struct CachedPgeoData {
  fh1::PgeoTile tile;
  bool valid = false;
};

void read_u32_vec(fh1::BeReader& r, std::vector<uint32_t>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining() / 4u) throw fh1::FormatError("u32 section overflow");
  dst.resize(n);
  for (uint32_t& v : dst) v = r.u32();
}

void read_u16_vec(fh1::BeReader& r, std::vector<uint16_t>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining() / 2u) throw fh1::FormatError("u16 section overflow");
  dst.resize(n);
  for (uint16_t& v : dst) v = r.u16();
}

void read_u8_vec(fh1::BeReader& r, std::vector<uint8_t>& dst) {
  const uint32_t n = r.u32();
  if (n > r.remaining()) throw fh1::FormatError("u8 section overflow");
  const auto sp = r.raw(n);
  dst.assign(sp.begin(), sp.end());
}

void read_ext_vec(fh1::BeReader& r, std::vector<fh1data::PvszExternalRef>& dst) {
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

bool decode_pvsz_section11(std::span<const uint8_t> data, size_t sec11_start, size_t expected_count,
                           size_t route_elem_bytes, std::vector<fh1data::PvszPlacement>& out_pls,
                           std::vector<std::vector<uint16_t>>& out_routes_u16) {
  try {
    fh1::BeReader r(data, sec11_start);
    const uint32_t n11 = r.u32();
    if (n11 != expected_count || n11 > r.remaining() / 53u) return false;
    std::vector<fh1data::PvszPlacement> pls(n11);
    std::vector<std::vector<uint16_t>> routes_u16(n11);
    for (uint32_t i = 0; i < n11; ++i) {
      auto& p = pls[i];
      for (int k = 0; k < 3; ++k) p.raw_distances[size_t(k)] = r.u16();
      p.distances = fh1data::resolve_pvsz_distances(p.raw_distances);
      for (int k = 0; k < 3; ++k) p.position[size_t(k)] = r.f32();
      for (int k = 0; k < 9; ++k) {
        p.raw_rotation[size_t(k)] = r.u16();
        p.rotation[size_t(k)] = fh1data::d3d_float16_to_float(p.raw_rotation[size_t(k)]);
      }
      for (int k = 0; k < 4; ++k) p.instance_param[size_t(k)] = r.f32();
      const uint8_t flag = r.u8();
      if (flag > 1u) return false;
      p.has_extra = (flag == 1u);
      if (!p.has_extra) continue;
      p.link_id = r.i32();
      const uint8_t route_count = r.u8();
      if (size_t(route_count) * route_elem_bytes + 32u > r.remaining()) return false;
      p.routes.reserve(route_count);
      routes_u16[i].reserve(route_count);
      for (uint8_t ri = 0; ri < route_count; ++ri) {
        const uint32_t rid = (route_elem_bytes == 2u) ? uint32_t(r.u16()) : r.u32();
        p.routes.push_back(static_cast<uint8_t>(std::min<uint32_t>(rid, 255u)));
        routes_u16[i].push_back(static_cast<uint16_t>(std::min<uint32_t>(rid, 65535u)));
      }
      const auto nb = r.raw(32);
      size_t nlen = 32;
      while (nlen > 0 && nb[nlen - 1] == 0) --nlen;
      p.gameplay_id.assign(reinterpret_cast<const char*>(nb.data()), nlen);
    }
    if (r.remaining() != 0u) return false;
    out_pls = std::move(pls);
    out_routes_u16 = std::move(routes_u16);
    return true;
  } catch (...) {
    return false;
  }
}

bool parse_pvsz_zone_flexible(std::span<const uint8_t> data, fh1data::PvszZone& out, bool& out_has_placements,
                              std::vector<std::vector<uint16_t>>& out_routes_u16) {
  out_has_placements = false;
  out_routes_u16.clear();
  if (fh1data::PvszZone::parse(data, out, nullptr)) {
    out_has_placements = (out.placements.size() == out.raw_object_ids.size());
    out_routes_u16.resize(out.placements.size());
    for (size_t i = 0; i < out.placements.size(); ++i) {
      out_routes_u16[i].assign(out.placements[i].routes.begin(), out.placements[i].routes.end());
    }
    return true;
  }

  out = fh1data::PvszZone{};
  size_t sec11_start = 0;
  try {
    fh1::BeReader r(data, 0);
    read_u32_vec(r, out.raw_object_ids);
    read_u16_vec(r, out.secondary_model_ids);
    read_ext_vec(r, out.secondary_external_refs);
    read_u32_vec(r, out.secondary_texture_ids);
    read_u8_vec(r, out.secondary_texture_flags);
    read_u16_vec(r, out.primary_model_ids);
    read_u32_vec(r, out.primary_texture_ids);
    read_u8_vec(r, out.primary_texture_flags);
    read_ext_vec(r, out.primary_external_refs);
    read_u8_vec(r, out.reflection_visible);
    sec11_start = r.at();
  } catch (...) {
    out = fh1data::PvszZone{};
    return false;
  }

  const size_t n1 = out.raw_object_ids.size();
  for (size_t route_elem_bytes : {size_t(2), size_t(4)}) {
    if (decode_pvsz_section11(data, sec11_start, n1, route_elem_bytes, out.placements, out_routes_u16)) {
      out_has_placements = true;
      return true;
    }
  }
  return !out.primary_model_ids.empty() || !out.secondary_model_ids.empty() || !out.primary_external_refs.empty() ||
         !out.secondary_external_refs.empty();
}

template <typename RouteElem>
bool route_list_visible(const std::vector<RouteElem>& routes, bool has_routes, int active_route) {
  if (active_route < 0 || !has_routes || routes.empty()) return true;
  for (RouteElem ext_route : routes) {
    if (int(ext_route) == active_route) return true;
  }
  return false;
}

void process_pvsz_modern_objects(const CachedPvszData& cz, uint8_t ring, bool allow_world, bool allow_props,
                                 const ft360::PvsObjectTable& pvs_table, const std::array<double, 3>& focus_game,
                                 double focus_x, double focus_z, double prop_rad, int active_route, double pvs_safety_m,
                                 const std::vector<uint32_t>* hidden_oids, PvszStreamWork& pvs_work) {
  const auto& z = cz.zone;
  if (allow_world) {
    for (uint16_t mid : z.primary_model_ids) {
      if (mid > 0u && pvs_work.seen_zone_primary.insert(mid).second) pvs_work.zone_primary_mids.push_back(mid);
    }
    if (ring == 0u) {
      for (uint16_t mid : z.secondary_model_ids) {
        if (mid > 0u && pvs_work.seen_zone_secondary.insert(mid).second) pvs_work.zone_secondary_mids.push_back(mid);
      }
    }
  }
  if (pvs_table.objects.empty()) return;

  const bool have_pl = cz.has_placements && (z.placements.size() == z.raw_object_ids.size());
  for (size_t oi = 0; oi < z.raw_object_ids.size(); ++oi) {
    const uint32_t oid = fh1data::PvszZone::object_id(z.raw_object_ids[oi]);
    if (oid >= pvs_table.objects.size()) continue;
    const uint32_t mid = pvs_table.objects[oid].member;
    if (mid == 0u && !pvs_table.model_lists_zero_based) continue;
    if (!have_pl) {
      if (allow_world && pvs_object_allows_main_view(pvs_table.objects[oid])) {
        pvs_work.pvs_accepted.insert(mid);
        pvs_work.add_primary(mid);
      }
      continue;
    }
    const auto& pl_rec = z.placements[oi];
    if (is_hidden_gameplay_placement(pl_rec)) continue;
    if (OpenWorldStreamCache::is_oid_hidden(hidden_oids, oid)) continue;
    const bool visible_route = (oi < cz.placement_routes_u16.size())
                                   ? route_list_visible(cz.placement_routes_u16[oi], pl_rec.has_extra, active_route)
                                   : route_list_visible(pl_rec.routes, pl_rec.has_extra, active_route);
    if (!visible_route) continue;
    if (!pvs_placement_visible_main(pvs_table, oid, pl_rec, focus_game, pvs_safety_m)) {
      if (allow_world) pvs_work.pvs_rejected.insert(mid);
      continue;
    }
    const PvsLodSpec lod_spec = build_pvs_lod_spec(pvs_table, oid, pl_rec);
    if (pl_rec.is_world_space()) {
      if (!allow_world) continue;
      pvs_work.pvs_accepted.insert(mid);
      pvs_work.add_primary(mid);
      pvs_work.record_world_lod_spec(mid, lod_spec, ring == 0u);
    } else if (allow_props) {
      pvs_work.placed_dedup.try_add(pvs_table, mid, oid, double(pl_rec.position[0]), double(pl_rec.position[1]),
                                    double(pl_rec.position[2]), focus_x, focus_z, prop_rad,
                                    pvsz_placement_to_file_placement(pl_rec), pvs_work.placed_items, lod_spec);
    }
  }
}

void process_pvsz_legacy_objects(const fh1::PvszZone& old_z, bool allow_props, const ft360::PvsObjectTable& pvs_table,
                                 const std::array<double, 3>& focus_game, double focus_x, double focus_z,
                                 double prop_rad, const std::vector<uint32_t>* hidden_oids, PvszStreamWork& pvs_work) {
  if (pvs_table.objects.empty()) return;
  const bool have_rec = (old_z.records.size() == old_z.ids.size());
  for (size_t oi = 0; oi < old_z.ids.size(); ++oi) {
    const uint32_t oid = fh1::pvsz_object_id(old_z.ids[oi]);
    if (oid >= pvs_table.objects.size() || !pvs_object_allows_main_view(pvs_table.objects[oid]) ||
        OpenWorldStreamCache::is_oid_hidden(hidden_oids, oid))
      continue;
    const uint32_t mid = pvs_table.objects[oid].member;
    if (mid == 0u) continue;
    if (!have_rec) {
      pvs_work.add_primary(mid);
      continue;
    }
    const auto& rec = old_z.records[oi];
    if (!pvs_legacy_record_visible_main(pvs_table, oid, rec, focus_game)) continue;
    if (rec.position[0] == 0.0f && rec.position[1] == 0.0f && rec.position[2] == 0.0f) {
      pvs_work.add_primary(mid);
    } else if (allow_props && fh1::pvsz_record_rigid(rec)) {
      pvs_work.placed_dedup.try_add(pvs_table, mid, oid, double(rec.position[0]), double(rec.position[1]),
                                    double(rec.position[2]), focus_x, focus_z, prop_rad, fh1::pvsz_placement(rec),
                                    pvs_work.placed_items);
    }
  }
}

void collect_pgeo_tile_instances(const fh1::PgeoTile& tile, const ft360::PvsObjectTable& pvs_table, double focus_x,
                                 double focus_z, double prop_rad, int active_route,
                                 const std::vector<uint32_t>* /*hidden_oids*/, PgeoBillboardCollector& bb,
                                 PvszStreamWork& pvs_work, const ResolvePgeoNameFn& resolve_pgeo_name,
                                 StreamedPgeoExtras& extras) {
  const bool visible_route = !tile.routes_u16.empty()
                                 ? route_list_visible(tile.routes_u16, tile.has_routes, active_route)
                                 : route_list_visible(tile.routes, tile.has_routes, active_route);
  if (!visible_route) return;
  if (tile.kind == 2u) {
    bb.append_tile(tile, pvs_table, focus_x, focus_z, 900.0);
    return;
  }
  if (tile.kind != 7u) {
    collect_pgeo_extra_tile(tile, focus_x, focus_z, prop_rad, resolve_pgeo_name, extras);
    return;
  }
  const double min_x = std::min(double(tile.box_min[0]), double(tile.box_max[0]));
  const double max_x = std::max(double(tile.box_min[0]), double(tile.box_max[0]));
  const double min_z = std::min(double(tile.box_min[2]), double(tile.box_max[2]));
  const double max_z = std::max(double(tile.box_min[2]), double(tile.box_max[2]));
  const double dx = std::max({0.0, min_x - focus_x, focus_x - max_x});
  const double dz = std::max({0.0, min_z - focus_z, focus_z - max_z});
  const double td2 = dx * dx + dz * dz;
  if (td2 <= 2600.0 * 2600.0) bb.append_tile(tile, pvs_table, focus_x, focus_z, 2600.0);
  if (td2 > prop_rad * prop_rad) return;
  for (const auto& grp : tile.groups) {
    if (grp.model_record >= tile.models.size() || grp.instances.empty()) continue;
    const auto& mr = tile.models[grp.model_record];
    const auto* lod_ids = !mr.ids[0].empty() ? &mr.ids[0] : (!mr.ids[1].empty() ? &mr.ids[1] : &mr.ids[2]);
    if (lod_ids->empty()) continue;
    for (const auto& inst : grp.instances) {
      const fh1::Placement pl = fh1::pgeo_placement(inst);
      for (uint32_t oid : *lod_ids) {
        if (oid >= pvs_table.objects.size() || !pvs_object_allows_main_view(pvs_table.objects[oid])) continue;
        // Kind-7 .pgeo prototypes are hidden in static PVS (CPVSManager w0 & 1); keep ungrouped trees visible.
        const size_t n0 = pvs_work.placed_items.size();
        pvs_work.placed_dedup.try_add(pvs_table, pvs_table.objects[oid].member, oid, double(inst.translation[0]),
                                      double(inst.translation[1]), double(inst.translation[2]), focus_x, focus_z,
                                      prop_rad, pl, pvs_work.placed_items);
        if (!tile.has_routes && pvs_work.placed_items.size() > n0) pvs_work.placed_items.back().oid = 0xFFFFFFFFu;
      }
    }
  }
}

}  // namespace

struct OpenWorldStreamCache::Impl {
  StreamingPolicy policy = detect_streaming_policy();
  BoundedLruCache<std::string, std::shared_ptr<const CachedRmbData>> rmb_cache{policy.rmb_cache_entries,
                                                                               policy.rmb_cache_bytes};
  BoundedLruCache<std::string, std::shared_ptr<const CachedPvszData>> pvsz_cache{policy.pvsz_cache_entries};
  BoundedLruCache<std::string, std::shared_ptr<const CachedPgeoData>> pgeo_cache{policy.pgeo_cache_entries};
  BoundedLruCache<uint32_t, std::shared_ptr<const ft360::FizTile>> fiz_cache{policy.fiz_cache_entries};

  CollisionSurfaceTable surfaces;
  std::unordered_set<uint32_t> occupied_cells;
  std::atomic<int> active_route{0};
  std::atomic<float> floor_y{0.0f};
  mutable std::mutex hidden_oids_mutex;
  std::shared_ptr<const std::vector<uint32_t>> hidden_oids;

  std::atomic<uint64_t> rmb_hits{0};
  std::atomic<uint64_t> rmb_misses{0};
  std::atomic<uint64_t> pvsz_hits{0};
  std::atomic<uint64_t> pvsz_misses{0};
  std::atomic<uint64_t> pgeo_hits{0};
  std::atomic<uint64_t> pgeo_misses{0};
  std::atomic<uint64_t> fiz_hits{0};
  std::atomic<uint64_t> fiz_misses{0};

  std::shared_ptr<const ft360::FizTile> get_or_load_fiz(const shift::vfs::StreamingZipArchive& bin_zip,
                                                        uint32_t tile_id) {
    std::shared_ptr<const ft360::FizTile> cached;
    if (fiz_cache.try_get(tile_id, cached)) {
      fiz_hits.fetch_add(1u, std::memory_order_relaxed);
      return cached;
    }
    fiz_misses.fetch_add(1u, std::memory_order_relaxed);
    const std::string fiz_name = std::to_string(tile_id) + ".fiz";
    std::string resolved;
    std::vector<uint8_t> bytes;
    if (!bin_zip.read_member(fiz_name, bytes, nullptr)) {
      if (!bin_zip.find_by_basename(fiz_name, resolved) || !bin_zip.read_member(resolved, bytes, nullptr)) {
        fiz_cache.put(tile_id, nullptr);
        return nullptr;
      }
    }
    auto ft = std::make_shared<ft360::FizTile>();
    if (!fh1::parse_fiz(bytes, *ft, nullptr)) {
      fiz_cache.put(tile_id, nullptr);
      return nullptr;
    }
    fiz_cache.put(tile_id, ft);
    return ft;
  }

  std::shared_ptr<const CachedPvszData> get_or_load_pvsz(const shift::vfs::StreamingZipArchive& bin_zip,
                                                         const std::string& resolved_member) {
    std::shared_ptr<const CachedPvszData> cached;
    if (pvsz_cache.try_get(resolved_member, cached)) {
      pvsz_hits.fetch_add(1u, std::memory_order_relaxed);
      return cached;
    }
    pvsz_misses.fetch_add(1u, std::memory_order_relaxed);
    auto entry = std::make_shared<CachedPvszData>();
    std::vector<uint8_t> bytes;
    if (bin_zip.read_member(resolved_member, bytes, nullptr)) {
      if (parse_pvsz_zone_flexible(bytes, entry->zone, entry->has_placements, entry->placement_routes_u16)) {
        entry->valid = true;
      } else if (fh1::parse_pvsz(bytes, entry->legacy_zone, nullptr)) {
        entry->is_legacy = true;
        entry->valid = true;
      }
    }
    pvsz_cache.put(resolved_member, entry);
    return entry;
  }

  std::shared_ptr<const CachedPgeoData> get_or_load_pgeo(const shift::vfs::StreamingZipArchive& bin_zip,
                                                         const std::string& pgeo_member) {
    std::shared_ptr<const CachedPgeoData> cached;
    if (pgeo_cache.try_get(pgeo_member, cached)) {
      pgeo_hits.fetch_add(1u, std::memory_order_relaxed);
      return cached;
    }
    pgeo_misses.fetch_add(1u, std::memory_order_relaxed);
    auto entry = std::make_shared<CachedPgeoData>();
    std::vector<uint8_t> bytes;
    if (bin_zip.read_member(pgeo_member, bytes, nullptr) && fh1::parse_pgeo_any(bytes, entry->tile, nullptr)) {
      entry->valid = true;
    }
    pgeo_cache.put(pgeo_member, entry);
    return entry;
  }
};

OpenWorldStreamCache::OpenWorldStreamCache() : impl_(std::make_unique<Impl>()) {}
OpenWorldStreamCache::~OpenWorldStreamCache() = default;

void OpenWorldStreamCache::clear() {
  impl_->rmb_cache.clear();
  impl_->pvsz_cache.clear();
  impl_->pgeo_cache.clear();
  impl_->fiz_cache.clear();
  impl_->surfaces.clear();
  impl_->occupied_cells.clear();
  impl_->active_route.store(0, std::memory_order_relaxed);
  impl_->floor_y.store(0.0f, std::memory_order_relaxed);
  {
    std::lock_guard<std::mutex> lock(impl_->hidden_oids_mutex);
    impl_->hidden_oids.reset();
  }
  for (auto* c : {&impl_->rmb_hits, &impl_->rmb_misses, &impl_->pvsz_hits, &impl_->pvsz_misses, &impl_->pgeo_hits,
                  &impl_->pgeo_misses, &impl_->fiz_hits, &impl_->fiz_misses}) {
    c->store(0, std::memory_order_relaxed);
  }
}

void OpenWorldStreamCache::load_surfaces(const shift::vfs::VirtualFileSystem& vfs) {
  (void)impl_->surfaces.load_from_vfs(vfs);
}

void OpenWorldStreamCache::set_occupied_cells(const ft360::ColIndex& col_index) {
  impl_->occupied_cells.clear();
  impl_->occupied_cells.reserve(col_index.records.size());
  for (const auto& rec : col_index.records) impl_->occupied_cells.insert(rec.cell);
}

void OpenWorldStreamCache::set_active_route(int route) {
  impl_->active_route.store(route, std::memory_order_release);
}
int OpenWorldStreamCache::active_route() const {
  return impl_->active_route.load(std::memory_order_acquire);
}
void OpenWorldStreamCache::set_guest_hidden_oids(std::shared_ptr<const std::vector<uint32_t>> sorted_oids) {
  std::lock_guard<std::mutex> lock(impl_->hidden_oids_mutex);
  impl_->hidden_oids = std::move(sorted_oids);
}
bool OpenWorldStreamCache::is_oid_hidden(const std::vector<uint32_t>* sorted_oids, uint32_t oid) {
  return sorted_oids && !sorted_oids->empty() && std::binary_search(sorted_oids->begin(), sorted_oids->end(), oid);
}
void OpenWorldBackend::set_guest_hidden_oids(std::shared_ptr<const std::vector<uint32_t>> sorted_oids) {
  if (stream_cache_) stream_cache_->set_guest_hidden_oids(std::move(sorted_oids));
}
void OpenWorldStreamCache::set_floor_y(float y) {
  impl_->floor_y.store(y, std::memory_order_relaxed);
}
float OpenWorldStreamCache::floor_y() const {
  return impl_->floor_y.load(std::memory_order_relaxed);
}

OpenWorldCacheStats OpenWorldStreamCache::stats() const {
  return OpenWorldCacheStats{
      impl_->rmb_hits.load(std::memory_order_relaxed),  impl_->rmb_misses.load(std::memory_order_relaxed),
      impl_->pvsz_hits.load(std::memory_order_relaxed), impl_->pvsz_misses.load(std::memory_order_relaxed),
      impl_->pgeo_hits.load(std::memory_order_relaxed), impl_->pgeo_misses.load(std::memory_order_relaxed),
      impl_->fiz_hits.load(std::memory_order_relaxed),  impl_->fiz_misses.load(std::memory_order_relaxed),
  };
}

bool OpenWorldStreamCache::gather_collision_window(const shift::vfs::StreamingZipArchive& bin_zip,
                                                   const ft360::ColIndex& col_index, double focus_x, double focus_z,
                                                   double radius_m, int active_route,
                                                   std::vector<LoadedFizTile>& out_tiles,
                                                   std::shared_ptr<drive::MeshGround>& out_ground,
                                                   std::vector<WorldTriangle>& out_scenery, size_t max_tiles) const {
  out_tiles.clear();
  out_ground.reset();
  out_scenery.clear();
  if (!bin_zip.is_open() || col_index.width == 0u) return false;

  const double x0 = double(col_index.x0);
  const double z0 = double(col_index.z0);
  const double cs = double(col_index.cell_size);
  const double rad2 = radius_m * radius_m;

  struct CandTile {
    double dist2;
    ft360::ColRecord record;
  };
  std::vector<CandTile> cands;
  cands.reserve(160);
  for (const auto& rec : col_index.records) {
    const uint32_t ci = rec.cell % col_index.width;
    const uint32_t cj = rec.cell / col_index.width;
    const double cx = x0 + (double(ci) + 0.5) * cs;
    const double cz = z0 + (double(cj) + 0.5) * cs;
    const double dx = cx - focus_x;
    const double dz = cz - focus_z;
    const double d2 = dx * dx + dz * dz;
    if (d2 <= rad2) cands.push_back({d2, rec});
  }
  std::sort(cands.begin(), cands.end(), [](const CandTile& a, const CandTile& b) { return a.dist2 < b.dist2; });
  std::vector<ft360::ColRecord> records;
  records.reserve(cands.size());
  for (const auto& c : cands) records.push_back(c.record);
  const auto id = collision_trace::select_tiles(records, active_route, max_tiles, focus_x, focus_z, radius_m);
  return build_collision_tiles(bin_zip, col_index, records, active_route, max_tiles, out_tiles, out_ground,
                               &out_scenery, id);
}

bool OpenWorldStreamCache::build_route_ground(const shift::vfs::StreamingZipArchive& bin_zip,
                                              const ft360::ColIndex& col_index,
                                              std::span<const ft360::ColRecord> records, int active_route,
                                              std::shared_ptr<drive::MeshGround>& out_ground) const {
  std::vector<LoadedFizTile> loaded;
  const auto id = collision_trace::select_tiles(records, active_route, records.size());
  return build_collision_tiles(bin_zip, col_index, records, active_route, records.size(), loaded, out_ground, nullptr,
                               id);
}

bool OpenWorldStreamCache::build_collision_tiles(const shift::vfs::StreamingZipArchive& bin_zip,
                                                 const ft360::ColIndex& col_index,
                                                 std::span<const ft360::ColRecord> records, int active_route,
                                                 size_t max_tiles, std::vector<LoadedFizTile>& out_tiles,
                                                 std::shared_ptr<drive::MeshGround>& out_ground,
                                                 std::vector<WorldTriangle>* scenery, uint64_t trace_id) const {
  std::unordered_set<uint32_t> seen_tiles;
  std::vector<ft360::ColRecord> unique_recs;
  unique_recs.reserve(std::min(records.size(), max_tiles));
  for (const auto& c : records) {
    if (!seen_tiles.insert(c.tile).second) continue;
    unique_recs.push_back(c);
    if (unique_recs.size() >= max_tiles) break;
  }
  std::vector<std::shared_ptr<const ft360::FizTile>> loaded_fiz(unique_recs.size());
  auto* io_acc = shift::vfs::RangeReadProbe::current_accumulator();
  fh1::parallel_for(unique_recs.size(), [this, &bin_zip, &unique_recs, &loaded_fiz, io_acc](size_t i) {
    shift::vfs::RangeReadProbe probe(io_acc);
    loaded_fiz[i] = impl_->get_or_load_fiz(bin_zip, unique_recs[i].tile);
  });
  std::vector<FilteredFizTile> filtered_inputs;
  filtered_inputs.reserve(unique_recs.size());
  for (size_t i = 0; i < unique_recs.size(); ++i) {
    auto& ft = loaded_fiz[i];
    if (!ft && !scenery) return false;
    if (!ft) continue;
    filtered_inputs.push_back({ft.get(), unique_recs[i].cell, true, unique_recs[i].tile});
    out_tiles.push_back({std::move(ft), unique_recs[i].cell});
  }
  if (out_tiles.empty()) return false;

  const CollisionSurfaceTable* surf_ptr = impl_->surfaces.empty() ? nullptr : &impl_->surfaces;
  const std::unordered_set<uint32_t>* occ_ptr = impl_->occupied_cells.empty() ? nullptr : &impl_->occupied_cells;
  out_ground = build_filtered_fiz_mesh_ground(filtered_inputs, active_route, &col_index, occ_ptr, surf_ptr, nullptr,
                                              /*allow_untagged_fallback=*/true, trace_id);
  if (scenery)
    append_filtered_fiz_scenery(filtered_inputs, active_route, &col_index, occ_ptr, *scenery,
                                /*allow_untagged_fallback=*/true);
  return out_ground && out_ground->triangle_count() != 0;
}

bool OpenWorldStreamCache::is_rmb_cached(const std::string& member_path) const {
  std::shared_ptr<const CachedRmbData> cached;
  return impl_->rmb_cache.try_get(member_path, cached);
}

void OpenWorldStreamCache::ingest_rmb_bytes(const std::string& member_path, std::vector<uint8_t> raw,
                                            const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                                            const MaterialFallbackFn& fallback_fn) const {
  impl_->rmb_misses.fetch_add(1u, std::memory_order_relaxed);
  auto entry = std::make_shared<CachedRmbData>();
  entry->raw = std::move(raw);
  if (!entry->raw.empty() && fh1::parse_render_model(entry->raw, entry->model, nullptr)) {
    if (entry->model.materials.empty() && entry->model.effects.empty() &&
        entry->model.geometry_end < entry->raw.size()) {
      if (!fh1::parse_render_materials(entry->raw, entry->model, nullptr) && fallback_fn) {
        (void)fallback_fn(entry->raw, entry->model, zip_tex_map);
      }
    }
    entry->is_world_space = fh1::rmb_is_world_space(entry->model), entry->valid = true;
  } else {
    entry->raw.clear();
  }
  size_t approx_bytes = entry->raw.size() + sizeof(CachedRmbData);
  for (const auto& obj : entry->model.objects) {
    approx_bytes += obj.vertices.capacity() + obj.submeshes.capacity() * sizeof(fh1::RmbSubmesh);
    for (const auto& sm : obj.submeshes) approx_bytes += sm.indices.capacity() * sizeof(uint16_t);
  }
  impl_->rmb_cache.put(member_path, std::move(entry), approx_bytes);
}

std::shared_ptr<const CachedRmbData> OpenWorldStreamCache::get_or_load_rmb(
    const shift::vfs::StreamingZipArchive& bin_zip, const std::string& member_path,
    const std::unordered_map<uint32_t, std::string>& zip_tex_map, const MaterialFallbackFn& fallback_fn) const {
  std::shared_ptr<const CachedRmbData> cached;
  if (impl_->rmb_cache.try_get(member_path, cached)) {
    impl_->rmb_hits.fetch_add(1u, std::memory_order_relaxed);
    return (cached && cached->valid) ? cached : nullptr;
  }
  std::vector<uint8_t> raw;
  (void)bin_zip.read_member(member_path, raw, nullptr);
  ingest_rmb_bytes(member_path, std::move(raw), zip_tex_map, fallback_fn);
  return impl_->rmb_cache.try_get(member_path, cached) && cached && cached->valid ? cached : nullptr;
}

void OpenWorldStreamCache::gather_hex_pvs_zones(const shift::vfs::StreamingZipArchive& bin_zip,
                                                const ft360::HexGrid& hex_grid, const ft360::PvsObjectTable& pvs_table,
                                                const ft360::PvszLookup& pvsz_lookup,
                                                const ft360::FilenameMap& filename_map, double focus_x, double focus_y,
                                                double focus_z, double prop_rad, int active_route,
                                                HexPvsGatherResult& out) const {
  out = HexPvsGatherResult{};
  std::shared_ptr<const std::vector<uint32_t>> hidden_oids;
  {
    std::lock_guard<std::mutex> lock(impl_->hidden_oids_mutex);
    hidden_oids = impl_->hidden_oids;
  }
  const std::vector<uint32_t>* hidden_ptr = hidden_oids.get();
  std::vector<ActiveZoneRing> zones;
  build_active_pvs_zones(hex_grid, focus_x, focus_z, zones);
  const std::array<double, 3> focus_game{focus_x, focus_y + 1.5, focus_z};
  PvszStreamWork pvs_work;
  pvs_work.init(pvs_table);
  std::unordered_set<uint32_t> seen_pgeo_files;
  PgeoBillboardCollector bb_collector;
  StreamedPgeoExtras streamed_extras;
  const ResolvePgeoNameFn resolve_pgeo_name = [&](uint32_t pgeo_id) -> std::string {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "__r00g%05u.pgeo", static_cast<unsigned>(pgeo_id));
    std::string mem;
    if (!bin_zip.find_by_basename(buf, mem)) return {};
    auto ref_pgeo = impl_->get_or_load_pgeo(bin_zip, mem);
    return (ref_pgeo && ref_pgeo->valid) ? ref_pgeo->tile.name : std::string{};
  };
  auto process_pgeo_refs = [&](const std::vector<fh1data::PvszExternalRef>& refs) {
    for (const auto& ext : refs) {
      if ((ext.type != 2u && ext.type != 9u) || !seen_pgeo_files.insert(ext.filename_map_index).second) continue;
      const std::string_view pgeo_name = filename_map.at(ext.filename_map_index);
      std::string pgeo_mem;
      if (pgeo_name.empty() || !bin_zip.find_by_basename(pgeo_name, pgeo_mem)) continue;
      auto cached_pgeo = impl_->get_or_load_pgeo(bin_zip, pgeo_mem);
      if (!cached_pgeo || !cached_pgeo->valid) continue;
      collect_pgeo_tile_instances(cached_pgeo->tile, pvs_table, focus_x, focus_z, prop_rad, active_route, hidden_ptr,
                                  bb_collector, pvs_work, resolve_pgeo_name, streamed_extras);
    }
  };
  for (const ActiveZoneRing& rz : zones) {
    const bool allow_world = (rz.ring <= 2u);
    const bool allow_props = (rz.ring <= 4u);
    const bool allow_secondary_pgeo = (rz.ring <= 5u);
    std::string pvsz_name;
    if (!pvsz_lookup.empty() && !filename_map.empty()) {
      pvsz_name = pvsz_lookup.zone_filename(static_cast<uint32_t>(rz.zid), filename_map);
    }
    if (pvsz_name.empty()) {
      char buf[32];
      std::snprintf(buf, sizeof(buf), "__r00z%05u.pvsz", static_cast<unsigned>(rz.zid));
      pvsz_name = buf;
    }
    std::string resolved;
    if (!bin_zip.find_by_basename(pvsz_name, resolved)) continue;
    auto cz = impl_->get_or_load_pvsz(bin_zip, resolved);
    if (!cz || !cz->valid) continue;
    if (!cz->is_legacy) {
      if (rz.ring == 0u && cz->has_placements) out.active_zone_pvs = true;
      process_pvsz_modern_objects(*cz, rz.ring, allow_world, allow_props, pvs_table, focus_game, focus_x, focus_z,
                                  prop_rad, active_route, effective_pvs_travel_margin(impl_->policy), hidden_ptr,
                                  pvs_work);
      if (!filename_map.empty() && !pvs_table.objects.empty()) {
        process_pgeo_refs(cz->zone.primary_external_refs);
        if (allow_secondary_pgeo) process_pgeo_refs(cz->zone.secondary_external_refs);
      }
    } else {
      process_pvsz_legacy_objects(cz->legacy_zone, allow_props, pvs_table, focus_game, focus_x, focus_z, prop_rad,
                                  hidden_ptr, pvs_work);
    }
  }

  pvs_work.finalize_world_lists();
  std::sort(pvs_work.placed_items.begin(), pvs_work.placed_items.end(),
            [](const PlacedPropWork& a, const PlacedPropWork& b) {
              return a.dist2 != b.dist2 ? (a.dist2 < b.dist2) : (a.lod_rank < b.lod_rank);
            });
  out.primary_world_ids = std::move(pvs_work.primary_world_ids);
  out.secondary_world_ids = std::move(pvs_work.secondary_world_ids);
  out.world_lod_specs = std::move(pvs_work.world_lod_specs);
  out.placed_items.reserve(pvs_work.placed_items.size());
  for (const auto& item : pvs_work.placed_items) {
    out.placed_items.push_back(
        {item.mid, item.oid, item.lod_rank, item.qx, item.qz, item.dist2, item.placement, item.pvs_lod});
  }
  bb_collector.flush_into(out.billboard_batches);
  out.pgeo_extras = std::move(streamed_extras);
  out.has_pgeo_extras = true;
}

}  // namespace world
