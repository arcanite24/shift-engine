#include "world/vfx.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>

#include "fh1data/archive.h"
#include "world/world.h"

namespace world {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;

std::string to_lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::string normalize_xds_name(std::string_view raw) {
  std::string s = to_lower(raw);
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
  if (s.empty()) return {};
  if (const size_t slash = s.find_last_of("/\\"); slash != std::string::npos) {
    s = s.substr(slash + 1);
  }
  if (s.empty()) return {};
  for (const std::string_view ext : {".xds", ".tga", ".dds", ".png", ".bmp"}) {
    if (s.size() > ext.size() && s.compare(s.size() - ext.size(), ext.size(), ext) == 0) {
      s.resize(s.size() - ext.size());
      break;
    }
  }
  s += ".xds";
  return s;
}

bool is_rally_world_dir(const std::filesystem::path& world_dir) {
  if (world_dir.empty()) return false;
  const std::string low = to_lower(world_dir.string());
  return low.find("coloradodirt") != std::string::npos || low.find("1600_pri_65") != std::string::npos;
}

std::string read_archive_ribbon_xml(const std::filesystem::path& world_dir, std::string_view world_key_low,
                                    std::string_view filename_low) {
  std::error_code ec;
  std::vector<std::filesystem::path> zip_cands;
  if (to_lower(world_dir.extension().string()) == ".zip" && std::filesystem::exists(world_dir, ec)) {
    zip_cands.push_back(world_dir);
  }
  std::filesystem::path cur = world_dir;
  for (int depth = 0; depth < 6 && !cur.empty(); ++depth) {
    if (cur.has_filename() && cur.has_parent_path()) {
      const auto sib = cur.parent_path() / (cur.filename().string() + ".zip");
      if (std::filesystem::exists(sib, ec)) zip_cands.push_back(sib);
    }
    const auto z1600 = cur / "1600_pri_65.zip";
    if (std::filesystem::exists(z1600, ec)) zip_cands.push_back(z1600);
    const auto dlcz = cur / "Media" / "DLCZips" / "1600_pri_65.zip";
    if (std::filesystem::exists(dlcz, ec)) zip_cands.push_back(dlcz);
    const auto par = cur.parent_path();
    if (par == cur) break;
    cur = par;
  }
  const std::string suffix = std::string(world_key_low) + "/ribbon_00/" + std::string(filename_low);
  for (const auto& zp : zip_cands) {
    auto ar = fh1::Archive::open(zp, nullptr);
    if (!ar) continue;
    for (const auto& m : ar->members()) {
      std::string low = to_lower(m.name);
      for (char& c : low) {
        if (c == '\\') c = '/';
      }
      if (low.size() >= suffix.size() && low.compare(low.size() - suffix.size(), suffix.size(), suffix) == 0) {
        const auto rd = ar->read(m);
        if (rd.ok() && !rd.data.empty()) {
          return std::string(reinterpret_cast<const char*>(rd.data.data()), rd.data.size());
        }
      }
    }
  }
  return {};
}

std::string read_text_file(const std::filesystem::path& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

bool read_attr(std::string_view tag, std::string_view name, std::string& out) {
  for (size_t p = tag.find(name); p != std::string_view::npos; p = tag.find(name, p + 1)) {
    if (p == 0 || (tag[p - 1] != ' ' && tag[p - 1] != '\t' && tag[p - 1] != '\n' && tag[p - 1] != '\r')) continue;
    size_t q = p + name.size();
    while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) ++q;
    if (q >= tag.size() || tag[q] != '=') continue;
    ++q;
    while (q < tag.size() && (tag[q] == ' ' || tag[q] == '\t')) ++q;
    if (q >= tag.size() || (tag[q] != '"' && tag[q] != '\'')) continue;
    const size_t close = tag.find(tag[q], q + 1);
    if (close == std::string_view::npos) return false;
    out = std::string(tag.substr(q + 1, close - q - 1));
    return true;
  }
  return false;
}

bool read_attr_f(std::string_view tag, std::string_view name, float& out) {
  std::string v;
  if (!read_attr(tag, name, v)) return false;
  out = float(std::atof(v.c_str()));
  return true;
}

bool read_attr_i(std::string_view tag, std::string_view name, int& out) {
  std::string v;
  if (!read_attr(tag, name, v)) return false;
  out = std::atoi(v.c_str());
  return true;
}

size_t find_tag(std::string_view xml, std::string_view name, size_t from, size_t to) {
  const std::string open = "<" + std::string(name);
  for (size_t p = xml.find(open, from); p != std::string_view::npos && p < to; p = xml.find(open, p + 1)) {
    const size_t q = p + open.size();
    if (q < xml.size() && (xml[q] == ' ' || xml[q] == '\t' || xml[q] == '/' || xml[q] == '>' || xml[q] == '\r' ||
                           xml[q] == '\n'))
      return p;
  }
  return std::string_view::npos;
}

std::string_view tag_slice(std::string_view xml, size_t start) {
  const size_t end = xml.find('>', start);
  return end == std::string_view::npos ? std::string_view{} : xml.substr(start, end - start + 1);
}

std::array<float, 3> vec_norm(std::array<float, 3> v, std::array<float, 3> fallback = {0.0f, 1.0f, 0.0f}) {
  const float len2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  if (len2 < 1e-8f) return fallback;
  const float inv = 1.0f / std::sqrt(len2);
  return {v[0] * inv, v[1] * inv, v[2] * inv};
}

std::array<float, 3> vec_cross(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

}  // namespace

bool ParticleEffectDef::active_at_hour(float hour) const {
  float h = std::fmod(hour, 24.0f);
  if (h < 0.0f) h += 24.0f;
  const float start = float(start_h) + float(start_m) / 60.0f;
  const float end = float(end_h) + float(end_m) / 60.0f;
  if (start <= 0.0f && end >= 24.0f) return true;
  if (std::fabs(end - start) < 1e-3f) return true;
  if (start < end) return h >= start && h <= end;
  // Wraps past midnight (e.g. 20:00 .. 04:00 for night fireworks/flares).
  return h >= start || h <= end;
}

bool parse_particle_effect_xml(std::string_view xml, const std::string& name, ParticleEffectDef& out) {
  out = ParticleEffectDef{};
  out.name = to_lower(name);
  const size_t eff = find_tag(xml, "Effect", 0, xml.size());
  if (eff == std::string_view::npos) return false;
  const auto eff_tag = tag_slice(xml, eff);
  read_attr_i(eff_tag, "Version", out.version);
  read_attr_i(eff_tag, "budget", out.budget);
  read_attr_i(eff_tag, "lowerbudget", out.lower_budget);

  if (const size_t tod = find_tag(xml, "TimeOfDayData", eff, xml.size()); tod != std::string_view::npos) {
    const auto t = tag_slice(xml, tod);
    read_attr_i(t, "startH", out.start_h);
    read_attr_i(t, "startM", out.start_m);
    read_attr_i(t, "endH", out.end_h);
    read_attr_i(t, "endM", out.end_m);
  }

  auto find_in = [&](std::string_view elem, size_t from, size_t to) {
    const size_t p = find_tag(xml, elem, from, to);
    return p == std::string_view::npos ? std::string_view{} : tag_slice(xml, p);
  };

  if (const size_t ep = find_tag(xml, "EmitterProperties", eff, xml.size()); ep != std::string_view::npos) {
    const size_t ep_end = std::min(xml.size(), xml.find("</EmitterProperties>", ep));
    if (auto t = find_in("OffAxis", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.off_axis_deg);
      read_attr_f(t, "variation", out.off_axis_var_deg);
    }
    if (auto t = find_in("OffPlane", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.off_plane_deg);
      read_attr_f(t, "variation", out.off_plane_var_deg);
    }
    if (auto t = find_in("Quantity", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.quantity);
      read_attr_f(t, "var", out.quantity_var);
    }
    if (auto t = find_in("Velocity", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.velocity);
      read_attr_f(t, "variation", out.velocity_var);
    }
    if (auto t = find_in("EmitTime", ep, ep_end); !t.empty()) {
      read_attr_f(t, "start", out.emit_start);
      read_attr_f(t, "end", out.emit_end);
      int inf = 1;
      if (read_attr_i(t, "infinite", inf)) out.emit_infinite = (inf != 0);
    }
    if (auto t = find_in("Life", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.life);
      read_attr_f(t, "variation", out.life_var);
    }
    if (auto t = find_in("Density", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.density);
    }
    if (auto t = find_in("ParticleShaderType", ep, ep_end); !t.empty()) {
      std::string st;
      if (read_attr(t, "value", st)) {
        st = to_lower(st);
        if (st == "_soft") out.shader_kind = ParticleShaderKind::kSoft;
        else if (st == "_animated_soft") out.shader_kind = ParticleShaderKind::kAnimatedSoft;
        else if (st == "_animated_rowonly") out.shader_kind = ParticleShaderKind::kAnimatedRowOnly;
        else if (st == "_animated_rowonly_gradient") out.shader_kind = ParticleShaderKind::kAnimatedRowOnlyGradient;
        else if (st == "_gradient") out.shader_kind = ParticleShaderKind::kGradient;
        else if (st == "_gradient_soft") out.shader_kind = ParticleShaderKind::kGradientSoft;
        else if (st == "_animated") out.shader_kind = ParticleShaderKind::kAnimated;
        else if (st == "_animated_gradient") out.shader_kind = ParticleShaderKind::kAnimatedGradient;
        else if (st == "_animated_rowonly_soft") out.shader_kind = ParticleShaderKind::kAnimatedRowOnlySoft;
        else out.shader_kind = ParticleShaderKind::kDefault;
      }
    }
    if (auto t = find_in("Animation", ep, ep_end); !t.empty()) {
      read_attr_f(t, "rate", out.anim_rate);
      read_attr_i(t, "numFramesX", out.num_frames_x);
      read_attr_i(t, "numFramesY", out.num_frames_y);
      out.num_frames_x = std::max(1, out.num_frames_x);
      out.num_frames_y = std::max(1, out.num_frames_y);
    }
    if (auto t = find_in("Gradient", ep, ep_end); !t.empty()) {
      read_attr_i(t, "numGradientRows", out.num_gradient_rows);
      out.num_gradient_rows = std::max(1, out.num_gradient_rows);
    }
    if (auto t = find_in("RenderInMirror", ep, ep_end); !t.empty()) {
      int rm = 1;
      if (read_attr_i(t, "value", rm)) out.render_in_mirror = (rm != 0);
    }
    // Box emitters have a <Size length width height/> before the particle <Size valueX valueY .../>.
    for (size_t sp = find_tag(xml, "Size", ep, ep_end); sp != std::string_view::npos;
         sp = find_tag(xml, "Size", sp + 1, ep_end)) {
      const auto t = tag_slice(xml, sp);
      float vx = 0.0f;
      if (read_attr_f(t, "valueX", vx)) {
        out.size_x = vx;
        read_attr_f(t, "valueY", out.size_y);
        read_attr_f(t, "variationX", out.size_var_x);
        read_attr_f(t, "variationY", out.size_var_y);
        read_attr_f(t, "growforX", out.grow_for_x);
        read_attr_f(t, "growforY", out.grow_for_y);
        read_attr_f(t, "shrinkforX", out.shrink_for_x);
        read_attr_f(t, "shrinkforY", out.shrink_for_y);
        read_attr_f(t, "maxValueX", out.max_size_x);
        read_attr_f(t, "maxValueY", out.max_size_y);
        read_attr_f(t, "endValueX", out.end_size_x);
        read_attr_f(t, "endValueY", out.end_size_y);
        read_attr_f(t, "growFrom", out.grow_from);
        read_attr_f(t, "shrinkTo", out.shrink_to);
        break;
      }
    }
    if (auto t = find_in("SpinTime", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.spin_time);
      read_attr_f(t, "variation", out.spin_time_var);
    }
    if (auto t = find_in("SpinPhase", ep, ep_end); !t.empty()) {
      read_attr_f(t, "value", out.spin_phase);
      read_attr_f(t, "variation", out.spin_phase_var);
    }
    if (auto t = find_in("SpinAxis", ep, ep_end); !t.empty()) {
      int alt = 0;
      if (read_attr_i(t, "alternate", alt)) out.spin_alternate = (alt != 0);
    }
  }

  if (const size_t bh = find_tag(xml, "Behavior", eff, xml.size()); bh != std::string_view::npos) {
    const size_t bh_end = std::min(xml.size(), xml.find("</Behavior>", bh));
    if (auto t = find_in("MotionInheritance", bh, bh_end); !t.empty()) {
      read_attr_f(t, "influence", out.motion_influence);
      read_attr_f(t, "multiplier", out.motion_multiplier);
    }
    if (auto t = find_in("Gravity", bh, bh_end); !t.empty()) {
      read_attr_f(t, "strength", out.gravity_strength);
      read_attr_f(t, "decay", out.gravity_decay);
    }
    if (auto t = find_in("Friction", bh, bh_end); !t.empty()) {
      read_attr_f(t, "strength", out.friction_strength);
      out.has_friction_vel_kept = read_attr_f(t, "velocityKept", out.friction_vel_kept);
    }
    if (auto t = find_in("ParticleSpawn", bh, bh_end); !t.empty()) {
      std::string cs;
      if (read_attr(t, "type", cs) && to_lower(cs) != "none") out.child_spawn = to_lower(cs);
    }
  }

  if (const size_t rn = find_tag(xml, "Render", eff, xml.size()); rn != std::string_view::npos) {
    const size_t rn_end = std::min(xml.size(), xml.find("</Render>", rn));
    if (auto t = find_in("ParticleType", rn, rn_end); !t.empty()) {
      std::string mode;
      if (read_attr(t, "value", mode)) out.velocity_quad = (to_lower(mode) == "quad");
      int dl = 1, zs = 0;
      if (read_attr_i(t, "dynamic_lighting", dl)) out.dynamic_lighting = (dl != 0);
      if (read_attr_i(t, "zsort", zs)) out.zsort = (zs != 0);
      read_attr_f(t, "max_screen_size", out.max_screen_size);
    }
    if (auto t = find_in("light_influence", rn, rn_end); !t.empty()) {
      read_attr_f(t, "v.x", out.light_influence[0]);
      read_attr_f(t, "v.y", out.light_influence[1]);
      read_attr_f(t, "v.z", out.light_influence[2]);
      read_attr_f(t, "v.w", out.light_influence[3]);
    }
    if (auto t = find_in("HeadLightPower", rn, rn_end); !t.empty()) {
      read_attr_f(t, "value", out.headlight_power);
    }
    if (auto t = find_in("Texture", rn, rn_end); !t.empty()) {
      std::string tex;
      if (read_attr(t, "value", tex)) out.texture_name = normalize_xds_name(tex);
    }
    if (auto t = find_in("Texture2", rn, rn_end); !t.empty()) {
      std::string tex2;
      if (read_attr(t, "value", tex2)) out.texture2_name = normalize_xds_name(tex2);
    }
    if (auto t = find_in("BlendType", rn, rn_end); !t.empty()) {
      std::string bt;
      if (read_attr(t, "value", bt)) out.additive = (to_lower(bt) == "additive");
    }
    auto read_rgba = [&](const char* elem, std::array<float, 4>& c) {
      if (auto t = find_in(elem, rn, rn_end); !t.empty()) {
        read_attr_f(t, "r", c[0]);
        read_attr_f(t, "g", c[1]);
        read_attr_f(t, "b", c[2]);
        read_attr_f(t, "a", c[3]);
      }
    };
    read_rgba("RGBStart", out.rgb_start);
    read_rgba("RGBMid", out.rgb_mid);
    read_rgba("RGBEnd", out.rgb_end);
    if (auto t = find_in("FadeInTo", rn, rn_end); !t.empty()) read_attr_f(t, "fadeInTo", out.fade_in_to);
    if (auto t = find_in("FadeOutFrom", rn, rn_end); !t.empty()) read_attr_f(t, "fadeOutFrom", out.fade_out_from);
    if (auto t = find_in("NearFade", rn, rn_end); !t.empty()) read_attr_f(t, "nearFade", out.near_fade);
  }
  return true;
}

bool parse_smashable_effects_xml(std::string_view xml, std::map<std::string, std::string>& out) {
  out.clear();
  for (size_t p = find_tag(xml, "FileEffectPair", 0, xml.size()); p != std::string_view::npos;
       p = find_tag(xml, "FileEffectPair", p + 1, xml.size())) {
    const auto t = tag_slice(xml, p);
    std::string stem, eff;
    if (read_attr(t, "smashableName", stem) && read_attr(t, "system_name", eff)) {
      out[to_lower(stem)] = to_lower(eff);
    }
  }
  return !out.empty();
}

bool parse_backfire_timer_config_xml(std::string_view xml, BackfireTimerConfig& out) {
  out = BackfireTimerConfig{};
  size_t idx = 0;
  for (size_t p = find_tag(xml, "Timer", 0, xml.size()); p != std::string_view::npos && idx < out.tiers.size();
       p = find_tag(xml, "Timer", p + 1, xml.size())) {
    const auto t = tag_slice(xml, p);
    auto& tier = out.tiers[idx++];
    read_attr_f(t, "MinTime", tier.min_time_ms);
    read_attr_f(t, "MaxTime", tier.max_time_ms);
    read_attr_f(t, "MinNormRPM", tier.min_norm_rpm);
    read_attr_f(t, "MaxNormRPM", tier.max_norm_rpm);
    read_attr_f(t, "SilenceWeighting", tier.silence_weighting);
  }
  out.loaded = (idx == 4);
  return out.loaded;
}

bool parse_particle_emitters_xml(std::string_view xml, std::vector<WorldEmitter>& out) {
  out.clear();
  auto parse_kind = [&](std::string_view block_tag, WorldEmitterKind kind) {
    const std::string close_tag = "</" + std::string(block_tag) + ">";
    for (size_t p = find_tag(xml, block_tag, 0, xml.size()); p != std::string_view::npos;
         p = find_tag(xml, block_tag, p + 1, xml.size())) {
      const size_t end = xml.find(close_tag, p);
      if (end == std::string_view::npos) break;
      WorldEmitter e;
      e.kind = kind;
      auto get_val = [&](std::string_view elem, std::string& dst) {
        if (const size_t q = find_tag(xml, elem, p, end); q != std::string_view::npos)
          read_attr(tag_slice(xml, q), "value", dst);
      };
      get_val("Name", e.name);
      get_val("GameplayID", e.gameplay_id);
      if (kind == WorldEmitterKind::kTriggerZone) {
        for (size_t q = find_tag(xml, "Emitter", p, end); q != std::string_view::npos;
             q = find_tag(xml, "Emitter", q + 1, end)) {
          std::string linked_name;
          if (read_attr(tag_slice(xml, q), "name", linked_name) && !linked_name.empty()) {
            e.linked_emitters.push_back(std::move(linked_name));
          }
        }
        if (!e.linked_emitters.empty()) e.effect = e.linked_emitters.front();
      } else {
        get_val("Effect", e.effect);
      }
      std::string vtype;
      get_val("Type", vtype);
      const std::string vt = to_lower(vtype);
      if (vt == "sphere") e.volume = WorldEmitterVolume::kSphere;
      else if (vt == "plane") e.volume = WorldEmitterVolume::kPlane;
      else if (vt == "box") e.volume = WorldEmitterVolume::kBox;
      else e.volume = WorldEmitterVolume::kSuperspray;

      auto read_vec3_file = [&](std::string_view elem, std::array<float, 3>& dst) {
        if (const size_t q = find_tag(xml, elem, p, end); q != std::string_view::npos) {
          const auto t = tag_slice(xml, q);
          read_attr_f(t, "v.x", dst[0]);
          read_attr_f(t, "v.y", dst[1]);
          read_attr_f(t, "v.z", dst[2]);
          // ParticleEmitters.xml uses the file frame; game frame negates Z.
          dst[2] = -dst[2];
        }
      };
      read_vec3_file("Position", e.pos);
      read_vec3_file("XAxis", e.x_axis);
      read_vec3_file("YAxis", e.y_axis);
      read_vec3_file("ZAxis", e.z_axis);

      if (const size_t q = find_tag(xml, "Radius", p, end); q != std::string_view::npos)
        read_attr_f(tag_slice(xml, q), "value", e.radius);
      if (const size_t q = find_tag(xml, "Width", p, end); q != std::string_view::npos)
        read_attr_f(tag_slice(xml, q), "value", e.width);
      if (const size_t q = find_tag(xml, "Length", p, end); q != std::string_view::npos)
        read_attr_f(tag_slice(xml, q), "value", e.length);
      if (const size_t q = find_tag(xml, "Height", p, end); q != std::string_view::npos)
        read_attr_f(tag_slice(xml, q), "value", e.height);
      if (const size_t q = find_tag(xml, "Size", p, end); q != std::string_view::npos) {
        const auto t = tag_slice(xml, q);
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        if (read_attr_f(t, "v.x", sx)) e.width = std::fabs(sx);
        if (read_attr_f(t, "v.y", sy)) e.height = std::fabs(sy);
        if (read_attr_f(t, "v.z", sz)) e.length = std::fabs(sz);
      }
      if (const size_t q = find_tag(xml, "RetriggerDelay", p, end); q != std::string_view::npos)
        read_attr_f(tag_slice(xml, q), "value", e.retrigger_delay);
      if (const size_t q = find_tag(xml, "Spray", p, end); q != std::string_view::npos) {
        const auto t = tag_slice(xml, q);
        read_attr_f(t, "offAxisSpread", e.off_axis_spread);
        read_attr_f(t, "planeSpread", e.plane_spread);
      }
      if (const size_t q = find_tag(xml, "Plane", p, end); q != std::string_view::npos) {
        const auto t = tag_slice(xml, q);
        read_attr_f(t, "width", e.width);
        read_attr_f(t, "length", e.length);
      }
      if (const size_t q = find_tag(xml, "Box", p, end); q != std::string_view::npos) {
        const auto t = tag_slice(xml, q);
        read_attr_f(t, "width", e.width);
        read_attr_f(t, "length", e.length);
        read_attr_f(t, "height", e.height);
      }
      out.push_back(std::move(e));
      p = end;
    }
  };
  parse_kind("SimpleEmitter", WorldEmitterKind::kSimple);
  parse_kind("TriggerZone", WorldEmitterKind::kTriggerZone);
  parse_kind("TriggerableEmitter", WorldEmitterKind::kTriggerable);
  return !out.empty();
}

std::vector<std::string> expand_composite_effect(std::string_view effect_name) {
  const std::string low = to_lower(effect_name);
  if (low.rfind("_composite_", 0) != 0) return {low};
  if (low.find("firework") != std::string::npos) {
    return {"amb_fireworktrail", "amb_fireworktrail_sparkle", "amb_fireworktrailsmoke",
            "amb_fireworkspark", "amb_fireworksmoke"};
  }
  if (low.find("sparkcannon") != std::string::npos) {
    return {"amb_sparkcannon_sparks", "amb_sparkcannon_flare", "amb_sparkcannon_smoke"};
  }
  if (low.find("confetticannon") != std::string::npos) {
    return {"amb_confetti_canon", "amb_confetti_canon_burst", "amb_confetti_canon_burst_flare", "amb_confetti_smoke"};
  }
  if (low.find("mainstage") != std::string::npos) {
    return {"amb_confetti_canon", "amb_confetti_smoke", "amb_main_stage_large_ambient_smoke",
            "amb_sparkcannon_sparks", "amb_sparkcannon_flare", "amb_fireworksmoke"};
  }
  if (low.find("substage") != std::string::npos) {
    return {"amb_confetti_canon", "amb_confetti_smoke", "amb_substage_large_ambient_smoke", "amb_sparkcannon_sparks"};
  }
  if (low.find("fountain") != std::string::npos) {
    return {"amb_fountainwater", "amb_fountainwaterspray", "amb_fountainwatermist"};
  }
  if (low.find("flaregun") != std::string::npos) {
    return {"amb_flaregun_redtrailsmoke", "amb_flaregun_sparks"};
  }
  if (low.find("flare") != std::string::npos) {
    // Ground road flares at event/outpost/showcase activation zones (`_Composite_Flare` / `_Composite_Flare_1..7`).
    // Map to the matching ground flare glow + handflare smoke (never aerial flare-gun trail smoke).
    std::string ground_flare = "amb_ground_flare";
    if (low.size() >= 2 && low[low.size() - 2] == '_' &&
        low.back() >= '1' && low.back() <= '7') {
      ground_flare += '_';
      ground_flare += low.back();
    }
    return {ground_flare, "amb_handflare_smoke"};
  }
  if (low.find("campfire") != std::string::npos) {
    return {"amb_fire_flame", "amb_fire_base", "amb_fire_smoke"};
  }
  if (low.find("chimney") != std::string::npos) {
    return {"amb_ind_chimney_smoke_dark", "amb_ind_chimney_smoke_white", "amb_housesmoke"};
  }
  return {};
}

namespace {

struct Tu4EffectsOverlay {
  std::unique_ptr<fh1::Archive> zip;
  std::unordered_map<std::string, std::string> xds_members;
};

std::mutex g_tu4_overlay_mutex;
std::unordered_map<const ParticleLibrary*, Tu4EffectsOverlay> g_tu4_overlays;

std::filesystem::path find_tu4_media_zip(const std::filesystem::path& media_dir,
                                         const std::filesystem::path& world_dir) {
  std::error_code ec;
  std::vector<std::filesystem::path> cands;
  auto push_unique = [&](const std::filesystem::path& p) {
    if (p.empty() || !std::filesystem::is_regular_file(p, ec)) return;
    if (std::find(cands.begin(), cands.end(), p) == cands.end()) cands.push_back(p);
  };
  {
    std::filesystem::path cur = world_dir;
    for (int depth = 0; depth < 12 && !cur.empty(); ++depth) {
      push_unique(cur / "title-update-v4" / "media.zip");
      const auto par = cur.parent_path();
      if (par == cur) break;
      cur = par;
    }
  }
  {
    std::filesystem::path cur = media_dir;
    for (int depth = 0; depth < 5 && !cur.empty(); ++depth) {
      push_unique(cur / "title-update-v4" / "media.zip");
      const auto par = cur.parent_path();
      if (par == cur) break;
      cur = par;
    }
  }
  if (const char* sr = std::getenv("SHIFT_STATE_ROOT"); sr && *sr) {
    push_unique(std::filesystem::path(sr) / "title-update-v4" / "media.zip");
  }
  return cands.empty() ? std::filesystem::path{} : cands.front();
}

}  // namespace

ParticleLibrary::ParticleLibrary() = default;
ParticleLibrary::~ParticleLibrary() {
  std::lock_guard<std::mutex> lk(g_tu4_overlay_mutex);
  g_tu4_overlays.erase(this);
}

bool ParticleLibrary::load(const std::filesystem::path& media_dir, const std::filesystem::path& world_dir,
                           std::string* error) {
  effects_.clear();
  xds_members_.clear();
  smashable_effects_.clear();
  world_emitters_.clear();
  backfire_config_ = BackfireTimerConfig{};
  rally_world_ = is_rally_world_dir(world_dir);
  {
    std::lock_guard<std::mutex> lk(g_tu4_overlay_mutex);
    g_tu4_overlays.erase(this);
  }

  const auto zip_path = media_dir / "effects.zip";
  if (std::filesystem::exists(zip_path)) {
    std::string zerr;
    effects_zip_ = fh1::Archive::open(zip_path, &zerr);
    if (!effects_zip_) {
      if (error) *error = "effects.zip: " + zerr;
      return false;
    }
    for (const auto& m : effects_zip_->members()) {
      const std::string low = to_lower(m.name);
      const size_t slash = low.find_last_of("/\\");
      const std::string base = (slash == std::string::npos) ? low : low.substr(slash + 1);
      if (base.size() > 4 && base.substr(base.size() - 4) == ".xml") {
        const auto res = effects_zip_->read(m);
        if (res.ok() && !res.data.empty()) {
          const std::string stem = base.substr(0, base.size() - 4);
          ParticleEffectDef def;
          const std::string_view view(reinterpret_cast<const char*>(res.data.data()), res.data.size());
          if (parse_particle_effect_xml(view, stem, def)) {
            effects_[stem] = std::move(def);
          }
        }
      } else if (base.size() > 4 && base.substr(base.size() - 4) == ".xds") {
        xds_members_[base] = m.name;
      }
    }
  }

  // Overlay TU4 media.zip (`effects/*.xml`, including Rally dirt2/dirt3/dust2/dust3/
  // dustbumper2/dustbumper3/amb_dirt_*/amb_rallystartgantry_*) on top of base effects.zip.
  if (const auto tu4_zip_path = find_tu4_media_zip(media_dir, world_dir); !tu4_zip_path.empty()) {
    if (auto tu4_zip = fh1::Archive::open(tu4_zip_path, nullptr)) {
      Tu4EffectsOverlay ov;
      for (const auto& m : tu4_zip->members()) {
        std::string low = to_lower(m.name);
        for (char& c : low)
          if (c == '\\') c = '/';
        const bool in_effects = (low.rfind("effects/", 0) == 0 || low.find("/effects/") != std::string::npos);
        if (!in_effects) continue;
        const size_t slash = low.find_last_of('/');
        const std::string base = (slash == std::string::npos) ? low : low.substr(slash + 1);
        if (base.size() > 4 && base.substr(base.size() - 4) == ".xml") {
          const auto res = tu4_zip->read(m);
          if (res.ok() && !res.data.empty()) {
            const std::string stem = base.substr(0, base.size() - 4);
            ParticleEffectDef def;
            const std::string_view view(reinterpret_cast<const char*>(res.data.data()), res.data.size());
            if (parse_particle_effect_xml(view, stem, def)) {
              effects_[stem] = std::move(def);
            }
          }
        } else if (base.size() > 4 && base.substr(base.size() - 4) == ".xds") {
          xds_members_[base] = m.name;
          ov.xds_members[base] = m.name;
        }
      }
      if (!ov.xds_members.empty()) {
        ov.zip = std::move(tu4_zip);
        std::lock_guard<std::mutex> lk(g_tu4_overlay_mutex);
        g_tu4_overlays[this] = std::move(ov);
      }
    }
  }

  auto load_ribbon_xml = [&](const char* filename, const char* filename_low) -> std::string {
    std::error_code ec;
    if (!world_dir.empty()) {
      const auto loose = world_dir / "Ribbon_00" / filename;
      if (std::filesystem::exists(loose, ec)) {
        std::string txt = read_text_file(loose);
        if (!txt.empty()) return txt;
      }
      if (rally_world_) {
        std::string arc_txt = read_archive_ribbon_xml(world_dir, "coloradodirt", filename_low);
        if (!arc_txt.empty()) return arc_txt;
      }
    }
    // Fallback to base Colorado XMLs only when the active world / Rally archive lacks them.
    if (!media_dir.empty()) {
      const auto fb = media_dir / "tracks" / "colorado" / "Ribbon_00" / filename;
      if (std::filesystem::exists(fb, ec)) return read_text_file(fb);
    }
    return {};
  };

  if (!world_dir.empty()) {
    const std::string se_xml = load_ribbon_xml("SmashableEffects.xml", "smashableeffects.xml");
    if (!se_xml.empty()) {
      parse_smashable_effects_xml(se_xml, smashable_effects_);
    }
    const std::string pe_xml = load_ribbon_xml("ParticleEmitters.xml", "particleemitters.xml");
    if (!pe_xml.empty()) {
      parse_particle_emitters_xml(pe_xml, world_emitters_);
    }
  }

  const auto bf_path = media_dir / "audio" / "BackfireTimerConfig.xml";
  if (std::filesystem::exists(bf_path)) {
    parse_backfire_timer_config_xml(read_text_file(bf_path), backfire_config_);
  }
  return !effects_.empty();
}

std::vector<std::string> ParticleLibrary::xds_names() const {
  std::vector<std::string> names;
  names.reserve(xds_members_.size());
  for (const auto& [k, _] : xds_members_) names.push_back(k);
  std::sort(names.begin(), names.end());
  return names;
}

const ParticleEffectDef* ParticleLibrary::find_effect(std::string_view name) const {
  const auto it = effects_.find(to_lower(name));
  return it == effects_.end() ? nullptr : &it->second;
}

std::string ParticleLibrary::smashable_effect_for(std::string_view stem) const {
  const auto it = smashable_effects_.find(to_lower(stem));
  return it == smashable_effects_.end() ? std::string{} : it->second;
}

bool ParticleLibrary::decode_texture(std::string_view filename, fh1::RgbaImage& out) const {
  const std::string key = normalize_xds_name(filename);
  std::vector<uint8_t> raw_bytes;
  {
    std::lock_guard<std::mutex> lk(g_tu4_overlay_mutex);
    if (auto oit = g_tu4_overlays.find(this); oit != g_tu4_overlays.end() && oit->second.zip) {
      if (auto xit = oit->second.xds_members.find(key); xit != oit->second.xds_members.end()) {
        const auto res = oit->second.zip->read(xit->second);
        if (res.ok() && !res.data.empty()) raw_bytes = res.data;
      }
    }
  }
  if (raw_bytes.empty()) {
    if (!effects_zip_) return false;
    auto it = xds_members_.find(key);
    if (it == xds_members_.end()) return false;
    const auto res = effects_zip_->read(it->second);
    if (!res.ok() || res.data.empty()) return false;
    raw_bytes = res.data;
  }
  const auto dec = fh1::decode_xds(raw_bytes, false);
  if ((dec.status != fh1::XdsStatus::kOk && dec.status != fh1::XdsStatus::kBaseOnly) || dec.levels.empty()) {
    return false;
  }
  out = dec.levels[0];
  return out.width > 0 && out.height > 0 && !out.rgba.empty();
}

void ParticleLibrary::add_effect(ParticleEffectDef def) {
  const std::string k = to_lower(def.name);
  def.name = k;
  effects_[k] = std::move(def);
}

namespace {
constexpr float kEmitterCellSize = 64.0f;
inline int64_t emitter_cell_key(int32_t cx, int32_t cz) {
  return (int64_t(uint32_t(cx)) << 32) | int64_t(uint32_t(cz));
}
}  // namespace

void ParticleSystem::rebuild_prepared_emitters() {
  prepared_emitters_.clear();
  emitter_grid_.clear();
  trigger_zone_emitters_.clear();
  firework_emitters_.clear();
  prepared_emitter_count_ = 0;
  prepared_effect_count_ = 0;
  if (!lib_) return;

  const auto& emitters = lib_->world_emitters();
  prepared_emitter_count_ = emitters.size();
  prepared_effect_count_ = lib_->effects().size();
  prepared_emitters_.reserve(emitters.size());

  for (size_t i = 0; i < emitters.size(); ++i) {
    const auto& em = emitters[i];
    if (em.kind == WorldEmitterKind::kTriggerable) continue;
    if (em.kind != WorldEmitterKind::kTriggerZone && (em.effect.empty() || em.effect == "AMB_Camera_Flash")) continue;

    if (em.kind == WorldEmitterKind::kTriggerZone) {
      std::vector<std::string> targets = em.linked_emitters;
      if (targets.empty() && !em.effect.empty()) targets.push_back(em.effect);
      const float trig_r = std::clamp(std::max({em.radius, em.width * 0.5f, em.length * 0.5f}), 4.0f, 4500.0f);
      const float trig_r2 = trig_r * trig_r;
      for (size_t link_idx = 0; link_idx < targets.size(); ++link_idx) {
        const std::string& tname = targets[link_idx];
        if (tname.empty() || to_lower(tname) == "amb_camera_flash") continue;
        PreparedEmitter pe;
        pe.index = (i << 8u) | (link_idx & 0xFFu);
        pe.pos = em.pos;
        pe.spawn_pos = em.pos;
        pe.spawn_dir = em.y_axis;
        pe.kind = em.kind;
        pe.volume = em.volume;
        pe.width = em.width;
        pe.length = em.length;
        pe.height = em.height;
        pe.radius = em.radius;
        pe.trig_r2 = trig_r2;
        pe.retrigger_delay = std::max(em.retrigger_delay, 2.0f);

        std::string target_eff = tname;
        if (const auto tit = triggerable_by_name_.find(to_lower(tname));
            tit != triggerable_by_name_.end() && tit->second < emitters.size()) {
          const auto& linked = emitters[tit->second];
          if (!linked.effect.empty()) target_eff = linked.effect;
          pe.spawn_pos = linked.pos;
          pe.spawn_dir = linked.y_axis;
          pe.volume = linked.volume;
          pe.width = linked.width;
          pe.length = linked.length;
          pe.height = linked.height;
          pe.radius = linked.radius;
        }
        const std::string target_low = to_lower(target_eff);
        if (target_low == "amb_camera_flash" || target_low.find("birds_flocking") != std::string::npos) continue;
        const auto expanded = expand_composite_effect(target_eff);
        pe.is_firework = (target_low.find("firework") != std::string::npos ||
                          to_lower(em.name).find("firework") != std::string::npos);
        pe.effects.reserve(expanded.size());
        for (const auto& ef_name : expanded) {
          if (ef_name.find("firework") != std::string::npos) pe.is_firework = true;
          const auto* def = lib_->find_effect(ef_name);
          if (!def && ef_name.rfind("amb_ground_flare_", 0) == 0) def = lib_->find_effect("amb_ground_flare");
          if (def) pe.effects.push_back(def);
        }
        if (pe.effects.empty()) continue;

        const uint32_t pe_idx = uint32_t(prepared_emitters_.size());
        prepared_emitters_.push_back(std::move(pe));
        trigger_zone_emitters_.push_back(pe_idx);
      }
      continue;
    }

    PreparedEmitter pe;
    pe.index = (i << 8u);
    pe.pos = em.pos;
    pe.spawn_pos = em.pos;
    pe.spawn_dir = em.y_axis;
    pe.kind = em.kind;
    pe.volume = em.volume;
    pe.width = em.width;
    pe.length = em.length;
    pe.height = em.height;
    pe.radius = em.radius;
    pe.retrigger_delay = std::max(em.retrigger_delay, 2.0f);

    const auto expanded = expand_composite_effect(em.effect);
    const std::string eff_low = to_lower(em.effect);
    pe.is_firework = (eff_low.find("firework") != std::string::npos ||
                      to_lower(em.name).find("firework") != std::string::npos);
    pe.effects.reserve(expanded.size());
    for (const auto& ef_name : expanded) {
      if (ef_name.find("firework") != std::string::npos) pe.is_firework = true;
      const auto* def = lib_->find_effect(ef_name);
      if (!def && ef_name.rfind("amb_ground_flare_", 0) == 0) def = lib_->find_effect("amb_ground_flare");
      if (def) pe.effects.push_back(def);
    }
    if (pe.effects.empty()) continue;

    const bool is_fw = pe.is_firework;
    const uint32_t pe_idx = uint32_t(prepared_emitters_.size());
    prepared_emitters_.push_back(std::move(pe));
    if (is_fw) {
      firework_emitters_.push_back(pe_idx);
    } else {
      const int32_t cx = int32_t(std::floor(em.pos[0] / kEmitterCellSize));
      const int32_t cz = int32_t(std::floor(em.pos[2] / kEmitterCellSize));
      emitter_grid_[emitter_cell_key(cx, cz)].push_back(pe_idx);
    }
  }
}

std::pair<uint16_t, uint16_t> ParticleSystem::resolve_def_textures(const ParticleEffectDef& def) {
  if (const auto it = def_tex_cache_.find(&def); it != def_tex_cache_.end()) return it->second;
  const std::pair<uint16_t, uint16_t> slots{resolve_texture_slot(def.texture_name),
                                            resolve_texture_slot(def.texture2_name)};
  def_tex_cache_.emplace(&def, slots);
  return slots;
}

void ParticleSystem::set_library(const ParticleLibrary* lib) {
  lib_ = lib;
  clear();
  triggerable_by_name_.clear();
  def_tex_cache_.clear();
  if (lib_) {
    const auto& ems = lib_->world_emitters();
    for (size_t i = 0; i < ems.size(); ++i) {
      if (ems[i].kind != WorldEmitterKind::kTriggerable) continue;
      if (!ems[i].name.empty()) triggerable_by_name_[to_lower(ems[i].name)] = i;
      if (!ems[i].gameplay_id.empty()) triggerable_by_name_[to_lower(ems[i].gameplay_id)] = i;
    }
  }
  rebuild_prepared_emitters();
}

void ParticleSystem::clear() {
  particles_.clear();
  rockets_.clear();
  firework_detonations_ = 0;
  evict_cursor_ = 0;
  accumulators_.clear();
  trigger_cooldowns_.clear();
  fallback_backfire_cooldown_ = 0.0f;
  festival_firework_timer_ = 1.5f;
}

uint16_t ParticleSystem::resolve_texture_slot(std::string_view tex_name) {
  const std::string key = to_lower(tex_name);
  if (key.empty()) return 0;
  auto it = tex_slot_map_.find(key);
  if (it != tex_slot_map_.end()) return it->second;
  // Slot 0 is reserved for procedural soft puff fallback.
  const uint16_t slot = uint16_t(used_textures_.size() + 1);
  used_textures_.push_back(key);
  tex_slot_map_[key] = slot;
  return slot;
}

float ParticleSystem::rand01() {
  uint32_t x = rng_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_ = x ? x : 0x9E3779B9u;
  return float(rng_ & 0x00FFFFFFu) / float(0x01000000u);
}

float ParticleSystem::rand_sym() { return rand01() * 2.0f - 1.0f; }

void ParticleSystem::spawn_one(const ParticleEffectDef& def, const std::array<float, 3>& pos,
                               const std::array<float, 3>& emit_dir, const std::array<float, 3>& emitter_vel,
                               float intensity_scale, uint8_t child_depth, bool world_ambient,
                               bool high_priority, float ground_y) {
  LiveParticle p;
  p.def = &def;
  const auto [t0, t1] = resolve_def_textures(def);
  p.tex_slot = t0;
  p.tex2_slot = t1;
  p.child_depth = child_depth;
  p.world_ambient = world_ambient;
  p.high_priority = high_priority;
  p.pos = pos;
  if (ground_y > -1e8f) {
    p.ground_y = ground_y;
    p.has_ground_y = true;
  } else if (!world_ambient && def.gravity_strength > 50.0f && def.name.find("firework") == std::string::npos &&
             def.name.find("fw_") == std::string::npos) {
    p.ground_y = pos[1] - 0.45f;
    p.has_ground_y = true;
  }
  p.age = 0.0f;
  const float base_life = std::max(0.05f, def.life);
  p.life = std::max(0.04f, base_life * (1.0f + rand_sym() * std::clamp(def.life_var, 0.0f, 0.8f)));

  // Build cone basis around emit_dir.
  const auto fwd = vec_norm(emit_dir, {0.0f, 1.0f, 0.0f});
  const std::array<float, 3> ref = std::fabs(fwd[1]) < 0.9f ? std::array<float, 3>{0, 1, 0} : std::array<float, 3>{1, 0, 0};
  const auto right = vec_norm(vec_cross(ref, fwd), {1.0f, 0.0f, 0.0f});
  const auto up = vec_cross(fwd, right);

  const float spread_a = (def.off_axis_deg + rand_sym() * def.off_axis_var_deg) * kDegToRad;
  const float spread_p = (def.off_plane_deg + rand_sym() * def.off_plane_var_deg) * kDegToRad;
  const float az = rand01() * 2.0f * kPi;
  const float min_spread = world_ambient ? 0.24f : 0.12f;
  const float cone_r =
      std::sin(std::clamp(std::fabs(spread_a) + std::fabs(spread_p) + min_spread, 0.0f, 1.35f)) * rand01();
  auto dir = vec_norm({fwd[0] + (right[0] * std::cos(az) + up[0] * std::sin(az)) * cone_r,
                       fwd[1] + (right[1] * std::cos(az) + up[1] * std::sin(az)) * cone_r,
                       fwd[2] + (right[2] * std::cos(az) + up[2] * std::sin(az)) * cone_r},
                      fwd);

  const float raw_spd = std::max(0.0f, def.velocity * (1.0f + rand_sym() * std::clamp(def.velocity_var, 0.0f, 0.8f)));
  // Keep ambient world smoke/flare plumes drifting gently instead of firing like vertical rockets.
  const float spd = world_ambient ? std::min(raw_spd, 4.5f) : raw_spd;
  const float inh = std::clamp(def.motion_influence * 0.01f, 0.0f, 1.0f) * def.motion_multiplier;
  p.vel = {
      dir[0] * spd + emitter_vel[0] * inh,
      dir[1] * spd + emitter_vel[1] * inh,
      dir[2] * spd + emitter_vel[2] * inh,
  };

  p.size_scale_x = std::max(0.25f, 1.0f + rand_sym() * std::clamp(def.size_var_x, 0.0f, 0.7f));
  p.size_scale_y = std::max(0.25f, 1.0f + rand_sym() * std::clamp(def.size_var_y, 0.0f, 0.7f));
  p.spin = def.spin_phase * kDegToRad + rand_sym() * def.spin_phase_var;
  if (def.spin_time > 0.05f) {
    const float st = std::max(0.1f, def.spin_time * (1.0f + rand_sym() * std::clamp(def.spin_time_var, 0.0f, 0.7f)));
    const float sign = (def.spin_alternate && (rand01() < 0.5f)) ? -1.0f : 1.0f;
    p.spin_rate = sign * (2.0f * kPi / st);
  }
  p.alpha_scale = std::clamp(intensity_scale, 0.1f, 2.0f);
  if (def.num_frames_y > 1) {
    p.anim_row = int(rand01() * float(def.num_frames_y)) % def.num_frames_y;
  }
  if (def.num_gradient_rows > 1) {
    p.grad_row = int(rand01() * float(def.num_gradient_rows)) % def.num_gradient_rows;
  }
  if (particles_.size() >= kMaxParticles) {
    // Protect high-priority particles (fireworks, sparks, backfire, player smoke) from
    // being evicted by ambient world emitters.
    const size_t n = particles_.size();
    if (evict_cursor_ >= n) evict_cursor_ = 0;
    size_t victim = n;
    for (size_t step = 0; step < n; ++step) {
      const size_t idx = (evict_cursor_ + step) % n;
      if (!particles_[idx].high_priority) {
        victim = idx;
        break;
      }
    }
    if (victim == n) {
      if (!p.high_priority) return;  // Do not overwrite high-priority particles with ambient ones.
      victim = evict_cursor_;
    }
    particles_[victim] = p;
    evict_cursor_ = (victim + 1) % n;
  } else {
    particles_.push_back(p);
  }
}

void ParticleSystem::emit_world_continuous(const ParticleEffectDef& def, const std::array<float, 3>& pos,
                                           const std::array<float, 3>& emit_dir, float dt, float intensity_scale,
                                           uint64_t emitter_key, bool is_point_emitter) {
  if (dt <= 0.0f || intensity_scale <= 0.01f) return;
  const bool slow_sky = (def.name == "amb_balloon" || def.name == "amb_lantern");
  const float max_rate = slow_sky ? 0.75f : (is_point_emitter ? 8.5f : 14.0f);
  const float rate = std::min(std::max(0.0f, def.quantity), max_rate) * std::clamp(intensity_scale, 0.0f, 1.25f);
  float& acc = accumulators_[emitter_key];
  acc += rate * dt;
  const int to_spawn = std::min(int(acc), 6);
  acc -= float(to_spawn);
  if (acc > 2.0f) acc = 2.0f;
  for (int i = 0; i < to_spawn; ++i) {
    std::array<float, 3> p = pos;
    if (is_point_emitter) {
      p[0] += rand_sym() * 0.18f;
      p[1] += rand01() * 0.12f;
      p[2] += rand_sym() * 0.18f;
    }
    spawn_one(def, p, emit_dir, {0.0f, 0.0f, 0.0f}, intensity_scale, 0, true);
  }
}

void ParticleSystem::spawn_burst(std::string_view effect_name, const std::array<float, 3>& pos,
                                 const std::array<float, 3>& emit_dir, const std::array<float, 3>& emitter_vel,
                                 int count, float intensity_scale, float ground_y) {
  if (!lib_ || count <= 0) return;
  const auto* def = lib_->find_effect(effect_name);
  if (!def) return;
  const int capped = std::min(count, std::max(1, def->budget));
  for (int i = 0; i < capped; ++i) {
    spawn_one(*def, pos, emit_dir, emitter_vel, intensity_scale, 0, false, true, ground_y);
  }
}

void ParticleSystem::emit_continuous(std::string_view effect_name, const std::array<float, 3>& pos,
                                     const std::array<float, 3>& emit_dir, const std::array<float, 3>& emitter_vel,
                                     float dt, float intensity_scale, uint64_t emitter_key, float ground_y) {
  if (!lib_ || dt <= 0.0f || intensity_scale <= 0.01f) return;
  const auto* def = lib_->find_effect(effect_name);
  if (!def) return;
  const float rate = std::max(0.0f, def->quantity) * std::clamp(intensity_scale, 0.0f, 2.0f);
  float& acc = accumulators_[emitter_key];
  acc += rate * dt;
  const int to_spawn = std::min(int(acc), 16);
  acc -= float(to_spawn);
  if (acc > 4.0f) acc = 4.0f;
  for (int i = 0; i < to_spawn; ++i) {
    spawn_one(*def, pos, emit_dir, emitter_vel, intensity_scale, 0, false, true, ground_y);
  }
}

void ParticleSystem::update_vehicle(const VehicleVfxInput& in, float dt) {
  if (!lib_ || dt <= 0.0f) return;
  const uint64_t key_base = uint64_t(in.vehicle_slot) << 12u;

  for (int w = 0; w < 4; ++w) {
    const auto& wh = in.wheels[size_t(w)];
    if (!wh.grounded) continue;

    // Emit slightly behind and above the contact patch so plumes billow out cleanly.
    const std::array<float, 3> patch = {
        wh.contact_pos[0] + wh.surface_normal[0] * 0.14f - wh.wheel_forward[0] * 0.18f,
        wh.contact_pos[1] + wh.surface_normal[1] * 0.14f - wh.wheel_forward[1] * 0.18f,
        wh.contact_pos[2] + wh.surface_normal[2] * 0.14f - wh.wheel_forward[2] * 0.18f,
    };
    const std::array<float, 3> plume_dir = vec_norm({
        wh.surface_normal[0] * 0.65f - wh.wheel_forward[0] * 0.75f,
        wh.surface_normal[1] * 0.65f - wh.wheel_forward[1] * 0.75f + 0.25f,
        wh.surface_normal[2] * 0.65f - wh.wheel_forward[2] * 0.75f,
    });
    const float speed_factor = std::clamp((wh.wheel_speed_mps - 2.0f) / 22.0f, 0.0f, 1.0f);
    const float slip_factor = std::clamp((wh.slip_combined - 0.50f) / 1.10f, 0.0f, 1.0f);

    const float wheel_gy = wh.contact_pos[1];
    // Asphalt tyre smoke: triggered above slip threshold.
    if (wh.surface.smoke_weight > 0.01f && slip_factor > 0.05f) {
      const float inten = slip_factor * wh.surface.smoke_weight;
      emit_continuous("smoke", patch, plume_dir, in.car_vel, dt, inten, key_base | (0x100u + uint64_t(w)), wheel_gy);
      if (slip_factor > 0.45f) {
        static constexpr const char* kSmokeRims[4] = {"smokerim0", "smokerim1", "smokerim2", "smokerim3"};
        const char* rim_eff = lib_->find_effect(kSmokeRims[size_t(w) & 3u]) ? kSmokeRims[size_t(w) & 3u] : "smokerim0";
        emit_continuous(rim_eff, patch, plume_dir, in.car_vel, dt, inten * 0.6f,
                        key_base | (0x110u + uint64_t(w)), wheel_gy);
      }
    }

    // Off-road dust, dirt, gravel, grass, leaves & litter plumes (scale with speed + slip).
    const float offroad_drive = std::max(slip_factor, speed_factor * std::max(wh.surface.skid_min_intensity, 0.45f));
    if (wh.surface.dust_weight > 0.01f && offroad_drive > 0.08f) {
      const char* primary_dust = "dust1";
      if (wh.surface.dust_variant == 3 && lib_->find_effect("dust3")) {
        primary_dust = "dust3";
      } else if (wh.surface.dust_variant == 2 && lib_->find_effect("dust2")) {
        primary_dust = "dust2";
      }
      emit_continuous(primary_dust, patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.dust_weight,
                      key_base | (0x120u + uint64_t(w)), wheel_gy);
      if (offroad_drive > 0.55f) {
        const char* secondary_dust =
            (wh.surface.dust_variant == 3 && lib_->find_effect("dustbumper3")) ? "dustbumper3"
            : (wh.surface.dust_variant == 2 && lib_->find_effect("dustbumper2")) ? "dustbumper2"
            : (lib_->find_effect("dust2") ? "dust2" : nullptr);
        if (secondary_dust && std::string_view(secondary_dust) != primary_dust) {
          emit_continuous(secondary_dust, patch, plume_dir, in.car_vel, dt,
                          offroad_drive * wh.surface.dust_weight * 0.65f,
                          key_base | (0x128u + uint64_t(w)), wheel_gy);
        }
      }
    }
    if (wh.surface.dirt_weight > 0.01f && offroad_drive > 0.08f) {
      const char* primary_dirt = "dirt1";
      if (wh.surface.dirt_variant == 3 && lib_->find_effect("dirt3")) {
        primary_dirt = "dirt3";
      } else if (wh.surface.dirt_variant == 2 && lib_->find_effect("dirt2")) {
        primary_dirt = "dirt2";
      }
      emit_continuous(primary_dirt, patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.dirt_weight * 0.75f,
                      key_base | (0x130u + uint64_t(w)), wheel_gy);
      if (offroad_drive > 0.55f && wh.surface.dirt_variant == 1 && lib_->find_effect("dirt2")) {
        emit_continuous("dirt2", patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.dirt_weight * 0.50f,
                        key_base | (0x134u + uint64_t(w)), wheel_gy);
      }
      // Dirt also kicks up soft dust plumes on Colorado trails.
      if (wh.surface.dust_weight < 0.05f) {
        const char* dirt_dust =
            (wh.surface.dirt_variant == 3 && lib_->find_effect("dust3")) ? "dust3"
            : (wh.surface.dirt_variant == 2 && lib_->find_effect("dust2")) ? "dust2"
            : "dust1";
        emit_continuous(dirt_dust, patch, plume_dir, in.car_vel, dt, offroad_drive * 0.55f,
                        key_base | (0x138u + uint64_t(w)), wheel_gy);
      }
    }
    if (wh.surface.gravel_weight > 0.01f && offroad_drive > 0.08f) {
      emit_continuous("gravelbits", patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.gravel_weight * 0.8f,
                      key_base | (0x140u + uint64_t(w)), wheel_gy);
      emit_continuous("dust1", patch, plume_dir, in.car_vel, dt, offroad_drive * 0.65f,
                      key_base | (0x148u + uint64_t(w)), wheel_gy);
    }
    if (wh.surface.grass_weight > 0.01f && offroad_drive > 0.12f) {
      emit_continuous("grass1", patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.grass_weight * 0.7f,
                      key_base | (0x150u + uint64_t(w)), wheel_gy);
    }
    if (wh.surface.leaf_weight > 0.01f && offroad_drive > 0.12f) {
      emit_continuous("leaf1", patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.leaf_weight * 0.6f,
                      key_base | (0x160u + uint64_t(w)), wheel_gy);
      if (lib_->find_effect("leaf2")) {
        emit_continuous("leaf2", patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.leaf_weight * 0.45f,
                        key_base | (0x168u + uint64_t(w)), wheel_gy);
      }
    }
    if (wh.surface.litter_weight > 0.01f && offroad_drive > 0.12f) {
      emit_continuous("litter", patch, plume_dir, in.car_vel, dt, offroad_drive * wh.surface.litter_weight * 0.6f,
                      key_base | (0x170u + uint64_t(w)), wheel_gy);
    }
  }

  // Continuous wall scrape or bottoming sparks on ShouldSpark surfaces.
  if (in.scraping && in.scrape_should_spark) {
    const std::array<float, 3> spark_dir = vec_norm({
        in.scrape_normal[0] * 0.5f - in.car_forward[0] * 0.85f,
        in.scrape_normal[1] * 0.5f + 0.35f,
        in.scrape_normal[2] * 0.5f - in.car_forward[2] * 0.85f,
    });
    const float scrape_gy = in.scrape_pos[1] - 0.25f;
    emit_continuous("sparks1", in.scrape_pos, spark_dir, in.car_vel, dt, 1.0f, key_base | 0x200u, scrape_gy);
    if (lib_->find_effect("s2s_sparks")) {
      emit_continuous("s2s_sparks", in.scrape_pos, spark_dir, in.car_vel, dt, 0.85f, key_base | 0x204u, scrape_gy);
    } else if (lib_->find_effect("s2s_scrape")) {
      emit_continuous("s2s_scrape", in.scrape_pos, spark_dir, in.car_vel, dt, 0.85f, key_base | 0x204u, scrape_gy);
    }
  }

  // Exhaust backfire flames: directly coupled to Slice 2 audio backfire triggers,
  // plus fallback simulation timer for the player vehicle when audio thread is inactive.
  bool fire_backfire = (in.audio_backfire_pulses > 0);
  if (in.vehicle_slot == 0) {
    fallback_backfire_cooldown_ = std::max(0.0f, fallback_backfire_cooldown_ - dt);
    if (!fire_backfire && in.backfire_level > 0 && fallback_backfire_cooldown_ <= 0.0f) {
      const int lv_idx = std::clamp(in.backfire_level, 0, 3);
      const auto& tier = lib_->backfire_config().tiers[size_t(lv_idx)];
      const bool in_rpm = (in.norm_rpm >= tier.min_norm_rpm && in.norm_rpm <= tier.max_norm_rpm);
      if ((in.upshift_event && in.norm_rpm > 0.65f) || (in.throttle < 0.05f && in_rpm && tier.max_time_ms > 0.0f)) {
        if (in.upshift_event || rand01() * 100.0f >= tier.silence_weighting) {
          fire_backfire = true;
        }
        const float lo = std::max(0.15f, tier.min_time_ms * 0.001f);
        const float hi = std::max(lo + 0.05f, tier.max_time_ms * 0.001f);
        fallback_backfire_cooldown_ = lo + rand01() * (hi - lo);
      }
    }
  }
  if (fire_backfire && in.exhaust_tip_count > 0) {
    const std::array<float, 3> exhaust_dir = {-in.car_forward[0], -in.car_forward[1] + 0.05f, -in.car_forward[2]};
    const int tip_n = std::min(in.exhaust_tip_count, VehicleVfxInput::kMaxExhaustTips);
    for (int t = 0; t < tip_n; ++t) {
      spawn_burst("backfire", in.exhaust_tips[size_t(t)], exhaust_dir, in.car_vel, 2, 1.4f);
      // Dark unburnt-fuel exhaust puff alongside each flame pop on up to all 4 tips.
      if (lib_->find_effect("smokecollision")) {
        spawn_burst("smokecollision", in.exhaust_tips[size_t(t)], exhaust_dir, in.car_vel, 1, 0.35f);
      } else if (lib_->find_effect("smoke")) {
        spawn_burst("smoke", in.exhaust_tips[size_t(t)], exhaust_dir, in.car_vel, 1, 0.30f);
      }
    }
  }
}

void ParticleSystem::spawn_collision_impact(const std::array<float, 3>& pos, const std::array<float, 3>& normal,
                                            const std::array<float, 3>& vel, float rel_speed_mps, bool should_spark) {
  if (!lib_ || rel_speed_mps < 2.5f) return;
  const float inten = std::clamp(rel_speed_mps / 18.0f, 0.25f, 1.5f);
  const auto dir = vec_norm({normal[0], normal[1] + 0.4f, normal[2]});
  const float impact_gy = pos[1] - 0.35f;
  if (should_spark) {
    spawn_burst("sparkscollision", pos, dir, vel, int(10.0f * inten), inten, impact_gy);
    spawn_burst("sparks1", pos, dir, vel, int(8.0f * inten), inten, impact_gy);
  }
  spawn_burst("smokecollision", pos, dir, vel, std::max(3, int(6.0f * inten)), inten * 0.85f, impact_gy);
  if (rel_speed_mps > 8.0f) {
    for (const char* deb : {"cardebris", "cardebris1", "cardebris_small", "s2s_impact"}) {
      if (lib_->find_effect(deb)) {
        spawn_burst(deb, pos, dir, vel, std::max(3, int(5.0f * inten)), inten * 0.9f, impact_gy);
        break;
      }
    }
  }
  if (rel_speed_mps > 12.0f) {
    if (lib_->find_effect("smokecollisionlinger")) {
      spawn_burst("smokecollisionlinger", pos, dir, vel, std::max(3, int(4.0f * inten)), inten * 0.75f, impact_gy);
    } else {
      spawn_burst("smokecollision", pos, {0.0f, 1.0f, 0.0f}, vel, std::max(2, int(3.0f * inten)), inten * 0.65f,
                  impact_gy);
    }
  }
}

void ParticleSystem::spawn_glass_shatter(const std::array<float, 3>& pos, const std::array<float, 3>& car_vel,
                                         const std::array<float, 3>& outward_dir) {
  const std::array<float, 3> emit_dir = vec_norm({
      outward_dir[0],
      std::max(outward_dir[1], 0.35f),
      outward_dir[2],
  }, {0.0f, 1.0f, 0.0f});

  // Prefer authentic retail effects.zip glass shard definitions when available.
  const ParticleEffectDef* shard_def = nullptr;
  if (lib_) {
    shard_def = lib_->find_effect("glass1");
    if (!shard_def) shard_def = lib_->find_effect("bi_glass_medium");
    if (!shard_def) shard_def = lib_->find_effect("bi_glass_small");
  }
  static const ParticleEffectDef kGlassShardFallback = []() {
    ParticleEffectDef d;
    d.name = "glass_shatter_shards";
    d.budget = 64;
    d.off_axis_var_deg = 55.0f;
    d.off_plane_var_deg = 55.0f;
    d.velocity = 5.2f;
    d.velocity_var = 0.45f;
    d.life = 0.85f;
    d.life_var = 0.30f;
    d.shader_kind = ParticleShaderKind::kDefault;
    d.size_x = 0.085f;
    d.size_y = 0.085f;
    d.size_var_x = 0.45f;
    d.size_var_y = 0.45f;
    d.max_size_x = 0.095f;
    d.max_size_y = 0.095f;
    d.grow_for_x = 0.0f;
    d.grow_for_y = 0.0f;
    d.spin_time = 0.38f;
    d.spin_time_var = 0.4f;
    d.spin_phase_var = 3.14159f;
    d.spin_alternate = true;
    d.motion_influence = 65.0f;
    d.motion_multiplier = 0.65f;
    d.gravity_strength = 270.0f;
    d.friction_strength = 0.18f;
    d.texture_name = "gr_glassshards_diff.xds";
    d.additive = false;
    d.rgb_start = {0.88f, 0.96f, 1.0f, 0.92f};
    d.rgb_mid = {0.82f, 0.92f, 1.0f, 0.72f};
    d.rgb_end = {0.72f, 0.86f, 0.96f, 0.0f};
    d.fade_in_to = 0.05f;
    d.fade_out_from = 0.60f;
    return d;
  }();
  static const ParticleEffectDef kGlassGlintFallback = []() {
    ParticleEffectDef d;
    d.name = "glass_shatter_glint";
    d.budget = 32;
    d.off_axis_var_deg = 60.0f;
    d.off_plane_var_deg = 60.0f;
    d.velocity = 6.4f;
    d.velocity_var = 0.40f;
    d.life = 0.34f;
    d.life_var = 0.25f;
    d.shader_kind = ParticleShaderKind::kDefault;
    d.velocity_quad = true;
    d.size_x = 0.045f;
    d.size_y = 0.11f;
    d.size_var_x = 0.35f;
    d.size_var_y = 0.35f;
    d.max_size_x = 0.055f;
    d.max_size_y = 0.13f;
    d.motion_influence = 55.0f;
    d.motion_multiplier = 0.55f;
    d.gravity_strength = 220.0f;
    d.additive = true;
    d.rgb_start = {0.95f, 0.99f, 1.0f, 0.95f};
    d.rgb_mid = {0.82f, 0.94f, 1.0f, 0.65f};
    d.rgb_end = {0.65f, 0.85f, 1.0f, 0.0f};
    d.fade_in_to = 0.04f;
    d.fade_out_from = 0.45f;
    return d;
  }();

  const ParticleEffectDef& use_shard = shard_def ? *shard_def : kGlassShardFallback;
  const float shard_gy = pos[1] - 0.85f;
  for (int i = 0; i < 16; ++i) {
    const std::array<float, 3> jitter_pos = {
        pos[0] + rand_sym() * 0.22f,
        pos[1] + rand_sym() * 0.12f,
        pos[2] + rand_sym() * 0.22f,
    };
    spawn_one(use_shard, jitter_pos, emit_dir, car_vel, 1.15f, 0, false, true, shard_gy);
  }
  for (int i = 0; i < 6; ++i) {
    spawn_one(kGlassGlintFallback, pos, emit_dir, car_vel, 0.85f, 0, false, true, shard_gy);
  }
  if (lib_) {
    if (lib_->find_effect("bi_dust_small")) {
      spawn_burst("bi_dust_small", pos, emit_dir, car_vel, 5, 0.55f, shard_gy);
    } else if (lib_->find_effect("dust1")) {
      spawn_burst("dust1", pos, emit_dir, car_vel, 4, 0.45f, shard_gy);
    }
  }
}

void ParticleSystem::spawn_smashable_burst(std::string_view prop_stem, const std::array<float, 3>& pos,
                                           const std::array<float, 3>& impulse_vel, int32_t surface_type_index,
                                           float impact_speed_mps) {
  if (!lib_) return;
  const std::string low = to_lower(prop_stem);
  const float spd = std::max(impact_speed_mps,
                             std::sqrt(impulse_vel[0] * impulse_vel[0] + impulse_vel[2] * impulse_vel[2]));
  const float speed_scale = std::clamp(spd / 22.0f, 0.55f, 1.65f);
  const bool high_speed = (spd >= 18.0f);

  // 1. Exact SmashableEffects.xml mapping (15 authored mappings).
  std::string primary = lib_->smashable_effect_for(prop_stem);
  std::string secondary;

  auto pick_existing = [&](std::initializer_list<const char*> cands) -> std::string {
    for (const char* c : cands) {
      if (lib_->find_effect(c)) return std::string(c);
    }
    return {};
  };

  // 2. SurfaceTypeIndex & semantic stem coverage across all 17 retail BI_* effects.
  if (primary.empty()) {
    const bool is_water_barrel = (low.find("highwaybarrel") != std::string::npos ||
                                  low.find("waterbarrel") != std::string::npos ||
                                  low.find("hydrant") != std::string::npos);
    const bool is_bin = (low.find("binocular") == std::string::npos) &&
                        (low.find("trash") != std::string::npos || low.find("garbage") != std::string::npos ||
                         low.find("bin") != std::string::npos || low.find("dumpster") != std::string::npos ||
                         low.find("litter") != std::string::npos);
    const bool is_foliage = (low.find("bush") != std::string::npos || low.find("shrub") != std::string::npos ||
                             low.find("cactus") != std::string::npos || low.find("hedge") != std::string::npos ||
                             low.find("plant") != std::string::npos || low.find("foliage") != std::string::npos ||
                             low.find("tree") != std::string::npos);
    const bool is_glass = (low.find("glass") != std::string::npos || low.find("lamp") != std::string::npos ||
                           low.find("light") != std::string::npos || low.find("lantern") != std::string::npos ||
                           surface_type_index == 62);
    const bool is_plastic_barrier = (low.find("plasticbarrier") != std::string::npos ||
                                     low.find("jersey") != std::string::npos ||
                                     low.find("waterbarrier") != std::string::npos);
    const bool is_plastic = (surface_type_index == 63 || surface_type_index == 64 || surface_type_index == 65 ||
                             low.find("cone") != std::string::npos || low.find("plastic") != std::string::npos ||
                             low.find("bollard") != std::string::npos || low.find("parasol") != std::string::npos ||
                             low.find("umbrella") != std::string::npos);
    const bool is_metal = (surface_type_index == 61 || surface_type_index == 66 || surface_type_index == 67 ||
                           low.find("mail") != std::string::npos || low.find("pole") != std::string::npos ||
                           low.find("metal") != std::string::npos || low.find("speedcamera") != std::string::npos ||
                           low.find("arrow") != std::string::npos || low.find("binocular") != std::string::npos ||
                           (low.find("sign") != std::string::npos && low.find("flyer") == std::string::npos &&
                            low.find("wood") == std::string::npos));
    const bool is_wood = (surface_type_index == 60 || surface_type_index == 15 ||
                          low.find("fence") != std::string::npos || low.find("wood") != std::string::npos ||
                          low.find("flyer") != std::string::npos || low.find("bench") != std::string::npos ||
                          low.find("crate") != std::string::npos || low.find("table") != std::string::npos ||
                          low.find("picnic") != std::string::npos || low.find("outhouse") != std::string::npos ||
                          low.find("log") != std::string::npos);
    const bool is_dirt = (low.find("hay") != std::string::npos || low.find("pot") != std::string::npos ||
                          low.find("planter") != std::string::npos || low.find("sand") != std::string::npos ||
                          low.find("rock") != std::string::npos || low.find("stone") != std::string::npos);

    if (is_water_barrel) {
      primary = pick_existing({"bi_water", "bi_plastic_barrier", "bi_plastic", "bi_dust_small"});
      secondary = pick_existing({"bi_plastic_barrier", "bi_plastic"});
    } else if (is_bin) {
      primary = pick_existing({"bi_litter", "bi_plastic", "bi_dust_medium"});
      secondary = pick_existing({"bi_dust_small"});
    } else if (is_foliage) {
      primary = pick_existing({"bi_foliage_small", "bi_dirt_small", "bi_dust_small"});
      secondary = pick_existing({"bi_dirt_small", "bi_dust_small"});
    } else if (is_glass) {
      primary = pick_existing({high_speed ? "bi_glass_medium" : "bi_glass_small", "bi_glass_small", "bi_sparks_small"});
      secondary = pick_existing({"bi_sparks_small", "bi_dust_small"});
    } else if (is_plastic_barrier) {
      primary = pick_existing({"bi_plastic_barrier", "bi_plastic", "bi_dust_medium"});
      secondary = pick_existing({"bi_dust_small"});
    } else if (is_plastic) {
      primary = pick_existing({"bi_plastic", "bi_plastic_barrier", "bi_dust_small"});
      secondary = pick_existing({"bi_dust_small"});
    } else if (is_metal) {
      primary = pick_existing({high_speed ? "bi_sparks_medium" : "bi_sparks_small", "bi_sparks_medium", "bi_sparks_small"});
      secondary = pick_existing({high_speed ? "bi_dust_medium" : "bi_dust_small", "bi_dust_small"});
    } else if (is_wood) {
      primary = pick_existing({"bi_wood", "bi_wooddust", "bi_dust_small"});
      secondary = pick_existing({"bi_wooddust", "bi_dust_small"});
    } else if (is_dirt) {
      primary = pick_existing({high_speed ? "bi_dirt_medium" : "bi_dirt_small", "bi_dirt_small", "bi_dust_medium"});
      secondary = pick_existing({"bi_dust_small"});
    } else {
      primary = pick_existing({high_speed ? "bi_dust_medium" : "bi_dust_small", "bi_dust_small"});
    }
  } else {
    // Pair SmashableEffects.xml wood hits with bi_wooddust, else bi_dust_small.
    const std::string pl = to_lower(primary);
    if (pl.find("wood") != std::string::npos && pl != "bi_wooddust") {
      secondary = pick_existing({"bi_wooddust", "bi_dust_small"});
    } else if (pl.find("water") == std::string::npos) {
      secondary = pick_existing({"bi_dust_small"});
    }
  }

  auto burst_count_for = [&](const std::string& eff_name, int fallback_n) -> int {
    int base = fallback_n;
    if (const auto* def = lib_->find_effect(eff_name)) {
      if (def->quantity > 0.5f) base = int(std::lround(def->quantity));
      else if (def->budget > 0) base = std::min(def->budget / 2, 24);
    }
    return std::clamp(int(std::lround(float(base) * speed_scale)), 6, 32);
  };

  const std::array<float, 3> up_dir = vec_norm({impulse_vel[0] * 0.35f, 1.0f, impulse_vel[2] * 0.35f});
  const float smash_gy = pos[1] - 0.45f;
  if (!primary.empty()) {
    spawn_burst(primary, pos, up_dir, impulse_vel, burst_count_for(primary, 16), 0.85f * speed_scale, smash_gy);
  }
  if (!secondary.empty() && secondary != primary) {
    spawn_burst(secondary, pos, up_dir, impulse_vel, std::max(4, burst_count_for(secondary, 8) / 2),
                0.65f * speed_scale, smash_gy);
  }
}

void ParticleSystem::spawn_firework_rocket(const std::array<float, 3>& pos, const std::array<float, 3>& vel,
                                           float fuse_s, int color_variant) {
  if (rockets_.size() >= 48) return;
  FireworkRocket r;
  r.pos = pos;
  r.vel = vel;
  r.age = 0.0f;
  r.fuse = std::clamp(fuse_s, 0.25f, 3.0f);
  r.color_variant = (color_variant >= 0) ? (color_variant % 4) : int(rand01() * 4.0f) % 4;
  r.trail_acc = 0.0f;
  rockets_.push_back(r);

  // Bright muzzle pop at launch point so rockets visibly lift off the gantry/cannon.
  if (lib_) {
    if (const auto* d = lib_->find_effect("amb_sparkcannon_flare")) {
      spawn_one(*d, pos, vec_norm(vel, {0, 1, 0}), {0, 0, 0}, 1.2f, 0, false, true);
    }
    if (const auto* d = lib_->find_effect("amb_fireworksmoke")) {
      spawn_one(*d, pos, {0, 1, 0}, {0, 0, 0}, 0.8f, 0, false, true);
    }
  }
}

void ParticleSystem::detonate_firework(const FireworkRocket& rocket) {
  ++firework_detonations_;
  const int v = (rocket.color_variant % 4 + 4) % 4;

  // Retail effects.zip firework starburst layers (when loaded).
  if (lib_) {
    static constexpr const char* kGlowNames[4] = {
        "amb_fireworkinitialglowpurple",
        "amb_fireworkinitialglow",
        "amb_fireworkinitialglowgreen",
        "amb_fireworkinitialglowred",
    };
    static constexpr const char* kChildNames[4] = {
        "amb_fireworkchildinitialpurplevar",
        "amb_fireworkchildinitial",
        "amb_fireworkchildinitialgreenvar",
        "amb_fireworkchildinitialredvar",
    };
    static constexpr const char* kTrailNames[4] = {
        "amb_fireworkchildinitialtrailpurplevar",
        "amb_fireworkchildinitialtrail",
        "amb_fireworkchildinitialtrailgreenvar",
        "amb_fireworkchildinitialtrailredvar",
    };
    if (const auto* glow = lib_->find_effect(kGlowNames[v])) {
      spawn_one(*glow, rocket.pos, {0, 1, 0}, {0, 0, 0}, 0.45f, 0, false, true);
    }
    if (const auto* flare = lib_->find_effect("amb_fireworkflare")) {
      spawn_one(*flare, rocket.pos, {0, 1, 0}, {0, 0, 0}, 0.30f, 0, false, true);
    }
    const auto* child_def = lib_->find_effect(kChildNames[v]);
    const auto* trail_def = lib_->find_effect(kTrailNames[v]);
    for (int i = 0; i < 24; ++i) {
      // Uniform sphere Fibonacci-ish jittered radial directions.
      const float z = rand_sym();
      const float r_xy = std::sqrt(std::max(0.0f, 1.0f - z * z));
      const float ang = rand01() * 2.0f * kPi;
      const std::array<float, 3> dir = {r_xy * std::cos(ang), z, r_xy * std::sin(ang)};
      if (child_def) spawn_one(*child_def, rocket.pos, dir, {0, 0, 0}, 0.85f, 0, false, true);
      if (trail_def && (i & 1) == 0) spawn_one(*trail_def, rocket.pos, dir, {0, 0, 0}, 0.75f, 0, false, true);
    }
    if (const auto* glisten = lib_->find_effect("amb_firework_glisten")) {
      for (int i = 0; i < 3; ++i) {
        const std::array<float, 3> p = {rocket.pos[0] + rand_sym() * 4.5f,
                                        rocket.pos[1] + rand_sym() * 4.5f,
                                        rocket.pos[2] + rand_sym() * 4.5f};
        spawn_one(*glisten, p, {0, 1, 0}, {0, 0, 0}, 0.25f, 0, false, true);
      }
    }
    if (const auto* spk = lib_->find_effect("amb_fireworksparklesmall")) {
      for (int i = 0; i < 4; ++i) {
        const std::array<float, 3> dir = vec_norm({rand_sym(), rand_sym(), rand_sym()});
        spawn_one(*spk, rocket.pos, dir, {0, 0, 0}, 0.35f, 0, false, true);
      }
    }
    if (const auto* smoke = lib_->find_effect("amb_fireworksmoke")) {
      for (int i = 0; i < 2; ++i) {
        spawn_one(*smoke, rocket.pos, {0, 1, 0}, {0, 0, 0}, 0.35f, 0, false, true);
      }
    }
  }

  // Layer vibrant, high-chroma Horizon starburst streaks & colored flash core so
  // bursts retain saturated pink/gold/cyan/crimson hues through HDR tonemapping.
  static constexpr std::array<std::array<float, 3>, 4> kBurstCols = {{
      {1.00f, 0.06f, 0.50f},  // Horizon magenta/pink
      {1.00f, 0.74f, 0.04f},  // festival gold
      {0.04f, 0.86f, 1.00f},  // electric cyan
      {1.00f, 0.20f, 0.04f},  // crimson-orange flare
  }};
  static const std::array<ParticleEffectDef, 4> kStarStreaks = []() {
    std::array<ParticleEffectDef, 4> defs{};
    for (size_t i = 0; i < 4; ++i) {
      auto& d = defs[i];
      d.name = "fw_star_streak_" + std::to_string(i);
      d.texture_name = "gr_firework_diff.xds";
      d.budget = 64;
      d.off_axis_var_deg = 8.0f;
      d.off_plane_var_deg = 8.0f;
      d.velocity = 17.5f;
      d.velocity_var = 0.28f;
      d.life = 1.45f;
      d.life_var = 0.25f;
      d.shader_kind = ParticleShaderKind::kDefault;
      d.velocity_quad = true;
      d.dynamic_lighting = false;
      d.size_x = 0.36f;
      d.size_y = 1.65f;
      d.size_var_x = 0.25f;
      d.size_var_y = 0.30f;
      d.max_size_x = 0.42f;
      d.max_size_y = 1.85f;
      d.shrink_for_x = 0.45f;
      d.shrink_for_y = 0.45f;
      d.end_size_x = 0.08f;
      d.end_size_y = 0.20f;
      d.gravity_strength = 135.0f;
      d.friction_strength = 0.55f;
      d.additive = true;
      const auto& c = kBurstCols[i];
      d.rgb_start = {c[0], c[1], c[2], 0.95f};
      d.rgb_mid = {c[0] * 0.92f, c[1] * 0.92f, c[2] * 0.92f, 0.90f};
      d.rgb_end = {c[0] * 0.55f, c[1] * 0.55f, c[2] * 0.55f, 0.0f};
      d.fade_in_to = 0.04f;
      d.fade_out_from = 0.55f;
    }
    return defs;
  }();
  static const std::array<ParticleEffectDef, 4> kFlashCores = []() {
    std::array<ParticleEffectDef, 4> defs{};
    for (size_t i = 0; i < 4; ++i) {
      auto& d = defs[i];
      d.name = "fw_flash_core_" + std::to_string(i);
      d.budget = 16;
      d.velocity = 0.4f;
      d.velocity_var = 0.2f;
      d.life = 0.22f;
      d.life_var = 0.12f;
      d.shader_kind = ParticleShaderKind::kSoft;
      d.dynamic_lighting = false;
      d.size_x = 0.9f;
      d.size_y = 0.9f;
      d.grow_for_x = 0.25f;
      d.grow_for_y = 0.25f;
      d.max_size_x = 3.0f;
      d.max_size_y = 3.0f;
      d.shrink_for_x = 0.6f;
      d.shrink_for_y = 0.6f;
      d.end_size_x = 0.6f;
      d.end_size_y = 0.6f;
      d.additive = true;
      const auto& c = kBurstCols[i];
      d.rgb_start = {std::min(1.0f, c[0] * 0.85f + 0.15f), std::min(1.0f, c[1] * 0.85f + 0.15f),
                     std::min(1.0f, c[2] * 0.85f + 0.15f), 0.78f};
      d.rgb_mid = {c[0] * 0.80f, c[1] * 0.80f, c[2] * 0.80f, 0.52f};
      d.rgb_end = {c[0] * 0.45f, c[1] * 0.45f, c[2] * 0.45f, 0.0f};
      d.fade_in_to = 0.08f;
      d.fade_out_from = 0.30f;
    }
    return defs;
  }();

  spawn_one(kFlashCores[size_t(v)], rocket.pos, {0, 1, 0}, {0, 0, 0}, 0.55f, 0, false, true);
  const auto& streak = kStarStreaks[size_t(v)];
  for (int i = 0; i < 32; ++i) {
    const float z = rand_sym();
    const float r_xy = std::sqrt(std::max(0.0f, 1.0f - z * z));
    const float ang = rand01() * 2.0f * kPi;
    const std::array<float, 3> dir = {r_xy * std::cos(ang), z, r_xy * std::sin(ang)};
    spawn_one(streak, rocket.pos, dir, {0, 0, 0}, 0.72f, 0, false, true);
  }
}

void ParticleSystem::spawn_confetti_cannon(const std::array<float, 3>& pos, const std::array<float, 3>& dir,
                                           float intensity) {
  const auto ndir = vec_norm(dir, {0.0f, 1.0f, 0.0f});
  const float sc = std::clamp(intensity, 0.25f, 2.0f);
  bool spawned_retail = false;
  if (lib_) {
    if (const auto* d = lib_->find_effect("amb_confetti_canon_burst")) {
      const int n = std::clamp(int(std::lround(18.0f * sc)), 6, 36);
      for (int i = 0; i < n; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc, 0, false, true);
      spawned_retail = true;
    }
    if (const auto* d = lib_->find_effect("amb_confetti_canon")) {
      const int n = std::clamp(int(std::lround(14.0f * sc)), 6, 28);
      for (int i = 0; i < n; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc, 0, false, true);
      spawned_retail = true;
    }
    if (const auto* d = lib_->find_effect("amb_confetti_canon_burst_flare")) {
      for (int i = 0; i < 3; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc, 0, false, true);
    }
    if (const auto* d = lib_->find_effect("amb_confetti_smoke")) {
      for (int i = 0; i < 4; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc * 0.75f, 0, false, true);
    }
  }
  if (!spawned_retail) {
    static const std::array<ParticleEffectDef, 3> kConfettiFallback = []() {
      std::array<ParticleEffectDef, 3> defs{};
      const std::array<std::array<float, 3>, 3> cols = {{{1.0f, 0.16f, 0.56f}, {1.0f, 0.85f, 0.15f}, {0.20f, 0.88f, 1.0f}}};
      for (size_t i = 0; i < 3; ++i) {
        auto& d = defs[i];
        d.name = "confetti_fallback_" + std::to_string(i);
        d.budget = 64;
        d.off_axis_var_deg = 32.0f;
        d.off_plane_var_deg = 32.0f;
        d.velocity = 13.5f;
        d.velocity_var = 0.35f;
        d.life = 2.6f;
        d.life_var = 0.35f;
        d.size_x = 0.18f;
        d.size_y = 0.11f;
        d.max_size_x = 0.20f;
        d.max_size_y = 0.12f;
        d.spin_time = 0.45f;
        d.spin_time_var = 0.45f;
        d.spin_alternate = true;
        d.gravity_strength = 95.0f;
        d.friction_strength = 0.9f;
        d.additive = false;
        d.dynamic_lighting = false;
        d.rgb_start = {cols[i][0], cols[i][1], cols[i][2], 0.96f};
        d.rgb_mid = {cols[i][0], cols[i][1], cols[i][2], 0.92f};
        d.rgb_end = {cols[i][0], cols[i][1], cols[i][2], 0.0f};
        d.fade_in_to = 0.04f;
        d.fade_out_from = 0.78f;
      }
      return defs;
    }();
    for (int i = 0; i < 18; ++i) {
      spawn_one(kConfettiFallback[size_t(i % 3)], pos, ndir, {0, 0, 0}, sc, 0, false, true);
    }
  }
}

void ParticleSystem::spawn_spark_cannon(const std::array<float, 3>& pos, const std::array<float, 3>& dir,
                                        float intensity) {
  const auto ndir = vec_norm(dir, {0.0f, 1.0f, 0.0f});
  const float sc = std::clamp(intensity, 0.25f, 2.0f);
  bool spawned_retail = false;
  if (lib_) {
    if (const auto* d = lib_->find_effect("amb_sparkcannon_sparks")) {
      const int n = std::clamp(int(std::lround(18.0f * sc)), 6, 36);
      for (int i = 0; i < n; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc * 1.25f, 0, false, true);
      spawned_retail = true;
    }
    if (const auto* d = lib_->find_effect("amb_sparkcannon_flare")) {
      for (int i = 0; i < 4; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc * 1.2f, 0, false, true);
      spawned_retail = true;
    }
    if (const auto* d = lib_->find_effect("amb_sparkcannon_smoke")) {
      for (int i = 0; i < 4; ++i) spawn_one(*d, pos, ndir, {0, 0, 0}, sc * 0.75f, 0, false, true);
    }
  }
  if (!spawned_retail) {
    static const ParticleEffectDef kSparkJetFallback = []() {
      ParticleEffectDef d;
      d.name = "spark_cannon_fallback";
      d.budget = 64;
      d.off_axis_var_deg = 16.0f;
      d.off_plane_var_deg = 16.0f;
      d.velocity = 14.0f;
      d.velocity_var = 0.30f;
      d.life = 0.85f;
      d.life_var = 0.25f;
      d.velocity_quad = true;
      d.dynamic_lighting = false;
      d.size_x = 0.16f;
      d.size_y = 0.85f;
      d.max_size_x = 0.18f;
      d.max_size_y = 0.95f;
      d.gravity_strength = 210.0f;
      d.friction_strength = 0.35f;
      d.additive = true;
      d.rgb_start = {1.0f, 0.96f, 0.82f, 1.0f};
      d.rgb_mid = {1.0f, 0.72f, 0.22f, 0.92f};
      d.rgb_end = {1.0f, 0.35f, 0.08f, 0.0f};
      d.fade_in_to = 0.04f;
      d.fade_out_from = 0.55f;
      return d;
    }();
    for (int i = 0; i < 20; ++i) {
      spawn_one(kSparkJetFallback, pos, ndir, {0, 0, 0}, sc * 1.2f, 0, false, true);
    }
  }
}

void ParticleSystem::trigger_speed_camera_flash(const std::array<float, 3>& pos) {
  std::array<float, 3> flash_pos = {pos[0], pos[1] + 2.8f, pos[2]};
  if (lib_) {
    float best_d2 = 40.0f * 40.0f;
    for (const auto& em : lib_->world_emitters()) {
      if (to_lower(em.effect) != "amb_camera_flash") continue;
      const float dx = em.pos[0] - pos[0];
      const float dz = em.pos[2] - pos[2];
      const float d2 = dx * dx + dz * dz;
      if (d2 < best_d2) {
        best_d2 = d2;
        flash_pos = em.pos;
      }
    }
    if (const auto* d = lib_->find_effect("amb_camera_flash")) {
      for (int i = 0; i < 4; ++i) {
        spawn_one(*d, flash_pos, {0, 1, 0}, {0, 0, 0}, 1.5f, 0, false, true);
      }
      return;
    }
  }
  static const ParticleEffectDef kCameraFlashFallback = []() {
    ParticleEffectDef d;
    d.name = "speed_camera_flash";
    d.budget = 8;
    d.velocity = 0.2f;
    d.life = 0.22f;
    d.life_var = 0.1f;
    d.shader_kind = ParticleShaderKind::kSoft;
    d.dynamic_lighting = false;
    d.size_x = 1.6f;
    d.size_y = 1.6f;
    d.grow_for_x = 0.2f;
    d.grow_for_y = 0.2f;
    d.max_size_x = 4.2f;
    d.max_size_y = 4.2f;
    d.shrink_for_x = 0.65f;
    d.shrink_for_y = 0.65f;
    d.end_size_x = 0.5f;
    d.end_size_y = 0.5f;
    d.additive = true;
    d.rgb_start = {1.0f, 0.99f, 0.95f, 1.0f};
    d.rgb_mid = {0.95f, 0.97f, 1.0f, 0.85f};
    d.rgb_end = {0.85f, 0.92f, 1.0f, 0.0f};
    d.fade_in_to = 0.06f;
    d.fade_out_from = 0.28f;
    return d;
  }();
  spawn_one(kCameraFlashFallback, flash_pos, {0, 1, 0}, {0, 0, 0}, 1.5f, 0, false, true);
}

void ParticleSystem::emit_engine_damage_smoke(const std::array<float, 3>& hood_pos, const std::array<float, 3>& car_vel,
                                              float damage_01, float dt) {
  if (!lib_ || dt <= 0.0f || damage_01 <= 0.55f) return;
  const float inten = std::clamp((damage_01 - 0.55f) / 0.45f, 0.0f, 1.0f);
  const std::string_view eff = lib_->find_effect("enginesmoke") ? std::string_view("enginesmoke")
                                                                : std::string_view("smokecollision");
  emit_continuous(eff, hood_pos, {0.0f, 1.0f, 0.0f}, car_vel, dt, 0.45f + 0.85f * inten, 0x3F0001ull);
}

uint32_t ParticleSystem::consume_firework_detonations() {
  const uint32_t n = firework_detonations_;
  firework_detonations_ = 0;
  return n;
}

void ParticleSystem::update_world_emitters(const std::array<float, 3>& focus_pos, float tod_hour, float dt) {
  if (!lib_ || dt <= 0.0f) return;
  if (lib_->world_emitters().size() != prepared_emitter_count_ || lib_->effects().size() != prepared_effect_count_) {
    rebuild_prepared_emitters();
  }
  constexpr float kMaxDist = 180.0f;
  constexpr float kMaxDist2 = kMaxDist * kMaxDist;
  constexpr float kTriggerSpawnMaxDist = 220.0f;
  constexpr float kTriggerSpawnMaxDist2 = kTriggerSpawnMaxDist * kTriggerSpawnMaxDist;
  constexpr float kFireworkMaxDist = 1500.0f;
  constexpr float kFireworkMaxDist2 = kFireworkMaxDist * kFireworkMaxDist;

  // Advance TriggerZone cooldown timers.
  for (auto it = trigger_cooldowns_.begin(); it != trigger_cooldowns_.end();) {
    it->second -= dt;
    if (it->second <= 0.0f) it = trigger_cooldowns_.erase(it);
    else ++it;
  }

  auto offset_in_volume = [&](const PreparedEmitter& pe, const std::array<float, 3>& base) {
    std::array<float, 3> spawn_p = base;
    if (pe.volume == WorldEmitterVolume::kBox) {
      spawn_p[0] += rand_sym() * pe.width * 0.5f;
      spawn_p[1] += rand_sym() * pe.height * 0.5f;
      spawn_p[2] += rand_sym() * pe.length * 0.5f;
    } else if (pe.volume == WorldEmitterVolume::kPlane) {
      spawn_p[0] += rand_sym() * pe.width * 0.5f;
      spawn_p[2] += rand_sym() * pe.length * 0.5f;
    } else if (pe.volume == WorldEmitterVolume::kSphere && pe.radius > 0.1f && pe.radius < 25.0f) {
      spawn_p[0] += rand_sym() * pe.radius * 0.5f;
      spawn_p[1] += rand_sym() * pe.radius * 0.35f;
      spawn_p[2] += rand_sym() * pe.radius * 0.5f;
    }
    return spawn_p;
  };

  for (uint32_t pe_idx : trigger_zone_emitters_) {
    const auto& pe = prepared_emitters_[pe_idx];
    const float dx = pe.pos[0] - focus_pos[0];
    const float dz = pe.pos[2] - focus_pos[2];
    const float d2 = dx * dx + dz * dz;
    if (d2 > pe.trig_r2) continue;

    // Skip linked spawn points far from the camera even inside wide regional trigger zones
    // (aerial fireworks use 1500 m skyline cull radius).
    const float sdx = pe.spawn_pos[0] - focus_pos[0];
    const float sdz = pe.spawn_pos[2] - focus_pos[2];
    const float sd2 = sdx * sdx + sdz * sdz;
    const float max_sd = pe.is_firework ? kFireworkMaxDist : kTriggerSpawnMaxDist;
    const float max_sd2 = pe.is_firework ? kFireworkMaxDist2 : kTriggerSpawnMaxDist2;
    if (sd2 > max_sd2) continue;

    const float dist_fade = 1.0f - std::clamp(std::sqrt(sd2) / max_sd, 0.0f, 1.0f);
    const float scale = std::clamp(0.35f + 0.65f * dist_fade, 0.25f, 1.0f);
    const bool is_point = (pe.volume == WorldEmitterVolume::kSuperspray);

    bool has_oneshot = false;
    for (size_t k = 0; k < pe.effects.size(); ++k) {
      const auto* def = pe.effects[k];
      if (!def || !def->active_at_hour(tod_hour)) continue;
      if (def->emit_infinite) {
        const auto sp = offset_in_volume(pe, pe.spawn_pos);
        const uint64_t key = 0x200000ull + (uint64_t(pe.index) << 4) + uint64_t(k);
        emit_world_continuous(*def, sp, pe.spawn_dir, dt, scale, key, is_point);
      } else {
        has_oneshot = true;
      }
    }
    if (has_oneshot && trigger_cooldowns_.find(pe.index) == trigger_cooldowns_.end()) {
      trigger_cooldowns_[pe.index] = pe.retrigger_delay;
      for (const auto* def : pe.effects) {
        if (!def || def->emit_infinite || !def->active_at_hour(tod_hour)) continue;
        const float emit_dur = (def->emit_end > def->emit_start) ? std::clamp(def->emit_end - def->emit_start, 0.1f, 3.0f) : 0.4f;
        const int burst_n = std::clamp(int(std::lround(std::max(4.0f, def->quantity * emit_dur))), 4, 14);
        for (int b = 0; b < burst_n; ++b) {
          spawn_one(*def, offset_in_volume(pe, pe.spawn_pos), pe.spawn_dir, {0, 0, 0}, 0.9f * scale, 0, true);
        }
      }
    }
  }

  // Aerial firework world emitters (1500 m skyline cull radius).
  for (uint32_t pe_idx : firework_emitters_) {
    const auto& pe = prepared_emitters_[pe_idx];
    const float dx = pe.pos[0] - focus_pos[0];
    const float dz = pe.pos[2] - focus_pos[2];
    const float d2 = dx * dx + dz * dz;
    if (d2 > kFireworkMaxDist2) continue;
    const float dist_fade = 1.0f - std::clamp(std::sqrt(d2) / kFireworkMaxDist, 0.0f, 1.0f);
    const float scale = std::clamp(0.45f + 0.55f * dist_fade, 0.35f, 1.0f);
    const bool is_point = (pe.volume == WorldEmitterVolume::kSuperspray);
    for (size_t k = 0; k < pe.effects.size(); ++k) {
      const auto* def = pe.effects[k];
      if (!def || !def->active_at_hour(tod_hour)) continue;
      const auto spawn_p = offset_in_volume(pe, pe.pos);
      const uint64_t key = 0x180000ull + (uint64_t(pe.index) << 4) + uint64_t(k);
      emit_world_continuous(*def, spawn_p, pe.spawn_dir, dt, scale, key, is_point);
    }
  }

  // Ambient free-roam night Horizon Festival skyline fireworks (visible up to 1500 m).
  const bool is_night = (tod_hour >= 20.0f || tod_hour < 5.5f);
  if (is_night && !lib_->is_rally_world()) {
    constexpr std::array<float, 3> kFestOrigin = {-1410.0f, 32.0f, -310.0f};
    const float fdx = kFestOrigin[0] - focus_pos[0];
    const float fdz = kFestOrigin[2] - focus_pos[2];
    if (fdx * fdx + fdz * fdz <= kFireworkMaxDist2) {
      festival_firework_timer_ -= dt;
      if (festival_firework_timer_ <= 0.0f) {
        festival_firework_timer_ = 3.5f + rand01() * 3.5f;
        const std::array<float, 3> launch_pos = {
            kFestOrigin[0] + rand_sym() * 75.0f,
            kFestOrigin[1],
            kFestOrigin[2] + rand_sym() * 75.0f,
        };
        const std::array<float, 3> launch_vel = {
            rand_sym() * 4.5f,
            42.0f + rand01() * 14.0f,
            rand_sym() * 4.5f,
        };
        const float fuse_s = 1.4f + rand01() * 0.55f;
        spawn_firework_rocket(launch_pos, launch_vel, fuse_s, -1);
      }
    }
  }

  const int32_t min_cx = int32_t(std::floor((focus_pos[0] - kMaxDist) / kEmitterCellSize));
  const int32_t max_cx = int32_t(std::floor((focus_pos[0] + kMaxDist) / kEmitterCellSize));
  const int32_t min_cz = int32_t(std::floor((focus_pos[2] - kMaxDist) / kEmitterCellSize));
  const int32_t max_cz = int32_t(std::floor((focus_pos[2] + kMaxDist) / kEmitterCellSize));

  for (int32_t cz = min_cz; cz <= max_cz; ++cz) {
    for (int32_t cx = min_cx; cx <= max_cx; ++cx) {
      const auto git = emitter_grid_.find(emitter_cell_key(cx, cz));
      if (git == emitter_grid_.end()) continue;
      for (uint32_t pe_idx : git->second) {
        const auto& pe = prepared_emitters_[pe_idx];
        const float dx = pe.pos[0] - focus_pos[0];
        const float dz = pe.pos[2] - focus_pos[2];
        const float d2 = dx * dx + dz * dz;
        if (d2 > kMaxDist2) continue;

        const float dist_fade = 1.0f - std::clamp(std::sqrt(d2) / kMaxDist, 0.0f, 1.0f);
        const float scale = std::clamp(0.35f + 0.65f * dist_fade, 0.25f, 1.0f);
        const bool is_point = (pe.volume == WorldEmitterVolume::kSuperspray);

        for (size_t k = 0; k < pe.effects.size(); ++k) {
          const auto* def = pe.effects[k];
          if (!def || !def->active_at_hour(tod_hour)) continue;
          const auto spawn_p = offset_in_volume(pe, pe.pos);
          const uint64_t key = 0x100000ull + (uint64_t(pe.index) << 4) + uint64_t(k);
          emit_world_continuous(*def, spawn_p, pe.spawn_dir, dt, scale, key, is_point);
        }
      }
    }
  }
}

void ParticleSystem::step(float dt, const std::array<float, 3>& wind_dir, float wind_speed) {
  if (dt <= 0.0f) return;
  const float step_dt = std::min(dt, 0.1f);

  // Step active firework rockets: emit sparkling ascent trail and detonate at fuse.
  if (!rockets_.empty()) {
    static const ParticleEffectDef kRocketTrailFallback = []() {
      ParticleEffectDef d;
      d.name = "fw_rocket_trail";
      d.budget = 64;
      d.off_axis_var_deg = 12.0f;
      d.off_plane_var_deg = 12.0f;
      d.velocity = 1.4f;
      d.velocity_var = 0.35f;
      d.life = 0.42f;
      d.life_var = 0.25f;
      d.velocity_quad = true;
      d.dynamic_lighting = false;
      d.size_x = 0.24f;
      d.size_y = 0.95f;
      d.max_size_x = 0.28f;
      d.max_size_y = 1.05f;
      d.shrink_for_x = 0.5f;
      d.shrink_for_y = 0.5f;
      d.end_size_x = 0.06f;
      d.end_size_y = 0.15f;
      d.gravity_strength = 60.0f;
      d.additive = true;
      d.rgb_start = {1.0f, 0.96f, 0.80f, 1.0f};
      d.rgb_mid = {1.0f, 0.72f, 0.24f, 0.85f};
      d.rgb_end = {1.0f, 0.40f, 0.10f, 0.0f};
      d.fade_in_to = 0.05f;
      d.fade_out_from = 0.45f;
      return d;
    }();
    const ParticleEffectDef* retail_trail = lib_ ? lib_->find_effect("amb_fireworktrail") : nullptr;
    const ParticleEffectDef* retail_sparkle = lib_ ? lib_->find_effect("amb_fireworktrail_sparkle") : nullptr;
    const ParticleEffectDef* retail_smoke = lib_ ? lib_->find_effect("amb_fireworktrailsmoke") : nullptr;

    size_t r_write = 0;
    for (size_t i = 0; i < rockets_.size(); ++i) {
      FireworkRocket r = rockets_[i];
      r.age += step_dt;
      r.vel[1] -= 4.2f * step_dt;
      r.pos[0] += r.vel[0] * step_dt;
      r.pos[1] += r.vel[1] * step_dt;
      r.pos[2] += r.vel[2] * step_dt;

      r.trail_acc += step_dt * 42.0f;
      const int n_trail = std::min(int(r.trail_acc), 4);
      r.trail_acc -= float(n_trail);
      const auto back_dir = vec_norm({-r.vel[0], -r.vel[1], -r.vel[2]}, {0.0f, -1.0f, 0.0f});
      for (int t = 0; t < n_trail; ++t) {
        spawn_one(retail_trail ? *retail_trail : kRocketTrailFallback, r.pos, back_dir, {0, 0, 0}, 1.25f, 0, false,
                  true);
        if (retail_sparkle && (t & 1) == 0) {
          spawn_one(*retail_sparkle, r.pos, back_dir, {0, 0, 0}, 1.15f, 0, false, true);
        }
        if (retail_smoke && t == 0) {
          spawn_one(*retail_smoke, r.pos, back_dir, {0, 0, 0}, 0.55f, 0, false, true);
        }
      }

      if (r.age >= r.fuse) {
        detonate_firework(r);
      } else {
        rockets_[r_write++] = r;
      }
    }
    rockets_.resize(r_write);
  }

  child_spawns_scratch_.clear();
  size_t write = 0;
  for (size_t i = 0; i < particles_.size(); ++i) {
    LiveParticle& p = particles_[i];
    p.age += step_dt;
    if (!p.def || p.age >= p.life) {
      if (p.def && !p.def->child_spawn.empty() && p.child_depth < 2 && child_spawns_scratch_.size() < 24) {
        child_spawns_scratch_.push_back(
            {p.def->child_spawn, p.pos, p.vel, uint8_t(p.child_depth + 1), p.world_ambient, p.high_priority});
      }
      continue;
    }

    // Gravity scale: positive XML values (60..300) represent downward gravity (~2..10 m/s^2);
    // negative XML values represent gentle upward smoke buoyancy (clamped so smoke plumes never
    // accelerate upward like a vertical rocket column).
    const float g_xml = p.def->gravity_strength;
    float accel_y = 0.0f;
    if (g_xml >= 0.0f) {
      accel_y = -g_xml * (9.81f / 300.0f);
    } else if (g_xml >= -5.0f) {
      accel_y = std::min(-g_xml * 0.40f, 2.0f);
    } else {
      accel_y = std::min(-g_xml * (9.81f / 300.0f), 2.2f);
    }
    if (p.def->gravity_decay > 1e-4f) {
      accel_y *= std::exp(-p.def->gravity_decay * p.age);
    }
    p.vel[1] += accel_y * step_dt;
    if (p.world_ambient && g_xml <= 0.0f && p.vel[1] > 3.2f) {
      p.vel[1] = 3.2f;
    }

    // Exponential air friction drag honoring XML velocityKept speed floor when authored.
    if (p.def->friction_strength > 0.001f) {
      const float damp = std::exp(-p.def->friction_strength * 1.4f * step_dt);
      const float spd2 = p.vel[0] * p.vel[0] + p.vel[1] * p.vel[1] + p.vel[2] * p.vel[2];
      if (p.def->has_friction_vel_kept && p.def->friction_vel_kept > 0.0f && spd2 > 1e-6f) {
        const float spd = std::sqrt(spd2);
        const float kept = std::min(spd, p.def->friction_vel_kept);
        const float new_spd = std::max(spd * damp, kept);
        const float ratio = new_spd / spd;
        p.vel[0] *= ratio;
        p.vel[1] *= ratio;
        p.vel[2] *= ratio;
      } else {
        p.vel[0] *= damp;
        p.vel[1] *= damp;
        p.vel[2] *= damp;
      }
    }

    // Gentle wind drift & dispersion on lightweight smoke/dust/leaf particles (low positive gravity).
    if (g_xml <= 80.0f && wind_speed > 0.01f) {
      const float w_inf = (g_xml <= 0.0f) ? (p.world_ambient ? 0.55f : 0.35f) : 0.20f;
      p.vel[0] += wind_dir[0] * wind_speed * w_inf * step_dt;
      p.vel[2] += wind_dir[2] * wind_speed * w_inf * step_dt;
    }

    p.pos[0] += p.vel[0] * step_dt;
    p.pos[1] += p.vel[1] * step_dt;
    p.pos[2] += p.vel[2] * step_dt;
    // Ground bounce with restitution & tangential friction for ballistic sparks/gravel/splinters/glass.
    if (p.has_ground_y && g_xml > 50.0f && p.pos[1] < p.ground_y + 0.02f) {
      p.pos[1] = p.ground_y + 0.02f;
      if (p.vel[1] < 0.0f) {
        const float restitution = (p.def->additive || p.def->velocity_quad) ? 0.43f : 0.37f;
        const float vy_next = -p.vel[1] * restitution;
        p.vel[1] = (vy_next < 0.25f) ? 0.0f : vy_next;
        p.vel[0] *= 0.72f;
        p.vel[2] *= 0.72f;
        p.spin_rate *= 0.65f;
      }
    }
    p.spin += p.spin_rate * step_dt;

    if (write != i) particles_[write] = p;
    ++write;
  }
  particles_.resize(write);
  if (evict_cursor_ >= particles_.size()) evict_cursor_ = 0;
  if (lib_ && !child_spawns_scratch_.empty()) {
    for (const auto& cs : child_spawns_scratch_) {
      const auto* cdef = lib_->find_effect(cs.effect);
      if (!cdef) continue;
      const int n = std::clamp(int(std::lround(std::max(3.0f, cdef->quantity * 0.25f))), 3, 12);
      for (int k = 0; k < n && particles_.size() < kMaxParticles; ++k) {
        spawn_one(*cdef, cs.pos, {0.0f, 1.0f, 0.0f}, cs.vel, 1.0f, cs.depth, cs.world_ambient, cs.high_priority);
      }
    }
  }
}

void ParticleSystem::build_sprites(const std::array<float, 3>& eye_game, std::vector<ParticleSprite>& alpha_out,
                                   std::vector<ParticleSprite>& additive_out) const {
  alpha_out.clear();
  additive_out.clear();
  if (particles_.empty()) return;

  alpha_sorted_scratch_.clear();
  alpha_sorted_scratch_.reserve(particles_.size());

  for (const auto& p : particles_) {
    if (!p.def) continue;
    const auto& d = *p.def;
    const float u = std::clamp(p.age / std::max(p.life, 1e-4f), 0.0f, 1.0f);

    // Evaluate size growth/shrink curve over normalized lifetime [0, 1], honoring grow_from / shrink_to.
    auto eval_size = [](float s0, float smax, float send, float grow_for, float shrink_for, float grow_from,
                        float shrink_to, float t) {
      const float start = (s0 <= 1e-4f && grow_for <= 1e-4f) ? smax : s0;
      const float gf = std::clamp(grow_from, 0.0f, 0.99f);
      const float st = std::clamp(shrink_to, 0.01f, 1.0f);
      float cur = start;
      if (grow_for > 1e-4f) {
        if (t <= gf) {
          cur = start;
        } else if (t < gf + grow_for) {
          cur = start + (smax - start) * ((t - gf) / grow_for);
        } else {
          cur = smax;
        }
      }
      if (shrink_for > 1e-4f) {
        const float shrink_start = st - shrink_for;
        if (t >= st) {
          cur = send;
        } else if (t > shrink_start) {
          const float k = std::clamp((t - shrink_start) / shrink_for, 0.0f, 1.0f);
          cur = cur + (send - cur) * k;
        }
      }
      return std::max(cur, 0.015f);
    };
    float sx = eval_size(d.size_x, d.max_size_x, d.end_size_x, d.grow_for_x, d.shrink_for_x, d.grow_from, d.shrink_to,
                         u) *
               p.size_scale_x;
    float sy = eval_size(d.size_y, d.max_size_y, d.end_size_y, d.grow_for_y, d.shrink_for_y, d.grow_from, d.shrink_to,
                         u) *
               p.size_scale_y;
    float max_scr = std::clamp(d.max_screen_size, 0.06f, 0.85f);

    // Evaluate 3-stop RGBA colour & alpha ramp (RGBStart -> RGBMid -> RGBEnd).
    const float f_in = std::clamp(d.fade_in_to, 0.01f, 0.95f);
    const float f_out = std::clamp(d.fade_out_from, f_in, 0.99f);
    std::array<float, 4> rgba{};
    if (u < f_in) {
      const float k = u / f_in;
      for (int c = 0; c < 4; ++c) rgba[c] = d.rgb_start[c] + (d.rgb_mid[c] - d.rgb_start[c]) * k;
    } else if (u < f_out) {
      rgba = d.rgb_mid;
    } else {
      const float k = (u - f_out) / std::max(1.0f - f_out, 1e-4f);
      for (int c = 0; c < 4; ++c) rgba[c] = d.rgb_mid[c] + (d.rgb_end[c] - d.rgb_mid[c]) * k;
    }
    rgba[3] = std::clamp(rgba[3] * p.alpha_scale, 0.0f, 1.0f);

    // Near-camera fade (XML <NearFade>) prevents oversized dust/smoke sheets clipping the windshield.
    const float dx_cam = p.pos[0] - eye_game[0];
    const float dy_cam = p.pos[1] - eye_game[1];
    const float dz_cam = p.pos[2] - eye_game[2];
    const float cam_dist2 = dx_cam * dx_cam + dy_cam * dy_cam + dz_cam * dz_cam;
    if (d.near_fade > 0.01f) {
      const float cam_dist = std::sqrt(cam_dist2);
      const float nf = std::clamp((cam_dist - d.near_fade * 0.25f) / std::max(d.near_fade * 0.75f, 0.1f), 0.0f, 1.0f);
      rgba[3] *= nf;
    }

    // Constrain world-ambient flare & festival emitters to authentic FH1 billboard scales
    // so ground activation flares and smoke plumes never expand into giant overlapping sheets.
    if (p.world_ambient) {
      const bool is_flare = (d.name.find("flare") != std::string::npos);
      const float max_dim = is_flare ? (d.additive ? 1.55f : 2.10f) : 4.0f;
      sx = std::min(sx, max_dim);
      sy = std::min(sy, max_dim);
      max_scr = std::min(max_scr, is_flare ? 0.28f : 0.40f);
      if (is_flare) {
        rgba[3] *= d.additive ? 0.62f : 0.72f;
      }
    }
    if (rgba[3] <= 0.004f) continue;

    ParticleSprite sp;
    sp.pos = p.pos;
    // Clamp smoke/dust billboard centers above local ground so puffs never bisect the road surface.
    if (p.has_ground_y && !d.additive && d.gravity_strength <= 50.0f) {
      sp.pos[1] = std::max(sp.pos[1], p.ground_y + 0.12f * sy);
    }
    sp.vel = p.vel;
    sp.size_x = sx;
    sp.size_y = sy;
    sp.spin_rad = p.spin;
    const bool is_soft = (d.shader_kind == ParticleShaderKind::kSoft ||
                          d.shader_kind == ParticleShaderKind::kAnimatedSoft ||
                          d.shader_kind == ParticleShaderKind::kAnimatedRowOnlySoft ||
                          d.shader_kind == ParticleShaderKind::kGradientSoft ||
                          p.world_ambient);
    sp.soft_depth_m = is_soft ? 0.55f : 0.0f;
    if (d.additive) {
      // particle.vert skips pow(rgb, 2.2) when is_add is set; convert sRGB-authored
      // additive XML / firework tints to linear so minor channels stay saturated
      // instead of blowing out to white under *2.2 + bloom + filmic tonemapping.
      for (int c = 0; c < 3; ++c) {
        const float v_srgb = std::clamp(rgba[c], 0.0f, 1.0f);
        rgba[c] = (v_srgb <= 0.04045f) ? (v_srgb / 12.92f) : std::pow((v_srgb + 0.055f) / 1.055f, 2.4f);
      }
    }
    sp.rgba = rgba;
    sp.light_influence = d.light_influence;
    sp.headlight_power = d.headlight_power;
    sp.max_screen_size = max_scr;
    sp.frames_x = std::max(1, d.num_frames_x);
    sp.frames_y = std::max(1, d.num_frames_y);
    if (d.shader_kind == ParticleShaderKind::kAnimatedRowOnly ||
        d.shader_kind == ParticleShaderKind::kAnimatedRowOnlyGradient ||
        d.shader_kind == ParticleShaderKind::kAnimatedRowOnlySoft) {
      const int col = int(u * float(sp.frames_x) * std::max(d.anim_rate, 0.5f)) % sp.frames_x;
      sp.frame_index = p.anim_row * sp.frames_x + col;
    } else {
      const int total = sp.frames_x * sp.frames_y;
      sp.frame_index = (total > 1) ? (int(u * float(total) * std::max(d.anim_rate, 0.5f)) % total) : 0;
    }
    sp.texture_slot = p.tex_slot;
    sp.use_gradient = (d.shader_kind == ParticleShaderKind::kGradient ||
                       d.shader_kind == ParticleShaderKind::kGradientSoft ||
                       d.shader_kind == ParticleShaderKind::kAnimatedGradient ||
                       d.shader_kind == ParticleShaderKind::kAnimatedRowOnlyGradient);
    // Only bind Texture2 gradient ramps on actual gradient shaders (many retail firework
    // XMLs carry a stale <Texture2> tag on kDefault/_animated shaders).
    sp.texture2_slot = sp.use_gradient ? p.tex2_slot : 0u;
    sp.gradient_row_v = (float(p.grad_row) + 0.5f) / float(std::max(1, d.num_gradient_rows));
    sp.additive = d.additive;
    sp.velocity_aligned = d.velocity_quad;
    sp.dynamic_lighting = d.dynamic_lighting;
    sp.render_in_mirror = d.render_in_mirror;

    if (sp.additive) {
      additive_out.push_back(sp);
    } else {
      alpha_sorted_scratch_.push_back({cam_dist2, sp});
    }
  }

  std::sort(alpha_sorted_scratch_.begin(), alpha_sorted_scratch_.end(),
            [](const KeyedSprite& a, const KeyedSprite& b) { return a.dist2 > b.dist2; });
  alpha_out.reserve(alpha_sorted_scratch_.size());
  for (auto& ks : alpha_sorted_scratch_) alpha_out.push_back(ks.sprite);
}

// ---------------------------------------------------------------------------
// SkidMarkSystem (CSkidMarks + surfaceTypes.xml <SkidData>)
// ---------------------------------------------------------------------------

SkidMarkSystem::SkidMarkSystem() { ring_.resize(kMaxSegments); }

void SkidMarkSystem::clear() {
  head_ = 0;
  count_ = 0;
  next_seq_ = 1;
  current_time_s_ = 0.0f;
  break_all();
}

void SkidMarkSystem::taper_strip_tail(WheelStrip& st) {
  if (st.active && st.last_seg_index >= 0 && size_t(st.last_seg_index) < ring_.size()) {
    Segment& last = ring_[size_t(st.last_seg_index)];
    if (last.seq == st.last_seg_seq) {
      last.v[2].rgba[3] = 0;
      last.v[3].rgba[3] = 0;
    }
  }
  st.active = false;
  st.last_seg_index = -1;
  st.last_seg_seq = 0;
}

void SkidMarkSystem::break_wheel(size_t wheel_slot) {
  if (wheel_slot < strips_.size()) taper_strip_tail(strips_[wheel_slot]);
}

void SkidMarkSystem::break_vehicle(size_t vehicle_slot) {
  if (vehicle_slot >= kMaxSkidVehicles) return;
  for (size_t w = 0; w < kWheelsPerVehicle; ++w) {
    taper_strip_tail(strips_[wheel_slot_for(vehicle_slot, w)]);
  }
}

void SkidMarkSystem::break_all() {
  for (auto& s : strips_) taper_strip_tail(s);
}

void SkidMarkSystem::truncate_after(float time_s) {
  break_all();
  if (count_ == 0) {
    current_time_s_ = std::min(current_time_s_, time_s);
    return;
  }
  const size_t start = (head_ + kMaxSegments - count_) % kMaxSegments;
  std::vector<Segment> kept;
  kept.reserve(count_);
  for (size_t i = 0; i < count_; ++i) {
    const Segment& seg = ring_[(start + i) % kMaxSegments];
    if (seg.time_s <= time_s) kept.push_back(seg);
  }
  const size_t new_count = std::min(kept.size(), kMaxSegments);
  for (size_t i = 0; i < new_count; ++i) ring_[i] = kept[i];
  count_ = new_count;
  head_ = new_count % kMaxSegments;
  current_time_s_ = std::min(current_time_s_, time_s);
}

float SkidMarkSystem::slip_intensity(float slip_combined, float min_intensity, float wheel_speed_mps) {
  // Map combined normalized slip [0.55, 1.45] -> [0, 1] per SPEC-VFX-AND-PARTICLES.
  const float slip_i = std::clamp((slip_combined - 0.55f) / 0.90f, 0.0f, 1.0f);
  const float min_i = (wheel_speed_mps > 0.6f) ? std::clamp(min_intensity, 0.0f, 1.0f) : 0.0f;
  return std::max(slip_i, min_i);
}

void SkidMarkSystem::update_vehicle_wheel(size_t vehicle_slot, size_t wheel_index, const WheelVfxInput& in,
                                          float time_s) {
  if (vehicle_slot >= kMaxSkidVehicles || wheel_index >= kWheelsPerVehicle) return;
  update_wheel(wheel_slot_for(vehicle_slot, wheel_index), in, time_s);
}

void SkidMarkSystem::update_wheel(size_t wheel_slot, const WheelVfxInput& in, float time_s) {
  if (time_s >= 0.0f) current_time_s_ = time_s;
  if (wheel_slot >= strips_.size()) return;
  auto& st = strips_[wheel_slot];
  if (!in.grounded || in.surface.skid_a == 0) {
    taper_strip_tail(st);
    return;
  }

  const float intensity = slip_intensity(in.slip_combined, in.surface.skid_min_intensity, in.wheel_speed_mps);
  const float alpha_f = (float(in.surface.skid_a) / 255.0f) * intensity;
  if (alpha_f <= 0.015f) {
    taper_strip_tail(st);
    return;
  }

  const int tex_idx = (in.surface.skid_texture_index == 1) ? 1 : 0;
  const auto n = vec_norm(in.surface_normal, {0.0f, 1.0f, 0.0f});
  // Tight 8 mm lift above the road surface (post-blended draw order + depth bias prevents Z-fighting
  // without visibly floating above the asphalt).
  constexpr float kLift = kSkidLiftM;
  const std::array<float, 3> center = {
      in.contact_pos[0] + n[0] * kLift,
      in.contact_pos[1] + n[1] * kLift,
      in.contact_pos[2] + n[2] * kLift,
  };
  // Use authored per-axle tyre width (default safely to 0.25 m if <= 0).
  const float tyre_w = (in.tyre_width_m > 0.01f) ? in.tyre_width_m : 0.25f;
  const float half_w = std::clamp(tyre_w * 0.5f, 0.08f, 0.25f);
  const auto fallback_right = vec_norm(in.wheel_right, {1.0f, 0.0f, 0.0f});
  const std::array<uint8_t, 4> rgba = {
      in.surface.skid_r,
      in.surface.skid_g,
      in.surface.skid_b,
      uint8_t(std::clamp(alpha_f * 255.0f, 0.0f, 255.0f)),
  };
  const std::array<uint8_t, 4> start_rgba = {rgba[0], rgba[1], rgba[2], 0};

  auto reset_strip = [&]() {
    st.active = true;
    st.prev_center = center;
    st.prev_left = {center[0] - fallback_right[0] * half_w, center[1] - fallback_right[1] * half_w,
                    center[2] - fallback_right[2] * half_w};
    st.prev_right = {center[0] + fallback_right[0] * half_w, center[1] + fallback_right[1] * half_w,
                     center[2] + fallback_right[2] * half_w};
    st.prev_normal = n;
    st.prev_right_dir = fallback_right;
    st.prev_half_w = half_w;
    // Ramp smoothly from alpha 0 -> target over the first segment so strips have zero hard start edge.
    st.prev_rgba = start_rgba;
    st.v_coord = 0.0f;
    st.texture_index = tex_idx;
    st.last_seg_index = -1;
    st.last_seg_seq = 0;
  };

  if (!st.active || st.texture_index != tex_idx) {
    taper_strip_tail(st);
    reset_strip();
    return;
  }

  const float dx = center[0] - st.prev_center[0];
  const float dy = center[1] - st.prev_center[1];
  const float dz = center[2] - st.prev_center[2];
  const float dist2 = dx * dx + dy * dy + dz * dz;
  if (dist2 > 16.0f) {
    // Teleport or rewind jump: taper old tail and restart strip cleanly without stretching a giant quad.
    taper_strip_tail(st);
    reset_strip();
    return;
  }
  if (dist2 < 0.0625f) return;  // wait until >= 0.25 m travelled

  // Extrude ribbon perpendicular to actual wheel travel direction projected onto the road plane
  // (prevents drift bowties when wheel_right is angled relative to velocity).
  const float t_dot_n = dx * n[0] + dy * n[1] + dz * n[2];
  const std::array<float, 3> tangent = {dx - n[0] * t_dot_n, dy - n[1] * t_dot_n, dz - n[2] * t_dot_n};
  auto right = vec_norm(vec_cross(n, tangent), fallback_right);
  if (st.v_coord > 0.0f) {
    const float align =
        right[0] * st.prev_right_dir[0] + right[1] * st.prev_right_dir[1] + right[2] * st.prev_right_dir[2];
    if (align < -0.5f) {
      // Sharp 180-degree direction reversal (e.g. forward -> reverse): break cleanly instead of folding quad.
      taper_strip_tail(st);
      reset_strip();
      return;
    }
  } else {
    // Align the very first segment's start edge perpendicular to initial travel direction.
    st.prev_left = {st.prev_center[0] - right[0] * st.prev_half_w, st.prev_center[1] - right[1] * st.prev_half_w,
                    st.prev_center[2] - right[2] * st.prev_half_w};
    st.prev_right = {st.prev_center[0] + right[0] * st.prev_half_w, st.prev_center[1] + right[1] * st.prev_half_w,
                     st.prev_center[2] + right[2] * st.prev_half_w};
  }

  const std::array<float, 3> left_p = {center[0] - right[0] * half_w, center[1] - right[1] * half_w,
                                       center[2] - right[2] * half_w};
  const std::array<float, 3> right_p = {center[0] + right[0] * half_w, center[1] + right[1] * half_w,
                                        center[2] + right[2] * half_w};

  const float dist = std::sqrt(dist2);
  const float next_v = st.v_coord + dist * 0.65f;

  Segment seg;
  seg.texture_index = tex_idx;
  seg.seq = next_seq_++;
  seg.time_s = (time_s >= 0.0f) ? time_s : current_time_s_;
  seg.v[0] = {st.prev_left, st.prev_normal, {0.0f, st.v_coord}, st.prev_rgba};
  seg.v[1] = {st.prev_right, st.prev_normal, {1.0f, st.v_coord}, st.prev_rgba};
  seg.v[2] = {right_p, n, {1.0f, next_v}, rgba};
  seg.v[3] = {left_p, n, {0.0f, next_v}, rgba};

  const size_t seg_idx = head_;
  ring_[seg_idx] = seg;
  head_ = (head_ + 1) % kMaxSegments;
  if (count_ < kMaxSegments) ++count_;

  st.prev_center = center;
  st.prev_left = left_p;
  st.prev_right = right_p;
  st.prev_normal = n;
  st.prev_right_dir = right;
  st.prev_half_w = half_w;
  st.prev_rgba = rgba;
  st.v_coord = next_v;
  st.last_seg_index = int(seg_idx);
  st.last_seg_seq = seg.seq;
}

size_t SkidMarkSystem::count_by_texture(int texture_index) const {
  size_t n = 0;
  const size_t start = (head_ + kMaxSegments - count_) % kMaxSegments;
  for (size_t i = 0; i < count_; ++i) {
    const auto& seg = ring_[(start + i) % kMaxSegments];
    if (seg.texture_index == texture_index) ++n;
  }
  return n;
}

void SkidMarkSystem::build_geometry(std::vector<SkidVertex>& asphalt_tris, std::vector<SkidVertex>& rut_tris) const {
  asphalt_tris.clear();
  rut_tris.clear();
  if (count_ == 0) return;

  const size_t start = (head_ + kMaxSegments - count_) % kMaxSegments;
  // Smoothly fade the oldest 15% of segments once the ring approaches capacity.
  const size_t fade_len = (count_ > kMaxSegments / 2) ? (kMaxSegments * 15 / 100) : 0;

  for (size_t i = 0; i < count_; ++i) {
    const auto& seg = ring_[(start + i) % kMaxSegments];
    float tail = 1.0f;
    if (fade_len > 0 && i < fade_len) {
      tail = float(i + 1) / float(fade_len + 1);
    }
    auto apply_tail = [tail](SkidVertex v) {
      if (tail < 0.999f) v.rgba[3] = uint8_t(float(v.rgba[3]) * tail);
      return v;
    };
    const SkidVertex v0 = apply_tail(seg.v[0]);
    const SkidVertex v1 = apply_tail(seg.v[1]);
    const SkidVertex v2 = apply_tail(seg.v[2]);
    const SkidVertex v3 = apply_tail(seg.v[3]);

    auto& dst = (seg.texture_index == 1) ? rut_tris : asphalt_tris;
    dst.push_back(v0);
    dst.push_back(v1);
    dst.push_back(v2);
    dst.push_back(v0);
    dst.push_back(v2);
    dst.push_back(v3);
  }
}

}  // namespace world
