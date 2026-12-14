#include "titles/shared/forzatech_side_thumbs.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

#include "fh1data/carbin.h"
#include "fh1data/xds.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

using shift::core::lower_ascii;
constexpr uint32_t kSuper = 2u;
constexpr uint32_t kRw = Ui4SideThumbCache::kWidth * kSuper;
constexpr uint32_t kRh = Ui4SideThumbCache::kHeight * kSuper;
constexpr float kPi = 3.14159265358979323846f;

enum class TriMat : uint8_t { kOpaque = 0, kPaint = 1, kGlass = 2, kChrome = 3, kDarkTrim = 4, kTyre = 5, kAlloy = 6 };

struct Vec3 {
  float x = 0.0f, y = 0.0f, z = 0.0f;
};
Vec3 operator+(Vec3 a, Vec3 b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 operator-(Vec3 a, Vec3 b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 operator*(Vec3 a, float s) {
  return {a.x * s, a.y * s, a.z * s};
}
float dot(Vec3 a, Vec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 normalize(Vec3 v) {
  const float len = std::sqrt(dot(v, v));
  return (len > 1e-6f) ? (v * (1.0f / len)) : Vec3{0.0f, 1.0f, 0.0f};
}

struct RVert {
  Vec3 p{};
  Vec3 n{};
  float u = 0.0f, v = 0.0f;
  float ao = 1.0f;
};

struct RTri {
  RVert v[3]{};
  TriMat mat = TriMat::kOpaque;
  bool use_tex = true;
};

struct Tex2D {
  uint32_t w = 0, h = 0;
  std::vector<uint8_t> rgba;
  void sample(float u, float v, float& r, float& g, float& b, float& a) const {
    if (w == 0 || h == 0 || rgba.empty()) {
      r = g = b = 0.72f;
      a = 0.0f;
      return;
    }
    const float fu = u - std::floor(u);
    const float fv = v - std::floor(v);
    const uint32_t x = std::min(w - 1u, uint32_t(fu * float(w)));
    const uint32_t y = std::min(h - 1u, uint32_t(fv * float(h)));
    const uint8_t* p = rgba.data() + (size_t(y) * size_t(w) + size_t(x)) * 4u;
    r = float(p[0]) / 255.0f;
    g = float(p[1]) / 255.0f;
    b = float(p[2]) / 255.0f;
    a = float(p[3]) / 255.0f;
  }
};

bool is_hidden_part(std::string_view raw_name, const std::unordered_set<std::string>& all_parts) {
  const std::string n = lower_ascii(raw_name);
  if (n == "wheel" || shift::core::iends_with_ascii(n, "race")) return true;
  if (n.find("shadow") != std::string::npos || n.find("driver") != std::string::npos) return true;
  if (n.find("damage") != std::string::npos || n.find("debris") != std::string::npos) return true;
  if (n.find("blurred") != std::string::npos || n.find("blur") != std::string::npos) return true;
  if (n.find("roof_down") != std::string::npos || n.find("rollcage") != std::string::npos) return true;
  if (n.size() > 1u) {
    const char last = n.back();
    if (last >= 'b' && last <= 'h') {
      const std::string stem = n.substr(0, n.size() - 1u);
      if (stem == "wing" || stem == "bumperf" || stem == "bumperr" || stem == "hood" || stem == "skirtl" ||
          stem == "skirtr")
        return true;
      for (char c = 'a'; c < last; ++c) {
        if (all_parts.count(stem + c) != 0u) return true;
      }
    }
    if (n.size() >= 2u && n[n.size() - 2u] == '_' && (last == 'b' || last == 'c' || last == 'd')) return true;
  }
  return false;
}

TriMat classify_material(std::string_view tech, bool transparent) {
  const std::string t = lower_ascii(tech);
  if (t.find("window") != std::string::npos || t.find("glass") != std::string::npos || transparent)
    return TriMat::kGlass;
  if (t.find("paint") != std::string::npos || t.find("body") != std::string::npos ||
      t.find("livery") != std::string::npos)
    return TriMat::kPaint;
  if (t.find("chrome") != std::string::npos || t.find("metal") != std::string::npos ||
      t.find("mirror") != std::string::npos)
    return TriMat::kChrome;
  if (t.find("rubber") != std::string::npos || t.find("plastic") != std::string::npos ||
      t.find("carbon") != std::string::npos || t.find("grill") != std::string::npos)
    return TriMat::kDarkTrim;
  return TriMat::kOpaque;
}

bool parse_xml_attr(std::string_view tag, std::string_view attr, float& out) {
  const std::string needle = std::string(attr) + "=\"";
  const size_t pos = tag.find(needle);
  if (pos == std::string_view::npos) return false;
  const size_t v0 = pos + needle.size();
  const size_t v1 = tag.find('"', v0);
  if (v1 == std::string_view::npos) return false;
  try {
    out = std::stof(std::string(tag.substr(v0, v1 - v0)));
    return std::isfinite(out);
  } catch (...) {
    return false;
  }
}

void append_wheel_mesh(std::vector<RTri>& tris, Vec3 center, float side_sign, float outer_r, float rim_r, float width) {
  constexpr int kSegs = 28;
  const float x_out = center.x + side_sign * (0.5f * width);
  const float x_in = center.x - side_sign * (0.5f * width);
  const float x_face = center.x + side_sign * (0.44f * width);
  const float x_hub = center.x + side_sign * (0.34f * width);
  const float bevel_r = outer_r - (outer_r - rim_r) * 0.18f;

  auto emit_quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n, TriMat mat) {
    RTri t1{}, t2{};
    t1.mat = t2.mat = mat;
    t1.use_tex = t2.use_tex = false;
    t1.v[0] = {a, n, 0, 0, 0.92f};
    t1.v[1] = {b, n, 0, 0, 0.92f};
    t1.v[2] = {c, n, 0, 0, 0.92f};
    t2.v[0] = {a, n, 0, 0, 0.92f};
    t2.v[1] = {c, n, 0, 0, 0.92f};
    t2.v[2] = {d, n, 0, 0, 0.92f};
    tris.push_back(t1);
    tris.push_back(t2);
  };

  for (int i = 0; i < kSegs; ++i) {
    const float a0 = (2.0f * kPi * float(i)) / float(kSegs);
    const float a1 = (2.0f * kPi * float(i + 1)) / float(kSegs);
    const float c0 = std::cos(a0), s0 = std::sin(a0);
    const float c1 = std::cos(a1), s1 = std::sin(a1);
    const float cm = std::cos(0.5f * (a0 + a1)), sm = std::sin(0.5f * (a0 + a1));
    const Vec3 rad_n{0.0f, sm, cm};
    const Vec3 side_n{side_sign, 0.0f, 0.0f};

    // Tire tread + shoulder bevel.
    const Vec3 t0{x_out, center.y + bevel_r * s0, center.z + bevel_r * c0};
    const Vec3 t1{x_out, center.y + bevel_r * s1, center.z + bevel_r * c1};
    const Vec3 ti0{x_in, center.y + outer_r * s0, center.z + outer_r * c0};
    const Vec3 ti1{x_in, center.y + outer_r * s1, center.z + outer_r * c1};
    emit_quad(t0, t1, ti1, ti0, rad_n, TriMat::kTyre);

    // Outer tire sidewall ring.
    const Vec3 r0{x_face, center.y + rim_r * s0, center.z + rim_r * c0};
    const Vec3 r1{x_face, center.y + rim_r * s1, center.z + rim_r * c1};
    emit_quad(r0, r1, t1, t0, normalize({side_sign * 0.9f, sm * 0.3f, cm * 0.3f}), TriMat::kTyre);

    // Alloy outer lip + recessed dark inner barrel.
    const float lip_r = rim_r * 0.86f;
    const Vec3 l0{x_face, center.y + lip_r * s0, center.z + lip_r * c0};
    const Vec3 l1{x_face, center.y + lip_r * s1, center.z + lip_r * c1};
    emit_quad(l0, l1, r1, r0, side_n, TriMat::kAlloy);

    const Vec3 h0{x_hub, center.y + lip_r * 0.96f * s0, center.z + lip_r * 0.96f * c0};
    const Vec3 h1{x_hub, center.y + lip_r * 0.96f * s1, center.z + lip_r * 0.96f * c1};
    const Vec3 hc{x_hub, center.y, center.z};
    RTri disc{};
    disc.mat = TriMat::kDarkTrim;
    disc.use_tex = false;
    disc.v[0] = {hc, side_n, 0, 0, 0.55f};
    disc.v[1] = {h0, side_n, 0, 0, 0.65f};
    disc.v[2] = {h1, side_n, 0, 0, 0.65f};
    tris.push_back(disc);
  }

  // 8 crisp metallic alloy spokes + center cap on the camera-facing side.
  constexpr int kSpokes = 8;
  const float spk_w = rim_r * 0.13f;
  const Vec3 side_n{side_sign, 0.0f, 0.0f};
  for (int i = 0; i < kSpokes; ++i) {
    const float ang = (2.0f * kPi * float(i)) / float(kSpokes);
    const float cs = std::cos(ang), sn = std::sin(ang);
    const float py = -cs * spk_w, pz = sn * spk_w;
    const float r_in = rim_r * 0.18f, r_out = rim_r * 0.89f;
    const Vec3 a{x_face + side_sign * 0.008f, center.y + r_in * sn - py, center.z + r_in * cs - pz};
    const Vec3 b{x_face + side_sign * 0.008f, center.y + r_in * sn + py, center.z + r_in * cs + pz};
    const Vec3 c{x_face + side_sign * 0.004f, center.y + r_out * sn + py * 0.85f, center.z + r_out * cs + pz * 0.85f};
    const Vec3 d{x_face + side_sign * 0.004f, center.y + r_out * sn - py * 0.85f, center.z + r_out * cs - pz * 0.85f};
    emit_quad(a, b, c, d, side_n, TriMat::kAlloy);
  }
}

struct CamBasis {
  Vec3 pos{};
  Vec3 right{};
  Vec3 up{};
  Vec3 fwd{};
  float fx = 1.0f;
  float fy = 1.0f;
  float cx = 0.5f * float(kRw);
  float cy = 0.5f * float(kRh);
};

CamBasis build_camera(const SideThumbCamera& sc, float min_z, float max_z, float min_y, float max_y) {
  CamBasis cb{};
  cb.fwd = normalize({sc.face[0], sc.face[1], sc.face[2]});
  const Vec3 world_up{0.0f, 1.0f, 0.0f};
  cb.right = normalize(cross(cb.fwd, world_up));
  cb.up = normalize(cross(cb.right, cb.fwd));
  const float fov_y = std::clamp(sc.fov_deg, 10.0f, 35.0f) * (kPi / 180.0f);
  const float tan_half = std::tan(0.5f * fov_y);
  cb.fy = (0.5f * float(kRh)) / tan_half;
  cb.fx = cb.fy;

  // Preserve retail camera distance (~11.1m) so compact cars like Abarth 595 look proportionally
  // smaller than long sedans, while centering horizontally and aligning tires cleanly on y=0.
  const float car_mid_z = 0.5f * (min_z + max_z);
  const float car_len = std::max(2.2f, max_z - min_z);
  const float car_h = std::max(0.95f, max_y - min_y);
  const float dist_base = std::max(9.2f, std::sqrt(sc.pos[0] * sc.pos[0] + sc.pos[2] * sc.pos[2]));
  const float need_dist_len = (0.5f * car_len * 1.18f) / (tan_half * (float(kRw) / float(kRh)));
  const float need_dist_h = (0.5f * car_h * 1.32f) / tan_half;
  const float dist = std::max({dist_base, need_dist_len, need_dist_h});
  // Place target slightly above ground so tires sit at ~86% down from the top edge (matching retail).
  const float target_y = std::max(0.45f, 0.36f * dist * tan_half * 2.0f);
  const Vec3 target{0.0f, target_y, car_mid_z};
  cb.pos = target - cb.fwd * dist;
  return cb;
}

Vec3 shade_pixel(TriMat mat, Vec3 n, Vec3 view_dir, float ao, float tr, float tg, float tb, float ta,
                 const std::array<float, 3>& paint, bool metallic, bool use_tex) {
  const Vec3 l_key = normalize({0.58f, 0.74f, 0.34f});
  const Vec3 l_fill = normalize({-0.35f, 0.55f, -0.45f});
  const float ndl = std::max(0.0f, dot(n, l_key));
  const float ndf = std::max(0.0f, dot(n, l_fill));
  const float ndv = std::clamp(std::abs(dot(n, view_dir)), 0.0f, 1.0f);
  const float hemi = 0.5f + 0.5f * n.y;
  const float occ = std::clamp(0.42f + 0.58f * ao, 0.32f, 1.0f);
  const float fresnel = 0.04f + 0.96f * std::pow(1.0f - ndv, 4.0f);
  const Vec3 h_key = normalize(l_key + view_dir);
  const float spec = std::pow(std::max(0.0f, dot(n, h_key)), metallic ? 44.0f : 64.0f);
  const float env_y = std::clamp(0.5f + 0.5f * (2.0f * ndv * n.y - view_dir.y), 0.0f, 1.0f);
  const float env_band = (env_y > 0.58f) ? (0.85f + 0.15f * env_y) : (0.34f + 0.35f * env_y);

  if (mat == TriMat::kTyre) {
    const float lum = (0.11f + 0.14f * ndl + 0.07f * hemi) * occ;
    return {lum, lum, lum * 1.02f};
  }
  if (mat == TriMat::kAlloy) {
    const float lum = std::clamp((0.36f + 0.42f * ndl + 0.18f * env_band + 0.35f * spec) * occ, 0.18f, 0.96f);
    return {lum, lum * 1.01f, lum * 1.03f};
  }
  if (mat == TriMat::kChrome) {
    const float lum = std::clamp((0.28f + 0.54f * env_band + 0.45f * spec) * occ, 0.16f, 0.98f);
    return {lum, lum, lum * 1.02f};
  }
  if (mat == TriMat::kDarkTrim) {
    const float base = use_tex ? (0.35f * (0.299f * tr + 0.587f * tg + 0.114f * tb) + 0.08f) : 0.14f;
    const float lum = base * (0.55f + 0.65f * ndl + 0.25f * hemi) * occ + 0.08f * spec;
    return {lum, lum, lum * 1.02f};
  }
  if (mat == TriMat::kGlass) {
    const float refl = std::clamp(0.14f + 0.55f * fresnel + 0.30f * env_band + 0.40f * spec, 0.10f, 0.88f);
    return {refl * 0.86f, refl * 0.91f, refl * 0.97f};
  }
  Vec3 albedo{tr, tg, tb};
  if (mat == TriMat::kPaint) {
    const float tex_w = use_tex ? std::clamp(ta, 0.0f, 1.0f) : 0.0f;
    albedo.x = paint[0] * (1.0f - tex_w) + tr * tex_w;
    albedo.y = paint[1] * (1.0f - tex_w) + tg * tex_w;
    albedo.z = paint[2] * (1.0f - tex_w) + tb * tex_w;
  } else if (!use_tex) {
    albedo = {0.48f, 0.49f, 0.52f};
  }
  const float diff = (0.48f + 0.56f * ndl + 0.18f * ndf + 0.24f * hemi) * occ;
  const float coat = (mat == TriMat::kPaint) ? (0.24f * fresnel * env_band + 0.30f * spec) : (0.10f * spec);
  return {std::clamp(albedo.x * diff + coat, 0.0f, 1.0f), std::clamp(albedo.y * diff + coat, 0.0f, 1.0f),
          std::clamp(albedo.z * diff + coat, 0.0f, 1.0f)};
}

struct BodyMeshResult {
  std::vector<RTri> tris;
  Tex2D tex;
  float min_y = std::numeric_limits<float>::max();
  float max_y = -std::numeric_limits<float>::max();
  float min_z = std::numeric_limits<float>::max();
  float max_z = -std::numeric_limits<float>::max();
  float max_x = 0.72f;
};

int pick_exterior_lod(const fh1::Carbin& carbin, const std::unordered_set<std::string>& all_parts) {
  for (int try_lod : {2, 1, 3}) {
    for (const auto& part : carbin.parts) {
      if (is_hidden_part(part.name, all_parts) || part.lod_pool.vertices.empty()) continue;
      for (const auto& s : part.subsections) {
        if (s.lod == try_lod && !s.indices.empty()) return try_lod;
      }
    }
  }
  return -1;
}

bool collect_carbin_triangles(const shift::vfs::VirtualFileSystem& vfs, const SideThumbRequest& req,
                              BodyMeshResult& out) {
  const std::string media_lo = lower_ascii(req.media_name);
  shift::vfs::StreamingZipArchive arc;
  if (!arc.open(vfs, "media/cars/" + media_lo + ".zip", nullptr)) return false;
  std::vector<uint8_t> carbin_bytes;
  std::string matched;
  if (!(arc.find_by_basename(media_lo + ".carbin", matched) && arc.read_member(matched, carbin_bytes, nullptr)))
    return false;
  fh1::Carbin carbin;
  if (!fh1::parse_carbin(carbin_bytes, carbin, nullptr) || carbin.parts.empty()) return false;

  std::vector<uint8_t> xds_bytes;
  if (arc.find_by_basename("nodamage.xds", matched) && arc.read_member(matched, xds_bytes, nullptr)) {
    fh1::XdsResult xr = fh1::decode_xds(xds_bytes, true);
    if (!xr.levels.empty()) {
      const size_t mip = (xr.levels.size() >= 2u && xr.levels[0].width > 512u) ? 1u : 0u;
      out.tex.w = xr.levels[mip].width;
      out.tex.h = xr.levels[mip].height;
      out.tex.rgba = std::move(xr.levels[mip].rgba);
    }
  }
  std::unordered_set<std::string> all_parts;
  for (const auto& part : carbin.parts) {
    if (!part.lod_pool.vertices.empty()) all_parts.insert(lower_ascii(part.name));
  }
  const int chosen_lod = pick_exterior_lod(carbin, all_parts);
  if (chosen_lod < 0) return false;

  const auto trans_flags = fh1::carbin_transparent_flags(carbin);
  float lift = 0.22f, pitch = 0.0f;
  if (req.has_geom && req.geom.ride_height[0] && req.geom.ride_height[1] && req.geom.bottom_center_wheelbase_pos_y) {
    lift = 0.5f * (*req.geom.ride_height[0] + *req.geom.ride_height[1]) - *req.geom.bottom_center_wheelbase_pos_y;
    if (req.geom.wheelbase && *req.geom.wheelbase > 0.5f) {
      pitch = std::atan((*req.geom.ride_height[1] - *req.geom.ride_height[0]) / *req.geom.wheelbase);
    }
  }
  const float cp = std::cos(pitch), sp = std::sin(pitch);
  out.tris.reserve(16384u);
  for (size_t pi = 0; pi < carbin.parts.size(); ++pi) {
    const auto& part = carbin.parts[pi];
    if (is_hidden_part(part.name, all_parts) || part.lod_pool.vertices.empty()) continue;
    for (size_t si = 0; si < part.subsections.size(); ++si) {
      const auto& s = part.subsections[si];
      if (s.lod != chosen_lod) continue;
      const bool transp = (pi < trans_flags.size() && si < trans_flags[pi].size()) ? trans_flags[pi][si] : false;
      const TriMat mat = classify_material(s.material, transp);
      const auto idx = fh1::carbin_triangle_list(s);
      for (size_t k = 0; k + 2u < idx.size(); k += 3u) {
        if (idx[k] >= part.lod_pool.vertices.size() || idx[k + 1] >= part.lod_pool.vertices.size() ||
            idx[k + 2] >= part.lod_pool.vertices.size())
          continue;
        RTri tri{};
        tri.mat = mat;
        tri.use_tex = (out.tex.w > 0 && out.tex.h > 0);
        for (int c = 0; c < 3; ++c) {
          const auto& v = part.lod_pool.vertices[idx[k + size_t(c)]];
          const auto p = fh1::carbin_position(part, v);
          const auto n = fh1::carbin_normal(v);
          const Vec3 bp{p[0], cp * p[1] + sp * p[2] + lift, sp * p[1] - cp * p[2]};
          const Vec3 bn = normalize({n[0], cp * n[1] + sp * n[2], sp * n[1] - cp * n[2]});
          const auto uv = fh1::carbin_uv(s, v, 0);
          tri.v[c] = {bp, bn, uv[0], uv[1], std::min(1.0f, float(v.lighting[0]) / 100.0f)};
          out.min_y = std::min(out.min_y, bp.y);
          out.max_y = std::max(out.max_y, bp.y);
          out.min_z = std::min(out.min_z, bp.z);
          out.max_z = std::max(out.max_z, bp.z);
          out.max_x = std::max(out.max_x, std::abs(bp.x));
        }
        out.tris.push_back(tri);
      }
    }
  }
  return !out.tris.empty();
}

float append_car_wheels(const SideThumbRequest& req, BodyMeshResult& mesh, std::vector<Vec3>& wheel_centers) {
  float avg_wheel_r = 0.31f;
  const size_t wheel_rows[4] = {5, 6, 8, 7};
  if (req.has_geom && req.geom.has_part_position[5] && req.geom.has_part_position[8]) {
    for (size_t w = 0; w < 4u; ++w) {
      const size_t axle = (w < 2u) ? 0u : 1u;
      const float rim_r = float(req.geom.rim_inches[axle].value_or(16.0f)) * 0.0254f * 0.5f;
      const float width = float(req.geom.tyre_width_mm[axle].value_or(205.0f)) * 0.001f;
      const float aspect = float(req.geom.tyre_aspect[axle].value_or(50.0f)) * 0.01f;
      const float outer_r = rim_r + width * aspect;
      const float side = (w % 2u == 0u) ? -1.0f : 1.0f;
      const float track_outer = req.geom.track_outer[axle].value_or(mesh.max_x * 1.92f);
      const float offset = req.geom.track_offset[axle].value_or(0.0f);
      const float tx = std::max(0.45f, 0.5f * (track_outer - width) + offset);
      const size_t row = req.geom.has_part_position[wheel_rows[w]] ? wheel_rows[w] : ((w < 2u) ? 5u : 8u);
      const Vec3 wc{side * tx, outer_r, req.geom.part_positions[row][2]};
      wheel_centers.push_back(wc);
      append_wheel_mesh(mesh.tris, wc, side, outer_r, rim_r, width);
      avg_wheel_r = outer_r;
    }
    mesh.min_y = std::min(mesh.min_y, 0.0f);
    return avg_wheel_r;
  }
  const float body_len = std::max(2.4f, mesh.max_z - mesh.min_z);
  const float outer_r = std::clamp(body_len * 0.075f, 0.24f, 0.38f);
  const float rim_r = outer_r * 0.66f;
  const float z_f = mesh.max_z - body_len * 0.20f;
  const float z_r = mesh.min_z + body_len * 0.22f;
  const float tx = std::max(0.55f, mesh.max_x - 0.12f);
  for (int i = 0; i < 4; ++i) {
    const float side = (i % 2 == 0) ? -1.0f : 1.0f;
    const Vec3 wc{side * tx, outer_r, (i < 2) ? z_f : z_r};
    wheel_centers.push_back(wc);
    append_wheel_mesh(mesh.tris, wc, side, outer_r, rim_r, 0.22f);
  }
  mesh.min_y = std::min(mesh.min_y, 0.0f);
  return outer_r;
}

void draw_ground_shadow(std::vector<float>& fb, const CamBasis& cb, float min_z, float max_z,
                        const std::vector<Vec3>& wheel_centers, float wheel_r) {
  const float cx = 0.0f;
  const float cz = 0.5f * (min_z + max_z);
  const float half_l = std::max(1.25f, 0.52f * (max_z - min_z));
  for (uint32_t y = kRh / 2u; y < kRh; ++y) {
    const float ny = (cb.cy - (float(y) + 0.5f)) / cb.fy;
    for (uint32_t x = 0; x < kRw; ++x) {
      const float nx = ((float(x) + 0.5f) - cb.cx) / cb.fx;
      const Vec3 dir = normalize(cb.fwd + cb.right * nx + cb.up * ny);
      if (dir.y >= -1e-4f) continue;
      const float t = -cb.pos.y / dir.y;
      if (t <= 0.1f || t > 40.0f) continue;
      const Vec3 hit = cb.pos + dir * t;
      const float dx = (hit.x - cx) / 1.05f;
      const float dz = (hit.z - cz) / half_l;
      const float r2 = dx * dx + dz * dz;
      float occ = 0.0f;
      if (r2 < 1.25f) {
        const float soft = std::clamp(1.0f - r2 / 1.25f, 0.0f, 1.0f);
        occ = std::max(occ, 0.34f * soft * soft);
      }
      for (const Vec3& wc : wheel_centers) {
        const float wx = (hit.x - wc.x) / std::max(0.22f, wheel_r * 0.72f);
        const float wz = (hit.z - wc.z) / std::max(0.26f, wheel_r * 0.92f);
        const float wr2 = wx * wx + wz * wz;
        if (wr2 < 1.0f) {
          const float s = 1.0f - wr2;
          occ = std::max(occ, 0.58f * s * s);
        }
      }
      if (occ > 1e-3f) {
        const float mul = 1.0f - occ;
        float* px = fb.data() + (size_t(y) * size_t(kRw) + size_t(x)) * 3u;
        px[0] *= mul;
        px[1] *= mul;
        px[2] *= mul;
      }
    }
  }
}

void rasterize_pass(const std::vector<RTri>& tris, bool glass_pass, const CamBasis& cb, const Tex2D& tex,
                    const std::array<float, 3>& paint, bool metallic, std::vector<float>& fb,
                    std::vector<float>& zbuf) {
  for (const RTri& tri : tris) {
    if ((tri.mat == TriMat::kGlass) != glass_pass) continue;
    float sx[3], sy[3], sz[3], inv_z[3];
    bool clipped = false;
    for (int i = 0; i < 3; ++i) {
      const Vec3 d = tri.v[i].p - cb.pos;
      const float cz = dot(d, cb.fwd);
      if (cz <= 0.25f) {
        clipped = true;
        break;
      }
      inv_z[i] = 1.0f / cz;
      sx[i] = cb.cx + (dot(d, cb.right) * inv_z[i]) * cb.fx;
      sy[i] = cb.cy - (dot(d, cb.up) * inv_z[i]) * cb.fy;
      sz[i] = cz;
    }
    if (clipped) continue;
    const float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (std::abs(area) < 1e-4f) continue;
    const float inv_area = 1.0f / area;
    const int x0 = std::max(0, int(std::floor(std::min({sx[0], sx[1], sx[2]}))));
    const int x1 = std::min(int(kRw) - 1, int(std::ceil(std::max({sx[0], sx[1], sx[2]}))));
    const int y0 = std::max(0, int(std::floor(std::min({sy[0], sy[1], sy[2]}))));
    const int y1 = std::min(int(kRh) - 1, int(std::ceil(std::max({sy[0], sy[1], sy[2]}))));
    if (x0 > x1 || y0 > y1) continue;

    for (int py = y0; py <= y1; ++py) {
      const float fy = float(py) + 0.5f;
      for (int px = x0; px <= x1; ++px) {
        const float fx = float(px) + 0.5f;
        const float w0 = ((sx[1] - fx) * (sy[2] - fy) - (sx[2] - fx) * (sy[1] - fy)) * inv_area;
        const float w1 = ((sx[2] - fx) * (sy[0] - fy) - (sx[0] - fx) * (sy[2] - fy)) * inv_area;
        const float w2 = 1.0f - w0 - w1;
        if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
        const float iz = w0 * inv_z[0] + w1 * inv_z[1] + w2 * inv_z[2];
        const float depth = 1.0f / iz;
        const size_t idx = size_t(py) * size_t(kRw) + size_t(px);
        if (depth >= zbuf[idx]) continue;

        const float u = (w0 * tri.v[0].u * inv_z[0] + w1 * tri.v[1].u * inv_z[1] + w2 * tri.v[2].u * inv_z[2]) * depth;
        const float v = (w0 * tri.v[0].v * inv_z[0] + w1 * tri.v[1].v * inv_z[1] + w2 * tri.v[2].v * inv_z[2]) * depth;
        const Vec3 n = normalize(tri.v[0].n * w0 + tri.v[1].n * w1 + tri.v[2].n * w2);
        const Vec3 wp = tri.v[0].p * w0 + tri.v[1].p * w1 + tri.v[2].p * w2;
        const float ao = w0 * tri.v[0].ao + w1 * tri.v[1].ao + w2 * tri.v[2].ao;
        float tr = 0.72f, tg = 0.72f, tb = 0.72f, ta = 0.0f;
        if (tri.use_tex) tex.sample(u, v, tr, tg, tb, ta);
        const Vec3 col =
            shade_pixel(tri.mat, n, normalize(cb.pos - wp), ao, tr, tg, tb, ta, paint, metallic, tri.use_tex);
        float* dst = fb.data() + idx * 3u;
        if (glass_pass) {
          constexpr float kGlassA = 0.78f;
          dst[0] = dst[0] * (1.0f - kGlassA) + col.x * kGlassA;
          dst[1] = dst[1] * (1.0f - kGlassA) + col.y * kGlassA;
          dst[2] = dst[2] * (1.0f - kGlassA) + col.z * kGlassA;
        } else {
          zbuf[idx] = depth;
          dst[0] = col.x;
          dst[1] = col.y;
          dst[2] = col.z;
        }
      }
    }
  }
}

}  // namespace

Ui4SideThumbCache& ui4_side_thumb_cache() {
  static Ui4SideThumbCache instance;
  return instance;
}

Ui4SideThumbCache::~Ui4SideThumbCache() {
  shutdown();
}

bool Ui4SideThumbCache::parse_camera_xml(std::string_view xml_text,
                                         std::unordered_map<int32_t, SideThumbCamera>& out_cams,
                                         SideThumbCamera& out_default) {
  out_cams.clear();
  size_t pos = 0;
  bool any = false;
  while ((pos = xml_text.find("<Thumb ", pos)) != std::string_view::npos) {
    const size_t end = xml_text.find("/>", pos);
    if (end == std::string_view::npos) break;
    const std::string_view tag = xml_text.substr(pos, end - pos);
    pos = end + 2u;
    float w = 0.0f, h = 0.0f, ord_f = 0.0f;
    if (!parse_xml_attr(tag, "width", w) || !parse_xml_attr(tag, "height", h)) continue;
    if (std::lround(w) != 288 || std::lround(h) != 160) continue;
    if (!parse_xml_attr(tag, "ordinal", ord_f)) continue;
    SideThumbCamera cam{};
    if (!parse_xml_attr(tag, "posx", cam.pos[0]) || !parse_xml_attr(tag, "posy", cam.pos[1]) ||
        !parse_xml_attr(tag, "posz", cam.pos[2]) || !parse_xml_attr(tag, "facex", cam.face[0]) ||
        !parse_xml_attr(tag, "facey", cam.face[1]) || !parse_xml_attr(tag, "facez", cam.face[2]))
      continue;
    (void)parse_xml_attr(tag, "fov", cam.fov_deg);
    const int32_t ord = static_cast<int32_t>(std::lround(ord_f));
    if (ord == -1) {
      out_default = cam;
    } else if (ord > 0) {
      out_cams[ord] = cam;
    }
    any = true;
  }
  return any;
}

void Ui4SideThumbCache::init(const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& cache_dir) {
  shutdown();
  vfs_ = vfs;
  cache_dir_ = cache_dir;
  cameras_.clear();
  default_cam_ = SideThumbCamera{};
  if (vfs_) {
    std::vector<uint8_t> xml_bytes;
    if (vfs_->read_file("media/thumbnailcamsettings.xml", xml_bytes, nullptr) && !xml_bytes.empty()) {
      const std::string_view sv(reinterpret_cast<const char*>(xml_bytes.data()), xml_bytes.size());
      (void)parse_camera_xml(sv, cameras_, default_cam_);
    }
  }
  if (!cache_dir_.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(cache_dir_, ec);
  }
  stop_.store(false);
  worker_ = std::thread(&Ui4SideThumbCache::worker_loop, this);
}

void Ui4SideThumbCache::shutdown() {
  stop_.store(true);
  cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  std::lock_guard<std::mutex> lk(mu_);
  queue_.clear();
  ready_.clear();
  inflight_or_done_.clear();
}

std::filesystem::path Ui4SideThumbCache::cache_file_path(int32_t ordinal) const {
  if (cache_dir_.empty() || ordinal <= 0) return {};
  return cache_dir_ / ("side_" + std::to_string(ordinal) + ".sth1");
}

bool Ui4SideThumbCache::try_load_cached(int32_t ordinal, std::vector<uint8_t>& out_rgba) const {
  const auto path = cache_file_path(ordinal);
  if (path.empty()) return false;
  std::vector<uint8_t> raw;
  if (!shift::core::read_binary_file(path, raw) || raw.size() != 12u + size_t(kWidth) * size_t(kHeight) * 4u)
    return false;
  if (std::memcmp(raw.data(), "STH1", 4) != 0) return false;
  uint32_t w = 0, h = 0;
  std::memcpy(&w, raw.data() + 4, 4);
  std::memcpy(&h, raw.data() + 8, 4);
  if (w != kWidth || h != kHeight) return false;
  out_rgba.assign(raw.begin() + 12, raw.end());
  return true;
}

void Ui4SideThumbCache::write_cache_file(int32_t ordinal, const std::vector<uint8_t>& rgba) const {
  const auto path = cache_file_path(ordinal);
  if (path.empty() || rgba.size() != size_t(kWidth) * size_t(kHeight) * 4u) return;
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f.is_open()) return;
  const char magic[4] = {'S', 'T', 'H', '1'};
  const uint32_t w = kWidth, h = kHeight;
  f.write(magic, 4);
  f.write(reinterpret_cast<const char*>(&w), 4);
  f.write(reinterpret_cast<const char*>(&h), 4);
  f.write(reinterpret_cast<const char*>(rgba.data()), static_cast<std::streamsize>(rgba.size()));
}

