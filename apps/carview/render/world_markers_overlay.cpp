// Retail Sumo_Marker SDF 3D World Event Pin billboard builder (ABI v27+; #386/#393).
#include "render/world_markers_overlay.h"

#include <algorithm>
#include <cmath>

namespace carview {
namespace {

using V3 = std::array<float, 3>;

uint8_t f_to_u8(float v) {
  return uint8_t(std::clamp(int(std::lround(v * 255.0f)), 0, 255));
}

int8_t pack_n8(float v) {
  return int8_t(std::clamp(int(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f)), -127, 127));
}

WorldVertex make_marker_wv(const V3& p, const V3& n, std::array<uint8_t, 4> rgba, float u = 0.5f, float v = 0.5f) {
  WorldVertex wv{};
  wv.position[0] = p[0];
  wv.position[1] = p[1];
  wv.position[2] = p[2];
  wv.normal[0] = pack_n8(n[0]);
  wv.normal[1] = pack_n8(n[1]);
  wv.normal[2] = pack_n8(n[2]);
  wv.normal[3] = 0;
  wv.uv0[0] = u;
  wv.uv0[1] = v;
  wv.uv1[0] = u;
  wv.uv1[1] = v;
  wv.colour[0] = rgba[0];
  wv.colour[1] = rgba[1];
  wv.colour[2] = rgba[2];
  wv.colour[3] = rgba[3];
  return wv;
}

void push_marker_quad(std::vector<WorldVertex>& out, const V3& a, const V3& b, const V3& c, const V3& d, const V3& n,
                      std::array<uint8_t, 4> rgba) {
  // Non-(0,0) UVs keep Showroom::set_world_overlay from classifying pin quads as driving-line chevrons.
  out.push_back(make_marker_wv(a, n, rgba, 0.25f, 0.25f));
  out.push_back(make_marker_wv(b, n, rgba, 0.75f, 0.25f));
  out.push_back(make_marker_wv(c, n, rgba, 0.75f, 0.75f));
  out.push_back(make_marker_wv(a, n, rgba, 0.25f, 0.25f));
  out.push_back(make_marker_wv(c, n, rgba, 0.75f, 0.75f));
  out.push_back(make_marker_wv(d, n, rgba, 0.25f, 0.75f));
}

std::array<float, 3> marker_bg_linear_rgb(const WorldMarkerGpuPose& m) {
  std::array<float, 3> rgb{0.898f, 0.200f, 0.4156f};  // Festival Hub pink c1=(0.898, 0.200, 0.4156)
  if (m.color_rgba != 0u) {
    rgb[0] = float((m.color_rgba >> 24u) & 0xFFu) / 255.0f;
    rgb[1] = float((m.color_rgba >> 16u) & 0xFFu) / 255.0f;
    rgb[2] = float((m.color_rgba >> 8u) & 0xFFu) / 255.0f;
  } else {
    switch (m.kind) {
      case 1u:  // Festival Hub (H)
        rgb = {0.898f, 0.200f, 0.4156f};
        break;
      case 2u:  // Race event pin
        rgb = {0.110f, 0.560f, 0.940f};
        break;
      case 3u:  // XP / Smash / Bonus pin
        rgb = {0.960f, 0.780f, 0.140f};
        break;
      case 4u:  // Bucket List pin
        rgb = {0.120f, 0.800f, 0.780f};
        break;
      default:
        rgb = {0.898f, 0.200f, 0.4156f};
        break;
    }
  }
  if (m.is_completed != 0u) {
    const float gray = 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
    for (float& c : rgb) c = (c * 0.35f + gray * 0.65f) * 0.62f;
  }
  return rgb;
}

std::array<uint8_t, 4> encode_sumo_marker_rgba(const std::array<float, 3>& lin_rgb, float luma_scale, float alpha) {
  // Encode linear (lin_rgb * luma_scale) into sRGB bytes (pow 1/2.2) so eval_world_unlit_overlay's
  // pow(v_colour, 2.2) recovers exact linear Sumo_Marker color without pastel shadow lift or bloom blowout.
  constexpr float kInvGamma = 1.0f / 2.2f;
  return {
      f_to_u8(std::pow(std::clamp(lin_rgb[0] * luma_scale, 0.0f, 1.0f), kInvGamma)),
      f_to_u8(std::pow(std::clamp(lin_rgb[1] * luma_scale, 0.0f, 1.0f), kInvGamma)),
      f_to_u8(std::pow(std::clamp(lin_rgb[2] * luma_scale, 0.0f, 1.0f), kInvGamma)),
      f_to_u8(std::clamp(alpha, 0.0f, 1.0f)),
  };
}

void emit_marker_glyph(uint8_t kind, const V3& ctr, const V3& right, const V3& fwd, float r,
                       std::array<uint8_t, 4> fg_col, std::vector<WorldVertex>& out) {
  const V3 off{fwd[0] * (r * 0.04f), fwd[1] * (r * 0.04f), fwd[2] * (r * 0.04f)};
  auto push_bar = [&](float u0, float v0, float u1, float v1) {
    const V3 q0{ctr[0] + right[0] * u0 + off[0], ctr[1] + v0 + off[1], ctr[2] + right[2] * u0 + off[2]};
    const V3 q1{ctr[0] + right[0] * u1 + off[0], ctr[1] + v0 + off[1], ctr[2] + right[2] * u1 + off[2]};
    const V3 q2{ctr[0] + right[0] * u1 + off[0], ctr[1] + v1 + off[1], ctr[2] + right[2] * u1 + off[2]};
    const V3 q3{ctr[0] + right[0] * u0 + off[0], ctr[1] + v1 + off[1], ctr[2] + right[2] * u0 + off[2]};
    push_marker_quad(out, q0, q1, q2, q3, fwd, fg_col);
  };
  if (kind == 1u) {
    // Bold Horizon Festival 'H' glyph.
    push_bar(-r * 0.36f, -r * 0.42f, -r * 0.13f, r * 0.42f);
    push_bar(r * 0.13f, -r * 0.42f, r * 0.36f, r * 0.42f);
    push_bar(-r * 0.15f, -r * 0.11f, r * 0.15f, r * 0.11f);
  } else if (kind == 2u) {
    // 2x2 checkered race flag glyph.
    push_bar(-r * 0.36f, r * 0.02f, -r * 0.02f, r * 0.36f);
    push_bar(r * 0.02f, -r * 0.36f, r * 0.36f, -r * 0.02f);
    push_bar(-r * 0.42f, -r * 0.42f, -r * 0.34f, r * 0.42f);
  } else if (kind == 3u) {
    // XP / Smash diamond emblem.
    const V3 top{ctr[0] + off[0], ctr[1] + r * 0.46f + off[1], ctr[2] + off[2]};
    const V3 bot{ctr[0] + off[0], ctr[1] - r * 0.46f + off[1], ctr[2] + off[2]};
    const V3 lft{ctr[0] - right[0] * (r * 0.46f) + off[0], ctr[1] + off[1], ctr[2] - right[2] * (r * 0.46f) + off[2]};
    const V3 rgt{ctr[0] + right[0] * (r * 0.46f) + off[0], ctr[1] + off[1], ctr[2] + right[2] * (r * 0.46f) + off[2]};
    push_marker_quad(out, lft, bot, rgt, top, fwd, fg_col);
  } else {
    // Generic / Bucket List upward chevron emblem.
    push_bar(-r * 0.32f, -r * 0.10f, r * 0.32f, r * 0.10f);
    push_bar(-r * 0.10f, -r * 0.32f, r * 0.10f, r * 0.32f);
  }
}

void emit_single_marker_pin(const WorldMarkerGpuPose& m, float luma_scale, double origin_x, double origin_z,
                            const V3& eye_rel, std::vector<WorldVertex>& out) {
  const float cx = float(m.pos[0] - origin_x);
  const float cy = float(m.pos[1]);
  const float cz = float(m.pos[2] - origin_z);
  const float dx = cx - eye_rel[0];
  const float dy = cy - eye_rel[1];
  const float dz = cz - eye_rel[2];
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
  const float dscale = sumo_marker_distance_scale(dist);
  if (dscale < 0.0f) return;

  const float hdist = std::hypot(dx, dz);
  const float inv_h = (hdist > 1e-3f) ? (1.0f / hdist) : 1.0f;
  const V3 fwd{-dx * inv_h, 0.0f, -dz * inv_h};
  const V3 right{-fwd[2], 0.0f, fwd[0]};

  const float default_stem = (m.kind == 1u) ? 42.0f : 26.0f;
  const float ref_stem = (std::isfinite(m.stem_height_m) && m.stem_height_m > 0.5f) ? m.stem_height_m : default_stem;
  // Retail Sumo_Marker VS multiplies the entire local mesh (stem, head disc, rim, and glyph) by
  // dscale = saturate(0.0002*dist), keeping constant angular size (~34px Hub head at 35m and 108.46m).
  constexpr float kRefScale = kSumoMarkerRefDistM * kSumoMarkerDistScale;
  const float dist_ratio = dscale / kRefScale;
  const float stem_h = ref_stem * dist_ratio;
  const float r = sumo_marker_scaled_head_radius(m.kind, dist);
  const float head_y = cy + stem_h;

  const auto bg_rgb = marker_bg_linear_rgb(m);
  constexpr std::array<float, 3> kWhite{1.0f, 1.0f, 1.0f};
  // SDF border blend (outer antialiased rim at sdf=0.55 -> smoothstep=0.784; interior bg at sdf=0.30).
  const float rim_t = sumo_marker_sdf_smoothstep(0.56f);
  const std::array<float, 3> rim_rgb{
      bg_rgb[0] + (kWhite[0] - bg_rgb[0]) * rim_t,
      bg_rgb[1] + (kWhite[1] - bg_rgb[1]) * rim_t,
      bg_rgb[2] + (kWhite[2] - bg_rgb[2]) * rim_t,
  };
  const float alpha_in =
      (m.color_rgba != 0u && (m.color_rgba & 0xFFu) != 0u) ? float(m.color_rgba & 0xFFu) / 255.0f : 1.0f;
  const auto bg_col = encode_sumo_marker_rgba(bg_rgb, luma_scale, 0.96f * alpha_in);
  const auto rim_col = encode_sumo_marker_rgba(rim_rgb, luma_scale, 0.98f * alpha_in);
  const auto fg_col = encode_sumo_marker_rgba(kWhite, luma_scale, 0.99f * alpha_in);
  const auto stem_col = encode_sumo_marker_rgba({0.85f, 0.88f, 0.92f}, luma_scale, 0.65f * alpha_in);

  // Vertical stem from ground anchor up to pin pointer tip.
  const float tip_y = head_y - r * 1.58f;
  if (tip_y > cy + 0.5f) {
    const float tw = std::clamp(0.15f * dist_ratio, 0.04f, 0.65f);
    push_marker_quad(out, {cx - right[0] * tw, cy, cz - right[2] * tw}, {cx + right[0] * tw, cy, cz + right[2] * tw},
                     {cx + right[0] * tw, tip_y, cz + right[2] * tw}, {cx - right[0] * tw, tip_y, cz - right[2] * tw},
                     fwd, stem_col);
  }

  // Outer SDF border disc + teardrop lower tail, then inner colored disc + crisp glyph.
  constexpr int kSegs = 16;
  constexpr float kTwoPi = 6.2831853f;
  const float outer_r = r * 1.08f;
  const V3 back_off{-fwd[0] * (r * 0.03f), 0.0f, -fwd[2] * (r * 0.03f)};
  const V3 outer_ctr{cx + back_off[0], head_y, cz + back_off[2]};
  for (int s = 0; s < kSegs; ++s) {
    const float a0 = kTwoPi * float(s) / float(kSegs);
    const float a1 = kTwoPi * float(s + 1) / float(kSegs);
    const V3 p0{outer_ctr[0] + right[0] * (std::cos(a0) * outer_r), head_y + std::sin(a0) * outer_r,
                outer_ctr[2] + right[2] * (std::cos(a0) * outer_r)};
    const V3 p1{outer_ctr[0] + right[0] * (std::cos(a1) * outer_r), head_y + std::sin(a1) * outer_r,
                outer_ctr[2] + right[2] * (std::cos(a1) * outer_r)};
    out.push_back(make_marker_wv(outer_ctr, fwd, rim_col, 0.5f, 0.5f));
    out.push_back(make_marker_wv(p0, fwd, rim_col, 0.75f, 0.5f));
    out.push_back(make_marker_wv(p1, fwd, rim_col, 0.5f, 0.75f));
  }
  const V3 ctr{cx, head_y, cz};
  for (int s = 0; s < kSegs; ++s) {
    const float a0 = kTwoPi * float(s) / float(kSegs);
    const float a1 = kTwoPi * float(s + 1) / float(kSegs);
    const V3 p0{cx + right[0] * (std::cos(a0) * r), head_y + std::sin(a0) * r, cz + right[2] * (std::cos(a0) * r)};
    const V3 p1{cx + right[0] * (std::cos(a1) * r), head_y + std::sin(a1) * r, cz + right[2] * (std::cos(a1) * r)};
    out.push_back(make_marker_wv(ctr, fwd, bg_col, 0.5f, 0.5f));
    out.push_back(make_marker_wv(p0, fwd, bg_col, 0.75f, 0.5f));
    out.push_back(make_marker_wv(p1, fwd, bg_col, 0.5f, 0.75f));
  }
  const float tail_y = head_y - r * 0.44f;
  const float tail_rx = r * 0.88f;
  out.push_back(make_marker_wv({cx - right[0] * tail_rx, tail_y, cz - right[2] * tail_rx}, fwd, bg_col, 0.25f, 0.25f));
  out.push_back(make_marker_wv({cx, tip_y, cz}, fwd, bg_col, 0.5f, 0.75f));
  out.push_back(make_marker_wv({cx + right[0] * tail_rx, tail_y, cz + right[2] * tail_rx}, fwd, bg_col, 0.75f, 0.25f));

  emit_marker_glyph(m.kind, ctr, right, fwd, r, fg_col, out);
}

}  // namespace

