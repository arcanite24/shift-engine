// Native multi-title driving HUD host & async minimap rasterizer (100% VFS, pluggable title backends).
#include "forzatech_hud.h"
#include "forzatech_hud_fm4.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "fh1data/vfont.h"
#include "race/racing_line_provider.h"
#include "renderer.h"
#include "screens/map/driving_minimap.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "traffic/nav.h"
#include "ui/ui4_map_hud_widgets.h"

namespace shift::forzatech_render {
namespace {

#ifdef __ANDROID__
constexpr uint32_t kMinimapPx = 256u;
#else
constexpr uint32_t kMinimapPx = 512u;
#endif

void build_ahead_race_route(const std::vector<race::AiLinePoint>& track, double focus_x, double focus_z,
                            std::vector<std::array<double, 2>>& out_route) {
  out_route.clear();
  if (track.size() < 2u) return;
  size_t best_i = 0u;
  double best_d2 = 1e30;
  for (size_t i = 0u; i < track.size(); ++i) {
    const double dx = track[i].x - focus_x;
    const double dz = track[i].z - focus_z;
    if (const double d2 = dx * dx + dz * dz; d2 < best_d2) best_d2 = d2, best_i = i;
  }
  const size_t n = track.size();
  out_route.reserve(n);
  out_route.push_back({focus_x, focus_z});
  double acc_m = 0.0;
  for (size_t step = 1u; step < n && acc_m < 900.0; ++step) {
    const size_t idx = (best_i + step) % n;
    const auto& prev = track[(idx + n - 1u) % n];
    const auto& pt = track[idx];
    acc_m += std::hypot(pt.x - prev.x, pt.z - prev.z);
    out_route.push_back({pt.x, pt.z});
  }
}

carview::ui::TextStyle make_font(carview::ui::Font f, float px, uint32_t col,
                                 carview::ui::Align a = carview::ui::Align::kLeft) {
  carview::ui::TextStyle ts{};
  ts.font = f;
  ts.size = px;
  ts.color = col;
  ts.align = a;
  return ts;
}

bool load_fonts_from_vfs(const shift::vfs::VirtualFileSystem& vfs) {
  shift::vfs::StreamingZipArchive sz;
  if (!sz.open(vfs, "media/ui/fonts.zip", nullptr)) return false;
  auto load = [&](const char* name) -> std::shared_ptr<const fh1::VFont> {
    std::vector<uint8_t> raw;
    if (!sz.read_member(name, raw) || raw.empty()) return nullptr;
    auto f = std::make_shared<fh1::VFont>();
    if (!fh1::parse_vfont(raw, *f, nullptr)) return nullptr;
    return f;
  };
  std::vector<uint8_t> fm_raw;
  if (sz.read_member("fontmap.xml", fm_raw) && !fm_raw.empty()) {
    fh1::UiFontMap map;
    std::string_view xml(reinterpret_cast<const char*>(fm_raw.data()), fm_raw.size());
    if (fh1::parse_fontmap_xml(xml, map)) carview::ui::set_font_map(map);
  }
  auto a = load("aru_vector_aa.dt");
  if (!a) a = load("a_vector_aa.dt");
  auto b = load("bru_vector_aa.dt");
  if (!b) b = load("b_vector_aa.dt");
  auto e = load("eru_vector_aa.dt");
  if (!e) e = load("e_vector_aa.dt");
  auto d = load("dru_vector_aa.dt");
  if (!d) d = load("d_vector_aa.dt");
  carview::ui::set_vector_fonts(a, b, e, d);
  static constexpr std::pair<carview::ui::Font, const char*> kExtras[] = {
      {carview::ui::Font::kC, "c_vector_aa.dt"},     {carview::ui::Font::kSym, "sym_vector_aa.dt"},
      {carview::ui::Font::kDg1, "dg1_vector_aa.dt"}, {carview::ui::Font::kDg2, "dg2_vector_aa.dt"},
      {carview::ui::Font::kDg3, "dg3_vector_aa.dt"}, {carview::ui::Font::kDg4, "dg4_vector_aa.dt"},
      {carview::ui::Font::kDg5, "dg5_vector_aa.dt"},
  };
  for (const auto& [role, file] : kExtras) {
    if (auto f = load(file)) carview::ui::set_named_vector_font(role, std::move(f));
  }
  return b != nullptr;
}

bool project_minimap_blip_pos(const carview::DrivingMinimapProjection& proj, const ShiftMinimapBlip& b, bool split_hud,
                              carview::MinimapPoint& out_mp) {
  out_mp = proj.project(b.world_x, b.world_z);
  const float r2 = out_mp.x * out_mp.x + out_mp.y * out_mp.y;
  if (r2 <= 0.90f * 0.90f) return true;
  // Retail FH2 minimap pins the pink (H) Horizon Hub beacon (poi_icon_id == 0) onto the
  // outer rim when outside radar range instead of clipping it away.
  if (split_hud && b.kind == 3u && b.poi_icon_id == 0u) {
    const float len = std::sqrt(r2);
    out_mp.x *= 0.88f / len;
    out_mp.y *= 0.88f / len;
    return true;
  }
  return false;
}

void draw_minimap_markers(carview::ui::List& list, const carview::DrivingMinimapProjection& proj,
                          const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame,
                          const RetailHudAssetHost& retail, const std::vector<StaticHudPoi>& static_pois, float cx,
                          float cy, float rad, float s) {
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  MinimapIconSheets sheets;
  sheets.split_hud = retail.has_split_gear_hud();
  sheets.has_sheet = retail.minimap_icon_sheet_uv(sheets.sheet_uv);
  sheets.du = sheets.has_sheet ? ((sheets.sheet_uv[2] - sheets.sheet_uv[0]) * 0.125f) : 0.0f;
  sheets.dv = sheets.has_sheet ? ((sheets.sheet_uv[3] - sheets.sheet_uv[1]) * 0.125f) : 0.0f;
  sheets.has_large = sheets.split_hud && retail.minimap_large_icon_sheet_uv(sheets.large_uv);
  sheets.ldu = sheets.has_large ? ((sheets.large_uv[2] - sheets.large_uv[0]) * 0.125f) : 0.0f;
  sheets.ldv = sheets.has_large ? ((sheets.large_uv[3] - sheets.large_uv[1]) * 0.125f) : 0.0f;
  if (frame.checkpoints && frame.checkpoint_count > 0u) {
    for (uint32_t ci = 0u; ci < std::min(frame.checkpoint_count, 8u); ++ci) {
      const auto& cp = frame.checkpoints[ci];
      if (!cp.is_active) continue;
      const auto mp = proj.project(cp.center[0], cp.center[2]);
      if (mp.x * mp.x + mp.y * mp.y > 0.90f * 0.90f) continue;
      const auto p = proj.to_radar(mp, cx, cy, rad);
      const float sc = std::clamp(mp.scale, 0.55f, 1.30f);
      constexpr uint32_t kCheckpointGreen = rgba(74, 238, 97, 255);
      if (sheets.has_sheet) {
        const float hs = 16.0f * s * sc;
        list.image(p[0] - hs, p[1] - hs, p[0] + hs, p[1] + hs, sheets.cell(2, 5), kCheckpointGreen);
      } else {
        list.circle(p[0], p[1], 11.0f * s * sc, rgba(74, 238, 97, 92));
        list.circle(p[0], p[1], 6.0f * s * sc, kCheckpointGreen);
      }
    }
  }
  bool has_poi_blips = false;
  if (hud.blips && hud.blip_count > 0u) {
    const uint32_t n = std::min(hud.blip_count, 64u);
    for (uint32_t i = 0; i < n; ++i) {
      const auto& b = hud.blips[i];
      if (b.kind == 3u) has_poi_blips = true;
      if (b.kind == 3u && b.poi_icon_id == 12u) {
        const double fdx = b.world_x - hud.player_x;
        const double fdz = b.world_z - hud.player_z;
        if (fdx * fdx + fdz * fdz > 115.0 * 115.0) continue;
      }
      carview::MinimapPoint mp{};
      if (!project_minimap_blip_pos(proj, b, sheets.split_hud, mp)) continue;
      const auto p = proj.to_radar(mp, cx, cy, rad);
      const float sc = std::clamp(mp.scale, 0.55f, 1.30f);
      if (sheets.has_sheet && b.kind <= 2u) {
        const float hs = 5.5f * s * sc;
        const uint32_t col =
            b.color_rgba ? b.color_rgba : ((b.kind == 0u) ? rgba(96, 98, 102, 220) : rgba(100, 0, 249, 250));
        list.image(p[0] - hs, p[1] - hs, p[0] + hs, p[1] + hs, sheets.cell(5, 3), col);
      } else if (b.kind == 3u) {
        draw_minimap_poi_icon(list, sheets, p[0], p[1], sc, s, b.poi_icon_id, b.color_rgba, b.is_new != 0u,
                              b.is_completed != 0u);
      } else {
        const float r = 3.2f * s * sc;
        list.circle(p[0], p[1], r + 1.0f * s, rgba(0, 0, 0, 175));
        list.circle(p[0], p[1], r, b.color_rgba ? b.color_rgba : rgba(240, 242, 246, 235));
      }
    }
  }
  if (!has_poi_blips && !static_pois.empty()) {
    for (const auto& poi : static_pois) {
      const auto mp = proj.project(poi.x, poi.z);
      if (mp.x * mp.x + mp.y * mp.y > 0.92f * 0.92f) continue;
      const auto p = proj.to_radar(mp, cx, cy, rad);
      const float sc = std::clamp(mp.scale, 0.55f, 1.30f);
      draw_minimap_poi_icon(list, sheets, p[0], p[1], sc, s, poi.icon_id, rgba(240, 242, 246, 235), false, false);
    }
  }
  if (hud.has_gps_dest) {
    const auto mp = proj.project(hud.gps_dest_x, hud.gps_dest_z);
    const float len = std::hypot(mp.x, mp.y);
    carview::MinimapPoint clamped = mp;
    if (len > 0.88f) {
      clamped.x *= 0.88f / len;
      clamped.y *= 0.88f / len;
    }
    const auto p = proj.to_radar(clamped, cx, cy, rad);
    if (sheets.has_sheet) {
      const float hs = 9.0f * s;
      list.image(p[0] - hs, p[1] - hs, p[0] + hs, p[1] + hs, sheets.cell(2, 4), rgba(74, 238, 97, 250));
    } else {
      list.circle(p[0], p[1], 5.5f * s, rgba(30, 215, 96, 245));
    }
    double dist_m = 0.0;
    if (hud.gps_route && hud.gps_route_count >= 2u) {
      for (uint32_t i = 1u; i < hud.gps_route_count; ++i) {
        dist_m += std::hypot(hud.gps_route[i].world_x - hud.gps_route[i - 1u].world_x,
                             hud.gps_route[i].world_z - hud.gps_route[i - 1u].world_z);
      }
    } else {
      dist_m = std::hypot(hud.gps_dest_x - hud.player_x, hud.gps_dest_z - hud.player_z);
    }
    char db[24];
    if (hud.metric_units) {
      if (dist_m >= 1000.0)
        std::snprintf(db, sizeof(db), "%.1f km", dist_m * 0.001);
      else
        std::snprintf(db, sizeof(db), "%.0f m", dist_m);
    } else {
      const double mi = dist_m / 1609.344;
      if (mi >= 0.2)
        std::snprintf(db, sizeof(db), "%.1f mi", mi);
      else
        std::snprintf(db, sizeof(db), "%.0f yd", dist_m * 1.0936133);
    }
    list.text(cx, cy + rad + 6.0f * s, db, make_font(Font::kB, 11.5f * s, rgba(190, 255, 196, 240), Align::kCenter));
  }
}

}  // namespace

ForzaTechHud::~ForzaTechHud() {
  stop_minimap_worker();
}

void ForzaTechHud::start_minimap_worker() {
  if (minimap_thread_.joinable()) return;
  minimap_stop_ = minimap_job_pending_ = minimap_job_running_ = minimap_result_ready_ = false;
  minimap_thread_ = std::thread(&ForzaTechHud::minimap_worker_loop, this);
}

void ForzaTechHud::stop_minimap_worker() {
  if (!minimap_thread_.joinable()) return;
  {
    std::lock_guard<std::mutex> lock(minimap_mtx_);
    minimap_stop_ = true;
    minimap_job_pending_ = false;
  }
  minimap_cv_.notify_one();
  minimap_thread_.join();
  minimap_result_ready_ = minimap_job_running_ = false;
}

void ForzaTechHud::minimap_worker_loop() {
  std::vector<uint8_t> scratch_rgba;
  for (;;) {
    MinimapJob job;
    {
      std::unique_lock<std::mutex> lock(minimap_mtx_);
      minimap_cv_.wait(lock, [this]() { return minimap_stop_ || minimap_job_pending_; });
      if (minimap_stop_) return;
      job = std::move(minimap_job_);
      minimap_job_pending_ = false;
      minimap_job_running_ = true;
    }
    const carview::DrivingMinimapProjection proj(job.x, job.z, double(job.heading_rad), job.range_m);
    carview::raster_driving_minimap(scratch_rgba, kMinimapPx, proj, roads_loaded_ ? &roads_ : nullptr, job.track,
                                    job.route, map_style_, job.ellipses);
    {
      std::lock_guard<std::mutex> lock(minimap_mtx_);
      minimap_job_running_ = false;
      if (!minimap_stop_) {
        minimap_result_.x = job.x;
        minimap_result_.z = job.z;
        minimap_result_.range_m = job.range_m;
        minimap_result_.heading_rad = job.heading_rad;
        minimap_result_.real_time_sec = job.real_time_sec;
        minimap_result_.route_sig = job.route_sig;
        minimap_result_.rgba.swap(scratch_rgba);
        minimap_result_ready_ = true;
      }
    }
  }
}

void ForzaTechHud::init(const shift::vfs::VirtualFileSystem& vfs, const std::string& world_name,
                        const std::string& default_world, const std::string& mlp_stem, const std::string& game_id) {
  stop_minimap_worker();
  game_id_ = shift::core::lower_ascii(game_id);
  backend_ = create_hud_backend_for_game(game_id_);
  roads_loaded_ = false;
  cached_race_route_.clear();
  if (!fonts_loaded_) {
    carview::ui::set_gpu_atlas_mode(true);
    carview::ui::atlas_reset();
    fonts_loaded_ = load_fonts_from_vfs(vfs);
    if (fonts_loaded_) carview::ui::prewarm_common_glyphs();
  }
  const std::string wlo = shift::core::lower_ascii(world_name.empty() ? default_world : world_name);
  const std::string dlo = shift::core::lower_ascii(default_world.empty() ? std::string("colorado") : default_world);
  std::vector<uint8_t> nav_bytes;
  if (vfs.read_file("media/tracks/" + wlo + "/" + wlo + ".nav", nav_bytes) ||
      vfs.read_file("media/tracks/" + dlo + "/" + dlo + ".nav", nav_bytes)) {
    traffic::NavMap nav;
    if (traffic::parse_nav(nav_bytes, nav, nullptr)) {
      roads_.build(nav);
      roads_loaded_ = true;
    }
  }
  std::vector<uint8_t> xml_bytes;
  if (vfs.read_file("media/ui/MapProfileMinimap.xml", xml_bytes)) {
    std::string_view xml(reinterpret_cast<const char*>(xml_bytes.data()), xml_bytes.size());
    (void)carview::parse_map_profile(xml, map_style_);
  }
  if (!roads_loaded_ && !mlp_stem.empty()) {
    std::vector<uint8_t> geo_bytes;
    const std::string mlo = shift::core::lower_ascii(mlp_stem);
    if (vfs.read_file("media/ai/tracks/" + mlo + ".geo", geo_bytes) ||
        vfs.read_file("media/ai/tracks/" + mlp_stem + ".geo", geo_bytes)) {
      race::MlpCircuitData mlp{};
      if (race::parse_mlp_geo(geo_bytes, mlp) && mlp.line.points.size() >= 2u) {
        cached_race_route_ = std::move(mlp.line.points);
      }
    }
  }
  load_static_hud_pois_from_vfs(vfs, wlo, dlo, static_pois_);
  (void)load_custom_map_icon_atlas_from_vfs(vfs, custom_map_atlas_);
  if (game_id_ == "fh2")
    (void)load_custom_map_large_icon_atlas_from_vfs(vfs, custom_map_large_atlas_);
  else
    custom_map_large_atlas_ = {};
  minimap_uploaded_ = minimap_has_uv_ = last_ui_empty_ = false;
  minimap_uv_ = {};
  minimap_upload_seq_ = route_gen_ = 0u;
  hud_cache_ = {};
  last_map_x_ = last_map_z_ = 1e9;
  (void)retail_.init(vfs);
}

void ForzaTechHud::set_race_route(std::vector<race::AiLinePoint> route_pts) {
  cached_race_route_ = std::move(route_pts);
  last_route_sig_ = 0u;
  ++route_gen_;
  hud_cache_.valid = false;
}

void ForzaTechHud::fill_minimap_route_scratch(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame) {
  track_scratch_.clear();
  route_scratch_.clear();
  ellipses_scratch_.clear();
  if (!hud.in_race && hud.barn_find_zones && hud.barn_find_zone_count > 0u) {
    const uint32_t bn = std::min(hud.barn_find_zone_count, 9u);
    ellipses_scratch_.reserve(bn);
    for (uint32_t i = 0u; i < bn; ++i) {
      const auto& z = hud.barn_find_zones[i];
      ellipses_scratch_.push_back({z.world_x, z.world_z, z.radius_x_m, z.radius_z_m});
    }
  }
  if (hud.in_race) {
    if (cached_race_route_.size() >= 2u) {
      track_scratch_ = cached_race_route_;
      build_ahead_race_route(cached_race_route_, hud.player_x, hud.player_z, route_scratch_);
    } else if (hud.gps_route && hud.gps_route_count >= 2u) {
      route_scratch_.reserve(hud.gps_route_count);
      for (uint32_t i = 0; i < hud.gps_route_count; ++i)
        route_scratch_.push_back({hud.gps_route[i].world_x, hud.gps_route[i].world_z});
    } else if (frame.driving_line_vertices && frame.driving_line_vertex_count >= 2u) {
      route_scratch_.reserve(frame.driving_line_vertex_count);
      for (uint32_t i = 0; i < frame.driving_line_vertex_count; ++i)
        route_scratch_.push_back(
            {double(frame.driving_line_vertices[i].position[0]), double(frame.driving_line_vertices[i].position[2])});
    }
  } else if (hud.gps_route && hud.gps_route_count >= 2u) {
    route_scratch_.reserve(hud.gps_route_count);
    for (uint32_t i = 0; i < hud.gps_route_count; ++i)
      route_scratch_.push_back({hud.gps_route[i].world_x, hud.gps_route[i].world_z});
  } else if (hud.has_gps_dest) {
    route_scratch_.push_back({hud.player_x, hud.player_z});
    route_scratch_.push_back({hud.gps_dest_x, hud.gps_dest_z});
  }
}

bool ForzaTechHud::poll_async_minimap(float real_time_sec) {
  bool got_async = false;
  MinimapResult done_res;
  {
    std::lock_guard<std::mutex> lock(minimap_mtx_);
    if (minimap_result_ready_) {
      done_res = std::move(minimap_result_);
      minimap_result_ready_ = false;
      got_async = true;
    }
  }
  if (!got_async || done_res.rgba.size() != size_t(kMinimapPx) * kMinimapPx * 4u) return false;
  minimap_rgba_.swap(done_res.rgba);
  std::array<float, 4> uv{};
  if (!carview::ui::atlas_update("ft.hud.minimap", kMinimapPx, kMinimapPx, minimap_rgba_, uv)) return false;
  minimap_uploaded_ = minimap_has_uv_ = true;
  minimap_uv_ = uv;
  ++minimap_upload_seq_;
  last_map_x_ = done_res.x;
  last_map_z_ = done_res.z;
  last_map_range_ = done_res.range_m;
  last_map_heading_ = done_res.heading_rad;
  last_map_time_sec_ = real_time_sec;
  last_route_sig_ = done_res.route_sig;
  return true;
}

void ForzaTechHud::draw_minimap(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float /*w*/, float h,
                                float s) {
  using carview::ui::rgba;
  if (!hud.show_minimap) return;
  const bool split_hud = retail_.has_split_gear_hud();
  const float rad = (split_hud ? 100.0f : 104.0f) * s;
  const float cx = (split_hud ? 182.5f : 181.0f) * s;
  const float cy = h - (split_hud ? 211.0f : 234.0f) * s;
  const double range_m = carview::kMinimapBaseRangeM;
  const uint64_t route_sig = (uint64_t(hud.in_race ? 1u : 0u) << 63) ^ (uint64_t(cached_race_route_.size()) << 32) ^
                             (uint64_t(hud.gps_route_count) << 16) ^ (uint64_t(hud.barn_find_zone_count) << 8) ^
                             uint64_t(hud.has_gps_dest) ^
                             uint64_t(int64_t(std::llround(hud.gps_dest_x)) * 2654435761ull) ^
                             uint64_t(int64_t(std::llround(hud.gps_dest_z)) * 2246822519ull);
  const MinimapUpdateState cur_state{minimap_uploaded_, last_route_sig_, last_map_x_,
                                     last_map_z_,       last_map_range_, last_map_heading_};
  if (should_dispatch_minimap_update(cur_state, hud.player_x, hud.player_z, range_m, hud.player_heading_rad,
                                     route_sig)) {
    start_minimap_worker();
    bool should_queue = false;
    {
      std::lock_guard<std::mutex> lock(minimap_mtx_);
      const MinimapUpdateState pend_state{minimap_job_pending_, minimap_job_.route_sig, minimap_job_.x,
                                          minimap_job_.z,       minimap_job_.range_m,   minimap_job_.heading_rad};
      should_queue =
          !minimap_job_pending_ || should_dispatch_minimap_update(pend_state, hud.player_x, hud.player_z, range_m,
                                                                  hud.player_heading_rad, route_sig);
    }
    if (should_queue) {
      fill_minimap_route_scratch(hud, frame);
      bool wake = false;
      {
        std::lock_guard<std::mutex> lock(minimap_mtx_);
        wake = !minimap_job_running_;
        minimap_job_.x = hud.player_x;
        minimap_job_.z = hud.player_z;
        minimap_job_.range_m = range_m;
        minimap_job_.heading_rad = hud.player_heading_rad;
        minimap_job_.real_time_sec = frame.real_time_sec;
        minimap_job_.route_sig = route_sig;
        minimap_job_.track.swap(track_scratch_);
        minimap_job_.route.swap(route_scratch_);
        minimap_job_.ellipses.swap(ellipses_scratch_);
        minimap_job_pending_ = true;
      }
      if (wake) minimap_cv_.notify_one();
    }
  }
  const carview::DrivingMinimapProjection active_proj(
      minimap_uploaded_ ? last_map_x_ : hud.player_x, minimap_uploaded_ ? last_map_z_ : hud.player_z,
      double(minimap_uploaded_ ? last_map_heading_ : hud.player_heading_rad),
      minimap_uploaded_ ? last_map_range_ : range_m);
  if (minimap_uploaded_ && (minimap_has_uv_ || carview::ui::atlas_find("ft.hud.minimap", minimap_uv_))) {
    minimap_has_uv_ = true;
    list_.image(cx - rad, cy - rad, cx + rad, cy + rad, minimap_uv_, rgba(255, 255, 255, 255));
  } else {
    list_.circle(cx, cy, rad, rgba(16, 20, 26, 170));
  }
  draw_minimap_markers(list_, active_proj, hud, frame, retail_, static_pois_, cx, cy, rad, s);
  const auto pc = active_proj.to_radar(active_proj.project(active_proj.x(), active_proj.z()), cx, cy, rad);
  std::array<float, 4> sheet_uv{};
  if (retail_.minimap_icon_sheet_uv(sheet_uv)) {
    const float du = (sheet_uv[2] - sheet_uv[0]) * 0.125f;
    const float dv = (sheet_uv[3] - sheet_uv[1]) * 0.125f;
    const float base_hw = 18.0f * s;
    const std::array<float, 4> base_uv{sheet_uv[0] + 2.0f * du, sheet_uv[1] + 3.0f * dv, sheet_uv[0] + 3.0f * du,
                                       sheet_uv[1] + 4.0f * dv};
    const std::array<float, 4> top_uv{sheet_uv[0] + 3.0f * du, sheet_uv[1] + 3.0f * dv, sheet_uv[0] + 4.0f * du,
                                      sheet_uv[1] + 4.0f * dv};
    list_.image(pc[0] - base_hw, pc[1] - base_hw, pc[0] + base_hw, pc[1] + base_hw, base_uv, rgba(255, 255, 255, 220));
    list_.image(pc[0] - base_hw, pc[1] - base_hw, pc[0] + base_hw, pc[1] + base_hw, top_uv, rgba(255, 255, 255, 255));
  } else {
    carview::ui4hud::draw_minimap_player_chevron(list_, pc[0], pc[1], 16.5f * s);
  }
}

void ForzaTechHud::build_and_push(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h,
                                  carview::Renderer& renderer) {
  if (!frame.hud || !frame.hud->enabled || target_w == 0u || target_h == 0u) {
    if (!last_ui_empty_) {
      renderer.set_ui({});
      last_ui_empty_ = true;
      hud_cache_.valid = false;
    }
    return;
  }
  if (!backend_) backend_ = create_hud_backend_for_game(game_id_);
  const float dt = std::clamp(frame.dt_sec, 0.001f, 0.05f);
  const float raw_rate = (frame.hud->rpm - prev_rpm_) / dt;
  rpm_rate_ += (raw_rate - rpm_rate_) * std::clamp(dt * 8.0f, 0.0f, 1.0f);
  if (raw_rate == 0.0f && std::fabs(rpm_rate_) < 0.5f) rpm_rate_ = 0.0f;
  prev_rpm_ = frame.hud->rpm;
  abs_flash_ = frame.hud->abs_active ? 0.25f : std::max(0.0f, abs_flash_ - dt);
  tcs_flash_ = frame.hud->tcs_active ? 0.25f : std::max(0.0f, tcs_flash_ - dt);
  stm_flash_ = frame.hud->stm_active ? 0.25f : std::max(0.0f, stm_flash_ - dt);

  const bool map_updated =
      (backend_->uses_async_minimap() && frame.hud->show_minimap) ? poll_async_minimap(frame.real_time_sec) : false;
  const bool skill_animating =
      backend_->uses_horizon_skill_chain() && retail_.tick_skill_chain(*frame.hud, double(frame.real_time_sec), dt);
  const float red_rpm = std::max(1000.0f, frame.hud->redline_rpm > 100.0f ? frame.hud->redline_rpm : 7000.0f);
  const bool fallback_red_pulse = backend_->uses_horizon_skill_chain() && !retail_.ready() && frame.hud->gear > 0 &&
                                  frame.hud->rpm >= red_rpm * 0.92f;
  const uint64_t hud_hash = compute_hud_state_hash(frame, target_w, target_h, minimap_upload_seq_, route_gen_,
                                                   rpm_rate_, abs_flash_, tcs_flash_, stm_flash_);
  if (!should_rebuild_hud(hud_cache_, hud_hash,
                          map_updated || skill_animating || fallback_red_pulse || last_ui_empty_)) {
    return;
  }
  hud_cache_ = {true, hud_hash};
  last_ui_empty_ = false;

  const float w = float(target_w);
  const float h = float(target_h);
  const float s = std::min(w / 1280.0f, h / 720.0f);
  list_.clear();
  ForzaTechHudDrawContext dctx{
      list_,
      retail_,
      static_pois_,
      cached_race_route_,
      dt,
      rpm_rate_,
      abs_flash_,
      tcs_flash_,
      stm_flash_,
      w,
      h,
      s,
      [this, &frame, w, h, s]() { draw_minimap(*frame.hud, frame, w, h, s); },
  };
  backend_->draw(frame, dctx);
  for (auto& patch : carview::ui::atlas_take_dirty_patches()) {
    renderer.ui_atlas_put(patch.x, patch.y, patch.w, patch.h, std::move(patch.rgba));
  }
  renderer.set_ui(list_.items());
}

void ForzaTechHud::build_and_push_nametags_only(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h,
                                                carview::Renderer& renderer) {
  const bool eligible = frame.hud && frame.hud->enabled && frame.hud->blips && frame.hud->blip_count > 0u &&
                        !frame.is_paused && !frame.is_rewinding && target_w > 0u && target_h > 0u &&
                        game_id_ != "fm3" && game_id_ != "fm4";
  if (!eligible) {
    if (!last_ui_empty_) {
      renderer.set_ui({});
      last_ui_empty_ = true;
      hud_cache_.valid = false;
    }
    return;
  }
  const float w = float(target_w);
  const float h = float(target_h);
  const float s = std::min(w / 1280.0f, h / 720.0f);
  list_.clear();
  retail_.draw_world_nametags(list_, *frame.hud, frame, w, h, s);
  for (auto& patch : carview::ui::atlas_take_dirty_patches()) {
    renderer.ui_atlas_put(patch.x, patch.y, patch.w, patch.h, std::move(patch.rgba));
  }
  hud_cache_.valid = false;
  if (list_.items().empty()) {
    if (!last_ui_empty_) {
      renderer.set_ui({});
      last_ui_empty_ = true;
    }
    return;
  }
  last_ui_empty_ = false;
  for (uint32_t i = 0u; i < std::min(frame.hud->blip_count, 32u); ++i) {
    const auto& b = frame.hud->blips[i];
    if (b.label[0] != '\0' && b.kind != 0u && b.kind != 3u) {
      if (last_logged_nametag_ != b.label) {
        last_logged_nametag_ = b.label;
        std::fprintf(stderr, "ft: nametags_only emitted items=%zu first='%s' kind=%u blips=%u\n", list_.items().size(),
                     b.label, unsigned(b.kind), frame.hud->blip_count);
      }
      break;
    }
  }
  renderer.set_ui(list_.items());
}

bool ForzaTechHud::render_custom_map_rgba(double focus_x, double focus_z, float heading_rad, double range_m,
                                          uint32_t dim, std::vector<uint8_t>& out_rgba,
                                          std::span<const CustomMapBlip> blips,
                                          std::span<const std::array<double, 2>> gps_route,
                                          std::span<const carview::MinimapEllipse> ellipses, bool in_race) const {
  if (dim < 16u || dim > 1024u) return false;
  if (!has_roads() && blips.empty() && ellipses.empty() && gps_route.empty()) return false;
  const double safe_range = std::clamp(std::isfinite(range_m) ? range_m : carview::kMinimapBaseRangeM, 40.0, 4000.0);
  const float safe_hdg = std::isfinite(heading_rad) ? heading_rad : 0.0f;
  const carview::DrivingMinimapProjection proj(focus_x, focus_z, double(safe_hdg), safe_range);
  const auto& style = map_style_.roads.empty() ? carview::default_minimap_profile() : map_style_;
  const std::span<const race::AiLinePoint> track =
      in_race ? std::span<const race::AiLinePoint>(cached_race_route_) : std::span<const race::AiLinePoint>{};
  std::vector<std::array<double, 2>> ahead_route;
  std::span<const std::array<double, 2>> active_route = gps_route;
  if (in_race && active_route.empty() && cached_race_route_.size() >= 2u) {
    build_ahead_race_route(cached_race_route_, focus_x, focus_z, ahead_route);
    active_route = ahead_route;
  }
  // Retail 947_HUD DRAW_FF_MESH applies the circular s1 mask + sqrt() gamma2 encode to the 256x256 CUSTOM_MAP RTT.
  carview::raster_driving_minimap(out_rgba, dim, proj, roads_loaded_ ? &roads_ : nullptr, track, active_route, style,
                                  ellipses, /*apply_radial_feather=*/false, /*linearize_for_ui4_gamma2=*/true);
  if (out_rgba.size() != size_t(dim) * size_t(dim) * 4u) return false;
  const bool draw_player_arrow = (safe_range < 900.0);
  const CustomMapTitle map_title = (game_id_ == "fh2") ? CustomMapTitle::kFh2 : CustomMapTitle::kFh1;
  const CustomMapIconAtlas* large_ptr = custom_map_large_atlas_.valid() ? &custom_map_large_atlas_ : nullptr;
  (void)render_custom_map_sprites_rgba(out_rgba, dim, proj, custom_map_atlas_, blips, draw_player_arrow, map_title,
                                       large_ptr);
  return true;
}

bool ForzaTechHud::render_fm4_inline_minimap_rgba(double focus_x, double focus_z, float heading_rad, uint32_t w,
                                                  uint32_t h, std::vector<uint8_t>& out_rgba,
                                                  std::span<const CustomMapBlip> blips) const {
  return raster_fm4_inline_minimap_rgba(focus_x, focus_z, heading_rad, w, h, cached_race_route_, blips, out_rgba);
}

}  // namespace shift::forzatech_render
