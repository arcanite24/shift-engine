// Retail FH1 Anark UI4 (947_HUD) asset mount & oracle-calibrated GAUGE_ANALOG renderer.
#include "forzatech_hud_retail.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <mutex>
#include <unordered_set>
#include <vector>

#include "fh1data/xds.h"
#include "forzatech_hud_retail_internal.h"
#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "ui4_chrome.h"

namespace carview {
namespace {

std::function<std::string(const std::string&)>& ft_text_fn() {
  static std::function<std::string(const std::string&)> f;
  return f;
}

std::function<bool(const std::string&, std::array<float, 4>&)>& ft_tex_fn() {
  static std::function<bool(const std::string&, std::array<float, 4>&)> f;
  return f;
}

}  // namespace

void set_game_text(std::function<std::string(const std::string&)> source) {
  ft_text_fn() = std::move(source);
}

void set_ui_textures(std::function<bool(const std::string&, std::array<float, 4>&)> source) {
  ft_tex_fn() = source;
  ui4::set_texture_loader(std::move(source));
  notify_ui_atlas_changed();
}

bool ui_texture(const std::string& path, std::array<float, 4>& uv) {
  return ft_tex_fn() && ft_tex_fn()(path, uv);
}

std::string strip_ui_inline_tags(std::string s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '{') {
      const size_t close = s.find('}', i + 1);
      if (close != std::string::npos && close - i <= 64) {
        i = close + 1;
        continue;
      }
    }
    out.push_back(s[i++]);
  }
  return out;
}

std::string game_text(const std::string& value) {
  std::string r = ft_text_fn() ? ft_text_fn()(value) : value;
  return (r.find('{') != std::string::npos) ? strip_ui_inline_tags(std::move(r)) : r;
}

std::string game_text_raw(const std::string& value) {
  return ft_text_fn() ? ft_text_fn()(value) : value;
}

}  // namespace carview

