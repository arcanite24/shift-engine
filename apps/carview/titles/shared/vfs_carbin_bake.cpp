#include "titles/shared/vfs_carbin_bake.h"

#include <algorithm>
#include <cfloat>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "cars/bake.h"
#include "fh1data/carbin.h"
#include "fh1data/xds.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "titles/shared/forzatech_car_filter.h"
#include "titles/shared/vfs_car_shared_cache.h"

namespace carview {
namespace {

struct VfsCarSource {
  std::string media_name;
  std::string zip_vpath;
  std::string loose_dir_vpath;
  std::vector<uint8_t> zip_bytes;
  std::vector<std::string> members;  // original member names

  bool read_member(const std::string& name, std::vector<uint8_t>& out, const shift::vfs::VirtualFileSystem& vfs) const {
    if (!zip_bytes.empty()) {
      return shift::vfs::read_zip_member_from_bytes(zip_bytes, name, out, nullptr) && !out.empty();
    }
    if (!loose_dir_vpath.empty()) {
      return vfs.read_file(loose_dir_vpath + "/" + name, out, nullptr) && !out.empty();
    }
    return false;
  }
};

std::string basename_lower(std::string_view p) {
  const size_t s = p.find_last_of("/\\");
  return shift::core::lower_ascii(s == std::string_view::npos ? p : p.substr(s + 1u));
}

bool open_vfs_archive_or_dir(const shift::vfs::VirtualFileSystem& vfs, std::string_view base_prefix,
                             std::string_view stem, VfsCarSource& out) {
  out = {};
  const std::string lo = shift::core::lower_ascii(stem);
  const std::string zpath = std::string(base_prefix) + "/" + lo + ".zip";
  if (vfs.read_file(zpath, out.zip_bytes, nullptr) && !out.zip_bytes.empty()) {
    std::vector<shift::vfs::ZipMemberInfo> infos;
    if (shift::vfs::list_zip_members_from_bytes(out.zip_bytes, infos, nullptr)) {
      out.media_name = std::string(stem);
      out.zip_vpath = zpath;
      for (const auto& m : infos) out.members.push_back(m.name);
      return !out.members.empty();
    }
  }
  const std::string dpath = std::string(base_prefix) + "/" + lo;
  const std::string dslash = dpath + "/";
  const auto files = vfs.list_files(dpath);
  for (const auto& f : files) {
    if (f.size() > dslash.size() && shift::core::istarts_with_ascii(f, dslash)) {
      out.members.push_back(f.substr(dslash.size()));
    }
  }
  if (!out.members.empty()) {
    out.media_name = std::string(stem);
    out.loose_dir_vpath = dpath;
    return true;
  }
  return false;
}

bool resolve_car_source(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog& catalog,
                        std::string_view requested_car, std::string_view default_car, bool prefer_slod,
                        VfsCarSource& out) {
  auto try_name = [&](std::string_view raw) -> bool {
    if (raw.empty()) return false;
    std::string media(raw);
    if (!shift::core::iends_with_ascii(media, "_slod")) {
      if (const auto* found = catalog.find_car_by_media(media)) media = found->media_name;
      if (prefer_slod && open_vfs_archive_or_dir(vfs, "media/cars", media + "_slod", out)) return true;
    }
    if (open_vfs_archive_or_dir(vfs, "media/cars", media, out)) return true;
    if (shift::core::iends_with_ascii(media, "_slod") && media.size() > 5u) {
      std::string base = media.substr(0, media.size() - 5u);
      if (const auto* found = catalog.find_car_by_media(base)) base = found->media_name;
      if (open_vfs_archive_or_dir(vfs, "media/cars", base, out)) return true;
    }
    return false;
  };
  if (try_name(requested_car) || try_name(default_car)) return true;
  for (const auto& f : vfs.list_files("media/cars")) {
    const std::string fl = shift::core::lower_ascii(f);
    if (shift::core::iends_with_ascii(fl, ".zip") && fl.find("null") == std::string::npos &&
        fl.find("shared") == std::string::npos) {
      const size_t sl = f.find_last_of('/');
      const size_t dt = f.find_last_of('.');
      if (sl != std::string::npos && dt != std::string::npos && dt > sl + 1u) {
        if (open_vfs_archive_or_dir(vfs, "media/cars", f.substr(sl + 1u, dt - sl - 1u), out)) return true;
      }
    }
  }
  return false;
}

void decode_all_xds_into_bake(const VfsCarSource& src, const shift::vfs::VirtualFileSystem& vfs, cars::bake::Bake& dst,
                              LoadedCarStats* stats) {
  std::set<std::string> seen;
  for (const auto& m : src.members) {
    const std::string base = basename_lower(m);
    if (!shift::core::iends_with_ascii(base, ".xds") || !seen.insert(base).second) continue;
    std::vector<uint8_t> raw;
    if (!src.read_member(m, raw, vfs)) continue;
    fh1::XdsBlocks blocks;
    if (!fh1::extract_xds_blocks(raw, blocks, nullptr) || blocks.levels.empty()) continue;
    cars::bake::Texture bt;
    bt.name = base;
    bt.format = cars::bake::TextureFormat(uint32_t(blocks.format));
    bt.swizzle = blocks.swizzle;
    bt.srgb = blocks.header.gamma;
    bt.levels.reserve(blocks.levels.size());
    for (auto& lvl : blocks.levels) bt.levels.push_back({lvl.width, lvl.height, std::move(lvl.blocks)});
    if (stats && !stats->has_real_xds_texture && base.find("nodamage") != std::string::npos) {
      stats->has_real_xds_texture = true;
      stats->texture_member = m;
      stats->tex_width = bt.levels.front().width;
      stats->tex_height = bt.levels.front().height;
    }
    dst.textures.push_back(std::move(bt));
  }
}

cars::bake::Role classify_carbin_role(std::string_view base_low, cars::bake::Corner& corner) {
  corner = cars::bake::Corner::kNone;
  const bool is_caliper = base_low.find("caliper") != std::string_view::npos;
  const bool is_rotor = base_low.find("rotor") != std::string_view::npos;
  if (is_caliper || is_rotor) {
    if (base_low.find("lf") != std::string_view::npos)
      corner = cars::bake::Corner::kLF;
    else if (base_low.find("rf") != std::string_view::npos)
      corner = cars::bake::Corner::kRF;
    else if (base_low.find("lr") != std::string_view::npos)
      corner = cars::bake::Corner::kLR;
    else if (base_low.find("rr") != std::string_view::npos)
      corner = cars::bake::Corner::kRR;
    return is_caliper ? cars::bake::Role::kCaliper : cars::bake::Role::kRotor;
  }
  if (shift::core::iends_with_ascii(base_low, "_cockpit.carbin") ||
      shift::core::iends_with_ascii(base_low, "_cockpit_s.carbin")) {
    return cars::bake::Role::kCockpit;
  }
  if (shift::core::iends_with_ascii(base_low, "_lod0.carbin")) return cars::bake::Role::kLod0;
  return cars::bake::Role::kExterior;
}

float half_u16_to_f32(uint16_t h) {
  const uint32_t s = uint32_t(h & 0x8000u) << 16u;
  const uint32_t e = (h >> 10u) & 0x1Fu;
  uint32_t m = h & 0x03FFu;
  uint32_t bits = 0;
  if (e == 0) {
    if (m != 0) {
      int32_t exp = -14;
      while ((m & 0x0400u) == 0u) {
        m <<= 1u;
        --exp;
      }
      bits = s | (uint32_t(exp + 127) << 23u) | ((m & 0x03FFu) << 13u);
    } else {
      bits = s;
    }
  } else if (e == 31) {
    bits = s | 0x7F800000u | (m << 13u);
  } else {
    bits = s | ((e + 112u) << 23u) | (m << 13u);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

std::vector<cars::bake::MorphTarget> decode_wheel_morphs(const fh1::CarbinPart& part, const fh1::CarbinDamageBlock& d,
                                                         size_t verts) {
  std::vector<cars::bake::MorphTarget> out;
  if (d.count != verts || verts == 0 || (d.stride != 8u && d.stride != 16u)) return out;
  std::vector<uint8_t> bytes = d.table;
  bytes.insert(bytes.end(), d.words.begin(), d.words.end());
  const size_t body = size_t(d.count) * d.stride;
  if (bytes.size() < body) return out;
  const size_t skip = bytes.size() - body;
  const size_t targets = d.stride / 8u;
  out.assign(targets, cars::bake::MorphTarget(verts));
  auto be32 = [](const uint8_t* p) -> uint32_t {
    return (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) | (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
  };
  for (size_t v = 0; v < verts; ++v) {
    for (size_t t = 0; t < targets; ++t) {
      const uint8_t* at = bytes.data() + skip + v * d.stride + t * 8u;
      const uint32_t w0 = be32(at), w1 = be32(at + 4);
      const float h[4] = {half_u16_to_f32(uint16_t(w0 & 0xFFFFu)), half_u16_to_f32(uint16_t(w0 >> 16u)),
                          half_u16_to_f32(uint16_t(w1 & 0xFFFFu)), half_u16_to_f32(uint16_t(w1 >> 16u))};
      const float len = std::isfinite(h[3]) ? h[3] : 0.0f;
      for (size_t a = 0; a < 3u; ++a) {
        const float delta = (len != 0.0f && std::isfinite(h[a])) ? (h[a] * len) : 0.0f;
        out[t][v][a] = delta + part.bounds[a];
      }
    }
  }
  return out;
}

void assign_subsection_slots(cars::bake::Subsection& s, cars::bake::Role role, const std::set<std::string>& own) {
  const std::string t = shift::core::lower_ascii(s.technique);
  auto own_ref = [&](const std::string& a, const std::string& b, const std::string& c = {}) -> std::string {
    const std::string pfx = (role == cars::bake::Role::kWheel || role == cars::bake::Role::kTyre) ? "wheel:" : "car:";
    if (!a.empty() && own.count(a)) return pfx + a;
    if (!b.empty() && own.count(b)) return pfx + b;
    if (!c.empty() && own.count(c)) return pfx + c;
    return "";
  };
  if (role == cars::bake::Role::kWheel) {
    s.slots[0] = own_ref("wheel_s_lod0.xds", s.lod == 0 ? "wheel_lod0.xds" : "wheel.xds", "wheel_lod0.xds");
    if (cars::is_blur_rim_technique(t) && own.count("wheel0.xds")) s.slots[1] = "wheel:wheel0.xds";
    return;
  }
  if (role == cars::bake::Role::kTyre) {
    // Retail FH2/FM3/FM4 tread*_clr.xds and sidewall*_clr.xds pack bright luminance/AO masks intended
    // for shader rubber tinting; leaving slot[1] unset lets showroom_frag use dark vulcanized rubber
    // albedo while slot[3] still binds tyre:tread_nrm / tyre:sidewall_nrm for 3D tread relief.
    return;
  }
  if (s.material != cars::bake::MaterialClass::kGauge) s.slots[0] = "@atlas";
  switch (s.material) {
    case cars::bake::MaterialClass::kInterior:
      if (t == "cockpit_solid" || t == "solid" || t == "cockpit_headliner" || t == "headliner" ||
          t == "suede_headliner") {
        // Retail cockpit_solid (#1064/#1190) and cockpit_headliner (#921/[343]) use flat shader albedo.
        s.slots[1].clear();
      } else if (t == "wood" || t == "cockpit_wood") {
        s.slots[1] = own.count("wood.xds") ? "car:wood.xds"
                                           : own_ref("interior_s_lod0.xds", "interior_lod0.xds", "interior.xds");
      } else if (t == "interior" && role != cars::bake::Role::kCockpit) {
        s.slots[1] = "@atlas";
      } else {
        s.slots[1] = own_ref("interior_s_lod0.xds", "interior_lod0.xds", "interior.xds");
      }
      break;
    case cars::bake::MaterialClass::kGauge:
      if (t == "digital_gauge" || t == "cockpit_digital_gauge") break;
      if (t.find("gauge_emissive") != std::string::npos && own.count("interior_emissive_lod0.xds")) {
        s.slots[1] = "car:interior_emissive_lod0.xds";
      } else {
        s.slots[1] = own_ref("interior_s_lod0.xds", "interior_lod0.xds", "interior.xds");
      }
      break;
    case cars::bake::MaterialClass::kLamp:
      s.slots[1] = (s.lod == 0) ? own_ref("lights_s_lod0.xds", "lights_lod0.xds", "lights.xds")
                                : own_ref("lights.xds", "lights_lod0.xds", "lights_s_lod0.xds");
      break;
    case cars::bake::MaterialClass::kCarbon:
      s.slots[1] = "shared:carbonfiber.xds";
      break;
    case cars::bake::MaterialClass::kGlass:
      if (shift::core::istarts_with_ascii(t, "detail_glass_") || shift::core::istarts_with_ascii(t, "lights_gls_") ||
          t == "lights_glass" || t == "light_glass") {
        s.slots[1] = (s.lod == 0) ? own_ref("lights_s_lod0.xds", "lights_lod0.xds", "lights.xds")
                                  : own_ref("lights.xds", "lights_lod0.xds", "lights_s_lod0.xds");
      }
      break;
    default:
      if (t == "numplate") {
        s.slots[1] = (s.lod == 0) ? own_ref("lights_s_lod0.xds", "lights_lod0.xds", "lights.xds")
                                  : own_ref("lights.xds", "lights_lod0.xds", "lights_s_lod0.xds");
      }
      if (t == "bumper_frame") s.slots[1] = "shared:bumper_frame.xds";
      if (t == "grille1" || t == "grille1_alpha" || t == "grille1_alpha_s_lod0") {
        s.slots[1] = "shared:grille1_alpha.xds";
      }
      if (t == "grille2" || t == "grille2_alpha") s.slots[1] = "shared:grille2_alpha.xds";
      if (t == "grille3" || t == "grille3_alpha") {
        s.slots[1] = own.count("grill3_s_lod0.xds") ? "car:grill3_s_lod0.xds" : "shared:grille2_alpha.xds";
      }
      break;
  }
}

bool convert_carbin_to_model(const std::vector<uint8_t>& bytes, const std::string& name, cars::bake::Role role,
                             cars::bake::Corner corner, const std::set<std::string>& own_xds, cars::bake::Model& out,
                             LoadedCarStats* stats) {
  fh1::Carbin cb;
  if (!fh1::parse_carbin(bytes, cb, nullptr)) return false;
  const auto transparent = fh1::carbin_transparent_flags(cb);
  const bool filter_variants =
      (role == cars::bake::Role::kExterior || role == cars::bake::Role::kLod0 || role == cars::bake::Role::kCockpit);
  CarUpgradeFilter filter;
  if (filter_variants) filter.index_carbin(cb);

  out.name = name;
  out.role = role;
  out.corner = corner;
  out.header_kind = cb.kind;
  if (cb.kind == 3u && cb.head.size() >= 48u) {
    for (size_t k = 0; k < 4u; ++k) {
      const uint8_t* p = cb.head.data() + 32u + 4u * k;
      const uint32_t bits = (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) | (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
      std::memcpy(&out.header_bounds[k], &bits, 4u);
    }
  }
  if (stats && stats->format_version == 0) stats->format_version = cb.kind;

  for (size_t p = 0; p < cb.parts.size(); ++p) {
    const fh1::CarbinPart& part = cb.parts[p];
    if (part.empty_box()) continue;
    const std::string plow = shift::core::lower_ascii(part.name);
    // Keep all stock LOD0 parts from *_cockpit.carbin (hooda, a_pillar/fenders, mirrorL/R,
    // glassF/LF/RF, headlightL/R) matching FH1 libs/cars/src/bake.cpp; Showroom::assemble_body_and_cockpit_draws
    // deduplicates cockpit parts strictly against the selected LOD0 body model's part names.
    if (filter_variants && filter.should_skip_upgrade_variant(part.name)) {
      continue;
    }
    if (stats) {
      if (plow.find("hood") != std::string::npos) stats->has_hood_mesh = true;
      if (plow.find("doorl") != std::string::npos || plow.find("door_l") != std::string::npos)
        stats->has_door_left_mesh = true;
      if (plow.find("doorr") != std::string::npos || plow.find("door_r") != std::string::npos)
        stats->has_door_right_mesh = true;
      if (plow.find("trunk") != std::string::npos || plow.find("boot") != std::string::npos ||
          plow.find("reardeck") != std::string::npos) {
        stats->has_trunk_mesh = true;
      }
    }

    cars::bake::Part bp;
    bp.name = part.name;
    bp.bounds = part.bounds;
    auto copy_pool = [&](const fh1::CarbinPool& src_pool, std::vector<cars::bake::Vertex>& dst_v) {
      if (src_pool.vertices.empty()) return;
      dst_v.reserve(src_pool.vertices.size());
      for (const auto& v : src_pool.vertices) {
        dst_v.push_back({fh1::carbin_position(part, v), v.frame, v.uv0, v.uv1, v.lighting});
      }
    };
    copy_pool(part.lod_pool, bp.lod_vertices);
    copy_pool(part.lod0_pool, bp.lod0_vertices);
    if ((role == cars::bake::Role::kWheel || role == cars::bake::Role::kTyre) && part.damage.size() == 2u) {
      bp.lod_morphs = decode_wheel_morphs(part, part.damage[0], bp.lod_vertices.size());
      bp.lod0_morphs = decode_wheel_morphs(part, part.damage[1], bp.lod0_vertices.size());
    } else if (!part.damage.empty()) {
      bp.lod_damage = cars::decode_carbin_damage(part, part.damage[0], bp.lod_vertices.size());
      if (part.damage.size() > 1u) {
        bp.lod0_damage = cars::decode_carbin_damage(part, part.damage[1], bp.lod0_vertices.size());
      }
    }

    const bool has_t = (p < transparent.size());
    for (size_t si = 0; si < part.subsections.size(); ++si) {
      const auto& ss = part.subsections[si];
      auto tri_indices = fh1::carbin_triangle_list(ss);
      if (tri_indices.size() < 3u) continue;
      cars::bake::Subsection bs;
      bs.technique = ss.material;
      bs.transparent = has_t && si < transparent[p].size() && transparent[p][si];
      bs.material = cars::classify(ss.material, bs.transparent, role);
      bs.lod = ss.lod;
      bs.uv_transform = ss.uv_transform;
      bs.indices = std::move(tri_indices);
      assign_subsection_slots(bs, role, own_xds);
      if (stats) stats->body_triangles += bs.indices.size() / 3u;
      bp.subsections.push_back(std::move(bs));
    }
    if (!bp.subsections.empty()) {
      if (stats) ++stats->part_count;
      out.parts.push_back(std::move(bp));
    }
  }
  return !out.parts.empty();
}

bool load_wheel_or_tyre_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view stem, bool tyre,
                                 cars::bake::Bake& out) {
  VfsCarSource src;
  if (!open_vfs_archive_or_dir(vfs, "media/wheels", stem, src)) return false;
  out = {};
  out.kind = cars::bake::Kind::kWheel;
  decode_all_xds_into_bake(src, vfs, out, nullptr);
  std::set<std::string> own_xds;
  for (const auto& t : out.textures) own_xds.insert(t.name);
  const cars::bake::Role role = tyre ? cars::bake::Role::kTyre : cars::bake::Role::kWheel;
  for (const auto& m : src.members) {
    if (m.find('/') != std::string::npos || m.find('\\') != std::string::npos) continue;
    const std::string base = basename_lower(m);
    if (!shift::core::iends_with_ascii(base, ".carbin") || shift::core::istarts_with_ascii(base, "stripped_")) continue;
    std::vector<uint8_t> raw;
    if (!src.read_member(m, raw, vfs)) continue;
    cars::bake::Model mdl;
    if (convert_carbin_to_model(raw, base, role, cars::bake::Corner::kNone, own_xds, mdl, nullptr)) {
      out.models.push_back(std::move(mdl));
    }
  }
  return !out.models.empty() || !out.textures.empty();
}

void apply_visual_dimensions(const shift::catalog::CatalogCarVisualGeometry& vg, cars::bake::CarInfo& info) {
  info.wheel_media = vg.wheel_media;
  info.ride_height = {0.13f, 0.14f};
  for (size_t axle = 0; axle < 2; ++axle) {
    if (vg.tyre_width_mm[axle] && *vg.tyre_width_mm[axle] > 0 && *vg.tyre_width_mm[axle] < 2000)
      info.tyre_width_mm[axle] = std::lround(*vg.tyre_width_mm[axle]);
    if (vg.tyre_aspect[axle] && *vg.tyre_aspect[axle] > 0 && *vg.tyre_aspect[axle] < 200)
      info.tyre_aspect[axle] = std::lround(*vg.tyre_aspect[axle]);
    if (vg.rim_inches[axle] && *vg.rim_inches[axle] > 0 && *vg.rim_inches[axle] < 100)
      info.rim_inches[axle] = std::lround(*vg.rim_inches[axle]);
    if (vg.ride_height[axle] && *vg.ride_height[axle] > 0 && *vg.ride_height[axle] < 1)
      info.ride_height[axle] = *vg.ride_height[axle];
    if (vg.caliper_rgb[axle]) info.caliper_rgb[axle] = *vg.caliper_rgb[axle];
    if (vg.caliper_angle[axle]) info.caliper_angle[axle] = *vg.caliper_angle[axle];
  }
  for (size_t part = 5; part <= 9; ++part) {
    if (vg.has_part_position[part]) info.part_positions[part] = vg.part_positions[part];
  }
}

void apply_visual_stance(const shift::catalog::CatalogCarVisualGeometry& vg, cars::bake::CarInfo& info, float hx,
                         float hz, float bottom_y) {
  info.body_bottom_y = vg.bottom_center_wheelbase_pos_y.value_or(bottom_y);
  info.lift = std::clamp(0.5f * (info.ride_height[0] + info.ride_height[1]) - info.body_bottom_y, -1.0f, 1.0f);
  const bool has_wheelbase = vg.wheelbase && *vg.wheelbase > 0.5f && *vg.wheelbase < 10.0f;
  info.wheelbase = has_wheelbase ? *vg.wheelbase : 1.16f * hz;
  info.pitch = std::atan((info.ride_height[1] - info.ride_height[0]) / info.wheelbase);
  const float cs = std::cos(info.pitch), sn = std::sin(info.pitch);
  constexpr size_t rows[] = {5, 6, 8, 7};
  for (size_t w = 0; w < 4; ++w) {
    const size_t axle = w < 2 ? 0 : 1;
    const float width_m = float(info.tyre_width_mm[axle]) / 1000.0f;
    const float outer = float(info.rim_inches[axle]) * 0.0127f + width_m * float(info.tyre_aspect[axle]) / 100.0f;
    const bool has_track = vg.track_outer[axle] && *vg.track_outer[axle] > width_m && *vg.track_outer[axle] < 5;
    const float offset = vg.track_offset[axle].value_or(0.0f);
    const float track_x =
        has_track ? 0.5f * (*vg.track_outer[axle] - width_m) + offset : std::max(0.58f, hx - 0.5f * width_m - 0.03f);
    info.track_outer[axle] = has_track ? *vg.track_outer[axle] + 2.0f * offset : 2.0f * track_x + width_m;
    info.has_track_offsets = info.has_track_offsets || vg.track_offset[axle].has_value();
    const float z =
        vg.has_part_position[rows[w]] ? vg.part_positions[rows[w]][2] : (w < 2 ? 0.5f : -0.5f) * info.wheelbase;
    const float x = (w % 2 == 0 ? -1.0f : 1.0f) * track_x;
    info.wheel_centres_body[w] = {x, outer, z};
    const float y = outer - info.lift;
    info.wheel_centres[w] = {x, cs * y + sn * z, sn * y - cs * z};
  }
}

void populate_car_info_defaults(const VfsCarSource& src, const shift::catalog::IRacingCatalog& catalog,
                                cars::bake::Bake& car_bake, float& out_lift_y, std::array<float, 3>& out_half_extents) {
  auto& info = car_bake.car;
  info.media_name = src.media_name;
  info.display_name = src.media_name;
  info.tyre_media = cars::kTyreModel;
  info.tyre_texture_media = cars::kTyreTextures;
  info.tyre_width_mm = {245, 295};
  info.tyre_aspect = {35, 30};
  info.rim_inches = {19, 19};
  info.caliper_rgb = {0xB81410u, 0xB81410u};

  shift::catalog::CatalogPaintSwatch fallback{{0.831f, 0.141f, 0.118f}, true, 1};
  const auto* entry = catalog.find_car_by_media(src.media_name);
  if (!entry && shift::core::iends_with_ascii(src.media_name, "_slod")) {
    entry = catalog.find_car_by_media(std::string_view(src.media_name).substr(0, src.media_name.size() - 5u));
  }
  if (entry) {
    if (!entry->display_name.empty()) info.display_name = entry->display_name;
    info.car_id = entry->id;
    info.has_livery = entry->has_livery;
    info.has_race_livery = entry->race_livery;
    if (entry->has_oem_paint) {
      fallback.rgb = entry->oem_paint_rgb;
      fallback.metallic = entry->oem_paint_metallic;
    }
  }
  shift::catalog::CatalogCarVisualGeometry vg;
  (void)catalog.query_car_visual_geometry(info.car_id, vg);
  apply_visual_dimensions(vg, info);

  std::set<std::string> own;
  for (const auto& t : car_bake.textures) own.insert(t.name);
  cars::bake::Colour col{};
  const CarAtlasSelection atlas_sel = select_car_atlas_members(src.members, src.media_name, true);
  const std::string l0_base = basename_lower(atlas_sel.body_lod0_xds);
  const std::string l1_base = basename_lower(atlas_sel.body_lod1_xds);
  col.atlas_lod0 =
      (!l0_base.empty() && own.count(l0_base))
          ? l0_base
          : (own.count("nodamage_lod0.xds") ? "nodamage_lod0.xds" : (own.count("nodamage.xds") ? "nodamage.xds" : ""));
  col.atlas_lod = (!l1_base.empty() && own.count(l1_base))
                      ? l1_base
                      : (own.count("nodamage.xds") ? "nodamage.xds" : col.atlas_lod0);
  const auto swatches = catalog.query_car_oem_paints(info.car_id);
  if (swatches.empty()) {
    append_vfs_oem_colours(std::span<const shift::catalog::CatalogPaintSwatch>(&fallback, 1), col, info.colours, &own);
  } else {
    append_vfs_oem_colours(swatches, col, info.colours, &own);
  }

  std::array<float, 3> bmin{FLT_MAX, FLT_MAX, FLT_MAX};
  std::array<float, 3> bmax{-FLT_MAX, -FLT_MAX, -FLT_MAX};
  for (const auto& m : car_bake.models) {
    if (m.role != cars::bake::Role::kExterior && m.role != cars::bake::Role::kLod0) continue;
    for (const auto& p : m.parts) {
      const auto& verts = !p.lod0_vertices.empty() ? p.lod0_vertices : p.lod_vertices;
      for (const auto& v : verts) {
        for (size_t k = 0; k < 3u; ++k) {
          bmin[k] = std::min(bmin[k], v.position[k]);
          bmax[k] = std::max(bmax[k], v.position[k]);
        }
      }
    }
  }
  if (bmin[0] < bmax[0]) {
    const float hx = std::clamp(0.5f * (bmax[0] - bmin[0]), 0.70f, 1.35f);
    const float hy = std::clamp(0.5f * (bmax[1] - bmin[1]), 0.45f, 1.15f);
    const float hz = std::clamp(0.5f * (bmax[2] - bmin[2]), 1.60f, 3.10f);
    out_half_extents = {hx, hy, hz};
    info.has_body = true;
    apply_visual_stance(vg, info, hx, hz, bmin[1]);
    out_lift_y = info.lift;
    if (!vg.has_part_position[9]) info.part_positions[9] = {-hx * 0.38f, bmin[1] + hy * 0.42f, -0.05f};
  }
}

void load_shared_shader_settings(const VfsCarSource& shared, const shift::vfs::VirtualFileSystem& vfs,
                                 cars::ShaderSettingsSet& settings) {
  std::vector<uint8_t> bytes;
  auto read_shared_xml = [&](const std::string& member, std::string_view loose_fallback) -> std::string_view {
    bytes.clear();
    if (shared.read_member(member, bytes, vfs) && !bytes.empty()) {
      return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
    bytes.clear();
    if (!loose_fallback.empty() && vfs.read_file(loose_fallback, bytes, nullptr) && !bytes.empty()) {
      return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
    return {};
  };
  if (const std::string_view normal_xml =
          read_shared_xml("ShaderSettings/Normal.xml", "media/cars/shadersettings/normal.xml");
      !normal_xml.empty()) {
    if (cars::parse_shader_settings_xml(normal_xml, settings.normal)) {
      settings.metallic = settings.matte = settings.normal;
      settings.gauge_emissive_scale = settings.normal.gauge_emissive_scale;
      settings.loaded_from_xml = true;
    }
    settings.loaded_from_xml |= cars::parse_normal_cockpit_settings_xml(normal_xml, settings);
  }
  settings.loaded_from_xml |= cars::parse_shader_settings_xml(
      read_shared_xml("ShaderSettings/Metallic.xml", "media/cars/shadersettings/metallic.xml"), settings.metallic);
  settings.loaded_from_xml |= cars::parse_shader_settings_xml(
      read_shared_xml("ShaderSettings/Matte.xml", "media/cars/shadersettings/matte.xml"), settings.matte);
}

void load_vfs_car_paint_overrides(const VfsCarSource& src, const shift::vfs::VirtualFileSystem& vfs,
                                  VfsCarBakeBundle& out) {
  std::vector<uint8_t> bytes;
  auto read_xml = [&](const VfsCarSource& source, const std::string& member) -> std::string_view {
    bytes.clear();
    if (!source.read_member(member, bytes, vfs)) return {};
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
  };

  constexpr std::string_view prefix = "colorshadersettings";
  constexpr std::string_view suffix = ".xml";
  for (const auto& member : src.members) {
    const std::string name = basename_lower(member);
    if (name == "carattribs.xml") {
      const std::string_view cxml = read_xml(src, member);
      (void)parse_car_driver_attribs_xml(cxml, out.paint.driver_attribs);
      if (shift::core::lower_ascii(cxml).find("root_wing") != std::string::npos) out.paint.has_rear_wing_anim = true;
      continue;
    }
    if (name == "caranimationevents.xml") {
      const std::string axml = shift::core::lower_ascii(read_xml(src, member));
      if (axml.find("rearwing") != std::string::npos || axml.find("rear_wing") != std::string::npos) {
        out.paint.has_rear_wing_anim = true;
      }
      if (axml.find("headlight") != std::string::npos) out.paint.has_headlight_anim = true;
      if (axml.find("enginevent") != std::string::npos || axml.find("engine_vent") != std::string::npos) {
        out.paint.has_engine_vent_anim = true;
      }
      continue;
    }
    if (name == "shadersettings.xml" || name == "shadersettings_slod.xml") {
      (void)cars::parse_car_shader_settings_xml(read_xml(src, member), out.paint.overrides);
      continue;
    }
    if (name == "rimshadersettings.xml") {
      (void)cars::parse_rim_shader_settings_xml(read_xml(src, member), out.paint.overrides.rim);
      continue;
    }
    if (name == "brakeshadersettings.xml") {
      if (cars::parse_shader_settings_xml(read_xml(src, member), out.paint.overrides.brake.params)) {
        out.paint.overrides.brake.has_override = true;
        out.paint.overrides.loaded_any = true;
      }
      continue;
    }
    if (!name.starts_with(prefix) || !name.ends_with(suffix) || name.size() <= prefix.size() + suffix.size()) continue;
    const char* end = name.data() + name.size() - suffix.size();
    int sequence = 0;
    const auto parsed = std::from_chars(name.data() + prefix.size(), end, sequence);
    if (parsed.ec == std::errc{} && parsed.ptr == end && sequence >= 0 && sequence <= 256) {
      add_vfs_color_override(out.paint, out.car.car.colours, sequence, read_xml(src, member));
    }
  }
}

}  // namespace

bool build_car_bake_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const shift::catalog::IRacingCatalog& catalog,
                             std::string_view requested_car, std::string_view default_car, bool prefer_slod,
                             VfsCarBakeBundle& out, std::string& error, bool include_cockpit) {
  out = {};
  VfsCarSource src;
  if (!resolve_car_source(vfs, catalog, requested_car, default_car, prefer_slod, src)) {
    error = "VFS car archive not found for '" + std::string(requested_car) + "'";
    return false;
  }

  out.stats.media_name = src.media_name;
  out.stats.is_slod = shift::core::iends_with_ascii(src.media_name, "_slod");
  out.car.kind = cars::bake::Kind::kCar;
  decode_all_xds_into_bake(src, vfs, out.car, &out.stats);

  std::set<std::string> own_xds;
  for (const auto& t : out.car.textures) own_xds.insert(t.name);

  std::vector<std::string> exterior_first;
  std::vector<std::string> cockpit_later;
  for (const auto& m : src.members) {
    if (m.find('/') != std::string::npos || m.find('\\') != std::string::npos) continue;
    const std::string base = basename_lower(m);
    if (!shift::core::iends_with_ascii(base, ".carbin") || shift::core::istarts_with_ascii(base, "stripped_")) continue;
    if (shift::core::iends_with_ascii(base, "_cockpit.carbin") ||
        shift::core::iends_with_ascii(base, "_cockpit_s.carbin")) {
      if (include_cockpit) cockpit_later.push_back(m);
    } else {
      exterior_first.push_back(m);
    }
  }

  auto process_member = [&](const std::string& m) {
    const std::string base = basename_lower(m);
    cars::bake::Corner corner = cars::bake::Corner::kNone;
    const cars::bake::Role role = classify_carbin_role(base, corner);
    std::vector<uint8_t> raw;
    if (!src.read_member(m, raw, vfs)) return;
    cars::bake::Model mdl;
    if (convert_carbin_to_model(raw, base, role, corner, own_xds, mdl, &out.stats)) {
      if (role == cars::bake::Role::kLod0 || out.stats.carbin_member.empty()) out.stats.carbin_member = m;
      out.car.models.push_back(std::move(mdl));
    }
  };
  for (const auto& m : exterior_first) process_member(m);
  for (const auto& m : cockpit_later) process_member(m);

  if (out.car.models.empty()) {
    error = "no drawable .carbin models decoded for '" + src.media_name + "'";
    return false;
  }

  populate_car_info_defaults(src, catalog, out.car, out.body_lift_y, out.half_extents);

  // Reuse session-cached shared textures, base ShaderSettings XMLs, and tyre bakes.
  const auto cached_shared = get_or_build_vfs_car_shared_cache(vfs, [&vfs](VfsCarSharedPayload& p) {
    VfsCarSource shared_src;
    if (open_vfs_archive_or_dir(vfs, "media/cars", "shared", shared_src)) {
      p.shared.kind = cars::bake::Kind::kShared;
      decode_all_xds_into_bake(shared_src, vfs, p.shared, nullptr);
    }
    load_shared_shader_settings(shared_src, vfs, p.base_shader_settings);
    (void)load_wheel_or_tyre_from_vfs(vfs, cars::kTyreModel, true, p.tyre);
    if (!load_wheel_or_tyre_from_vfs(vfs, cars::kTyreTextures, true, p.tyre_textures)) {
      p.tyre_textures = p.tyre;
    }
  });
  out.shared = cached_shared->shared;
  out.tyre = cached_shared->tyre;
  out.tyre_textures = cached_shared->tyre_textures;
  out.paint.settings = cached_shared->base_shader_settings;
  load_vfs_car_paint_overrides(src, vfs, out);

  auto load_cached_wheel = [&vfs](std::string_view stem, cars::bake::Bake& dst) {
    return get_or_build_vfs_wheel_cache(
        vfs, stem, false,
        [&vfs, stem](cars::bake::Bake& b) { return load_wheel_or_tyre_from_vfs(vfs, stem, false, b); }, dst);
  };
  if (!out.car.car.wheel_media.empty()) {
    if (out.stats.is_slod) {
      out.stats.has_real_wheel_mesh = load_cached_wheel(out.car.car.wheel_media + "_slod", out.wheel);
    }
    if (!out.stats.has_real_wheel_mesh) {
      out.stats.has_real_wheel_mesh = load_cached_wheel(out.car.car.wheel_media, out.wheel);
    }
  }
  if (!out.stats.has_real_wheel_mesh) {
    for (const auto& wf : vfs.list_files("media/wheels")) {
      const std::string wl = shift::core::lower_ascii(wf);
      if (!shift::core::iends_with_ascii(wl, ".zip") || wl.find("tire") != std::string::npos) continue;
      const size_t sl = wf.find_last_of('/');
      const size_t dt = wf.find_last_of('.');
      if (sl != std::string::npos && dt != std::string::npos && dt > sl + 1u) {
        if (load_cached_wheel(wf.substr(sl + 1u, dt - sl - 1u), out.wheel)) {
          out.stats.has_real_wheel_mesh = true;
          break;
        }
      }
    }
  }
  return true;
}

}  // namespace carview
