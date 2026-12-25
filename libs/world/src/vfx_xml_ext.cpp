// Retail effects.zip XML extensions: <Wind>, <BubbleMotion>, <Friction startFrom>,
// <SpinAxis type>, <specular_light_influence>, and forceEdgeOnFadeOff.
#include "vfx_xml_ext.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "shift/core/string_utils.h"

namespace world {
namespace {

size_t find_ci_tag(std::string_view xml, std::string_view tag, size_t from) {
  const std::string needle = "<" + shift::core::lower_ascii(tag);
  const std::string hay = shift::core::lower_ascii(xml.substr(from));
  size_t pos = 0;
  while ((pos = hay.find(needle, pos)) != std::string::npos) {
    const size_t after = pos + needle.size();
    if (after >= hay.size() || hay[after] == ' ' || hay[after] == '\t' || hay[after] == '>' || hay[after] == '/') {
      return from + pos;
    }
    pos += 1;
  }
  return std::string_view::npos;
}

std::string_view slice_tag(std::string_view xml, size_t pos) {
  const size_t end = xml.find('>', pos);
  return end == std::string_view::npos ? xml.substr(pos) : xml.substr(pos, end - pos + 1);
}

bool read_attr_str(std::string_view tag, std::string_view key, std::string& out) {
  const std::string low = shift::core::lower_ascii(tag);
  const std::string needle = shift::core::lower_ascii(key) + "=";
  size_t p = low.find(needle);
  if (p == std::string::npos) return false;
  p += needle.size();
  while (p < tag.size() && (tag[p] == ' ' || tag[p] == '\t')) ++p;
  if (p >= tag.size() || (tag[p] != '"' && tag[p] != '\'')) return false;
  const char q = tag[p++];
  const size_t end = tag.find(q, p);
  if (end == std::string_view::npos) return false;
  out.assign(tag.substr(p, end - p));
  return true;
}

bool read_attr_float(std::string_view tag, std::string_view key, float& out) {
  std::string s;
  if (!read_attr_str(tag, key, s) || s.empty()) return false;
  char* ep = nullptr;
  const float v = std::strtof(s.c_str(), &ep);
  if (ep == s.c_str() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

}  // namespace

void parse_particle_effect_xml_ext(std::string_view xml, ParticleEffectDef& out) {
  if (const size_t p = find_ci_tag(xml, "Wind", 0); p != std::string_view::npos) {
    const auto t = slice_tag(xml, p);
    float w = 0.0f;
    if (read_attr_float(t, "strength", w) || read_attr_float(t, "influence", w) || read_attr_float(t, "value", w)) {
      out.ext.wind_influence = std::max(w, 0.0f);
      out.ext.has_wind_override = true;
    }
    float dx = 1.0f, dy = 0.0f, dz = 0.0f;
    const bool has_d = read_attr_float(t, "direction.x", dx) | read_attr_float(t, "direction.y", dy) |
                       read_attr_float(t, "direction.z", dz);
    if (has_d) {
      const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (len > 1e-4f) {
        out.ext.wind_dir[0] = dx / len;
        out.ext.wind_dir[1] = dy / len;
        out.ext.wind_dir[2] = -dz / len;  // File frame -> game frame negates Z.
      }
    }
    read_attr_float(t, "turbulence", out.ext.wind_turbulence);
  }
  if (const size_t p = find_ci_tag(xml, "BubbleMotion", 0); p != std::string_view::npos) {
    const auto t = slice_tag(xml, p);
    read_attr_float(t, "amplitude", out.ext.bubble_amplitude);
    read_attr_float(t, "strength", out.ext.bubble_amplitude);
    read_attr_float(t, "frequency", out.ext.bubble_frequency);
    read_attr_float(t, "speed", out.ext.bubble_frequency);
  }
  if (const size_t p = find_ci_tag(xml, "Friction", 0); p != std::string_view::npos) {
    const auto t = slice_tag(xml, p);
    read_attr_float(t, "startFrom", out.ext.friction_start_from);
  }
  if (const size_t p = find_ci_tag(xml, "SpinAxis", 0); p != std::string_view::npos) {
    const auto t = slice_tag(xml, p);
    std::string st;
    if (read_attr_str(t, "type", st)) {
      const std::string lo = shift::core::lower_ascii(st);
      if (lo == "random" || lo == "world")
        out.ext.spin_axis_mode = 1u;
      else if (lo == "velocity")
        out.ext.spin_axis_mode = 2u;
    }
  }
  if (const size_t p = find_ci_tag(xml, "specular_light_influence", 0); p != std::string_view::npos) {
    const auto t = slice_tag(xml, p);
    out.ext.has_spec_light_influence = true;
    read_attr_float(t, "v.x", out.ext.specular_light_influence);
    read_attr_float(t, "value", out.ext.specular_light_influence);
    read_attr_float(t, "v.y", out.ext.spec_light_power);
    read_attr_float(t, "v.z", out.ext.spec_light_min_dif);
  }
  const bool has_shader_type = (find_ci_tag(xml, "ParticleShaderType", 0) != std::string_view::npos);
  const bool has_density = (find_ci_tag(xml, "Density", 0) != std::string_view::npos);
  if (const size_t p = find_ci_tag(xml, "ParticleType", 0); p != std::string_view::npos) {
    const auto t = slice_tag(xml, p);
    float fe = 0.0f;
    if (read_attr_float(t, "forceEdgeOnFadeOff", fe)) out.ext.force_edge_on_fade_off = (fe > 0.5f);
    float fmv = 0.0f;
    if (read_attr_float(t, "facingMatchesVelocity", fmv)) out.ext.facing_matches_velocity = (fmv > 0.5f);
    std::string mode;
    if (read_attr_str(t, "value", mode)) {
      const std::string lo = shift::core::lower_ascii(mode);
      if (lo == "line") {
        out.ext.is_line_particle = true;
        out.velocity_quad = true;
        out.texture_name.clear();
      } else if (lo == "quad" && !has_shader_type && out.ext.spin_axis_mode == 1u) {
        // FM3 Glass1.xml uses Quad + SpinAxis="Random" for 3D tumbling shards, not velocity streaks.
        out.velocity_quad = false;
      }
    }
    if (const size_t ml = find_ci_tag(xml, "MaxLength", p); ml != std::string_view::npos) {
      read_attr_float(slice_tag(xml, ml), "value", out.ext.line_max_length);
      out.ext.line_max_length = std::max(out.ext.line_max_length, 0.01f);
    }
    const bool has_child_li = (find_ci_tag(xml, "light_influence", p) != std::string_view::npos);
    if (!has_child_li) {
      float scalar_li = 0.0f;
      if (read_attr_float(t, "light_influence", scalar_li)) {
        out.light_influence = {0.0f, 1.0f, 1.0f, std::clamp(scalar_li, 0.0f, 1.0f)};
      } else if (!out.dynamic_lighting || out.ext.is_line_particle) {
        out.light_influence = {0.0f, 0.0f, 0.0f, 0.0f};
      }
    }
  }
  out.ext.has_rgb_mid = (find_ci_tag(xml, "RGBMid", 0) != std::string_view::npos);
  if (!out.ext.has_rgb_mid) {
    // 2-stop color ramp (FM3 DefaultTrack.xml effects omit <RGBMid>): linear lerp RGBStart -> RGBEnd.
    for (int c = 0; c < 4; ++c) out.rgb_mid[c] = 0.5f * (out.rgb_start[c] + out.rgb_end[c]);
    if (find_ci_tag(xml, "FadeInTo", 0) == std::string_view::npos) out.fade_in_to = 0.5f;
    if (find_ci_tag(xml, "FadeOutFrom", 0) == std::string_view::npos) out.fade_out_from = 0.5f;
  }
  if (!has_shader_type && !has_density && !out.ext.has_rgb_mid) {
    out.shader_kind = ParticleShaderKind::kDefault;
  }
}

void eval_retail_flipbook_frame(float age_u, float anim_rate, int frames_x, int frames_y, int anim_row, bool row_only,
                                int& out_frame0, int& out_frame1, float& out_blend) {
  const int fx = std::max(1, frames_x);
  const int fy = std::max(1, frames_y);
  const int row = std::clamp(anim_row, 0, fy - 1);
  const int count = row_only ? fx : (fx * fy);
  if (count <= 1) {
    out_frame0 = row_only ? (row * fx) : 0;
    out_frame1 = out_frame0;
    out_blend = 0.0f;
    return;
  }
  const float u = std::clamp(age_u, 0.0f, 1.0f);
  const float rate = std::max(anim_rate, 0.0f);
  const float span = std::max(rate * float(count) - 1.0f, 0.0f);
  const float frame_f = u * span;
  const int base_i = std::max(0, int(std::floor(frame_f)));
  const float frac = frame_f - float(base_i);
  out_blend = std::clamp(frac * 5.0f - 4.0f, 0.0f, 1.0f);
  int f0 = 0;
  int f1 = 0;
  if (rate <= 1.0f + 1e-4f) {
    f0 = std::min(base_i, count - 1);
    f1 = std::min(f0 + 1, count - 1);
  } else {
    f0 = base_i % count;
    f1 = (f0 + 1) % count;
  }
  out_frame0 = row_only ? (row * fx + f0) : f0;
  out_frame1 = row_only ? (row * fx + f1) : f1;
}

void apply_particle_xml_ext_forces(const ParticleEffectDef& def, float age, float life, float step_dt,
                                   bool /*world_ambient*/, const std::array<float, 3>& /*wind_dir*/,
                                   float /*wind_speed*/, uint32_t seed, std::array<float, 3>& vel) {
  const float u = std::clamp(age / std::max(life, 1e-4f), 0.0f, 1.0f);
  // Quadratic drag modifier: v *= clamp(1 - strength * |v| * dt, 0, 1).
  if (def.friction_strength > 0.001f && u >= def.ext.friction_start_from) {
    const float spd2 = vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2];
    if (spd2 > 1e-6f) {
      const float spd = std::sqrt(spd2);
      const float kept = def.has_friction_vel_kept ? std::max(def.friction_vel_kept, 0.0f) : 0.0f;
      if (spd > kept) {
        const float damp = std::clamp(1.0f - def.friction_strength * spd * step_dt, 0.0f, 1.0f);
        const float ratio = std::max(spd * damp, kept) / spd;
        vel[0] *= ratio;
        vel[1] *= ratio;
        vel[2] *= ratio;
      }
    }
  }
  // Wind modifier: applies only when XML defines <Wind>, using XML direction +
  // perpendicular turbulence scaled by strength * dt^2 (= (strength / 30.0) * dt at retail 30 Hz).
  if (def.ext.has_wind_override && def.ext.wind_influence > 0.001f) {
    const float wx = def.ext.wind_dir[0], wy = def.ext.wind_dir[1], wz = def.ext.wind_dir[2];
    const float ph = float(seed & 0xFFFFu) * 0.00009587f;
    const float turb = def.ext.wind_turbulence * std::sin(ph + age * 1.7f);
    const float px = -wz, pz = wx;
    const float plen = std::sqrt(px * px + pz * pz);
    const float tx = plen > 1e-4f ? (px / plen) * turb : 0.0f;
    const float tz = plen > 1e-4f ? (pz / plen) * turb : 0.0f;
    const float accel = (def.ext.wind_influence / 30.0f) * step_dt;
    vel[0] += (wx + tx) * accel;
    vel[1] += wy * accel;
    vel[2] += (wz + tz) * accel;
  }
  // Bubble motion modifier: bounded zero-mean oscillation perpendicular to motion.
  if (def.ext.bubble_amplitude > 0.001f) {
    const float freq = (def.ext.bubble_frequency > 0.01f) ? def.ext.bubble_frequency : 2.6f;
    const float ph = float(seed & 0xFFFFu) * 0.00009587f;
    const float t = age * freq * 6.2831853f + ph;
    const float amp = std::min(def.ext.bubble_amplitude, 0.65f);
    vel[0] += std::cos(t) * amp * step_dt;
    vel[2] += -std::sin(t * 0.87f + 1.3f) * amp * step_dt;
  }
}

}  // namespace world