namespace shift::forzatech_render {

using namespace hud_retail_detail;

namespace {

constexpr float kDialZero = 2.339f;
constexpr float kHalfPi = 1.5707963268f;
constexpr float kPi = 3.1415926536f;
// Retail FM3 GAUGE_ANALOG (947_HUD, verified on CrownJewel FOR_Fiesta_09): 0 RPM at 6:00 (180 deg),
// sweeping 228 deg clockwise to top RPM at ~1:36 (408 deg), followed by curved fuel arc at 57..128 deg.
constexpr float kFm3DialSweep = 3.9793506945f;  // 228 deg (180..408 deg clockwise from 12:00)
constexpr uint32_t kFm3RedZone = carview::ui::rgba(196, 40, 38, 245);
constexpr float kRedBandInner = 59.0f;
constexpr float kRedBandRim = 82.8f;
constexpr float kRedBandAlpha0 = 0.27f;
constexpr float kRedBandAlpha1 = 0.74f;
constexpr int kRedBandSteps = 8;
constexpr uint32_t kRedZone = carview::ui::rgba(255, 3, 96);
constexpr float kNeedleOut = -14.0f;
constexpr float kNeedleTrailPivotDx = 18.0f;
constexpr float kNeedleTrailRadialDy = 1.0f;
constexpr uint32_t kLeadingZero = carview::ui::rgba(200, 200, 200, 80);
constexpr uint32_t kActiveDigit = carview::ui::rgba(244, 244, 244);
constexpr uint32_t kAssistIdle = carview::ui::rgba(33, 33, 33);
constexpr uint32_t kGearGrey = carview::ui::rgba(0xBA, 0xB9, 0xB8);
constexpr uint32_t kSplitDialTrack = carview::ui::rgba(255, 255, 255, 28);
constexpr uint32_t kSplitDialInnerRim = carview::ui::rgba(255, 255, 255, 78);
constexpr uint32_t kSplitDialRimWhite = carview::ui::rgba(242, 244, 248, 240);
constexpr uint32_t kSplitDialRedline = carview::ui::rgba(232, 78, 30, 250);

void apply_split_gear_dial(carview::SceneScreen& sc, const carview::SceneDraw& sd, int gauge, int needle,
                           const ShiftDrivingHudState& hud) {
  sc.hide(find_child(sd, gauge, "TEXT_GEAR_ANALOG"));
  if (const int grp = direct_child(sd, needle, "Group"); grp >= 0) sc.at(grp).turn = -sd.angle(grp);
  sc.hide(find_child_path(sd, needle, "Group/Swooshes"));
  sc.hide(find_child(sd, needle, "rotation"));
  sc.hide(find_child(sd, needle, "rotation2"));
  sc.hide(find_child(sd, needle, "Redline"));
  if (const int gear_grp = direct_child(sd, gauge, "GEAR"); gear_grp >= 0) {
    for (int c : sd.children_of(gear_grp)) sc.hide(c);
    const int g = std::clamp(int(hud.gear), -1, 8);
    const std::string want = (g < 0)    ? "HUD_Dial_Digital_Gear_R"
                             : (g == 0) ? "HUD_Dial_Digital_Gear_N"
                                        : ("HUD_Dial_Digital_Gear_" + std::to_string(g));
    sc.show(find_child(sd, gear_grp, want), 1.0f);
  }
  if (const int assists = find_child(sd, gauge, "ASSIST_ICONS"); assists >= 0) {
    auto fix_idle = [&](std::string_view slot, std::string_view off_name, bool enabled, bool active) {
      const int n = find_child(sd, assists, slot);
      if (n < 0 || active) return;
      sc.show(n, 1.0f);
      sc.hide(find_child(sd, n, "Glow"));
      const int on_n = find_child(sd, n, "Rectangle_ON");
      const int off_n = find_child(sd, n, off_name);
      // Retail FH2 ABSOn.xds/TCS ON.xds (Rectangle_ON) are bright yellow active warning sprites;
      // ABSOff.xds/TCS OFF.xds (off_n) are the neutral grey unslashed idle circles (Xenos max 99,99,99).
      sc.hide(on_n);
      if (off_n >= 0) {
        sc.show(off_n, 1.0f);
        sc.at(off_n).tint = enabled ? carview::ui::rgba(112, 112, 112, 225) : carview::ui::rgba(72, 72, 72, 155);
      }
    };
    fix_idle("HUD_ABS", "ABSOff", hud.abs_enabled != 0u, hud.abs_active != 0u);
    fix_idle("HUD_TCS", "TCS_OFF", hud.tcs_enabled != 0u, hud.tcs_active != 0u);
    fix_idle("HUD_SHIFT_LIGHT", "Rectangle_OFF", false, false);
  }
  if (const int rpm_mph = find_child_path(sd, gauge, "RPM_ANALOG/Elements/RPM_and_MPH"); rpm_mph >= 0) {
    sc.hide(find_child(sd, rpm_mph, "MainBackRing"));
  }
  if (const int bar = find_child_path(sd, needle, "Group/Rectangle"); bar >= 0) {
    sc.at(bar).scale = 0.48f;
    sc.at(bar).dy = 21.0f;
  }
  if (const int ut = find_child(sd, gauge, "TEXT_SPEED_UNIT_ANALOG"); ut >= 0) {
    sc.text(ut, hud.metric_units ? "KM/H" : "MPH");
  }
}

void draw_split_gear_rim(carview::ui::List& l, float hx, float hy, float s, float rpm_a, float red_a0, float red_a1) {
  const float r_rim = (kRedBandRim + 2.2f) * s;
  const float r_in = (kRedBandInner + 14.0f) * s;
  const float band_w = (r_rim - r_in);
  const float r_mid = 0.5f * (r_in + r_rim);
  const float white_end = std::clamp(std::min(rpm_a, red_a0), -kDialZero, red_a0);
  if (red_a0 > -kDialZero) {
    l.arc(hx, hy, r_mid, band_w, -kDialZero, red_a0, kSplitDialTrack, true);
    l.arc(hx, hy, r_in, 1.0f * s, -kDialZero, red_a0, kSplitDialInnerRim, true);
  }
  if (white_end > -kDialZero + 0.01f) {
    l.arc(hx, hy, r_mid, band_w, -kDialZero, white_end, carview::ui::rgba(244, 246, 250, 215), true);
    l.arc(hx, hy, r_rim, 3.0f * s, -kDialZero, white_end, kSplitDialRimWhite, true);
  }
  if (red_a1 > red_a0) {
    l.arc(hx, hy, r_mid, band_w, red_a0, red_a1, carview::ui::fade(kSplitDialRedline, 0.72f), true);
    l.arc(hx, hy, r_rim, 3.4f * s, red_a0, red_a1, kSplitDialRedline, true);
  }
}

struct DialScale {
  int top = 8;
  int step = 1;
  int last = 7;
};

DialScale compute_dial_scale(double redline_rpm, bool is_fm3_dial) {
  const double clamped = std::clamp(redline_rpm, 1000.0, 20000.0);
  if (is_fm3_dial) {
    const int top = std::max(4, int(std::floor(clamped / 1000.0 + 1e-6)) + 1);
    if (top <= 10) return {top, 1, top - 1};
    const int even = ((top + 1) / 2) * 2;
    return {even, 2, even - 2};
  }
  const int top = int(std::floor(clamped / 1000.0 + 1e-6)) + 2;
  if (top <= 9) return {top, 1, top - 1};
  const int even = ((top + 1) / 2) * 2;
  return {even, 2, even};
}

float dial_angle_scene(double v_krpm, const DialScale& ds, bool is_fm3_dial) {
  const double t = std::clamp(v_krpm / double(ds.top), 0.0, 1.0);
  if (is_fm3_dial) return -kHalfPi - kFm3DialSweep * float(t);
  return kDialZero - 2.0f * kDialZero * float(t);
}

void draw_dial_redline_band(carview::ui::List& l, bool split_gear, bool is_fm3_dial, float hx, float hy, float s,
                            float rpm_scene_a, float red_a0, float red_a1, float fuel_fraction) {
  if (split_gear) {
    draw_split_gear_rim(l, hx, hy, s, -rpm_scene_a, red_a0, red_a1);
  } else if (is_fm3_dial) {
    constexpr int kFm3Segs = 22;
    const float step = kFm3DialSweep / float(kFm3Segs);
    const float gap = step * 0.22f;
    for (int i = 0; i < kFm3Segs; ++i) {
      const float a0 = kPi + float(i) * step + 0.5f * gap;
      const float a1 = kPi + float(i + 1) * step - 0.5f * gap;
      const float mid = 0.5f * (a0 + a1);
      const float t = (float(i) + 0.5f) / float(kFm3Segs);
      uint32_t col = kFm3RedZone;
      if (mid < red_a0) {
        // Retail FM3 static segmented scale: dark grey 0..1 kRPM ramping to crisp white 3..redline.
        const float ramp = std::clamp((t - 0.16f) / 0.30f, 0.0f, 1.0f);
        const uint8_t v = uint8_t(std::lround(82.0f + ramp * 144.0f));
        col = carview::ui::rgba(v, v, v, uint8_t(std::lround(215.0f + ramp * 25.0f)));
      }
      l.arc(hx, hy, 78.0f * s, 5.0f * s, a0, a1, col, true);
    }
    if (fuel_fraction >= 0.0f) {
      constexpr float kFuelA0 = 0.99483767f;  // 57 deg clockwise from 12:00
      constexpr float kFuelA1 = 2.23402144f;  // 128 deg clockwise from 12:00
      const float f01 = std::clamp(fuel_fraction, 0.0f, 1.0f);
      l.arc(hx, hy, 78.0f * s, 3.0f * s, kFuelA0, kFuelA1, carview::ui::rgba(52, 54, 58, 220), true);
      if (f01 > 0.01f) {
        const float f_end = kFuelA1;
        const float f_start = kFuelA1 - (kFuelA1 - kFuelA0) * f01;
        const uint32_t fcol = (f01 < 0.15f) ? carview::ui::rgba(232, 68, 42, 240) : carview::ui::rgba(88, 90, 94, 225);
        l.arc(hx, hy, 78.0f * s, 3.0f * s, f_start, f_end, fcol, true);
      }
    }
  } else if (red_a1 > red_a0) {
    for (int i = 0; i < kRedBandSteps; ++i) {
      const float k = float(i) / float(kRedBandSteps - 1);
      const float r = kRedBandInner + (kRedBandRim - kRedBandInner) * (float(i) + 0.5f) / float(kRedBandSteps);
      const float a = kRedBandAlpha0 + (kRedBandAlpha1 - kRedBandAlpha0) * k;
      l.arc(hx, hy, r * s, (kRedBandRim - kRedBandInner) / float(kRedBandSteps) * s + 0.5f, red_a0, red_a1,
            carview::ui::fade(kRedZone, a), true);
    }
    l.arc(hx, hy, (kRedBandRim + 1.25f) * s, 2.5f * s, red_a0, red_a1, kRedZone, true);
  }
}

void downsample_rgba_if_large(uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba, uint32_t max_dim) {
  while (w > max_dim || h > max_dim) {
    const uint32_t nw = std::max(1u, w / 2u);
    const uint32_t nh = std::max(1u, h / 2u);
    std::vector<uint8_t> dst(size_t(nw) * nh * 4u);
    for (uint32_t y = 0; y < nh; ++y) {
      for (uint32_t x = 0; x < nw; ++x) {
        for (uint32_t c = 0; c < 4u; ++c) {
          const uint32_t sx = std::min(w - 1u, x * 2u);
          const uint32_t sy = std::min(h - 1u, y * 2u);
          const uint32_t sx1 = std::min(w - 1u, sx + 1u);
          const uint32_t sy1 = std::min(h - 1u, sy + 1u);
          const uint32_t sum =
              uint32_t(rgba[(size_t(sy) * w + sx) * 4u + c]) + uint32_t(rgba[(size_t(sy) * w + sx1) * 4u + c]) +
              uint32_t(rgba[(size_t(sy1) * w + sx) * 4u + c]) + uint32_t(rgba[(size_t(sy1) * w + sx1) * 4u + c]);
          dst[(size_t(y) * nw + x) * 4u + c] = uint8_t((sum + 2u) >> 2);
        }
      }
    }
    rgba.swap(dst);
    w = nw;
    h = nh;
  }
}

bool load_retail_texture(const std::shared_ptr<RetailHudAssetHost::State>& st, const std::string& path,
                         std::array<float, 4>& uv) {
  if (carview::ui::atlas_find(path, uv)) return true;
  std::lock_guard<std::mutex> lk(st->mtx);
  if (carview::ui::atlas_find(path, uv)) return true;
  if (st->failed_textures.count(path) || !st->vfs) return false;

  const bool common = shift::core::istarts_with_ascii(path, "T:");
  std::string rel = shift::vfs::normalize_vpath(common ? std::string_view(path).substr(2) : path);
  if (rel.empty()) return false;
  if (!rel.ends_with(".xds")) rel += ".xds";
  auto& first = common ? st->tex_zip : st->horizon_zip;
  auto& second = common ? st->horizon_zip : st->tex_zip;
  std::vector<uint8_t> raw;
  auto read_leaf = [&](const shift::vfs::StreamingZipArchive& zip) {
    std::string resolved;
    return zip.find_by_basename(rel, resolved) && zip.read_member(resolved, raw);
  };
  const bool got = (!common && st->vfs->read_file("media/ui/textures/horizon/" + rel, raw)) ||
                   st->vfs->read_file("media/ui/textures/" + rel, raw) || st->vfs->read_file("media/ui/" + rel, raw) ||
                   first.read_member(rel, raw) || second.read_member(rel, raw) || read_leaf(first) || read_leaf(second);
  if (!got || raw.empty()) {
    st->failed_textures.insert(path);
    return false;
  }
  fh1::XdsResult decoded = fh1::decode_xds(raw, false);
  if (decoded.levels.empty() || decoded.levels[0].width == 0 || decoded.levels[0].height == 0) {
    st->failed_textures.insert(path);
    return false;
  }
  uint32_t w = decoded.levels[0].width;
  uint32_t h = decoded.levels[0].height;
  auto rgba = std::move(decoded.levels[0].rgba);
  // Keep thin horizontal HUD pill/tape masks (e.g. 1024x32 HUDPill01..03, 1024x64 CrispTapeSkills/SmudgeTape01)
  // at native 1:1 resolution so retail alpha speckles and distressed edges remain sharp.
  const uint32_t max_dim = (std::min(w, h) <= 128u) ? 1024u : 512u;
  downsample_rgba_if_large(w, h, rgba, max_dim);
  return carview::ui::atlas_image(path, w, h, rgba, uv);
}

const fh1::UiScene* load_retail_scene(const std::shared_ptr<RetailHudAssetHost::State>& st, const std::string& name) {
  const std::string key = shift::core::lower_ascii(name);
  std::lock_guard<std::mutex> lk(st->mtx);
  if (auto it = st->scene_cache.find(key); it != st->scene_cache.end()) return it->second.get();
  if (!st->vfs) return nullptr;
  auto& slot = st->scene_cache[key];
  const std::string stem = "scenes/ui4/" + key;
  auto read_part = [&](std::string_view ext, std::vector<uint8_t>& out) {
    const std::string member = stem + std::string(ext);
    return st->vfs->read_file("media/ui/" + member, out) || st->ui_zip.read_member(member, out);
  };
  std::vector<uint8_t> fbf, bsg, bgf;
  if (!read_part(".fbf", fbf) || !read_part(".bsg", bsg)) return nullptr;
  auto sc = std::make_unique<fh1::UiScene>();
  if (!fh1::parse_ui_fbf(fbf, *sc, nullptr) || !fh1::parse_ui_bsg(bsg, *sc, nullptr)) return nullptr;
  if (read_part(".bgf", bgf) && fh1::parse_ui_bgf(bgf, sc->bgf, nullptr)) {
    sc->has_bgf = true;
    fh1::apply_ui_bgf_defaults(*sc);
  }
  slot = std::move(sc);
  return slot.get();
}

void build_gauge_cache(const carview::SceneScreen& sc, GaugeNodeCache& c) {
  c = {};
  const carview::SceneDraw& sd = sc.scene();
  c.gauge = sc.node("GAUGE_ANALOG");
  if (c.gauge < 0) return;
  c.rpm_root = find_child(sd, c.gauge, "RPM_ANALOG");
  c.elements = find_child(sd, c.rpm_root, "Elements");
  if (c.elements < 0) return;
  c.split_gear = (direct_child(sd, c.gauge, "GEAR") >= 0);
  c.lh_group = find_child(sd, c.elements, "Large_Hatches");
  c.mh_group = find_child(sd, c.elements, "Mid_Hatches");
  c.sh_group = find_child(sd, c.elements, "Small_Hatches");
  c.numbers = find_child(sd, c.elements, "Numbers");
  c.rpm_mph = find_child(sd, c.elements, "RPM_and_MPH");
  c.red_node = find_child(sd, c.rpm_mph, "Redline");
  c.needle = find_child(sd, c.elements, "_P_Tach_Needle");
  c.needle_bar = find_child_path(sd, c.needle, "Group/Rectangle");
  c.swooshes = find_child_path(sd, c.needle, "Group/Swooshes");
  c.up_trail = find_child_path(sd, c.swooshes, "Up/Uptrail");
  c.down_trail = find_child_path(sd, c.swooshes, "Down/DownTrail");
  const int speedo = find_child_path(sd, find_child(sd, c.gauge, "Speedo"), "Group");
  for (int i = 0; i < 3; ++i) c.digits[size_t(i)] = find_child(sd, speedo, "digit" + std::to_string(i));
  c.speed_text = find_child(sd, c.gauge, "TEXT_SPEED_ANALOG");
  c.speed_unit = find_child(sd, c.gauge, "TEXT_SPEED_UNIT_ANALOG");
  c.gear_text = find_child(sd, c.gauge, "TEXT_GEAR_ANALOG");
  c.assists = find_child(sd, c.gauge, "ASSIST_ICONS");
  c.fuel = find_child(sd, c.gauge, "FUEL_ANALOG");
  c.fuel_bar = find_child(sd, c.fuel, "I_HUD_Analog_Fuel");
  c.fuel_icon = find_child(sd, c.fuel, "I_HUD_ICON_Fuel");
  static constexpr std::array<std::string_view, 4> kAssistNames = {"HUD_ABS", "HUD_TCS", "HUD_STM", "HUD_SHIFT_LIGHT"};
  for (size_t i = 0; i < kAssistNames.size(); ++i) {
    const int root = find_child(sd, c.assists, kAssistNames[i]);
    c.assist_items[i] = {root, find_child(sd, root, "Rectangle_ON"), find_child(sd, root, "Rectangle_OFF"),
                         find_child(sd, root, "Glow")};
  }
  auto collect_slots = [&](int group, std::vector<GaugeNodeCache::SlotRot>& out) {
    if (group < 0) return;
    for (int s : sd.children_of(group)) {
      const int r = find_child(sd, s, "rotation");
      out.push_back({s, r >= 0 ? r : s});
    }
  };
  collect_slots(c.lh_group, c.lh_slots);
  collect_slots(c.mh_group, c.mh_slots);
  collect_slots(c.sh_group, c.sh_slots);
  if (c.numbers >= 0) {
    for (int s : sd.children_of(c.numbers)) {
      const int r = find_child(sd, s, "rotation");
      const int pivot = r >= 0 ? r : s;
      c.num_slots.push_back({s, pivot, find_child(sd, pivot, "Text")});
    }
  }
  c.built = true;
}

void place_cached_slots(carview::SceneScreen& sc, const carview::SceneDraw& sd,
                        const std::vector<GaugeNodeCache::SlotRot>& slots, const float* angles, size_t angle_count) {
  for (size_t i = 0; i < slots.size(); ++i) {
    if (i >= angle_count || slots[i].rot < 0) {
      sc.hide(slots[i].slot);
      continue;
    }
    sc.at(slots[i].rot).turn = angles[i] - sd.angle(slots[i].rot);
  }
}

void bind_dial_assists_and_gear(carview::SceneScreen& sc, const carview::SceneDraw& sd, const GaugeNodeCache& c,
                                const ShiftDrivingHudState& hud, float abs_flash, float tcs_flash, float stm_flash,
                                float fuel_fraction) {
  static constexpr const char* kGearLabels[10] = {"R", "N", "1", "2", "3", "4", "5", "6", "7", "8"};
  const int g = std::clamp(int(hud.gear), -1, 8);
  const bool is_fm3_dial = (c.digits[0] < 0 && c.speed_text >= 0);
  if (c.gear_text >= 0) {
    sc.show(c.gear_text, 1.0f);
    sc.text(c.gear_text, kGearLabels[g + 1]);
    sc.at(c.gear_text).tint = is_fm3_dial ? kWhite : kGearGrey;
  }
  if (c.assists >= 0 && !is_fm3_dial) sc.at(c.assists).dx += 2.0f;
  auto bind_one = [&](const GaugeNodeCache::AssistNodes& a, bool enabled, bool active, float flash) {
    if (a.root < 0) return;
    if (!enabled) {
      sc.hide(a.root);
      return;
    }
    const bool lit = active || flash > 0.0f;
    sc.show(a.root, 1.0f);
    if (is_fm3_dial && a.glow < 0 && a.off >= 0) {
      if (lit) {
        sc.show(a.on, 1.0f);
        sc.hide(a.off);
      } else {
        sc.hide(a.on);
        sc.show(a.off, 0.90f);
      }
      return;
    }
    if (a.on >= 0) {
      sc.at(a.on).alpha = std::max(0.5f, sd.alpha(a.on));
      sc.at(a.on).tint = lit ? kWhite : kAssistIdle;
    }
    if (a.off >= 0) sc.hide(a.off);
    if (a.glow >= 0) {
      if (lit)
        sc.at(a.glow).alpha = 1.0f;
      else
        sc.hide(a.glow);
    }
  };
  bind_one(c.assist_items[0], hud.abs_enabled != 0u || (is_fm3_dial && hud.abs_active != 0u), hud.abs_active != 0u,
           abs_flash);
  bind_one(c.assist_items[1], hud.tcs_enabled != 0u || (is_fm3_dial && hud.tcs_active != 0u), hud.tcs_active != 0u,
           tcs_flash);
  bind_one(c.assist_items[2], hud.stm_enabled != 0u || (is_fm3_dial && hud.stm_active != 0u), hud.stm_active != 0u,
           stm_flash);
  const float red_thresh = (hud.redline_rpm > 100.0f ? hud.redline_rpm : 7000.0f) * 0.92f;
  const bool shift_lit = hud.rpm >= red_thresh && hud.gear > 0;
  bind_one(c.assist_items[3], true, shift_lit, 0.0f);
  if (c.fuel >= 0 && fuel_fraction >= 0.0f) {
    sc.show(c.fuel, 1.0f);
    const float f01 = std::clamp(fuel_fraction, 0.0f, 1.0f);
    if (c.fuel_icon >= 0) {
      sc.show(c.fuel_icon, 1.0f);
      sc.at(c.fuel_icon).tint = (f01 < 0.15f) ? carview::ui::rgba(255, 168, 36, 255)
                                              : (is_fm3_dial ? carview::ui::rgba(128, 128, 132, 235) : kWhite);
    }
    if (c.fuel_bar >= 0) {
      if (is_fm3_dial) {
        sc.hide(c.fuel_bar);
      } else {
        const auto r = sd.rect(c.fuel_bar);
        sc.show(c.fuel_bar, 1.0f);
        sc.at(c.fuel_bar).visible_width = std::max(0.0f, (r[2] - r[0]) * f01);
        sc.at(c.fuel_bar).tint = (f01 < 0.15f) ? carview::ui::rgba(245, 72, 42, 255) : kWhite;
      }
    }
  } else {
    sc.hide(c.fuel);
  }
}

void bind_gauge_speedo_readout(carview::SceneScreen& sc, const GaugeNodeCache& c, const ShiftDrivingHudState& hud) {
  const float disp_spd = std::fabs(hud.speed_mps) * (hud.metric_units ? 3.6f : 2.2369363f);
  const int spd_i = std::min(999, int(std::lround(disp_spd)));
  if (c.digits[0] >= 0) {
    char digits[8];
    std::snprintf(digits, sizeof(digits), "%03d", spd_i);
    const int lead = (spd_i >= 100) ? 0 : (spd_i >= 10) ? 1 : 2;
    for (int i = 0; i < 3; ++i) {
      const int d = c.digits[size_t(i)];
      const char dig[2]{digits[i], '\0'};
      sc.text(d, dig);
      if (d >= 0 && i >= 1) sc.at(d).dx += 0.8f;
      if (d >= 0) sc.at(d).tint = (i < lead) ? kLeadingZero : kActiveDigit;
    }
  } else if (c.speed_text >= 0) {
    char sbuf[12];
    std::snprintf(sbuf, sizeof(sbuf), "%d", spd_i);
    sc.show(c.speed_text, 1.0f);
    sc.text(c.speed_text, sbuf);
    sc.at(c.speed_text).tint = kActiveDigit;
  }
  if (c.speed_unit >= 0) {
    const bool is_fm3_dial = (c.digits[0] < 0 && c.speed_text >= 0);
    sc.text(c.speed_unit, hud.metric_units ? (is_fm3_dial ? "KPH" : "km/h") : (is_fm3_dial ? "MPH" : "mph"));
    if (!is_fm3_dial) sc.at(c.speed_unit).dx += 2.0f;
  }
}

}  // namespace

bool RetailHudAssetHost::init(const shift::vfs::VirtualFileSystem& vfs) {
  state_ = std::make_shared<State>();
  state_->vfs = &vfs;
  (void)state_->ui_zip.open(vfs, "media/ui.zip", nullptr);
  (void)state_->tex_zip.open(vfs, "media/ui/textures.zip", nullptr);
  (void)state_->horizon_zip.open(vfs, "media/ui/textures/horizon.zip", nullptr);
  (void)state_->strings.load_from_vfs(vfs, "EN");

  auto st = state_;
  carview::set_game_text([st](const std::string& value) {
    if (auto hit = st->strings.resolve(value)) return *hit;
    return value;
  });
  carview::set_ui_textures(
      [st](const std::string& path, std::array<float, 4>& uv) { return load_retail_texture(st, path, uv); });
  carview::set_ui_scenes([st](const std::string& name) { return load_retail_scene(st, name); });
  const fh1::UiScene* hud_scene = carview::ui_scene(kHudScene);
  ready_ = (hud_scene != nullptr);
  if (ready_) {
    std::unordered_set<std::string> seen_tex;
    std::array<float, 4> warm_uv{};
    state_->hud_screen = std::make_unique<carview::SceneScreen>(kHudScene);
    if (state_->hud_screen && state_->hud_screen->ok()) {
      build_gauge_cache(*state_->hud_screen, state_->gauge_cache);
      split_gear_hud_ = state_->gauge_cache.split_gear;
      // Pre-warm all 947_HUD textures during background init so first gauge/prompt/race
      // draw never stalls the render thread on ZIP/.xds decompression.
      const auto& sd = state_->hud_screen->scene();
      if (const auto* scene = sd.scene()) {
        for (int i = 0; i < int(scene->nodes.size()); ++i) {
          const std::string tk = sd.texture_key_of(i);
          if (!tk.empty() && seen_tex.insert(tk).second) (void)carview::ui_texture(tk, warm_uv);
        }
      }
      if (seen_tex.insert("CONTROLLER/X_BUTTON").second) (void)carview::ui_texture("CONTROLLER/X_BUTTON", warm_uv);
    }
    for (const fh1::UiObject& obj : hud_scene->objects) {
      if (obj.kind != fh1::UiObjectKind::kTexture || obj.path.empty()) continue;
      if (seen_tex.insert(obj.path).second) (void)carview::ui_texture(obj.path, warm_uv);
    }
    // Pre-warm and cache minimap icon sheets during background init so no ZIP/.xds decode or map lookup runs mid-drive.
    state_->has_minimap_icon_uv =
        carview::ui_texture("Map/icons/MapIcons/EN/MapIconSheetSmall", state_->minimap_icon_uv) ||
        carview::ui_texture("T:UI4/Map/MapIconSheetSmall", state_->minimap_icon_uv);
    state_->has_minimap_large_icon_uv =
        carview::ui_texture("Map/icons/MapIcons/EN/MapIconSheet", state_->minimap_large_icon_uv) ||
        carview::ui_texture("T:UI4/Map/MapIconSheet", state_->minimap_large_icon_uv);
  }
  return ready_;
}

carview::SceneScreen* RetailHudAssetHost::acquire_hud_screen() const {
  if (!ready_ || !state_ || !state_->hud_screen || !state_->hud_screen->ok()) return nullptr;
  auto& b = state_->hud_screen->bindings();
  b.by_name.clear();
  b.by_node.clear();
  b.anim.clear();
  b.ignore_zero_alpha = false;
  b.opacity = 1.0f;
  b.dx = 0.0f;
  b.dy = 0.0f;
  b.default_text_color = carview::ui::rgba(255, 255, 255, 255);
  b.fit_text = true;
  return state_->hud_screen.get();
}

bool RetailHudAssetHost::minimap_icon_sheet_uv(std::array<float, 4>& uv_out) const {
  if (!ready_ || !state_ || !state_->has_minimap_icon_uv) return false;
  uv_out = state_->minimap_icon_uv;
  return true;
}

bool RetailHudAssetHost::minimap_large_icon_sheet_uv(std::array<float, 4>& uv_out) const {
  if (!ready_ || !state_ || !state_->has_minimap_large_icon_uv) return false;
  uv_out = state_->minimap_large_icon_uv;
  return true;
}

bool RetailHudAssetHost::draw_gauge_analog(carview::ui::List& l, const ShiftDrivingHudState& hud, float rpm_rate,
                                           float abs_flash, float tcs_flash, float stm_flash, float fw, float fh,
                                           float sc_val, float fuel_fraction) const {
  carview::SceneScreen* scp = acquire_hud_screen();
  if (!scp || !state_ || !state_->gauge_cache.built) return false;
  carview::SceneScreen& sc = *scp;
  const carview::SceneDraw& sd = sc.scene();
  const GaugeNodeCache& c = state_->gauge_cache;

  const bool is_fm3_dial = (c.digits[0] < 0 && c.speed_text >= 0);
  const double red_rpm = double(hud.redline_rpm > 100.0f ? hud.redline_rpm : 7000.0f);
  const DialScale ds = compute_dial_scale(red_rpm, is_fm3_dial);
  const int marks = std::min(ds.top / ds.step, 24);
  const int numerals = std::min(ds.last / ds.step, 23);
  std::array<float, 24> large{};
  std::array<float, 24> mid{};
  std::array<float, 48> small{};
  size_t large_n = 0, mid_n = 0, small_n = 0;
  for (int i = 0; i <= numerals; ++i) large[large_n++] = dial_angle_scene(double(i * ds.step), ds, is_fm3_dial);
  for (int i = 0; i < marks; ++i) {
    mid[mid_n++] = dial_angle_scene((double(i) + 0.5) * ds.step, ds, is_fm3_dial);
    small[small_n++] = dial_angle_scene((double(i) + 0.25) * ds.step, ds, is_fm3_dial);
    if (i < numerals) small[small_n++] = dial_angle_scene((double(i) + 0.75) * ds.step, ds, is_fm3_dial);
  }
  place_cached_slots(sc, sd, c.lh_slots, large.data(), large_n);
  place_cached_slots(sc, sd, c.mh_slots, mid.data(), mid_n);
  place_cached_slots(sc, sd, c.sh_slots, small.data(), small_n);

  static constexpr const char* kTickNums[25] = {"0",  "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",
                                                "9",  "10", "11", "12", "13", "14", "15", "16", "17",
                                                "18", "19", "20", "21", "22", "23", "24"};
  for (size_t i = 0; i < c.num_slots.size(); ++i) {
    const auto& ns = c.num_slots[i];
    if (int(i) > numerals || ns.rot < 0 || ns.txt < 0) {
      sc.hide(ns.slot);
      continue;
    }
    const float turn = large[i] - sd.angle(ns.rot);
    sc.at(ns.rot).turn = turn;
    const int tick_v = int(i) * ds.step;
    if (tick_v >= 0 && tick_v <= 24) {
      sc.text(ns.txt, kTickNums[tick_v]);
    } else {
      char nb[12];
      std::snprintf(nb, sizeof(nb), "%d", tick_v);
      sc.text(ns.txt, nb);
    }
    sc.at(ns.txt).extra_angle = -(sd.angle(ns.txt) + turn);
  }

  if (c.red_node >= 0) sc.hide(c.red_node);
  if (is_fm3_dial) {
    sc.hide(find_child(sd, c.rpm_mph, "I_HUD_Analog_BKG"));
    sc.hide(c.lh_group);
    sc.hide(c.mh_group);
    sc.hide(c.sh_group);
  }
  const double fm3_red_k = std::min(red_rpm / 1000.0, double(ds.top) - 0.85);
  const float red_a0 = is_fm3_dial ? (kPi + kFm3DialSweep * float(std::clamp(fm3_red_k / double(ds.top), 0.0, 0.92)))
                                   : -dial_angle_scene(red_rpm / 1000.0, ds, false);
  const float red_a1 = is_fm3_dial ? (kPi + kFm3DialSweep) : kDialZero;

  const double rpm_t = std::clamp((double(hud.rpm) / 1000.0) / double(ds.top), 0.0, 1.0);
  const float rpm_scene_a =
      is_fm3_dial ? (-kFm3DialSweep * float(rpm_t)) : dial_angle_scene(double(hud.rpm) / 1000.0, ds, false);
  if (c.needle >= 0) sc.at(c.needle).turn = rpm_scene_a - sd.angle(c.needle);
  if (c.needle_bar >= 0 && !is_fm3_dial) sc.at(c.needle_bar).dy = kNeedleOut;
  const float eff_rate = (std::fabs(rpm_rate) > 3800.0f) ? rpm_rate : 0.0f;
  const float rate = std::clamp(eff_rate / 14000.0f, -0.45f, 0.45f);
  if (c.up_trail >= 0) {
    sc.at(c.up_trail).alpha = std::max(0.0f, rate);
    sc.at(c.up_trail).dx = kNeedleTrailPivotDx;
    sc.at(c.up_trail).dy = kNeedleTrailRadialDy;
  }
  if (c.down_trail >= 0) {
    sc.at(c.down_trail).alpha = std::max(0.0f, -rate);
    sc.at(c.down_trail).dx = -kNeedleTrailPivotDx;
    sc.at(c.down_trail).dy = kNeedleTrailRadialDy;
  }

  bind_gauge_speedo_readout(sc, c, hud);
  bind_dial_assists_and_gear(sc, sd, c, hud, abs_flash, tcs_flash, stm_flash, fuel_fraction);
  if (c.split_gear) apply_split_gear_dial(sc, sd, c.gauge, c.needle, hud);

  carview::SceneFrame f = make_hud_frame(HudAnchor::kBottomRight, fw, fh, sc_val);
  if (c.split_gear) f.oy -= 1.0f * f.s;
  const std::array<int, 5> over = {c.lh_group, c.mh_group, c.sh_group, c.numbers, c.needle};
  for (int n : over) {
    if (n >= 0) sc.at(n).visible = false;
  }
  if (sc.draw(l, f, c.gauge) <= 0) return false;
  const auto hub = sd.at(c.rpm_root);
  draw_dial_redline_band(l, c.split_gear, is_fm3_dial, f.x(hub[0]), f.y(hub[1]), f.s, rpm_scene_a, red_a0, red_a1,
                         fuel_fraction);
  for (int n : over) {
    if (n < 0 || (is_fm3_dial && (n == c.lh_group || n == c.mh_group || n == c.sh_group))) continue;
    sc.at(n).visible.reset();
    sc.draw(l, f, n);
  }
  return true;
}

}  // namespace shift::forzatech_render
