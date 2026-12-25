// Runtime FH1 Spherical Harmonics (.sh) light-probe cache and renderscenarios.zip resolver.
#include "forzatech_sh_scenarios.h"
#include "forzatech_transition_smoothing.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "renderer.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/tod.h"

namespace shift::forzatech_render {
namespace {

constexpr float kShBucketMeters = 200.0f;

uint64_t bucket_key(int32_t bx, int32_t bz) {
  return (uint64_t(uint32_t(bx)) << 32) | uint64_t(uint32_t(bz));
}

void load_scenarios_from_archive(const std::shared_ptr<fh1::Archive>& ar, fh1::RenderScenarioTable& dst) {
  if (!ar) return;
  for (const auto& m : ar->members()) {
    const std::string lo = shift::core::lower_ascii(m.name);
    if (!lo.ends_with(".xml")) continue;
    const auto rd = ar->read(m);
    if (!rd.ok() || rd.data.empty()) continue;
    const std::string stem = std::filesystem::path(m.name).stem().string();
    const std::string_view xml(reinterpret_cast<const char*>(rd.data.data()), rd.data.size());
    (void)dst.parse_xml_entry(stem, xml);
  }
}

const char* select_retail_scenario(const ShiftFrameDesc& frame, const std::string& active_world) {
  if (frame.is_showroom != 0u) {
    if (active_world.find("autoshow") != std::string::npos || active_world.find("paintshop") != std::string::npos ||
        active_world.find("workshop") != std::string::npos) {
      return "UI_Homespace";
    }
    return "UI_Showroom";
  }
  if (frame.camera_mode == 6u) return "PhotoMode";
  if (frame.game_mode == 3u || frame.game_mode == 18u || frame.game_mode == 20u) {
    return "Horizon_Race";
  }
  if (frame.car_count >= 12u) return "12-Car_Race";
  if (frame.car_count >= 6u) return "8-Car_Race";
  return "1-Car_Race";
}

}  // namespace

bool parse_sh_tile_world_xz(std::string_view name, int32_t& out_x, int32_t& out_z, bool& is_world_meters) {
  return fh1::parse_sh_tile_world_xz(name, out_x, out_z, is_world_meters);
}

ForzaTechShScenarios::~ForzaTechShScenarios() {
  stop_sh_worker();
}

void ForzaTechShScenarios::stop_sh_worker() {
  if (bin_index_future_.valid()) (void)bin_index_future_.get();
  if (sh_worker_.joinable()) {
    {
      std::lock_guard<std::mutex> lk(sh_mutex_);
      sh_stopping_ = true;
      sh_pending_.clear();
    }
    sh_cv_.notify_all();
    sh_worker_.join();
  }
  std::lock_guard<std::mutex> lk(sh_mutex_);
  sh_stopping_ = false;
  sh_pending_.clear();
  sh_queued_.clear();
  sh_ready_.clear();
}

bool ForzaTechShScenarios::read_and_parse_sh_tile(size_t idx, fh1::ShProbeTile& out) const {
  if (idx >= sh_members_.size()) return false;
  std::vector<uint8_t> raw;
  if (bin_archive_ && sh_members_[idx].member) {
    const auto rd = bin_archive_->read(*sh_members_[idx].member);
    if (!rd.ok()) return false;
    raw = rd.data;
  } else if (vfs_bin_zip_ && !sh_members_[idx].vfs_member.empty()) {
    if (!vfs_bin_zip_->read_member(sh_members_[idx].vfs_member, raw) || raw.empty()) return false;
  } else {
    return false;
  }
  return fh1::parse_sh_probe_tile(raw, out);
}

void ForzaTechShScenarios::sh_worker_loop() {
  for (;;) {
    size_t idx = 0u;
    {
      std::unique_lock<std::mutex> lk(sh_mutex_);
      sh_cv_.wait(lk, [&]() { return sh_stopping_ || !sh_pending_.empty(); });
      if (sh_stopping_) return;
      idx = sh_pending_.front();
      sh_pending_.pop_front();
    }
    ReadyShTile res{};
    res.idx = idx;
    res.ok = read_and_parse_sh_tile(idx, res.tile);
    std::lock_guard<std::mutex> lk(sh_mutex_);
    sh_queued_.erase(idx);
    if (!sh_stopping_) sh_ready_.push_back(std::move(res));
  }
}

void ForzaTechShScenarios::insert_cached_tile(size_t idx, fh1::ShProbeTile&& tile) {
  if (tile_cache_.size() >= 256u) {
    size_t evict_idx = idx;
    uint64_t oldest_seq = UINT64_MAX;
    for (const auto& [k, seq] : tile_use_seq_) {
      if (seq < oldest_seq) {
        oldest_seq = seq;
        evict_idx = k;
      }
    }
    tile_cache_.erase(evict_idx);
    tile_use_seq_.erase(evict_idx);
  }
  tile_cache_.emplace(idx, std::move(tile));
  tile_use_seq_[idx] = ++tile_seq_;
}

void ForzaTechShScenarios::drain_ready_tiles() {
  std::vector<ReadyShTile> ready;
  {
    std::lock_guard<std::mutex> lk(sh_mutex_);
    if (sh_ready_.empty()) return;
    ready.swap(sh_ready_);
  }
  for (auto& r : ready) {
    if (r.ok) {
      insert_cached_tile(r.idx, std::move(r.tile));
    } else {
      failed_tiles_.insert(r.idx);
    }
  }
}

void ForzaTechShScenarios::enqueue_sh_tile(size_t idx) {
  if (idx >= sh_members_.size() || failed_tiles_.count(idx) != 0u) return;
  {
    std::lock_guard<std::mutex> lk(sh_mutex_);
    if (sh_stopping_ || !sh_queued_.insert(idx).second) return;
    if (!sh_worker_.joinable()) {
      sh_worker_ = std::thread([this]() { sh_worker_loop(); });
    }
    sh_pending_.push_back(idx);
  }
  sh_cv_.notify_one();
}

void ForzaTechShScenarios::init(const std::filesystem::path& game_root, const std::string& world_name,
                                const shift::vfs::VirtualFileSystem* vfs) {
  std::error_code ec;
  if (scenarios_.count() == 0u) {
    const auto sc_zip = game_root / "media" / "renderscenarios.zip";
    std::string err;
    if (std::filesystem::exists(sc_zip, ec)) {
      load_scenarios_from_archive(fh1::Archive::open_shared(sc_zip, &err), scenarios_);
    } else if (vfs) {
      shift::vfs::StreamingZipArchive sz;
      if (sz.open(*vfs, "media/renderscenarios.zip", &err)) {
        for (const auto& name : sz.list_members_with_suffix(".xml")) {
          std::vector<uint8_t> raw;
          if (!sz.read_member(name, raw) || raw.empty()) continue;
          const std::string stem = std::filesystem::path(name).stem().string();
          const std::string_view xml(reinterpret_cast<const char*>(raw.data()), raw.size());
          (void)scenarios_.parse_xml_entry(stem, xml);
        }
      }
    }
  }
  const std::string wlow = shift::core::lower_ascii(world_name);
  if (wlow == active_world_ && (bin_index_loaded_ || bin_archive_ || vfs_bin_zip_)) return;
  stop_sh_worker();
  active_world_ = wlow;
  active_sh_ = {};
  active_sh_blend_ = 0.0f;
  has_last_sh_pos_ = false;
  scenario_ev_init_ = false;
  scenario_ev_delta_ = 0.0f;
  sh_members_.clear();
  matched_sh_count_ = 0u;
  tile_cache_.clear();
  tile_use_seq_.clear();
  failed_tiles_.clear();
  bucket_to_members_.clear();
  bin_archive_.reset();
  vfs_bin_zip_.reset();
  // Defer opening bin.zip (2.8 GB / 230k members) until first prefetch_sync()/apply_frame()
  // so mount_content() never pays a second synchronous central-directory parse on boot.
  pending_game_root_ = game_root;
  pending_vfs_ = vfs;
  bin_index_loaded_ = false;
  bin_index_started_ = false;
}

void ForzaTechShScenarios::start_bin_index_async() {
  if (bin_index_loaded_ || bin_index_started_ || active_world_.empty()) return;
  bin_index_started_ = true;
  const std::filesystem::path game_root = pending_game_root_;
  const std::string world = active_world_;
  const shift::vfs::VirtualFileSystem* vfs = pending_vfs_;
  bin_index_future_ = std::async(std::launch::async, [game_root, world, vfs]() -> PendingShIndex {
    PendingShIndex out{};
    auto register_sh = [&](std::string_view name, const fh1::ArchiveMember* m, std::string vfs_name) {
      int32_t cx = 0, cz = 0;
      bool is_world_m = false;
      const bool ok = parse_sh_tile_world_xz(name, cx, cz, is_world_m);
      const float wx = is_world_m ? float(cx) : (float(cx) * 128.0f + 64.0f);
      const float wz = is_world_m ? float(cz) : (float(cz) * 128.0f + 64.0f);
      const size_t idx = out.sh_members.size();
      out.sh_members.push_back({wx, wz, m, std::move(vfs_name)});
      if (ok) {
        ++out.matched_sh_count;
        const int32_t bx = int32_t(std::floor(wx / kShBucketMeters));
        const int32_t bz = int32_t(std::floor(wz / kShBucketMeters));
        out.bucket_to_members[bucket_key(bx, bz)].push_back(idx);
      }
    };
    std::error_code ec;
    const auto bin_zip = game_root / "media" / "tracks" / world / "bin.zip";
    std::string err;
    if (!game_root.empty() && std::filesystem::exists(bin_zip, ec)) {
      out.bin_archive = fh1::Archive::open_shared(bin_zip, &err);
    }
    if (out.bin_archive) {
      for (const auto& m : out.bin_archive->members()) {
        if (shift::core::lower_ascii(m.name).ends_with(".sh")) register_sh(m.name, &m, {});
      }
      return out;
    }
    if (vfs) {
      auto sz = std::make_unique<shift::vfs::StreamingZipArchive>();
      if (sz->open(*vfs, "media/tracks/" + world + "/bin.zip", &err)) {
        for (const auto& name : sz->list_members_with_suffix(".sh")) register_sh(name, nullptr, name);
        out.vfs_bin_zip = std::move(sz);
      }
    }
    return out;
  });
}

void ForzaTechShScenarios::poll_bin_index_async() {
  if (bin_index_loaded_) return;
  if (!bin_index_started_) {
    start_bin_index_async();
    return;
  }
  if (!bin_index_future_.valid()) return;
  if (bin_index_future_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  PendingShIndex res = bin_index_future_.get();
  bin_archive_ = std::move(res.bin_archive);
  vfs_bin_zip_ = std::move(res.vfs_bin_zip);
  sh_members_ = std::move(res.sh_members);
  bucket_to_members_ = std::move(res.bucket_to_members);
  matched_sh_count_ = res.matched_sh_count;
  bin_index_loaded_ = true;
}

void ForzaTechShScenarios::prefetch_sync(float x, float z) {
  poll_bin_index_async();
  if ((!bin_archive_ && !vfs_bin_zip_) || bucket_to_members_.empty()) return;
  drain_ready_tiles();
  const int32_t bx = int32_t(std::floor(x / kShBucketMeters));
  const int32_t bz = int32_t(std::floor(z / kShBucketMeters));
  size_t best_idx = SIZE_MAX;
  float best_d2 = 360.0f * 360.0f;
  for (int32_t dz = -1; dz <= 1; ++dz) {
    for (int32_t dx = -1; dx <= 1; ++dx) {
      auto bit = bucket_to_members_.find(bucket_key(bx + dx, bz + dz));
      if (bit == bucket_to_members_.end()) continue;
      for (size_t idx : bit->second) {
        const float ex = sh_members_[idx].wx - x;
        const float ez = sh_members_[idx].wz - z;
        const float d2 = ex * ex + ez * ez;
        if (d2 < best_d2) {
          best_d2 = d2;
          best_idx = idx;
        }
      }
    }
  }
  if (best_idx == SIZE_MAX || tile_cache_.count(best_idx) != 0u || failed_tiles_.count(best_idx) != 0u) return;
  fh1::ShProbeTile tile{};
  if (read_and_parse_sh_tile(best_idx, tile)) {
    insert_cached_tile(best_idx, std::move(tile));
  } else {
    failed_tiles_.insert(best_idx);
  }
}

bool ForzaTechShScenarios::load_sh_probe_for(float x, float z, fh1::ShL1Rgb& out, float tod_hours) {
  if ((!bin_archive_ && !vfs_bin_zip_) || bucket_to_members_.empty()) return false;
  drain_ready_tiles();
  const int32_t bx = int32_t(std::floor(x / kShBucketMeters));
  const int32_t bz = int32_t(std::floor(z / kShBucketMeters));
  struct Cand {
    float d2;
    size_t idx;
  };
  std::vector<Cand> cands;
  constexpr float kMaxSearchD2 = 360.0f * 360.0f;
  for (int32_t dz = -1; dz <= 1; ++dz) {
    for (int32_t dx = -1; dx <= 1; ++dx) {
      auto bit = bucket_to_members_.find(bucket_key(bx + dx, bz + dz));
      if (bit == bucket_to_members_.end()) continue;
      for (size_t idx : bit->second) {
        const float ex = sh_members_[idx].wx - x;
        const float ez = sh_members_[idx].wz - z;
        const float d2 = ex * ex + ez * ez;
        if (d2 < kMaxSearchD2) cands.push_back({d2, idx});
      }
    }
  }
  if (cands.empty()) return false;
  std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });
  const size_t try_n = std::min<size_t>(cands.size(), 4u);
  for (size_t ci = 0; ci < try_n; ++ci) {
    const size_t idx = cands[ci].idx;
    if (tile_cache_.find(idx) == tile_cache_.end()) enqueue_sh_tile(idx);
  }
  for (size_t ci = 0; ci < try_n; ++ci) {
    const size_t idx = cands[ci].idx;
    auto it = tile_cache_.find(idx);
    if (it == tile_cache_.end()) continue;
    tile_use_seq_[idx] = ++tile_seq_;
    if (fh1::sample_sh_probe_tile(it->second, x, z, tod_hours, out) && out.valid) return true;
  }
  return false;
}