float sumo_marker_sdf_smoothstep(float sdf) {
  const float t = std::clamp(sdf * 4.0f - 1.5f, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float sumo_marker_distance_scale(float dist_m) {
  if (!std::isfinite(dist_m) || dist_m <= kSumoMarkerMinDistM || dist_m >= kSumoMarkerMaxDistM) return -1.0f;
  return std::clamp(dist_m * kSumoMarkerDistScale, 0.0f, 1.0f);
}

float sumo_marker_scaled_stem_height(float ref_stem_m, float dist_m) {
  const float dscale = sumo_marker_distance_scale(dist_m);
  if (dscale < 0.0f || !std::isfinite(ref_stem_m) || ref_stem_m <= 0.0f) return 0.0f;
  constexpr float kRefScale = kSumoMarkerRefDistM * kSumoMarkerDistScale;
  return ref_stem_m * (dscale / kRefScale);
}

float sumo_marker_scaled_head_radius(uint8_t kind, float dist_m) {
  const float dscale = sumo_marker_distance_scale(dist_m);
  if (dscale < 0.0f) return 0.0f;
  constexpr float kRefScale = kSumoMarkerRefDistM * kSumoMarkerDistScale;
  const float ref_r = (kind == 1u) ? kSumoMarkerHubRefRadiusM : kSumoMarkerPinRefRadiusM;
  return ref_r * (dscale / kRefScale);
}

float sumo_marker_ambient_luma_scale(const std::array<float, 3>& ambient_rgb) {
  const float r = std::isfinite(ambient_rgb[0]) ? std::max(ambient_rgb[0], 0.0f) : 0.4f;
  const float g = std::isfinite(ambient_rgb[1]) ? std::max(ambient_rgb[1], 0.0f) : 0.4f;
  const float b = std::isfinite(ambient_rgb[2]) ? std::max(ambient_rgb[2], 0.0f) : 0.4f;
  // Exact retail Sumo_Marker PS: 1.4 * dot(c221.bgr, float3(0.114, 0.299, 0.587)), preserving
  // dark muted night pins (no fake 0.35 floor) and un-clipped saturated magenta at noon (<= 0.85).
  const float raw = 1.4f * (b * 0.114f + g * 0.299f + r * 0.587f);
  return std::clamp(raw, 0.05f, 0.85f);
}

void append_world_marker_pins(std::span<const WorldMarkerGpuPose> markers, const std::array<float, 3>& ambient_rgb,
                              double origin_x, double origin_z, const std::array<float, 3>& eye_world,
                              std::vector<WorldVertex>& out) {
  if (markers.empty()) return;
  const float luma_scale = sumo_marker_ambient_luma_scale(ambient_rgb);
  const V3 eye_rel{float(double(eye_world[0]) - origin_x), eye_world[1], float(double(eye_world[2]) - origin_z)};
  for (const auto& m : markers) {
    if (m.is_active == 0u) continue;
    emit_single_marker_pin(m, luma_scale, origin_x, origin_z, eye_rel, out);
  }
}

}  // namespace carview
