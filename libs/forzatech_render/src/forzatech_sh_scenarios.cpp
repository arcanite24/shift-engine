// Runtime FH1 Spherical Harmonics (.sh) light-probe cache and renderscenarios.zip resolver.
#include "forzatech_sh_scenarios.h"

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
  if (wlow == active_world_ && bin_archive_) return;
  active_world_ = wlow;
  sh_members_.clear();
  matched_sh_count_ = 0u;
  tile_cache_.clear();
  bucket_to_members_.clear();
  bin_archive_.reset();

  const auto bin_zip = game_root / "media" / "tracks" / wlow / "bin.zip";
  std::string err;
  if (std::filesystem::exists(bin_zip, ec)) {
    bin_archive_ = fh1::Archive::open_shared(bin_zip, &err);
  }
  if (!bin_archive_) return;
  for (const auto& m : bin_archive_->members()) {
    const std::string lo = shift::core::lower_ascii(m.name);
    if (!lo.ends_with(".sh")) continue;
    int32_t cx = 0, cz = 0;
    bool is_world_m = false;
    const bool ok = parse_sh_tile_world_xz(m.name, cx, cz, is_world_m);
    const float wx = is_world_m ? float(cx) : (float(cx) * 128.0f + 64.0f);
    const float wz = is_world_m ? float(cz) : (float(cz) * 128.0f + 64.0f);
    const size_t idx = sh_members_.size();
    sh_members_.push_back({wx, wz, &m});
    if (ok) {
      ++matched_sh_count_;
      const int32_t bx = int32_t(std::floor(wx / kShBucketMeters));
      const int32_t bz = int32_t(std::floor(wz / kShBucketMeters));
      bucket_to_members_[bucket_key(bx, bz)].push_back(idx);
    }
  }
}

bool ForzaTechShScenarios::load_sh_probe_for(float x, float z, fh1::ShL1Rgb& out, float tod_hours) {
  if (!bin_archive_ || bucket_to_members_.empty()) return false;
  const int32_t bx = int32_t(std::floor(x / kShBucketMeters));
  const int32_t bz = int32_t(std::floor(z / kShBucketMeters));
  size_t best_idx = SIZE_MAX;
  float best_d2 = 260.0f * 260.0f;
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
  if (best_idx == SIZE_MAX) return false;
  auto it = tile_cache_.find(best_idx);
  if (it == tile_cache_.end()) {
    if (tile_cache_.size() >= 64u) tile_cache_.clear();
    const auto rd = bin_archive_->read(*sh_members_[best_idx].member);
    if (!rd.ok()) return false;
    fh1::ShProbeTile tile{};
    if (!fh1::parse_sh_probe_tile(rd.data, tile)) return false;
    it = tile_cache_.emplace(best_idx, std::move(tile)).first;
  }
  return fh1::sample_sh_probe_tile(it->second, x, z, tod_hours, out);
}

void ForzaTechShScenarios::apply_frame(const ShiftFrameDesc& frame, float tod_hours, world::TodState& tod,
                                       carview::PostSettings& post) {
  if (scenarios_.count() > 0u) {
    const auto s = scenarios_.resolve(select_retail_scenario(frame, active_world_));
    if (!s.motion_blur) post.motion_blur = false;
    if (std::isfinite(s.exposure_shift_scale) && s.exposure_shift_scale > 0.25f && s.exposure_shift_scale < 4.0f) {
      post.exposure *= std::clamp(s.exposure_shift_scale, 0.75f, 1.35f);
    }
  }
  if (!frame.is_showroom && !bucket_to_members_.empty()) {
    const float px = (frame.cars && frame.car_count > 0u) ? float(frame.cars[0].position[0]) : float(frame.eye_d[0]);
    const float pz = (frame.cars && frame.car_count > 0u) ? float(frame.cars[0].position[2]) : float(frame.eye_d[2]);
    fh1::ShL1Rgb sh{};
    if (load_sh_probe_for(px, pz, sh, tod_hours)) {
      const auto sky_sh = fh1::evaluate_sh_irradiance(sh, {0.0f, 1.0f, 0.0f});
      const auto gnd_sh = fh1::evaluate_sh_irradiance(sh, {0.0f, -1.0f, 0.0f});
      constexpr float kBlend = 0.22f;
      for (int c = 0; c < 3; ++c) {
        if (std::isfinite(sky_sh[c]) && sky_sh[c] > 0.001f && sky_sh[c] < 8.0f) {
          tod.hl_top[c] = tod.hl_top[c] * (1.0f - kBlend) + sky_sh[c] * kBlend;
          tod.car_hl_top[c] = tod.car_hl_top[c] * (1.0f - kBlend) + sky_sh[c] * kBlend;
        }
        if (std::isfinite(gnd_sh[c]) && gnd_sh[c] > 0.001f && gnd_sh[c] < 8.0f) {
          tod.hl_bottom[c] = tod.hl_bottom[c] * (1.0f - kBlend) + gnd_sh[c] * kBlend;
          tod.car_hl_bottom[c] = tod.car_hl_bottom[c] * (1.0f - kBlend) + gnd_sh[c] * kBlend;
        }
      }
    }
  }
}

}  // namespace shift::forzatech_render
