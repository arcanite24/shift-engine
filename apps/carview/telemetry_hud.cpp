#include "telemetry_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace carview {
namespace {

uint32_t lerp_rgb(uint8_t r0, uint8_t g0, uint8_t b0, uint8_t r1, uint8_t g1, uint8_t b1, double t) {
  t = std::clamp(t, 0.0, 1.0);
  return ui::rgba(uint8_t(r0 + (r1 - r0) * t), uint8_t(g0 + (g1 - g0) * t), uint8_t(b0 + (b1 - b0) * t), 245);
}

const char* page_title(TelemetryPage p) {
  switch (p) {
    case TelemetryPage::kGeneral: return "TELEMETRY 1/5 : GENERAL";
    case TelemetryPage::kFriction: return "TELEMETRY 2/5 : FRICTION";
    case TelemetryPage::kSuspension: return "TELEMETRY 3/5 : SUSPENSION";
    case TelemetryPage::kTyresHeat: return "TELEMETRY 4/5 : TYRES & HEAT";
    case TelemetryPage::kDamage: return "TELEMETRY 5/5 : DAMAGE";
    default: return "";
  }
}

void draw_bar(ui::List& list, float x, float y, float w, float h, double frac, uint32_t fill_col,
              const char* label = nullptr) {
  list.rect(x, y, x + w, y + h, ui::rgba(28, 34, 44, 220), 2.5f);
  const float fw = float(std::clamp(frac, 0.0, 1.0)) * w;
  if (fw > 1.0f) list.rect(x, y, x + fw, y + h, fill_col, 2.5f);
  if (label && *label) {
    ui::TextStyle ts{};
    ts.size = 9.5f;
    ts.color = ui::rgba(235, 240, 248, 245);
    list.text(x + 4.0f, y + (h - 9.5f) * 0.5f, label, ts);
  }
}

void draw_body_acceleration(ui::List& out, const drive::Vehicle& vehicle, float bx, float by,
                            const ui::TextStyle& lbl) {
  const float cx = bx + 58.0f;
  const float cy = by + 58.0f;
  const float rad = 46.0f;
  out.circle(cx, cy, rad, ui::rgba(28, 36, 48, 220));
  out.frame(cx - rad, cy - rad, cx + rad, cy + rad, ui::rgba(110, 128, 152, 200), 1.5f, rad);
  out.line(cx - rad, cy, cx + rad, cy, 1.0f, ui::rgba(80, 96, 118, 180));
  out.line(cx, cy - rad, cx, cy + rad, 1.0f, ui::rgba(80, 96, 118, 180));
  const double lat = vehicle.lateral_g(), lon = vehicle.longitudinal_g();
  const double norm = std::max(1.5, std::hypot(lat, lon));
  const float gx = float(lat / norm) * (rad - 6.0f);
  const float gy = float(-lon / norm) * (rad - 6.0f);
  out.circle(cx + gx, cy + gy, 5.5f, ui::rgba(248, 72, 48, 255));
  char accel[64];
  std::snprintf(accel, sizeof(accel), "LAT %+.2f g   LONG %+.2f g", lat, lon);
  out.text(bx, cy + rad + 8.0f, accel, lbl);
}

}  // namespace

uint32_t thermal_gradient_color(double temp_c) {
  // Authentic Motorsport blue (cold <50C) -> green (optimal ~85-95C) -> yellow (115C) -> red (>140C).
  if (temp_c <= 50.0) return ui::rgba(46, 134, 244, 245);
  if (temp_c <= 88.0) return lerp_rgb(46, 134, 244, 46, 214, 96, (temp_c - 50.0) / 38.0);
  if (temp_c <= 118.0) return lerp_rgb(46, 214, 96, 248, 206, 36, (temp_c - 88.0) / 30.0);
  return lerp_rgb(248, 206, 36, 236, 44, 36, (temp_c - 118.0) / 32.0);
}

