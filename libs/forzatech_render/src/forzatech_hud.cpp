// Native FH1 driving HUD and circular tilted Colorado minimap for shift_forzatech_render.dll.
#include "forzatech_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "fh1data/archive.h"
#include "renderer.h"
#include "screens/map/driving_minimap.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "traffic/nav.h"
#include "ui/ui4_map_hud_widgets.h"

namespace shift::forzatech_render {

namespace {

constexpr uint32_t kMinimapPx = 256u;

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

bool project_world_to_screen(const double vp[16], double x, double y, double z, float w, float h, float& sx,
                             float& sy) {
  const double cx = vp[0] * x + vp[4] * y + vp[8] * z + vp[12];
  const double cy = vp[1] * x + vp[5] * y + vp[9] * z + vp[13];
  const double cw = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
  if (cw <= 0.2) return false;
  const double nx = cx / cw;
  const double ny = cy / cw;
  if (nx < -1.1 || nx > 1.1 || ny < -1.1 || ny > 1.1) return false;
  sx = float((nx * 0.5 + 0.5) * double(w));
  sy = float((ny * 0.5 + 0.5) * double(h));
  return true;
}

}  // namespace

void ForzaTechHud::init(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& game_root,
                        const std::string& world_name) {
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
  const bool dirt = shift::core::iequals_ascii(world_name, "coloradodirt");
  const std::string nav_path =
      dirt ? "media/tracks/coloradodirt/coloradodirt.nav" : "media/tracks/colorado/colorado.nav";
  std::vector<uint8_t> nav_bytes;
  if (vfs.read_file(nav_path, nav_bytes) || vfs.read_file("media/tracks/colorado/colorado.nav", nav_bytes)) {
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
  minimap_uploaded_ = false;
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

void ForzaTechHud::draw_minimap(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float /*w*/, float h,
                                float s) {
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  if (!hud.show_minimap) return;
  const float rad = 104.0f * s;
  const float cx = 182.0f * s;
  const float cy = h - 197.0f * s;
  const float spd_kmh = std::fabs(hud.speed_mps) * 3.6f;
  const double range_m = std::clamp(135.0 + double(spd_kmh) * 0.75, 135.0, 260.0);
  const carview::DrivingMinimapProjection proj(hud.player_x, hud.player_z, double(hud.player_heading_rad), range_m);

  const double dpos = std::hypot(hud.player_x - last_map_x_, hud.player_z - last_map_z_);
  const float dhdg = std::fabs(hud.player_heading_rad - last_map_heading_);
  if (!minimap_uploaded_ || dpos > 0.25 || dhdg > 0.008f || frame.driving_line_vertex_count != last_track_count_) {
    track_scratch_.clear();
    if (frame.driving_line_vertices && frame.driving_line_vertex_count >= 2u) {
      track_scratch_.reserve(frame.driving_line_vertex_count);
      for (uint32_t i = 0; i < frame.driving_line_vertex_count; ++i) {
        race::AiLinePoint pt{};
        pt.x = double(frame.driving_line_vertices[i].position[0]);
        pt.y = double(frame.driving_line_vertices[i].position[1]);
        pt.z = double(frame.driving_line_vertices[i].position[2]);
        track_scratch_.push_back(pt);
      }
    }
    route_scratch_.clear();
    if (hud.gps_route && hud.gps_route_count >= 2u) {
      route_scratch_.reserve(hud.gps_route_count);
      for (uint32_t i = 0; i < hud.gps_route_count; ++i) {
        route_scratch_.push_back({hud.gps_route[i].world_x, hud.gps_route[i].world_z});
      }
    } else if (hud.has_gps_dest) {
      route_scratch_.push_back({hud.player_x, hud.player_z});
      route_scratch_.push_back({hud.gps_dest_x, hud.gps_dest_z});
    }
    carview::raster_driving_minimap(minimap_rgba_, kMinimapPx, proj, roads_loaded_ ? &roads_ : nullptr, track_scratch_,
                                    route_scratch_, map_style_);
    std::array<float, 4> uv{};
    if (carview::ui::atlas_update("ft.hud.minimap", kMinimapPx, kMinimapPx, minimap_rgba_, uv)) {
      minimap_uploaded_ = true;
      last_map_x_ = hud.player_x;
      last_map_z_ = hud.player_z;
      last_map_heading_ = hud.player_heading_rad;
      last_track_count_ = frame.driving_line_vertex_count;
    }
  }
  std::array<float, 4> uv{};
  if (minimap_uploaded_ && carview::ui::atlas_find("ft.hud.minimap", uv)) {
    list_.image(cx - rad, cy - rad, cx + rad, cy + rad, uv, rgba(255, 255, 255, 238));
  } else {
    list_.circle(cx, cy, rad, rgba(16, 20, 26, 170));
  }

  if (hud.blips && hud.blip_count > 0u) {
    std::array<float, 4> sheet_uv{};
    const bool has_sheet = retail_.minimap_icon_sheet_uv(sheet_uv);
    const uint32_t n = std::min(hud.blip_count, 32u);
    for (uint32_t i = 0; i < n; ++i) {
      const auto& b = hud.blips[i];
      const auto mp = proj.project(b.world_x, b.world_z);
      if (mp.x * mp.x + mp.y * mp.y > 0.92f * 0.92f) continue;
      const auto p = proj.to_radar(mp, cx, cy, rad);
      if (has_sheet && b.kind <= 2u) {
        // Retail MapIconSheetSmall 8x8 atlas: cell (5, 3) is the AI/rival disc marker.
        const float du = (sheet_uv[2] - sheet_uv[0]) * 0.125f;
        const float dv = (sheet_uv[3] - sheet_uv[1]) * 0.125f;
        const std::array<float, 4> ai_uv{sheet_uv[0] + 5.0f * du, sheet_uv[1] + 3.0f * dv, sheet_uv[0] + 6.0f * du,
                                         sheet_uv[1] + 4.0f * dv};
        const float hs = 7.0f * s;
        const uint32_t col = (b.kind == 2u) ? rgba(255, 224, 64, 245) : rgba(242, 244, 248, 235);
        list_.image(p[0] - hs, p[1] - hs, p[0] + hs, p[1] + hs, ai_uv, col);
      } else {
        const float r = (b.kind == 3u ? 4.5f : 3.2f) * s;
        list_.circle(p[0], p[1], r + 1.0f * s, rgba(0, 0, 0, 175));
        list_.circle(p[0], p[1], r, b.color_rgba ? b.color_rgba : rgba(240, 242, 246, 235));
      }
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
    list_.circle(p[0], p[1], 5.5f * s, rgba(30, 215, 96, 245));
    const double dist_m = std::hypot(hud.gps_dest_x - hud.player_x, hud.gps_dest_z - hud.player_z);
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
    list_.text(cx, cy + rad + 6.0f * s, db, make_font(Font::kB, 11.5f * s, rgba(190, 255, 196, 240), Align::kCenter));
  }
  const auto pc = proj.to_radar(proj.project(hud.player_x, hud.player_z), cx, cy, rad);
  carview::ui4hud::draw_minimap_player_chevron(list_, pc[0], pc[1], 16.5f * s);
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
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  if (hud.blips && hud.blip_count > 0u) {
    const uint32_t n = std::min(hud.blip_count, 32u);
    const auto ts_shadow = make_font(Font::kB, 11.5f * s, rgba(0, 0, 0, 195), Align::kCenter);
    const auto ts = make_font(Font::kB, 11.5f * s, rgba(255, 255, 255, 242), Align::kCenter);
    for (uint32_t i = 0; i < n; ++i) {
      const auto& b = hud.blips[i];
      if (!b.label[0]) continue;
      const double dist = std::hypot(b.world_x - hud.player_x, b.world_z - hud.player_z);
      if (dist < 4.0 || dist > 140.0) continue;
      float sx = 0.0f, sy = 0.0f;
      if (project_world_to_screen(frame.view_proj_d, b.world_x, double(b.world_y) + 2.1, b.world_z, w, h, sx, sy)) {
        list_.text(sx + 1.0f * s, sy - 15.0f * s, b.label, ts_shadow);
        list_.text(sx, sy - 16.0f * s, b.label, ts);
      }
    }
  }
}

void ForzaTechHud::build_and_push(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h,
                                  carview::Renderer& renderer) {
  if (!frame.hud || !frame.hud->enabled || target_w == 0u || target_h == 0u) {
    renderer.set_ui({});
    return;
  }
  const float dt = std::clamp(frame.dt_sec, 0.001f, 0.05f);
  rpm_rate_ = (frame.hud->rpm - prev_rpm_) / dt;
  prev_rpm_ = frame.hud->rpm;
  abs_flash_ = frame.hud->abs_active ? 0.25f : std::max(0.0f, abs_flash_ - dt);
  tcs_flash_ = frame.hud->tcs_active ? 0.25f : std::max(0.0f, tcs_flash_ - dt);
  stm_flash_ = frame.hud->stm_active ? 0.25f : std::max(0.0f, stm_flash_ - dt);

  const float w = float(target_w);
  const float h = float(target_h);
  const float s = std::min(w / 1280.0f, h / 720.0f);
  list_.clear();
  draw_minimap(*frame.hud, frame, w, h, s);
  if (!retail_.draw_gauge_analog(list_, *frame.hud, rpm_rate_, abs_flash_, tcs_flash_, stm_flash_, w, h, s)) {
    draw_tachometer(*frame.hud, dt, frame.real_time_sec, w, h, s);
  }
  if (!retail_.draw_race_blocks(list_, *frame.hud, w, h, s)) {
    draw_race_and_skill(*frame.hud, w, h, s);
  } else {
    retail_.draw_skill_chain(list_, *frame.hud, w, h, s);
  }
  retail_.draw_radio_station(list_, *frame.hud, w, h, s);
  retail_.draw_notifications_and_prompts(list_, *frame.hud, w, h, s);
  draw_world_overlays(*frame.hud, frame, w, h, s);

  for (auto& patch : carview::ui::atlas_take_dirty_patches()) {
    renderer.ui_atlas_put(patch.x, patch.y, patch.w, patch.h, std::move(patch.rgba));
  }
  renderer.set_ui(list_.items());
}

}  // namespace shift::forzatech_render