void Ui4SideThumbCache::request(SideThumbRequest req) {
  if (!vfs_ || req.ordinal <= 0 || req.media_name.empty()) return;
  std::lock_guard<std::mutex> lk(mu_);
  if (!inflight_or_done_.insert(req.ordinal).second) return;
  queue_.push_back(std::move(req));
  cv_.notify_one();
}

std::vector<SideThumbReady> Ui4SideThumbCache::take_ready() {
  std::lock_guard<std::mutex> lk(mu_);
  std::vector<SideThumbReady> out;
  out.swap(ready_);
  return out;
}

bool Ui4SideThumbCache::render_car_now(const SideThumbRequest& req, std::vector<uint8_t>& out_rgba) const {
  if (!vfs_ || req.media_name.empty()) return false;
  BodyMeshResult mesh{};
  if (!collect_carbin_triangles(*vfs_, req, mesh)) return false;

  std::vector<Vec3> wheel_centers;
  const float avg_wheel_r = append_car_wheels(req, mesh, wheel_centers);

  SideThumbCamera cam_cfg = default_cam_;
  if (auto it = cameras_.find(req.ordinal); it != cameras_.end()) cam_cfg = it->second;
  const CamBasis cb = build_camera(cam_cfg, mesh.min_z, mesh.max_z, mesh.min_y, mesh.max_y);

  std::vector<float> fb(size_t(kRw) * size_t(kRh) * 3u, 1.0f);
  std::vector<float> zbuf(size_t(kRw) * size_t(kRh), 1e9f);
  draw_ground_shadow(fb, cb, mesh.min_z, mesh.max_z, wheel_centers, avg_wheel_r);
  rasterize_pass(mesh.tris, /*glass_pass=*/false, cb, mesh.tex, req.paint_rgb, req.metallic, fb, zbuf);
  rasterize_pass(mesh.tris, /*glass_pass=*/true, cb, mesh.tex, req.paint_rgb, req.metallic, fb, zbuf);

  out_rgba.resize(size_t(kWidth) * size_t(kHeight) * 4u);
  for (uint32_t y = 0; y < kHeight; ++y) {
    for (uint32_t x = 0; x < kWidth; ++x) {
      float sr = 0.0f, sg = 0.0f, sb = 0.0f;
      for (uint32_t dy = 0; dy < kSuper; ++dy) {
        for (uint32_t dx = 0; dx < kSuper; ++dx) {
          const float* p = fb.data() + (size_t(y * kSuper + dy) * size_t(kRw) + size_t(x * kSuper + dx)) * 3u;
          sr += p[0];
          sg += p[1];
          sb += p[2];
        }
      }
      constexpr float kInv = 1.0f / float(kSuper * kSuper);
      uint8_t* dst = out_rgba.data() + (size_t(y) * size_t(kWidth) + size_t(x)) * 4u;
      dst[0] = uint8_t(std::clamp(std::lround(sr * kInv * 255.0f), 0L, 255L));
      dst[1] = uint8_t(std::clamp(std::lround(sg * kInv * 255.0f), 0L, 255L));
      dst[2] = uint8_t(std::clamp(std::lround(sb * kInv * 255.0f), 0L, 255L));
      dst[3] = 255u;
    }
  }
  return true;
}

void Ui4SideThumbCache::worker_loop() {
  while (!stop_.load()) {
    SideThumbRequest req{};
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [&] { return stop_.load() || !queue_.empty(); });
      if (stop_.load()) break;
      req = std::move(queue_.front());
      queue_.pop_front();
    }
    std::vector<uint8_t> rgba;
    bool ok = try_load_cached(req.ordinal, rgba);
    if (!ok) {
      ok = render_car_now(req, rgba);
      if (ok) write_cache_file(req.ordinal, rgba);
    }
    if (ok && !stop_.load()) {
      std::lock_guard<std::mutex> lk(mu_);
      ready_.push_back({req.shell_index, req.ordinal, kWidth, kHeight, std::move(rgba)});
    }
  }
}

}  // namespace carview