void draw_motorsport_telemetry_hud(TelemetryPage page, const drive::Vehicle& vehicle,
                                   const drive::ConsumablesState& consumables, float x, float y, float w, float h,
                                   ui::List& out) {
  if (page == TelemetryPage::kOff) return;

  out.shadow(x, y, x + w, y + h, ui::rgba(0, 0, 0, 145), 6.0f, 12.0f);
  out.rect(x, y, x + w, y + h, ui::rgba(12, 16, 24, 224), 6.0f);
  out.rect(x, y, x + w, y + 22.0f, ui::rgba(24, 30, 42, 240), 4.0f);
  out.rect(x, y, x + w, y + 3.0f, ui::rgba(220, 44, 40, 255), 1.0f);

  ui::TextStyle hdr{};
  hdr.size = 10.5f;
  hdr.color = ui::rgba(245, 248, 252, 255);
  out.text(x + 8.0f, y + 7.0f, page_title(page), hdr);

  const float bx = x + 10.0f;
  const float by = y + 30.0f;
  const float bw = w - 20.0f;
  const float bh = h - 38.0f;

  ui::TextStyle lbl{};
  lbl.size = 10.0f;
  lbl.color = ui::rgba(186, 200, 218, 240);

  if (page == TelemetryPage::kGeneral) {
    const double tq = vehicle.engine_torque(vehicle.rpm(), vehicle.applied_throttle());
    const double kw = std::max(0.0, tq * vehicle.rpm() * (2.0 * 3.14159265 / 60.0) / 1000.0);
    const double hp = kw * 1.34102;
    char buf[96];
    std::snprintf(buf, sizeof(buf), "POWER %.0f HP (%.0f KW)", hp, kw);
    out.text(bx, by, buf, lbl);
    draw_bar(out, bx, by + 14.0f, bw, 11.0f, hp / 700.0, ui::rgba(244, 152, 28, 245));

    std::snprintf(buf, sizeof(buf), "TORQUE %.0f NM   BOOST %.1f PSI", tq, vehicle.boost_psi());
    out.text(bx, by + 32.0f, buf, lbl);
    draw_bar(out, bx, by + 46.0f, bw, 11.0f, std::fabs(tq) / 650.0, ui::rgba(64, 178, 248, 245));

    const auto& in = vehicle.shaped_input();
    out.text(bx, by + 66.0f, "THROTTLE / BRAKE / FUEL", lbl);
    draw_bar(out, bx, by + 80.0f, bw, 12.0f, in.throttle, ui::rgba(46, 218, 96, 245), "GAS");
    draw_bar(out, bx, by + 96.0f, bw, 12.0f, in.brake, ui::rgba(236, 48, 42, 245), "BRK");
    draw_bar(out, bx, by + 112.0f, bw, 12.0f, consumables.fuel_fraction(), ui::rgba(245, 198, 38, 245), "FUEL");
  } else if (page == TelemetryPage::kFriction) {
    draw_body_acceleration(out, vehicle, bx, by, lbl);

    const float rx = bx + 124.0f;
    const float rw = bw - 124.0f;
    const char* wnames[4] = {"FL", "FR", "RL", "RR"};
    for (int i = 0; i < 4; ++i) {
      const auto& ws = vehicle.wheels()[size_t(i)];
      char buf[48];
      std::snprintf(buf, sizeof(buf), "%s %.0fN", wnames[i], ws.load);
      draw_bar(out, rx, by + float(i) * 26.0f + 8.0f, rw, 18.0f, ws.load / 6500.0,
               thermal_gradient_color(consumables.tyres[size_t(i)].mean_temp_c()), buf);
    }
  } else if (page == TelemetryPage::kSuspension) {
    const char* wnames[4] = {"FL COMP", "FR COMP", "RL COMP", "RR COMP"};
    for (int i = 0; i < 4; ++i) {
      const auto& ws = vehicle.wheels()[size_t(i)];
      const double comp_norm = std::clamp((ws.compression + 0.04) / 0.14, 0.0, 1.0);
      char buf[48];
      std::snprintf(buf, sizeof(buf), "%s %.1fMM", wnames[i], ws.compression * 1000.0);
      draw_bar(out, bx, by + float(i) * 28.0f + 6.0f, bw, 20.0f, comp_norm, ui::rgba(72, 186, 248, 245), buf);
    }
  } else if (page == TelemetryPage::kTyresHeat) {
    // 4-corner 3-Zone (Inner / Mid / Outer) thermal blocks + live PSI, Wear %, Brake C, Fuel!
    const float col_w = (bw - 12.0f) * 0.5f;
    const float row_h = (bh - 30.0f) * 0.5f;
    const char* wnames[4] = {"FL", "FR", "RL", "RR"};
    for (int i = 0; i < 4; ++i) {
      const auto& t = consumables.tyres[size_t(i)];
      const float cx = bx + float(i % 2) * (col_w + 12.0f);
      const float cy = by + float(i / 2) * (row_h + 6.0f);
      const float zw = (col_w - 6.0f) / 3.0f;
      const float zh = std::max(18.0f, row_h - 24.0f);
      // Left wheel: Outer|Mid|Inner; Right wheel: Inner|Mid|Outer (authentic Forza layout!).
      const std::array<double, 3> z = (i % 2 == 0) ? std::array<double, 3>{t.temp_outer_c, t.temp_mid_c, t.temp_inner_c}
                                                   : std::array<double, 3>{t.temp_inner_c, t.temp_mid_c, t.temp_outer_c};
      for (int zi = 0; zi < 3; ++zi) {
        const float zx = cx + float(zi) * (zw + 3.0f);
        out.rect(zx, cy, zx + zw, cy + zh, thermal_gradient_color(z[zi]), 2.5f);
      }
      char info[64];
      std::snprintf(info, sizeof(info), "%s %.0fC %.0fPSI W%.0f%%", wnames[i], t.mean_temp_c(), t.pressure_psi,
                    t.wear * 100.0);
      ui::TextStyle small{};
      small.size = 7.5f;
      small.color = ui::rgba(225, 234, 246, 245);
      out.text(cx, cy + zh + 3.0f, info, small);
    }
    char fbuf[64];
    std::snprintf(fbuf, sizeof(fbuf), "FUEL %.1fL (%.0f%%)  BRK %.0fC", consumables.fuel_liters,
                  consumables.fuel_fraction() * 100.0, consumables.tyres[0].brake_temp_c);
    draw_bar(out, bx, by + bh - 16.0f, bw, 14.0f, consumables.fuel_fraction(), ui::rgba(244, 188, 36, 245), fbuf);
  } else if (page == TelemetryPage::kDamage) {
    const struct {
      const char* name;
      double val;
    } chans[6] = {
        {"ENGINE", consumables.damage.engine},
        {"TRANSMISSION", consumables.damage.transmission},
        {"AERO", consumables.damage.aero},
        {"SUSPENSION", consumables.damage.suspension},
        {"CLUTCH", consumables.damage.clutch},
        {"STEERING", consumables.damage.steering},
    };
    for (int i = 0; i < 6; ++i) {
      const uint32_t col = chans[i].val < 0.15 ? ui::rgba(46, 214, 96, 245)
                                               : (chans[i].val < 0.50 ? ui::rgba(248, 194, 34, 245)
                                                                      : ui::rgba(238, 46, 40, 245));
      char buf[48];
      std::snprintf(buf, sizeof(buf), "%s %.0f%%", chans[i].name, chans[i].val * 100.0);
      draw_bar(out, bx, by + float(i) * 20.0f + 2.0f, bw, 16.0f, 1.0 - chans[i].val, col, buf);
    }
  }
}

}  // namespace carview