void ForzaTechShScenarios::smooth_sh_probe_step(fh1::ShL1Rgb& cur, float& cur_blend, const fh1::ShL1Rgb& target,
                                                float target_blend, float dt_sec, bool snap) {
  smooth_sh_l1_step(cur.c, cur.valid, cur_blend, target.c, target.valid, target_blend, dt_sec, snap);
}

float ForzaTechShScenarios::smooth_scenario_ev_step(float& cur_ev, bool& initialized, float target_ev, float dt_sec,
                                                    bool snap) {
  return smooth_scenario_ev_delta(cur_ev, initialized, target_ev, dt_sec, snap);
}

void ForzaTechShScenarios::apply_frame(const ShiftFrameDesc& frame, float tod_hours, world::TodState& tod,
                                       carview::PostSettings& post) {
  const float dt_sec = frame.is_paused ? 0.0f : frame.dt_sec;
  if (scenarios_.count() > 0u) {
    const auto s = scenarios_.resolve(select_retail_scenario(frame, active_world_));
    if (!s.motion_blur) post.motion_blur = false;
    if (!s.depth_of_field) post.dof_max_blur = 0.0f;
    float target_ev_delta = 0.0f;
    if (std::isfinite(s.exposure_shift_scale) && s.exposure_shift_scale > 0.25f && s.exposure_shift_scale < 4.0f) {
      // post.exposure is stored in log2 EV stops (evaluated via exp2(ev_total)), so scale
      // applies additively in log2 space rather than multiplying EV stops.
      target_ev_delta = std::log2(std::clamp(s.exposure_shift_scale, 0.75f, 1.35f));
    }
    const float ev_delta = smooth_scenario_ev_step(scenario_ev_delta_, scenario_ev_init_, target_ev_delta, dt_sec,
                                                   frame.is_showroom != 0u);
    post.exposure = std::clamp(post.exposure + ev_delta, -2.0f, 6.0f);
  }
  if (frame.is_showroom) {
    active_sh_ = {};
    active_sh_blend_ = 0.0f;
    has_last_sh_pos_ = false;
    return;
  }
  poll_bin_index_async();
  if (bucket_to_members_.empty()) {
    active_sh_ = {};
    active_sh_blend_ = 0.0f;
    return;
  }
  const float px = (frame.cars && frame.car_count > 0u) ? float(frame.cars[0].position[0]) : float(frame.eye_d[0]);
  const float pz = (frame.cars && frame.car_count > 0u) ? float(frame.cars[0].position[2]) : float(frame.eye_d[2]);
  const float dx = px - last_sh_x_;
  const float dz = pz - last_sh_z_;
  const bool teleported = has_last_sh_pos_ && (dx * dx + dz * dz > 100.0f * 100.0f);
  last_sh_x_ = px;
  last_sh_z_ = pz;
  has_last_sh_pos_ = true;
  fh1::ShL1Rgb sh{};
  if (load_sh_probe_for(px, pz, sh, tod_hours) && sh.valid) {
    const float ibl_scale =
        (std::isfinite(tod.ibl_ambient_scale) && tod.ibl_ambient_scale > 0.01f) ? tod.ibl_ambient_scale : 1.0f;
    for (int ch = 0; ch < 3; ++ch)
      for (int b = 0; b < 4; ++b) sh.c[ch][b] *= ibl_scale;
    smooth_sh_probe_step(active_sh_, active_sh_blend_, sh, 0.90f, dt_sec, teleported);
  }
  // Retain previous valid SH probe across brief empty-cell seams (matching retail behavior).
}

}  // namespace shift::forzatech_render
