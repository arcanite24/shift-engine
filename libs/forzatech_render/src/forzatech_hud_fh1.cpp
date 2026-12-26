// FH1 Stage 4 HUD backend (947_HUD retail assets + Colorado fallback widgets & nametags).
#include "forzatech_hud_backend.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "forzatech_hud_auth.h"
#include "shift/core/string_utils.h"

namespace shift::forzatech_render {
namespace {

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

class Fh1HudBackend final : public IForzaTechHudBackend {
 public:
  std::string_view backend_id() const override { return "fh1"; }
  bool uses_async_minimap() const override { return true; }
  bool uses_horizon_skill_chain() const override { return true; }

  void draw(const ShiftFrameDesc& frame, ForzaTechHudDrawContext& ctx) override {
    if (!frame.hud) return;
    if (ctx.draw_minimap) ctx.draw_minimap();
    if (!ctx.retail.draw_gauge_analog(ctx.list, *frame.hud, ctx.rpm_rate, ctx.abs_flash, ctx.tcs_flash, ctx.stm_flash,
                                      ctx.width, ctx.height, ctx.scale)) {
      draw_horizon_fallback_tachometer(ctx.list, *frame.hud, ctx.rpm_rate, ctx.abs_flash, ctx.tcs_flash,
                                       frame.real_time_sec, ctx.width, ctx.height, ctx.scale);
    }
    if (!ctx.retail.draw_race_blocks(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale)) {
      if (frame.hud->in_race)
        draw_horizon_fallback_race_and_skill(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale);
    }
    ctx.retail.draw_skill_chain(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale);
    ctx.retail.draw_radio_station(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale);
    ShiftDrivingHudState eff_hud = *frame.hud;
    if (should_synthesize_static_poi_prompt(frame.frame_flags, eff_hud) && std::fabs(eff_hud.speed_mps) < 7.5f &&
        !ctx.static_pois.empty()) {
      double best_d2 = 1e18;
      const StaticHudPoi* best_poi = nullptr;
      for (const auto& poi : ctx.static_pois) {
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
    ctx.retail.draw_notifications_and_prompts(ctx.list, eff_hud, frame.frame_flags, ctx.width, ctx.height, ctx.scale);
    ctx.retail.draw_world_nametags(ctx.list, *frame.hud, frame, ctx.width, ctx.height, ctx.scale);
  }
};

}  // namespace

void draw_horizon_fallback_tachometer(carview::ui::List& list, const ShiftDrivingHudState& hud, float rpm_rate,
                                      float abs_flash, float tcs_flash, float real_t, float w, float h, float s) {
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
  list.circle(cx, cy, 88.0f * s, rgba(16, 18, 22, 162));
  list.circle(cx, cy, 86.0f * s, rgba(32, 34, 40, 74));
  list.arc(cx, cy, 86.5f * s, 1.5f * s, -kSweep, kSweep, rgba(255, 255, 255, 118));

  const float red = std::max(1000.0f, hud.redline_rpm > 100.0f ? hud.redline_rpm : 7000.0f);
  const float top = std::max(7000.0f, std::ceil(std::max(red + 1000.0f, hud.max_rpm) / 1000.0f) * 1000.0f);
  const float rpm = std::clamp(hud.rpm, 0.0f, top);
  const bool at_red = hud.gear > 0 && rpm >= red * 0.92f;
  const float red_pulse = at_red ? (0.5f + 0.5f * std::sin(real_t * 6.2831853f * 9.0f)) : 0.0f;
  auto angle = [&](float r) { return -kSweep + 2.0f * kSweep * std::clamp(r / top, 0.0f, 1.0f); };

  const float a_red = angle(red);
  if (kSweep > a_red + 0.01f) {
    list.arc(cx, cy, 67.0f * s, 9.5f * s, a_red, kSweep, fade(kPink, 0.18f + 0.18f * red_pulse), true);
    list.arc(cx, cy, 76.5f * s, 9.5f * s, a_red, kSweep, fade(kHot, 0.52f + 0.30f * red_pulse), true);
    list.arc(cx, cy, 85.0f * s, 3.0f * s, a_red, kSweep, fade(kHot, 0.94f), true);
  }
  if (at_red) list.arc(cx, cy, 88.2f * s, 3.0f * s, -kSweep, kSweep, fade(kHot, 0.25f + 0.65f * red_pulse));

  const float a = angle(rpm);
  const float sa = std::sin(a), ca = std::cos(a);
  const float accel_boost = std::clamp(rpm_rate / 5000.0f, 0.0f, 1.0f);
  const float span = std::min(a - (-kSweep), 0.44f + 0.28f * accel_boost);
  if (span > 0.02f) {
    for (int i = 0; i < 8; ++i) {
      const float t0 = float(i) / 8.0f, t1 = float(i + 1) / 8.0f;
      const float str = t1 * t1;
      list.arc(cx, cy, 74.0f * s, 16.0f * s, a - span * (1.0f - t0), a - span * (1.0f - t1), fade(kPink, 0.42f * str),
               true);
      list.arc(cx, cy, 85.0f * s, 2.5f * s, a - span * (1.0f - t0), a - span * (1.0f - t1),
               fade(rgba(255, 134, 188), 0.80f * str), true);
    }
  }

  const auto num_ts = make_font(Font::kB, 11.2f * s, rgba(245, 246, 250, 245), Align::kCenter);
  for (float k = 0.0f; k <= top + 1.0f; k += 500.0f) {
    const int q = int(std::lround(k / 500.0f));
    const bool major = (q % 2 == 0);
    const float ta = angle(k), tsa = std::sin(ta), tca = std::cos(ta);
    const float r0 = (major ? 78.5f : 81.5f) * s;
    list.line(cx + r0 * tsa, cy - r0 * tca, cx + 86.2f * s * tsa, cy - 86.2f * s * tca, (major ? 2.2f : 1.3f) * s,
              rgba(255, 255, 255, uint8_t(major ? 245 : 170)));
    if (major && (top <= 10000.0f || ((q / 2) % 2 == 0))) {
      char nb[8];
      std::snprintf(nb, sizeof(nb), "%d", q / 2);
      list.text(cx + 68.5f * s * tsa, cy - 68.5f * s * tca - 0.5f * num_ts.size, nb, num_ts);
    }
  }
  list.line(cx + 61.0f * s * sa, cy - 61.0f * s * ca, cx + 87.2f * s * sa, cy - 87.2f * s * ca, 4.8f * s,
            rgba(249, 0, 100, 140));
  list.line(cx + 61.5f * s * sa, cy - 61.5f * s * ca, cx + 87.0f * s * sa, cy - 87.0f * s * ca, 2.6f * s, kHot);
  list.line(cx + 63.0f * s * sa, cy - 63.0f * s * ca, cx + 86.5f * s * sa, cy - 86.5f * s * ca, 1.2f * s, kCore);

  auto unit_ts = make_font(Font::kA, 9.5f * s, rgba(218, 222, 230, 180), Align::kCenter);
  unit_ts.keep_case = true;
  list.text(cx, cy - 35.0f * s, hud.metric_units ? "km/h" : "mph", unit_ts);

  const int spd_i = std::min(999, int(std::lround(std::fabs(hud.speed_mps) * (hud.metric_units ? 3.6f : 2.2369363f))));
  char dbuf[8];
  std::snprintf(dbuf, sizeof(dbuf), "%03d", spd_i);
  const int lead = spd_i >= 100 ? 0 : (spd_i >= 10 ? 1 : 2);
  for (int i = 0; i < 3; ++i) {
    auto dts =
        make_font(Font::kE, 29.0f * s, (i < lead) ? rgba(235, 238, 244, 70) : rgba(250, 251, 255, 255), Align::kCenter);
    dts.stretch = 0.86f;
    list.text(cx + float(i - 1) * 20.5f * s, cy - 22.5f * s, std::string(1, dbuf[i]), dts);
  }

  char gbuf[8];
  const char* gstr =
      (hud.gear < 0) ? "R" : (hud.gear == 0 ? "N" : (std::snprintf(gbuf, sizeof(gbuf), "%d", hud.gear), gbuf));
  list.text(cx - 24.0f * s, cy + 19.0f * s, gstr,
            make_font(Font::kE, 18.0f * s, at_red ? kHot : rgba(238, 240, 245, 245), Align::kCenter));

  auto ats = make_font(Font::kA, 8.8f * s, rgba(255, 255, 255), Align::kLeft);
  ats.color = assist_color(hud.abs_enabled != 0u, hud.abs_active != 0u, abs_flash);
  list.text(cx - 4.0f * s, cy + 23.0f * s, "ABS", ats);
  ats.color = assist_color(hud.tcs_enabled != 0u, hud.tcs_active != 0u, tcs_flash);
  list.text(cx + 22.0f * s, cy + 23.0f * s, "TCS", ats);
}

void draw_horizon_fallback_race_and_skill(carview::ui::List& list, const ShiftDrivingHudState& hud, float w,
                                          float /*h*/, float s) {
  using carview::ui::Align;
  using carview::ui::Font;
  using carview::ui::rgba;
  if (hud.in_race) {
    const float top_y = 26.0f * s;
    if (hud.place > 0 && hud.total_cars > 0) {
      char pb[24];
      std::snprintf(pb, sizeof(pb), "%d / %d", hud.place, hud.total_cars);
      list.rect(36.0f * s, top_y, 128.0f * s, top_y + 34.0f * s, rgba(14, 16, 20, 155), 5.0f * s);
      list.text(82.0f * s, top_y + 6.0f * s, pb,
                make_font(Font::kE, 20.0f * s, rgba(255, 255, 255, 250), Align::kCenter));
    }
    char tb[32];
    const double t = std::max(0.0, hud.race_time_s);
    const int mins = int(t) / 60;
    const double secs = t - double(mins * 60);
    std::snprintf(tb, sizeof(tb), "%02d:%06.3f", mins, secs);
    list.rect(w - 166.0f * s, top_y, w - 36.0f * s, top_y + 34.0f * s, rgba(14, 16, 20, 155), 5.0f * s);
    list.text(w - 101.0f * s, top_y + 7.0f * s, tb,
              make_font(Font::kB, 17.0f * s, rgba(246, 248, 252, 245), Align::kCenter));
    if (hud.circuit && hud.total_laps > 0) {
      char lb[24];
      std::snprintf(lb, sizeof(lb), "LAP %d/%d", std::max(1, hud.lap), hud.total_laps);
      list.text(w - 101.0f * s, top_y + 40.0f * s, lb,
                make_font(Font::kB, 12.5f * s, rgba(235, 238, 244, 225), Align::kCenter));
    }
  }
  if (hud.skill_active && hud.skill_points > 0) {
    char sb[48];
    std::snprintf(sb, sizeof(sb), "%d x %.1f", hud.skill_points, std::max(1.0f, hud.skill_mult));
    list.text(w * 0.5f, 34.0f * s, sb, make_font(Font::kE, 22.0f * s, rgba(218, 255, 0, 250), Align::kCenter));
    if (hud.skill_label[0]) {
      list.text(w * 0.5f, 60.0f * s, hud.skill_label,
                make_font(Font::kB, 12.0f * s, rgba(255, 255, 255, 235), Align::kCenter));
    }
  }
}

std::unique_ptr<IForzaTechHudBackend> create_fh1_hud_backend() {
  return std::make_unique<Fh1HudBackend>();
}

std::unique_ptr<IForzaTechHudBackend> create_hud_backend_for_game(std::string_view game_id) {
  const std::string lo = shift::core::lower_ascii(game_id);
  if (lo == "fm4") return create_fm4_hud_backend();
  if (lo == "fm3") return create_fm3_hud_backend();
  if (lo == "fh2") return create_fh2_hud_backend();
  return create_fh1_hud_backend();
}

}  // namespace shift::forzatech_render
