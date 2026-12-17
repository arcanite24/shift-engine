// Retail FH1 Anark UI4 (947_HUD) asset mount & oracle-calibrated GAUGE_ANALOG renderer.
#include "forzatech_hud_retail.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <mutex>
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

struct RetailHudAssetHost::State {
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  shift::vfs::StreamingZipArchive ui_zip;
  shift::vfs::StreamingZipArchive tex_zip;
  shift::vfs::StreamingZipArchive horizon_zip;
  std::mutex mtx;
  std::unordered_map<std::string, std::unique_ptr<fh1::UiScene>> scene_cache;
  std::unordered_set<std::string> failed_textures;
};

namespace {

constexpr float kDialZero = 2.339f;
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

struct DialScale {
  int top = 8;
  int step = 1;
  int last = 7;
};

DialScale compute_dial_scale(double redline_rpm) {
  const int top = int(std::floor(std::clamp(redline_rpm, 1000.0, 20000.0) / 1000.0 + 1e-6)) + 2;
  if (top <= 9) return {top, 1, top - 1};
  const int even = ((top + 1) / 2) * 2;
  return {even, 2, even};
}

float dial_angle_scene(double v_krpm, const DialScale& ds) {
  const double t = std::clamp(v_krpm / double(ds.top), 0.0, 1.0);
  return kDialZero - 2.0f * kDialZero * float(t);
}

void place_dial_slots(carview::SceneScreen& sc, int group, const std::vector<float>& angles) {
  const carview::SceneDraw& sd = sc.scene();
  const auto slots = sd.children_of(group);
  for (size_t i = 0; i < slots.size(); ++i) {
    const int rot = find_child(sd, slots[i], "rotation");
    if (i >= angles.size() || rot < 0) {
      sc.hide(slots[i]);
      continue;
    }
    sc.at(rot).turn = angles[i] - sd.angle(rot);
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
  downsample_rgba_if_large(w, h, rgba, 512u);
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

void bind_dial_assists_and_gear(carview::SceneScreen& sc, const carview::SceneDraw& sd, int gauge,
                                const ShiftDrivingHudState& hud, float abs_flash, float tcs_flash, float stm_flash) {
  const int gear = find_child(sd, gauge, "TEXT_GEAR_ANALOG");
  const int g = std::clamp(int(hud.gear), -1, 8);
  const std::string g_str = (g < 0) ? "R" : (g == 0) ? "N" : std::to_string(g);
  if (gear >= 0) {
    sc.show(gear, 1.0f);
    sc.text(gear, g_str);
    sc.at(gear).tint = kGearGrey;
  }
  const int assists = find_child(sd, gauge, "ASSIST_ICONS");
  if (assists >= 0) sc.at(assists).dx += 2.0f;
  auto bind_one = [&](std::string_view name, bool enabled, bool active, float flash) {
    const int a = find_child(sd, assists, name);
    if (a < 0) return;
    if (!enabled) {
      sc.hide(a);
      return;
    }
    const bool lit = active || flash > 0.0f;
    sc.show(a, 1.0f);
    if (const int on = find_child(sd, a, "Rectangle_ON"); on >= 0) {
      sc.at(on).alpha = std::max(0.5f, sd.alpha(on));
      sc.at(on).tint = lit ? kWhite : kAssistIdle;
    }
    if (const int off = find_child(sd, a, "Rectangle_OFF"); off >= 0) sc.hide(off);
    if (const int glow = find_child(sd, a, "Glow"); glow >= 0) {
      if (lit)
        sc.at(glow).alpha = 1.0f;
      else
        sc.hide(glow);
    }
  };
  bind_one("HUD_ABS", hud.abs_enabled != 0u, hud.abs_active != 0u, abs_flash);
  bind_one("HUD_TCS", hud.tcs_enabled != 0u, hud.tcs_active != 0u, tcs_flash);
  bind_one("HUD_STM", hud.stm_enabled != 0u, hud.stm_active != 0u, stm_flash);
  sc.hide(find_child(sd, assists, "HUD_SHIFT_LIGHT"));
  sc.hide(find_child(sd, gauge, "FUEL_ANALOG"));
}

}  // namespace

bool RetailHudAssetHost::init(const shift::vfs::VirtualFileSystem& vfs) {
  state_ = std::make_shared<State>();
  state_->vfs = &vfs;
  (void)state_->ui_zip.open(vfs, "media/ui.zip", nullptr);
  (void)state_->tex_zip.open(vfs, "media/ui/textures.zip", nullptr);
  (void)state_->horizon_zip.open(vfs, "media/ui/textures/horizon.zip", nullptr);

  auto st = state_;
  carview::set_ui_textures(
      [st](const std::string& path, std::array<float, 4>& uv) { return load_retail_texture(st, path, uv); });
  carview::set_ui_scenes([st](const std::string& name) { return load_retail_scene(st, name); });
  ready_ = (carview::ui_scene(kHudScene) != nullptr);
  return ready_;
}

bool RetailHudAssetHost::minimap_icon_sheet_uv(std::array<float, 4>& uv_out) const {
  return ready_ && carview::ui_texture("T:UI4/Map/MapIconSheetSmall", uv_out);
}

bool RetailHudAssetHost::draw_gauge_analog(carview::ui::List& l, const ShiftDrivingHudState& hud, float rpm_rate,
                                           float abs_flash, float tcs_flash, float stm_flash, float fw, float fh,
                                           float sc_val) const {
  if (!ready_) return false;
  carview::SceneScreen sc(kHudScene);
  if (!sc.ok()) return false;
  const carview::SceneDraw& sd = sc.scene();
  const int gauge = sc.node("GAUGE_ANALOG");
  const int rpm_root = find_child(sd, gauge, "RPM_ANALOG");
  const int elements = find_child(sd, rpm_root, "Elements");
  if (gauge < 0 || elements < 0) return false;

  const double red_rpm = double(hud.redline_rpm > 100.0f ? hud.redline_rpm : 7000.0f);
  const DialScale ds = compute_dial_scale(red_rpm);
  const int marks = ds.top / ds.step;
  const int numerals = ds.last / ds.step;
  std::vector<float> large, mid, small;
  for (int i = 0; i <= numerals; ++i) large.push_back(dial_angle_scene(double(i * ds.step), ds));
  for (int i = 0; i < marks; ++i) {
    mid.push_back(dial_angle_scene((double(i) + 0.5) * ds.step, ds));
    small.push_back(dial_angle_scene((double(i) + 0.25) * ds.step, ds));
    if (i < numerals) small.push_back(dial_angle_scene((double(i) + 0.75) * ds.step, ds));
  }
  const int lh_group = find_child(sd, elements, "Large_Hatches");
  const int mh_group = find_child(sd, elements, "Mid_Hatches");
  const int sh_group = find_child(sd, elements, "Small_Hatches");
  place_dial_slots(sc, lh_group, large);
  place_dial_slots(sc, mh_group, mid);
  place_dial_slots(sc, sh_group, small);

  const int numbers = find_child(sd, elements, "Numbers");
  const auto num_slots = sd.children_of(numbers);
  for (size_t i = 0; i < num_slots.size(); ++i) {
    const int rot = find_child(sd, num_slots[i], "rotation");
    const int txt = find_child(sd, rot, "Text");
    if (int(i) > numerals || rot < 0 || txt < 0) {
      sc.hide(num_slots[i]);
      continue;
    }
    const float turn = large[i] - sd.angle(rot);
    sc.at(rot).turn = turn;
    sc.text(txt, std::to_string(int(i) * ds.step));
    sc.at(txt).extra_angle = -(sd.angle(txt) + turn);
  }

  const int rpm_mph = find_child(sd, elements, "RPM_and_MPH");
  const int red_node = find_child(sd, rpm_mph, "Redline");
  if (red_node >= 0) sc.hide(red_node);
  const float red_a0 = -dial_angle_scene(red_rpm / 1000.0, ds);
  const float red_a1 = kDialZero;

  const int needle = find_child(sd, elements, "_P_Tach_Needle");
  if (needle >= 0) sc.at(needle).turn = dial_angle_scene(double(hud.rpm) / 1000.0, ds);
  if (const int bar = find_child_path(sd, needle, "Group/Rectangle"); bar >= 0) sc.at(bar).dy = kNeedleOut;
  const int swooshes = find_child_path(sd, needle, "Group/Swooshes");
  const float rate = std::clamp(rpm_rate / 6000.0f, -1.0f, 1.0f);
  if (const int up = find_child_path(sd, swooshes, "Up/Uptrail"); up >= 0) {
    sc.at(up).alpha = std::max(0.0f, rate);
    sc.at(up).dx = kNeedleTrailPivotDx;
    sc.at(up).dy = kNeedleTrailRadialDy;
  }
  if (const int down = find_child_path(sd, swooshes, "Down/DownTrail"); down >= 0) {
    sc.at(down).alpha = std::max(0.0f, -rate);
    sc.at(down).dx = -kNeedleTrailPivotDx;
    sc.at(down).dy = kNeedleTrailRadialDy;
  }

  const float disp_spd = std::fabs(hud.speed_mps) * (hud.metric_units ? 3.6f : 2.2369363f);
  const int spd_i = std::min(999, int(std::lround(disp_spd)));
  char digits[8];
  std::snprintf(digits, sizeof(digits), "%03d", spd_i);
  const int lead = (spd_i >= 100) ? 0 : (spd_i >= 10) ? 1 : 2;
  const int speedo = find_child_path(sd, find_child(sd, gauge, "Speedo"), "Group");
  for (int i = 0; i < 3; ++i) {
    const int d = find_child(sd, speedo, "digit" + std::to_string(i));
    sc.text(d, std::string(1, digits[i]));
    if (d >= 0 && i >= 1) sc.at(d).dx += 0.8f;
    if (d >= 0) sc.at(d).tint = (i < lead) ? kLeadingZero : kActiveDigit;
  }
  if (const int ut = find_child(sd, gauge, "TEXT_SPEED_UNIT_ANALOG"); ut >= 0) {
    sc.text(ut, hud.metric_units ? "km/h" : "mph");
    sc.at(ut).dx += 2.0f;
  }
  bind_dial_assists_and_gear(sc, sd, gauge, hud, abs_flash, tcs_flash, stm_flash);

  const carview::SceneFrame f = make_hud_frame(HudAnchor::kBottomRight, fw, fh, sc_val);
  const std::array<int, 5> over = {lh_group, mh_group, sh_group, numbers, needle};
  for (int n : over) {
    if (n >= 0) sc.at(n).visible = false;
  }
  if (sc.draw(l, f, gauge) <= 0) return false;
  const auto hub = sd.at(rpm_root);
  const float hx = f.x(hub[0]);
  const float hy = f.y(hub[1]);
  if (red_a1 > red_a0) {
    for (int i = 0; i < kRedBandSteps; ++i) {
      const float k = float(i) / float(kRedBandSteps - 1);
      const float r = kRedBandInner + (kRedBandRim - kRedBandInner) * (float(i) + 0.5f) / float(kRedBandSteps);
      const float a = kRedBandAlpha0 + (kRedBandAlpha1 - kRedBandAlpha0) * k;
      l.arc(hx, hy, r * f.s, (kRedBandRim - kRedBandInner) / float(kRedBandSteps) * f.s + 0.5f, red_a0, red_a1,
            carview::ui::fade(kRedZone, a), true);
    }
    l.arc(hx, hy, (kRedBandRim + 1.25f) * f.s, 2.5f * f.s, red_a0, red_a1, kRedZone, true);
  }
  for (int n : over) {
    if (n < 0) continue;
    sc.at(n).visible.reset();
    sc.draw(l, f, n);
  }
  return true;
}

}  // namespace shift::forzatech_render
