// Title-agnostic Showroom draw tagging, brake/wheel/tyre assembly, and car metadata finalization.
#include "showroom_internal.h"

#include "cars/bake.h"
#include "cars/visual_setup.h"
#include "shift/core/string_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace carview {
namespace {

using shift::core::istarts_with_ascii;

std::array<float, 2> wheel_vertex_x_bounds(const bake::Model& rim) {
  std::array<float, 2> bounds{std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
  for (const auto& part : rim.parts) {
    const int32_t best = best_lod(part, 0);
    if (best < 0) continue;
    const auto& vertices = (best == 0 && !part.lod0_vertices.empty()) ? part.lod0_vertices : part.lod_vertices;
    for (const auto& vertex : vertices) {
      const float x = vertex.position[0];
      if (!std::isfinite(x)) continue;
      bounds[0] = std::min(bounds[0], x);
      bounds[1] = std::max(bounds[1], x);
    }
  }
  return bounds;
}

bool is_wing_linkage_part(const std::string& p) {
  return istarts_with_ascii(p, "winga_arm") || istarts_with_ascii(p, "winga_piston") ||
         istarts_with_ascii(p, "winga_lower") || istarts_with_ascii(p, "winga_suspension");
}

bake::Model fit_unmorphed_tyre_radial(const bake::Model& tyre, const bake::Model* rim, float target_outer) {
  bake::Model out = tyre;
  bool has_morphs = false;
  float r_in = 1e9f, r_out = 0.0f;
  for (const auto& p : out.parts) {
    if (!p.lod0_morphs.empty() || !p.lod_morphs.empty()) has_morphs = true;
    for (const auto* pool : {&p.lod0_vertices, &p.lod_vertices}) {
      for (const auto& v : *pool) {
        const float r = std::hypot(v.position[1], v.position[2]);
        if (r > 0.05f) {
          r_in = std::min(r_in, r);
          r_out = std::max(r_out, r);
        }
      }
    }
  }
  if (has_morphs || !(r_out > r_in + 0.01f)) return out;
  float rim_r = 0.0f;
  if (rim) {
    for (const auto& p : rim->parts) {
      const auto& pool = !p.lod0_vertices.empty() ? p.lod0_vertices : p.lod_vertices;
      for (const auto& v : pool) rim_r = std::max(rim_r, std::hypot(v.position[1], v.position[2]));
    }
  }
  const float new_in = rim_r > 0.10f ? std::max(r_in, rim_r * 0.96f) : r_in;
  const float new_out = std::max(target_outer, new_in + 0.055f);
  const float span = r_out - r_in;
  for (auto& p : out.parts) {
    for (auto* pool : {&p.lod0_vertices, &p.lod_vertices}) {
      for (auto& v : *pool) {
        const float r = std::hypot(v.position[1], v.position[2]);
        if (r <= 1e-4f) continue;
        const float t = std::clamp((r - r_in) / span, 0.0f, 1.0f);
        const float sc = (new_in + t * (new_out - new_in)) / r;
        v.position[1] *= sc;
        v.position[2] *= sc;
      }
    }
  }
  return out;
}

bake::Model morph_wheel_model(const bake::Model& model, const std::array<float, 2>& weights) {
  bake::Model out = model;
  for (auto& p : out.parts) {
    for (int lod = 0; lod < 2; ++lod) {
      auto& pool = lod == 0 ? p.lod0_vertices : p.lod_vertices;
      const auto& targets = lod == 0 ? p.lod0_morphs : p.lod_morphs;
      std::vector<std::array<float, 3>> base(pool.size());
      for (size_t i = 0; i < pool.size(); ++i) base[i] = pool[i].position;
      for (size_t t = 0; t < targets.size() && t < 2; ++t) {
        if (weights[t] == 0.0f || targets[t].size() != pool.size()) continue;
        for (size_t i = 0; i < pool.size(); ++i) {
          for (size_t k = 0; k < 3; ++k) {
            pool[i].position[k] += weights[t] * (targets[t][i][k] - base[i][k]);
          }
        }
      }
    }
    p.lod0_morphs.clear();
    p.lod_morphs.clear();
  }
  return out;
}

void build_wheel_hub_matrix(int corner, float sx, float dx, float cam, const std::array<float, 3>& hub_body,
                            const float body_to_model[16], float out_local[16], float out_model[16]) {
  const bool right = (corner % 2) == 1;
  const float turn = right ? -1.0f : 1.0f;
  identity(out_local);
  out_local[0] = turn * sx;
  out_local[10] = turn;
  out_local[12] = turn * dx;

  float local[16];
  if (cam != 0.0f) {
    float rz[16];
    identity(rz);
    const float cc = std::cos(cam), sc = std::sin(cam);
    rz[0] = cc;
    rz[1] = sc;
    rz[4] = -sc;
    rz[5] = cc;
    multiply(rz, out_local, local);
  } else {
    std::memcpy(local, out_local, sizeof local);
  }
  local[12] += hub_body[0];
  local[13] += hub_body[1];
  local[14] += hub_body[2];
  multiply(body_to_model, local, out_model);
}

void build_brake_hub_matrix(int corner, bool is_rotor, bool mirror_right, float brake_dx, float cal_rad, float cam,
                            const float pose[16], const std::array<float, 3>& hub_body, const float body_to_model[16],
                            float out_local[16], float out_model[16]) {
  const bool right = (corner % 2) == 1;
  const float ca = std::cos(cal_rad), sa = std::sin(cal_rad);
  float rot_x[16];
  identity(rot_x);
  rot_x[5] = ca;
  rot_x[6] = sa;
  rot_x[9] = -sa;
  rot_x[10] = ca;
  if (mirror_right) {
    float flip[16];
    identity(flip);
    flip[0] = right ? -1.0f : 1.0f;
    flip[10] = right ? -1.0f : 1.0f;
    multiply(rot_x, flip, out_local);
  } else {
    float lin_pose[16];
    std::memcpy(lin_pose, pose, sizeof lin_pose);
    lin_pose[13] = lin_pose[14] = 0.0f;
    multiply(rot_x, lin_pose, out_local);
  }
  out_local[12] += brake_dx;
  float local[16];
  if (cam != 0.0f) {
    float rz[16];
    identity(rz);
    const float cc = std::cos(cam), sc = std::sin(cam);
    rz[0] = cc;
    rz[1] = sc;
    rz[4] = -sc;
    rz[5] = cc;
    multiply(rz, out_local, local);
  } else {
    std::memcpy(local, out_local, sizeof local);
  }
  (void)is_rotor;
  local[12] += hub_body[0];
  local[13] += hub_body[1];
  local[14] += hub_body[2];
  multiply(body_to_model, local, out_model);
}

int8_t classify_part_anim_role(const std::string& p, bool active_wing, bool has_winga_main, bool dual_popup,
                               bool has_headlight_anim, bool has_engine_vent_anim, bool& out_has_popup) {
  if (active_wing && p == "winga") return 1;
  if (active_wing && is_wing_linkage_part(p)) return has_winga_main ? 8 : 1;
  if (dual_popup && (p == "headlightlup" || p == "headlightrup")) return 9;
  if (dual_popup && (p == "headlightldown" || p == "headlightrdown")) return 10;
  if (!dual_popup) {
    const bool expl = p == "headlightlup" || p == "headlightrup" || p == "headlightldown" || p == "headlightrdown" ||
                      istarts_with_ascii(p, "headlightcover") || p.find("popup") != std::string::npos ||
                      p.find("retract") != std::string::npos;
    if (expl || (has_headlight_anim && (p == "headlightl" || p == "headlightr"))) {
      out_has_popup = true;
      return 2;
    }
  }
  if (has_engine_vent_anim && p.find("vent") != std::string::npos) return 7;
  if (p.find("hood") != std::string::npos) return 11;
  if (p.find("doorl") != std::string::npos || p.find("door_l") != std::string::npos) return 13;
  if (p.find("doorr") != std::string::npos || p.find("door_r") != std::string::npos) return 14;
  if (p.find("trunk") != std::string::npos || p.find("boot") != std::string::npos ||
      p.find("reardeck") != std::string::npos) {
    return 15;
  }
  return 0;
}

}  // namespace

void Showroom::tag_animated_car_draws(bool has_rear_wing_anim, bool has_headlight_anim, bool has_engine_vent_anim) {
  bool has_wing_linkages = false, has_winga_main = false, has_hl_up = false, has_hl_down = false;
  for (const auto& d : draws_) {
    if (d.wheel >= 0 || d.cockpit_role >= 0) continue;
    if (d.part_name == "winga") has_winga_main = true;
    if (is_wing_linkage_part(d.part_name)) has_wing_linkages = true;
    if (d.part_name == "headlightlup" || d.part_name == "headlightrup") has_hl_up = true;
    if (d.part_name == "headlightldown" || d.part_name == "headlightrdown") has_hl_down = true;
  }
  const bool active_wing = has_rear_wing_anim || has_wing_linkages;
  const bool dual_popup = has_hl_up && has_hl_down;

  for (std::vector<Draw>* list : {&draws_, &far_draws_}) {
    if (list->empty()) continue;
    bool has_popup_pod = false;
    for (auto& d : *list) {
      if (d.wheel >= 0 || d.cockpit_role >= 0) continue;
      const int8_t role = classify_part_anim_role(d.part_name, active_wing, has_winga_main, dual_popup,
                                                  has_headlight_anim, has_engine_vent_anim, has_popup_pod);
      if (role == 0) continue;
      d.anim_part = role;
      if (role == 9) {
        std::memset(d.push.model, 0, sizeof d.push.model);
        d.push.model[15] = 1.0f;
      }
    }
    if (!has_popup_pod && !dual_popup) continue;
    for (auto& d : *list) {
      if (d.wheel >= 0 || d.cockpit_role >= 0 || d.anim_part != 0) continue;
      if (d.part_name != "glasslhl" && d.part_name != "glassrhl") continue;
      d.anim_part = dual_popup ? 9 : 2;
      if (dual_popup) {
        std::memset(d.push.model, 0, sizeof d.push.model);
        d.push.model[15] = 1.0f;
      }
    }
  }
}

void Showroom::assemble_brake_draws(const float pose[16], const std::array<cars::bake::Model, 2>& upg_rotor,
                                    const std::array<bool, 2>& has_upg_rotor,
                                    const std::array<cars::bake::Model, 2>& upg_caliper,
                                    const std::array<bool, 2>& has_upg_caliper) {
  static constexpr bake::Corner kCorners[4] = {bake::Corner::kLF, bake::Corner::kRF, bake::Corner::kLR,
                                               bake::Corner::kRR};
  const bake::CarInfo& info = car_.car;
  const cars::VisualSetup& vis = options_.visual;

  auto emit_brake = [&](const bake::Model& m, int corner, bool is_rotor, bool mirror_right) {
    const int axle = corner < 2 ? 0 : 1;
    const bool right = (corner % 2) == 1;
    const float brake_dx = vis.active ? ((right ? 1.0f : -1.0f) * vis.brake_draw_offset) : 0.0f;
    const float cal_rad = (!is_rotor && mirror_right)
                              ? (right ? -info.caliper_angle[size_t(axle)] : info.caliper_angle[size_t(axle)])
                              : 0.0f;
    float m4[16];
    build_brake_hub_matrix(corner, is_rotor, mirror_right, brake_dx, cal_rad, camber_rad_[corner], pose,
                           info.wheel_centres_body[size_t(corner)], body_to_model_, pending_local_, m4);
    pending_wheel_ = corner;
    pending_spins_ = is_rotor;
    pending_rotor_ = is_rotor;
    std::vector<std::string> parts;
    for (const auto& p : m.parts) parts.push_back(p.name);
    add_model(m, parts, m4, car_, axle);
  };

  for (int c = 0; c < 4; ++c) {
    const size_t axle = c < 2 ? 0u : 1u;
    if (has_upg_rotor[axle]) emit_brake(upg_rotor[axle], c, true, true);
    if (has_upg_caliper[axle] && !upg_caliper[axle].parts.empty()) emit_brake(upg_caliper[axle], c, false, true);
  }
  for (const auto& m : car_.models) {
    if (m.role != Role::kCaliper && m.role != Role::kRotor) continue;
    int corner = -1;
    for (int c = 0; c < 4; ++c) {
      if (m.corner == kCorners[c]) corner = c;
    }
    if (corner < 0) {
      notes_.push_back(m.name + ": no corner");
      continue;
    }
    const size_t axle = corner < 2 ? 0u : 1u;
    if (m.role == Role::kRotor && has_upg_rotor[axle]) continue;
    if (m.role == Role::kCaliper && has_upg_caliper[axle]) continue;
    emit_brake(m, corner, m.role == Role::kRotor, false);
  }
  pending_wheel_ = -1;
  pending_spins_ = false;
  pending_rotor_ = false;
}

void Showroom::assemble_wheel_and_tyre_draws(const std::array<int64_t, 2>& stock_rim_in,
                                             const std::array<int64_t, 2>& stock_width_mm,
                                             const std::array<int64_t, 2>& stock_aspect) {
  const bake::CarInfo& info = car_.car;
  const cars::VisualSetup& vis = options_.visual;
  const bake::Model* rim = nullptr;
  for (const auto& m : wheel_.models) {
    if (m.role == Role::kWheel) rim = &m;
  }
  const bake::Model* tyre = nullptr;
  for (const auto& m : tyre_.models) {
    if (m.role == Role::kTyre) tyre = &m;
  }
  if (info.tyre_media.size() > 5) notes_.push_back("own tyre set " + info.tyre_media + ": sized as the shared tyre");
  bool header_ok = false, extent_ok = false;
  if (rim) {
    const auto& hb = rim->header_bounds;
    auto finite = [](float f) { return std::isfinite(f) && std::fabs(f) < 1e3f; };
    header_ok = rim->header_kind == 3 && finite(hb[1]) && finite(hb[3]) && hb[1] - hb[3] > 0.01f;
    extent_ok = header_ok && finite(hb[0]) && finite(hb[2]) && hb[0] - hb[2] > 0.01f;
  }
  const auto vertex_bounds = rim && !header_ok ? wheel_vertex_x_bounds(*rim) : std::array<float, 2>{0, 0};
  const float vertex_width = vertex_bounds[1] - vertex_bounds[0];
  const bool vertex_bounds_ok = !header_ok && std::isfinite(vertex_width) && vertex_width > 0.01f;

  for (int c = 0; c < 4; ++c) {
    const int axle = c < 2 ? 0 : 1;
    const float inches = info.rim_inches[size_t(axle)] > 0 ? float(info.rim_inches[size_t(axle)]) : 14.0f;
    const float width_m =
        info.tyre_width_mm[size_t(axle)] > 0 ? float(info.tyre_width_mm[size_t(axle)]) / 1000.0f : 0.2f;
    const float outer = cars::compute_tire_outer_radius_m(stock_rim_in[size_t(axle)], stock_width_mm[size_t(axle)],
                                                          stock_aspect[size_t(axle)], info.rim_inches[size_t(axle)],
                                                          info.tyre_width_mm[size_t(axle)]);
    const float w_rim = (inches - 14.0f) / 10.0f;
    const float design_width = rim && header_ok   ? rim->header_bounds[1] - rim->header_bounds[3]
                               : vertex_bounds_ok ? vertex_width
                                                  : 0;
    const float rim_scale = design_width > 0 ? width_m / design_width : 1.0f;
    pending_wheel_ = c;
    pending_spins_ = true;
    pending_rotor_ = false;
    if (rim) {
      float m4[16];
      const float rim_dx =
          vis.active ? std::clamp(axle == 0 ? vis.rim_offset_front : vis.rim_offset_rear, -0.08f, 0.08f) : 0.0f;
      build_wheel_hub_matrix(c, rim_scale, rim_dx, camber_rad_[c], info.wheel_centres_body[size_t(c)], body_to_model_,
                             pending_local_, m4);
      const bake::Model sized = morph_wheel_model(*rim, {w_rim, 0.0f});
      std::vector<std::string> parts;
      for (const auto& p : sized.parts) parts.push_back(p.name);
      add_model(sized, parts, m4, wheel_, axle);
    }
    if (tyre) {
      const float w_outer = (outer - 0.2850f) / 0.1301f;
      const auto& hb = rim ? rim->header_bounds : std::array<float, 4>{};
      const float extent = extent_ok          ? hb[0] - hb[2]
                           : header_ok        ? hb[1] - hb[3]
                           : vertex_bounds_ok ? vertex_width
                                              : width_m;
      const float centre = extent_ok          ? (hb[0] + hb[2]) / 2.0f
                           : header_ok        ? (hb[1] + hb[3]) / 2.0f
                           : vertex_bounds_ok ? 0.5f * (vertex_bounds[0] + vertex_bounds[1])
                                              : 0.0f;
      float m4[16];
      build_wheel_hub_matrix(c, rim_scale * extent, rim_scale * centre, camber_rad_[c],
                             info.wheel_centres_body[size_t(c)], body_to_model_, pending_local_, m4);
      const bake::Model fitted = fit_unmorphed_tyre_radial(*tyre, rim, outer);
      const bake::Model sized = morph_wheel_model(fitted, {w_outer, w_rim});
      std::vector<std::string> parts;
      for (const auto& p : sized.parts) parts.push_back(p.name);
      add_model(sized, parts, m4, tyre_, axle);
    }
  }
  pending_wheel_ = -1;
  pending_spins_ = false;
  pending_rotor_ = false;
  if (!rim) notes_.push_back("no rim model in " + info.wheel_media);
  if (!tyre) notes_.push_back("no tyre model in " + info.tyre_media);
}

void Showroom::finalize_car_draw_metadata() {
  if (!guest_ && car_.car.colours.size() > 1) {
    std::set<std::string> alt_atlases;
    for (const auto& col : car_.car.colours) {
      if (!col.atlas_lod0.empty()) alt_atlases.insert(col.atlas_lod0);
      if (!col.atlas_lod.empty()) alt_atlases.insert(col.atlas_lod);
    }
    for (const auto& member : alt_atlases) (void)texture_index("car:" + member, car_, true);
  }
  has_blur_rim_mesh_ = false;
  for (const auto& d : draws_) {
    if (d.is_blur_rim) {
      has_blur_rim_mesh_ = true;
      break;
    }
  }
  if (has_blur_rim_mesh_) {
    for (std::vector<Draw>* list : {&draws_, &far_draws_}) {
      for (auto& d : *list) {
        if (d.wheel < 0 || !d.spins || d.is_blur_rim || d.is_rotor) continue;
        const auto kl = MaterialClass(uint32_t(d.push.params[0] + 0.5f));
        const int sm = int(d.push.params[2] + 0.5f);
        if ((kl == MaterialClass::kRim && sm != 2 && sm != 3 && sm != 4 && sm != 13 && sm != 14) ||
            kl == MaterialClass::kChrome) {
          d.is_static_spoke = true;
          d.push.params[1] = float(uint32_t(std::lround(d.push.params[1])) | kFlagHasBlurMesh);
        }
      }
    }
  }

  std::array<std::array<double, 3>, 3> glass_sum{}, part_sum{};
  std::array<int, 3> glass_cnt{0, 0, 0}, part_cnt{0, 0, 0};
  for (const auto& d : draws_) {
    if (d.wheel >= 0) continue;
    const uint32_t fl = uint32_t(std::lround(d.push.params[1]));
    const int sm = int(d.push.params[2] + 0.5f);
    if ((fl & kFlagMirror) != 0u) {
      const size_t b = (sm == 10) ? 0u : (sm == 12 ? 2u : 1u);
      for (size_t k = 0; k < 3; ++k) glass_sum[b][k] += double(d.centre[k]);
      ++glass_cnt[b];
    } else if (istarts_with_ascii(d.part_name, "mirrorl")) {
      for (size_t k = 0; k < 3; ++k) part_sum[0][k] += double(d.centre[k]);
      ++part_cnt[0];
    } else if (istarts_with_ascii(d.part_name, "mirrorr")) {
      for (size_t k = 0; k < 3; ++k) part_sum[2][k] += double(d.centre[k]);
      ++part_cnt[2];
    } else if (d.part_name.find("mirrormid") != std::string::npos ||
               d.part_name.find("mirrorcenter") != std::string::npos) {
      for (size_t k = 0; k < 3; ++k) part_sum[1][k] += double(d.centre[k]);
      ++part_cnt[1];
    }
  }
  const float bh_y = have_bounds_ ? (bounds_max_[1] - bounds_min_[1]) : 1.35f;
  const float mid_x = have_bounds_ ? 0.5f * (bounds_min_[0] + bounds_max_[0]) : 0.0f;
  const float mid_z = have_bounds_ ? 0.5f * (bounds_min_[2] + bounds_max_[2]) : 0.0f;
  const float min_y = have_bounds_ ? bounds_min_[1] : 0.0f;
  const std::array<std::array<float, 3>, 3> fallback = {
      std::array<float, 3>{(have_bounds_ ? bounds_min_[0] : -0.92f) - 0.04f, min_y + bh_y * 0.66f, mid_z - 0.12f},
      std::array<float, 3>{mid_x, min_y + bh_y * 0.82f, mid_z + 0.05f},
      std::array<float, 3>{(have_bounds_ ? bounds_max_[0] : 0.92f) + 0.04f, min_y + bh_y * 0.66f, mid_z - 0.12f},
  };
  for (size_t b = 0; b < 3; ++b) {
    if (glass_cnt[b] > 0) {
      for (size_t k = 0; k < 3; ++k) mirror_origins_[b][k] = float(glass_sum[b][k] / double(glass_cnt[b]));
      if (b == 0)
        mirror_origins_[b][0] -= 0.04f, mirror_origins_[b][2] += 0.08f;
      else if (b == 2)
        mirror_origins_[b][0] += 0.04f, mirror_origins_[b][2] += 0.08f;
      else
        mirror_origins_[b][2] += 0.10f;
      mirror_origin_valid_[b] = true;
    } else if (part_cnt[b] > 0) {
      for (size_t k = 0; k < 3; ++k) mirror_origins_[b][k] = float(part_sum[b][k] / double(part_cnt[b]));
      if (b == 0)
        mirror_origins_[b][0] -= 0.05f, mirror_origins_[b][2] += 0.10f;
      else if (b == 2)
        mirror_origins_[b][0] += 0.05f, mirror_origins_[b][2] += 0.10f;
      else
        mirror_origins_[b][2] += 0.10f;
      mirror_origin_valid_[b] = true;
    } else {
      mirror_origins_[b] = fallback[b];
      mirror_origin_valid_[b] = false;
    }
  }

  const auto& colours = car_.car.colours;
  const bake::Colour* col = colours.empty() ? nullptr : &colours[std::min(options_.colour, colours.size() - 1)];
  active_paint_params_ = (col && col->metallic) ? shader_settings_.metallic : shader_settings_.normal;
  if (col) {
    if (const cars::ShaderFinishParams* ov =
            car_shader_overrides_.find_color_override(int(col->sequence), int(options_.colour + 1))) {
      active_paint_params_ = *ov;
    }
  }
  sync_paint_shader_uniforms();
}

}  // namespace carview
