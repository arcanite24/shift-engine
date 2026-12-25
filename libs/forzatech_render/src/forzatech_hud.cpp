// Native FH1 driving HUD and circular tilted Colorado minimap for shift_forzatech_render.dll.
#include "forzatech_hud.h"
#include "forzatech_hud_auth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "fh1data/archive.h"
#include "forzatech_hud_fm3.h"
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

carview::ui::TextStyle make_font(carview::ui::Font f, float px, uint32_t col,
                                 carview::ui::Align a = carview::ui::Align::kLeft) {
  carview::ui::TextStyle ts{};
  ts.font = f;
  ts.size = px;
  ts.color = col;
  ts.align = a;
  return ts;
}

uint32_t assist_color(bool enabled, bool active, float flash_timer) {
  using carview::ui::rgba;
  if (!enabled && !active) return rgba(110, 114, 122, 130);
  if (active || flash_timer > 0.0f) {
    const bool bright = (std::fmod(flash_timer * 7.0f, 1.0f) < 0.55f);
    return bright ? rgba(255, 196, 36, 255) : rgba(255, 150, 20, 150);
  }
  return rgba(235, 238, 244, 210);
}

}  // namespace

ForzaTechHud::~ForzaTechHud() {
  stop_minimap_worker();
}

void ForzaTechHud::start_minimap_worker() {
  if (minimap_thread_.joinable()) return;
  minimap_stop_ = false;
  minimap_job_pending_ = false;
  minimap_job_running_ = false;
  minimap_result_ready_ = false;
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
  minimap_result_ready_ = false;
  minimap_job_running_ = false;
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

void ForzaTechHud::init(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& game_root,
                        const std::string& world_name, const std::string& default_world, const std::string& mlp_stem,
                        const std::string& game_id) {
  stop_minimap_worker();
  game_id_ = shift::core::lower_ascii(game_id);
  roads_loaded_ = false;
  cached_race_route_.clear();
  if (!fonts_loaded_) {
    carview::ui::set_gpu_atlas_mode(true);
    carview::ui::atlas_reset();
    std::error_code ec;
    const auto f1 = game_root / "media" / "ui" / "Fonts.zip";
    const auto f2 = game_root / "Media" / "UI" / "Fonts.zip";
    std::string err;
    std::shared_ptr<fh1::Archive> zip;
    if (std::filesystem::exists(f1, ec)) {
      zip = fh1::Archive::open_shared(f1, &err);
    }
    if (!zip && std::filesystem::exists(f2, ec)) {
      zip = fh1::Archive::open_shared(f2, &err);
    }
    if (zip) {
      fonts_loaded_ = carview::ui::load_fonts_from_zip(*zip);
      if (fonts_loaded_) carview::ui::prewarm_common_glyphs();
    }
  }
  const std::string wlo = shift::core::lower_ascii(world_name.empty() ? default_world : world_name);
  const std::string dlo = shift::core::lower_ascii(default_world.empty() ? std::string("colorado") : default_world);
  const std::string nav_path = "media/tracks/" + wlo + "/" + wlo + ".nav";
  const std::string fb_nav = "media/tracks/" + dlo + "/" + dlo + ".nav";
  std::vector<uint8_t> nav_bytes;
  if (vfs.read_file(nav_path, nav_bytes) || vfs.read_file(fb_nav, nav_bytes)) {
    traffic::NavMap nav;
    std::string err;
    if (traffic::parse_nav(nav_bytes, nav, &err)) {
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
  minimap_uploaded_ = false;
  minimap_has_uv_ = false;
  minimap_uv_ = {};
  minimap_upload_seq_ = 0u;
  route_gen_ = 0u;
  hud_cache_ = {};
  last_ui_empty_ = false;
  last_map_x_ = last_map_z_ = 1e9;
  (void)retail_.init(vfs);
}

void ForzaTechHud::draw_tachometer(const ShiftDrivingHudState& hud, float dt, float real_t, float w, float h, float s) {
  using carview::ui::Align;
  using carview::ui::fade;
  using carview::ui::Font;
  using carview::ui::rgba;
  constexpr float kSweep = 2.339f;
  constexpr uint32_t kPink = rgba(249, 0, 100);
  constexpr uint32_t kHot = rgba(255, 36, 126);
  constexpr uint32_t kCore = rgba(255, 232, 244, 245);

  const float cx = w - 122.0f * s;
  const float cy = h - 114.0f * s;
  list_.circle(cx, cy, 88.0f * s, rgba(16, 18, 22, 162));
  list_.circle(cx, cy, 86.0f * s, rgba(32, 34, 40, 74));
  list_.arc(cx, cy, 86.5f * s, 1.5f * s, -kSweep, kSweep, rgba(255, 255, 255, 118));

  const float red = std::max(1000.0f, hud.redline_rpm > 100.0f ? hud.redline_rpm : 7000.0f);
  const float top = std::max(7000.0f, std::ceil(std::max(red + 1000.0f, hud.max_rpm) / 1000.0f) * 1000.0f);
  const float rpm = std::clamp(hud.rpm, 0.0f, top);
  const bool at_red = hud.gear > 0 && rpm >= red * 0.92f;
  const float red_pulse = at_red ? (0.5f + 0.5f * std::sin(real_t * 6.2831853f * 9.0f)) : 0.0f;
  auto angle = [&](float r) { return -kSweep + 2.0f * kSweep * std::clamp(r / top, 0.0f, 1.0f); };

  const float a_red = angle(red);
  if (kSweep > a_red + 0.01f) {
    list_.arc(cx, cy, 67.0f * s, 9.5f * s, a_red, kSweep, fade(kPink, 0.18f + 0.18f * red_pulse), true);
    list_.arc(cx, cy, 76.5f * s, 9.5f * s, a_red, kSweep, fade(kHot, 0.52f + 0.30f * red_pulse), true);
    list_.arc(cx, cy, 85.0f * s, 3.0f * s, a_red, kSweep, fade(kHot, 0.94f), true);
  }
  if (at_red) {
    list_.arc(cx, cy, 88.2f * s, 3.0f * s, -kSweep, kSweep, fade(kHot, 0.25f + 0.65f * red_pulse));
  }

  const float a = angle(rpm);
  const float sa = std::sin(a), ca = std::cos(a);
  const float accel_boost = std::clamp(rpm_rate_ / 5000.0f, 0.0f, 1.0f);
  const float span = std::min(a - (-kSweep), 0.44f + 0.28f * accel_boost);
  if (span > 0.02f) {
    for (int i = 0; i < 8; ++i) {
      const float t0 = float(i) / 8.0f, t1 = float(i + 1) / 8.0f;
      const float str = t1 * t1;
      list_.arc(cx, cy, 74.0f * s, 16.0f * s, a - span * (1.0f - t0), a - span * (1.0f - t1), fade(kPink, 0.42f * str),
                true);
      list_.arc(cx, cy, 85.0f * s, 2.5f * s, a - span * (1.0f - t0), a - span * (1.0f - t1),
                fade(rgba(255, 134, 188), 0.80f * str), true);
    }
  }

  const auto num_ts = make_font(Font::kB, 11.2f * s, rgba(245, 246, 250, 245), Align::kCenter);
  for (float k = 0.0f; k <= top + 1.0f; k += 500.0f) {
    const int q = int(std::lround(k / 500.0f));
    const bool major = (q % 2 == 0);
    const float ta = angle(k), tsa = std::sin(ta), tca = std::cos(ta);
    const float r0 = (major ? 78.5f : 81.5f) * s;
    list_.line(cx + r0 * tsa, cy - r0 * tca, cx + 86.2f * s * tsa, cy - 86.2f * s * tca, (major ? 2.2f : 1.3f) * s,
               rgba(255, 255, 255, uint8_t(major ? 245 : 170)));
    const bool label_num = major && (top <= 10000.0f || ((q / 2) % 2 == 0));
    if (label_num) {
      char nb[8];
      std::snprintf(nb, sizeof(nb), "%d", q / 2);
      list_.text(cx + 68.5f * s * tsa, cy - 68.5f * s * tca - 0.5f * num_ts.size, nb, num_ts);
    }
  }
  list_.line(cx + 61.0f * s * sa, cy - 61.0f * s * ca, cx + 87.2f * s * sa, cy - 87.2f * s * ca, 4.8f * s,
             rgba(249, 0, 100, 140));
  list_.line(cx + 61.5f * s * sa, cy - 61.5f * s * ca, cx + 87.0f * s * sa, cy - 87.0f * s * ca, 2.6f * s, kHot);
  list_.line(cx + 63.0f * s * sa, cy - 63.0f * s * ca, cx + 86.5f * s * sa, cy - 86.5f * s * ca, 1.2f * s, kCore);

  auto unit_ts = make_font(Font::kA, 9.5f * s, rgba(218, 222, 230, 180), Align::kCenter);
  unit_ts.keep_case = true;
  list_.text(cx, cy - 35.0f * s, hud.metric_units ? "km/h" : "mph", unit_ts);

  const float disp_spd = std::fabs(hud.speed_mps) * (hud.metric_units ? 3.6f : 2.2369363f);
  const int spd_i = std::min(999, int(std::lround(disp_spd)));
  char dbuf[8];
  std::snprintf(dbuf, sizeof(dbuf), "%03d", spd_i);
  const int lead = spd_i >= 100 ? 0 : (spd_i >= 10 ? 1 : 2);
  for (int i = 0; i < 3; ++i) {
    auto dts =
        make_font(Font::kE, 29.0f * s, (i < lead) ? rgba(235, 238, 244, 70) : rgba(250, 251, 255, 255), Align::kCenter);
    dts.stretch = 0.86f;
    list_.text(cx + float(i - 1) * 20.5f * s, cy - 22.5f * s, std::string(1, dbuf[i]), dts);
  }

  char gbuf[8];
  const char* gstr =
      (hud.gear < 0) ? "R" : (hud.gear == 0 ? "N" : (std::snprintf(gbuf, sizeof(gbuf), "%d", hud.gear), gbuf));
  auto gts = make_font(Font::kE, 18.0f * s, at_red ? kHot : rgba(238, 240, 245, 245), Align::kCenter);
  list_.text(cx - 24.0f * s, cy + 19.0f * s, gstr, gts);

  abs_flash_ = hud.abs_active ? 0.25f : std::max(0.0f, abs_flash_ - dt);
  tcs_flash_ = hud.tcs_active ? 0.25f : std::max(0.0f, tcs_flash_ - dt);
  stm_flash_ = hud.stm_active ? 0.25f : std::max(0.0f, stm_flash_ - dt);
  auto ats = make_font(Font::kA, 8.8f * s, rgba(255, 255, 255), Align::kLeft);
  ats.color = assist_color(hud.abs_enabled != 0u, hud.abs_active != 0u, abs_flash_);
  list_.text(cx - 4.0f * s, cy + 23.0f * s, "ABS", ats);
  ats.color = assist_color(hud.tcs_enabled != 0u, hud.tcs_active != 0u, tcs_flash_);
  list_.text(cx + 22.0f * s, cy + 23.0f * s, "TCS", ats);
}

namespace {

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
      // MapProfileMinimap.xml checkpoints: Size=64, Atlas (2,5), ColourPrimary (74,238,97,255).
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
      const auto mp = proj.project(b.world_x, b.world_z);
      if (mp.x * mp.x + mp.y * mp.y > 0.90f * 0.90f) continue;
      const auto p = proj.to_radar(mp, cx, cy, rad);
      const float sc = std::clamp(mp.scale, 0.55f, 1.30f);
      if (sheets.has_sheet && b.kind <= 2u) {
        const float hs = (b.kind == 0u ? 5.5f : 10.5f) * s * sc;
        const uint32_t col =
            b.color_rgba ? b.color_rgba : ((b.kind == 0u) ? rgba(96, 98, 102, 220) : rgba(249, 0, 100, 250));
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
      size_t best_i = 0u;
      double best_d2 = 1e30;
      for (size_t i = 0u; i < cached_race_route_.size(); ++i) {
        const double dx = cached_race_route_[i].x - hud.player_x;
        const double dz = cached_race_route_[i].z - hud.player_z;
        const double d2 = dx * dx + dz * dz;
        if (d2 < best_d2) {
          best_d2 = d2;
          best_i = i;
        }
      }
      const size_t n = cached_race_route_.size();
      route_scratch_.reserve(n);
      route_scratch_.push_back({hud.player_x, hud.player_z});
      double acc_m = 0.0;
      for (size_t step = 1u; step < n && acc_m < 900.0; ++step) {
        const size_t idx = (best_i + step) % n;
        const auto& prev = cached_race_route_[(idx + n - 1u) % n];
        const auto& pt = cached_race_route_[idx];
        acc_m += std::hypot(pt.x - prev.x, pt.z - prev.z);
        route_scratch_.push_back({pt.x, pt.z});
      }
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
    for (uint32_t i = 0; i < hud.gps_route_count; ++i) {
      route_scratch_.push_back({hud.gps_route[i].world_x, hud.gps_route[i].world_z});
    }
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
  minimap_uploaded_ = true;
  minimap_has_uv_ = true;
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
  const float cx = (split_hud ? 176.5f : 181.0f) * s;
  const float cy = h - (split_hud ? 222.0f : 234.0f) * s;
  // Exact TU4 minimap half-range (speed_t = 0.0 -> 345.35 / cot(27.5 deg) = 179.778 m).
  const double range_m = carview::kMinimapBaseRangeM;

  const uint64_t route_sig = (uint64_t(hud.in_race ? 1u : 0u) << 63) ^ (uint64_t(cached_race_route_.size()) << 32) ^
                             (uint64_t(hud.gps_route_count) << 16) ^ (uint64_t(hud.barn_find_zone_count) << 8) ^
                             uint64_t(hud.has_gps_dest) ^
                             uint64_t(int64_t(std::llround(hud.gps_dest_x)) * 2654435761ull) ^
                             uint64_t(int64_t(std::llround(hud.gps_dest_z)) * 2246822519ull);
  const MinimapUpdateState cur_state{minimap_uploaded_, last_route_sig_, last_map_x_,
                                     last_map_z_,       last_map_range_, last_map_heading_};
  const bool map_due =
      should_dispatch_minimap_update(cur_state, hud.player_x, hud.player_z, range_m, hud.player_heading_rad, route_sig);
  if (map_due) {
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
    const float hw = 18.0f * s;
    const std::array<float, 4> base_uv{sheet_uv[0] + 2.0f * du, sheet_uv[1] + 3.0f * dv, sheet_uv[0] + 3.0f * du,
                                       sheet_uv[1] + 4.0f * dv};
    const std::array<float, 4> top_uv{sheet_uv[0] + 3.0f * du, sheet_uv[1] + 3.0f * dv, sheet_uv[0] + 4.0f * du,
                                      sheet_uv[1] + 4.0f * dv};
    list_.image(pc[0] - base_hw, pc[1] - base_hw, pc[0] + base_hw, pc[1] + base_hw, base_uv, rgba(255, 255, 255, 220));
    list_.image(pc[0] - hw, pc[1] - hw, pc[0] + hw, pc[1] + hw, top_uv, rgba(255, 255, 255, 255));
  } else {
    carview::ui4hud::draw_minimap_player_chevron(list_, pc[0], pc[1], 16.5f * s);
  }
}

void ForzaTechHud::draw_race_and_skill(const ShiftDrivingHudState& hud, float w, float /*h*/, float s) {
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  if (hud.in_race) {
    const float top_y = 26.0f * s;
    if (hud.place > 0 && hud.total_cars > 0) {
      char pb[24];
      std::snprintf(pb, sizeof(pb), "%d / %d", hud.place, hud.total_cars);
      list_.rect(36.0f * s, top_y, 128.0f * s, top_y + 34.0f * s, rgba(14, 16, 20, 155), 5.0f * s);
      list_.text(82.0f * s, top_y + 6.0f * s, pb,
                 make_font(Font::kE, 20.0f * s, rgba(255, 255, 255, 250), Align::kCenter));
    }
    char tb[32];
    const double t = std::max(0.0, hud.race_time_s);
    const int mins = int(t) / 60;
    const double secs = t - double(mins * 60);
    std::snprintf(tb, sizeof(tb), "%02d:%06.3f", mins, secs);
    list_.rect(w - 166.0f * s, top_y, w - 36.0f * s, top_y + 34.0f * s, rgba(14, 16, 20, 155), 5.0f * s);
    list_.text(w - 101.0f * s, top_y + 7.0f * s, tb,
               make_font(Font::kB, 17.0f * s, rgba(246, 248, 252, 245), Align::kCenter));
    if (hud.circuit && hud.total_laps > 0) {
      char lb[24];
      std::snprintf(lb, sizeof(lb), "LAP %d/%d", std::max(1, hud.lap), hud.total_laps);
      list_.text(w - 101.0f * s, top_y + 40.0f * s, lb,
                 make_font(Font::kB, 12.5f * s, rgba(235, 238, 244, 225), Align::kCenter));
    }
  }
  if (hud.skill_active && hud.skill_points > 0) {
    char sb[48];
    std::snprintf(sb, sizeof(sb), "%d x %.1f", hud.skill_points, std::max(1.0f, hud.skill_mult));
    list_.text(w * 0.5f, 34.0f * s, sb, make_font(Font::kE, 22.0f * s, rgba(218, 255, 0, 250), Align::kCenter));
    if (hud.skill_label[0]) {
      list_.text(w * 0.5f, 60.0f * s, hud.skill_label,
                 make_font(Font::kB, 12.0f * s, rgba(255, 255, 255, 235), Align::kCenter));
    }
  }
}

void ForzaTechHud::draw_world_overlays(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float w, float h,
                                       float s) {
  retail_.draw_world_nametags(list_, hud, frame, w, h, s);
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
  const float dt = std::clamp(frame.dt_sec, 0.001f, 0.05f);
  const float raw_rate = (frame.hud->rpm - prev_rpm_) / dt;
  rpm_rate_ += (raw_rate - rpm_rate_) * std::clamp(dt * 8.0f, 0.0f, 1.0f);
  if (raw_rate == 0.0f && std::fabs(rpm_rate_) < 0.5f) rpm_rate_ = 0.0f;
  prev_rpm_ = frame.hud->rpm;
  abs_flash_ = frame.hud->abs_active ? 0.25f : std::max(0.0f, abs_flash_ - dt);
  tcs_flash_ = frame.hud->tcs_active ? 0.25f : std::max(0.0f, tcs_flash_ - dt);
  stm_flash_ = frame.hud->stm_active ? 0.25f : std::max(0.0f, stm_flash_ - dt);

  const bool is_fm3 = (game_id_ == "fm3");
  const bool map_updated = (!is_fm3 && frame.hud->show_minimap) ? poll_async_minimap(frame.real_time_sec) : false;
  const bool skill_animating = !is_fm3 && retail_.tick_skill_chain(*frame.hud, double(frame.real_time_sec), dt);
  const float red_rpm = std::max(1000.0f, frame.hud->redline_rpm > 100.0f ? frame.hud->redline_rpm : 7000.0f);
  const bool fallback_red_pulse =
      !is_fm3 && !retail_.ready() && frame.hud->gear > 0 && frame.hud->rpm >= red_rpm * 0.92f;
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
  if (is_fm3) {
    draw_fm3_driving_hud(list_, *frame.hud, cached_race_route_, w, h, s);
    for (auto& patch : carview::ui::atlas_take_dirty_patches()) {
      renderer.ui_atlas_put(patch.x, patch.y, patch.w, patch.h, std::move(patch.rgba));
    }
    renderer.set_ui(list_.items());
    return;
  }
  draw_minimap(*frame.hud, frame, w, h, s);
  if (!retail_.draw_gauge_analog(list_, *frame.hud, rpm_rate_, abs_flash_, tcs_flash_, stm_flash_, w, h, s)) {
    draw_tachometer(*frame.hud, dt, frame.real_time_sec, w, h, s);
  }
  if (!retail_.draw_race_blocks(list_, *frame.hud, w, h, s)) {
    if (frame.hud->in_race) draw_race_and_skill(*frame.hud, w, h, s);
  }
  retail_.draw_skill_chain(list_, *frame.hud, w, h, s);
  retail_.draw_radio_station(list_, *frame.hud, w, h, s);
  ShiftDrivingHudState eff_hud = *frame.hud;
  if (should_synthesize_static_poi_prompt(frame.frame_flags, eff_hud) && std::fabs(eff_hud.speed_mps) < 7.5f &&
      !static_pois_.empty()) {
    double best_d2 = 1e18;
    const StaticHudPoi* best_poi = nullptr;
    for (const auto& poi : static_pois_) {
      if (poi.prompt_radius_m <= 0.0f || poi.title.empty()) continue;
      const double dx = poi.x - eff_hud.player_x;
      const double dz = poi.z - eff_hud.player_z;
      const double d2 = dx * dx + dz * dz;
      const double r2 = double(poi.prompt_radius_m) * double(poi.prompt_radius_m);
      if (d2 <= r2 && d2 < best_d2) {
        best_d2 = d2;
        best_poi = &poi;
      }
    }
    if (best_poi) {
      std::snprintf(eff_hud.prompt_title, sizeof(eff_hud.prompt_title), "%s", best_poi->title.c_str());
      std::snprintf(eff_hud.prompt_action, sizeof(eff_hud.prompt_action), "%s", best_poi->action.c_str());
    }
  }
  retail_.draw_notifications_and_prompts(list_, eff_hud, frame.frame_flags, w, h, s);
  draw_world_overlays(*frame.hud, frame, w, h, s);

  for (auto& patch : carview::ui::atlas_take_dirty_patches()) {
    renderer.ui_atlas_put(patch.x, patch.y, patch.w, patch.h, std::move(patch.rgba));
  }
  renderer.set_ui(list_.items());
}

}  // namespace shift::forzatech_render
