#include "world/world_backend.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <unordered_set>

#include "fh1data/archive.h"
#include "fh1data/bytes.h"
#include "fm3_material_resolve.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/archive_extent_cache.h"
#include "world/collision_residency.h"
#include "world/open_world_async_streamer.h"
#include "world/streaming_policy.h"
#include "world/world.h"
#include "world/world_anim.h"
#include "world/world_decoded_batch_cache.h"
#include "world_backend_lod.h"
#include "world_bundle_textures.h"
#include "world_collision_filter.h"

namespace world {
namespace {
using shift::core::lower_ascii;
using shift::core::strip_xml_comments;
using shift::core::upper_ascii;
bool parse_finite_float(std::string_view sv, float& out) {
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
  if (sv.empty()) return false;
  std::string tmp(sv);
  char* end = nullptr;
  const float v = std::strtof(tmp.c_str(), &end);
  if (end == tmp.c_str() || !std::isfinite(v)) return false;
  out = v;
  return true;
}
bool find_xml_element_ci(std::string_view xml, std::string_view elem_name, std::string_view& out_tag_body,
                         std::string_view& out_inner) {
  const std::string low_xml = lower_ascii(xml);
  const std::string needle = "<" + lower_ascii(elem_name);
  size_t pos = 0;
  while ((pos = low_xml.find(needle, pos)) != std::string::npos) {
    const size_t after = pos + needle.size();
    if (after < low_xml.size() &&
        (std::isspace(static_cast<unsigned char>(low_xml[after])) || low_xml[after] == '>' || low_xml[after] == '/')) {
      const size_t gt = low_xml.find('>', after);
      if (gt == std::string::npos) return false;
      const bool self_closing = (gt > pos && low_xml[gt - 1] == '/');
      const size_t body_end = self_closing ? (gt - 1) : gt;
      out_tag_body = xml.substr(after, body_end - after);
      out_inner = {};
      if (!self_closing) {
        const std::string close_tag = "</" + lower_ascii(elem_name) + ">";
        const size_t close_pos = low_xml.find(close_tag, gt + 1);
        if (close_pos != std::string::npos) {
          out_inner = xml.substr(gt + 1, close_pos - (gt + 1));
        }
      }
      return true;
    }
    pos = after;
  }
  return false;
}
bool xml_attr_string_ci(std::string_view tag_body, std::string_view attr_name, std::string& out) {
  const std::string low_body = lower_ascii(tag_body);
  const std::string low_attr = lower_ascii(attr_name);
  size_t pos = 0;
  while ((pos = low_body.find(low_attr, pos)) != std::string::npos) {
    const bool start_ok = (pos == 0) || std::isspace(static_cast<unsigned char>(low_body[pos - 1]));
    size_t after = pos + low_attr.size();
    while (after < low_body.size() && std::isspace(static_cast<unsigned char>(low_body[after]))) ++after;
    if (start_ok && after < low_body.size() && low_body[after] == '=') {
      ++after;
      while (after < low_body.size() && std::isspace(static_cast<unsigned char>(low_body[after]))) ++after;
      if (after < tag_body.size() && (tag_body[after] == '"' || tag_body[after] == '\'')) {
        const char q = tag_body[after++];
        const size_t end_q = tag_body.find(q, after);
        if (end_q != std::string_view::npos) {
          out = std::string(tag_body.substr(after, end_q - after));
          return true;
        }
      }
    }
    pos += low_attr.size();
  }
  return false;
}
bool xml_attr_float_ci(std::string_view tag_body, std::string_view attr_name, float& out) {
  std::string raw;
  if (!xml_attr_string_ci(tag_body, attr_name, raw)) return false;
  return parse_finite_float(raw, out);
}
bool xml_any_attr_float_ci(std::string_view tag_body, std::initializer_list<const char*> names, float& out) {
  for (const char* n : names) {
    if (xml_attr_float_ci(tag_body, n, out)) return true;
  }
  return false;
}
bool xml_attr_bool_ci(std::string_view tag_body, std::initializer_list<const char*> names, bool& out) {
  std::string raw;
  for (const char* n : names) {
    if (xml_attr_string_ci(tag_body, n, raw)) {
      const std::string lo = lower_ascii(raw);
      if (lo == "1" || lo == "true" || lo == "yes" || lo == "on") {
        out = true;
        return true;
      }
      if (lo == "0" || lo == "false" || lo == "no" || lo == "off") {
        out = false;
        return true;
      }
      float v = 0.0f;
      if (parse_finite_float(lo, v)) {
        out = (v != 0.0f);
        return true;
      }
    }
  }
  return false;
}
bool xml_child_float_ci(std::string_view inner, std::initializer_list<const char*> names, float& out) {
  if (inner.empty()) return false;
  for (const char* n : names) {
    std::string_view cb, ci;
    if (find_xml_element_ci(inner, n, cb, ci)) {
      if (xml_any_attr_float_ci(cb, {"value", "val"}, out) || parse_finite_float(ci, out)) return true;
    }
  }
  return false;
}
std::array<float, 3> surface_debug_color(uint8_t surface) {
  switch (surface) {
    case 0:
    case 1: return {0.26f, 0.27f, 0.29f};  // asphalt
    case 2:
    case 3: return {0.65f, 0.18f, 0.16f};  // curb / rumble
    case 4:
    case 5: return {0.24f, 0.42f, 0.20f};  // grass
    case 6:
    case 7: return {0.58f, 0.50f, 0.36f};  // gravel / sand
    default: return {0.36f, 0.40f, 0.34f};
  }
}

std::array<float, 3> material_debug_color(std::string_view mat) {
  const std::string lo = lower_ascii(mat);
  if (lo.find("road") != std::string::npos || lo.find("asph") != std::string::npos ||
      lo.find("track") != std::string::npos) {
    return {0.24f, 0.25f, 0.27f};
  }
  if (lo.find("curb") != std::string::npos || lo.find("kerb") != std::string::npos) {
    return {0.72f, 0.20f, 0.18f};
  }
  if (lo.find("grass") != std::string::npos || lo.find("tree") != std::string::npos ||
      lo.find("foli") != std::string::npos) {
    return {0.24f, 0.44f, 0.20f};
  }
  if (lo.find("sand") != std::string::npos || lo.find("grav") != std::string::npos ||
      lo.find("dirt") != std::string::npos || lo.find("terr") != std::string::npos) {
    return {0.56f, 0.48f, 0.35f};
  }
  if (lo.find("wall") != std::string::npos || lo.find("barr") != std::string::npos ||
      lo.find("conc") != std::string::npos) {
    return {0.76f, 0.76f, 0.74f};
  }
  return {0.48f, 0.50f, 0.54f};
}
std::array<float, 3> tri_normal(const std::array<float, 3>& a, const std::array<float, 3>& b,
                                const std::array<float, 3>& c) {
  const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
  const float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
  const float nx = uy * vz - uz * vy;
  const float ny = uz * vx - ux * vz;
  const float nz = ux * vy - uy * vx;
  const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
  if (len > 1e-6f) return {nx / len, ny / len, nz / len};
  return {0.0f, 1.0f, 0.0f};
}
void expand_bounds(WorldBounds& b, const std::array<float, 3>& p) {
  if (!b.valid) {
    b.min_pt = p;
    b.max_pt = p;
    b.valid = true;
    return;
  }
  for (int k = 0; k < 3; ++k) {
    b.min_pt[size_t(k)] = std::min(b.min_pt[size_t(k)], p[size_t(k)]);
    b.max_pt[size_t(k)] = std::max(b.max_pt[size_t(k)], p[size_t(k)]);
  }
}
uint32_t read_fpvs_version(std::span<const uint8_t> bytes) {
  return (bytes.size() >= 8 && std::memcmp(bytes.data(), "FPVS", 4) == 0) ? fh1::load_be32(bytes.data() + 4) : 0;
}
bool is_placeholder_texture_id(uint32_t id) {
  return id == 0u || id == 0x00002CA5u || id == 0x00002CA6u || id == 0x00002CA7u || id == 0x00002CA9u;
}
using world_bundle::index_zip_textures;
using world_bundle::parse_hex_texture_basename;
void index_vfs_track_files(const std::vector<std::string>& vfs_files,
                           std::unordered_map<uint32_t, std::string>& tex_map,
                           std::unordered_map<std::string, std::string>& basename_map,
                           std::vector<std::string>& rmb_list) {
  tex_map.clear();
  basename_map.clear();
  rmb_list.clear();
  for (const auto& p : vfs_files) {
    const size_t slash = p.rfind('/');
    const std::string_view leaf =
        (slash == std::string::npos) ? std::string_view(p) : std::string_view(p).substr(slash + 1);
    if (!leaf.empty()) basename_map.emplace(lower_ascii(leaf), p);
    const std::string lo = lower_ascii(leaf);
    if (lo.ends_with(".rmb.bin")) {
      rmb_list.push_back(p);
      continue;
    }
    uint32_t id = 0;
    bool is_bix = false;
    bool is_base = false;
    if (!parse_hex_texture_basename(leaf, id, is_bix, is_base) || is_base) continue;
    auto it = tex_map.find(id);
    if (it == tex_map.end() || is_bix) tex_map[id] = p;
  }
}
uint32_t parse_rmb_model_number(std::string_view member_name) {
  const size_t slash = member_name.find_last_of("/\\");
  std::string_view leaf = (slash == std::string_view::npos) ? member_name : member_name.substr(slash + 1);
  constexpr std::string_view kSuffix = ".rmb.bin";
  if (leaf.size() <= kSuffix.size()) return 0;
  std::string_view stem = leaf.substr(0, leaf.size() - kSuffix.size());
  size_t end = stem.size();
  while (end > 0 && !std::isdigit(static_cast<unsigned char>(stem[end - 1]))) {
    // Allow `.sky` before digits only if digits sit before `.sky`
    if (end >= 4 && lower_ascii(stem.substr(end - 4, 4)) == ".sky") {
      end -= 4;
      continue;
    }
    break;
  }
  size_t start = end;
  while (start > 0 && std::isdigit(static_cast<unsigned char>(stem[start - 1]))) --start;
  if (start == end) return 0;
  return static_cast<uint32_t>(std::strtoul(std::string(stem.substr(start, end - start)).c_str(), nullptr, 10));
}
// Lightweight fallback PVS texture-table recovery when FPVS version (e.g. FM3 0x18 or FH2 0x33)
// differs from FH1's exact 28-byte record signature. Matches record IDs against real textures in bin.zip.
std::vector<uint32_t> recover_fallback_pvs_textures(std::span<const uint8_t> pvs_bytes,
                                                    const std::unordered_map<uint32_t, std::string>& zip_tex_map) {
  std::vector<uint32_t> out;
  if (pvs_bytes.size() < 64 || zip_tex_map.empty()) return out;
  const size_t scan_limit = std::min<size_t>(pvs_bytes.size(), 1u << 20);
  constexpr size_t kStrides[] = {28, 24, 20, 16, 32};
  size_t best_hits = 0;
  for (size_t stride : kStrides) {
    for (size_t p = 8; p + 4 + stride * 4 <= scan_limit; p += 1) {
      const uint32_t n = fh1::load_be32(&pvs_bytes[p]);
      if (n < 4u || n > 65536u) continue;
      if (p + 4 + size_t(n) * stride > pvs_bytes.size()) continue;
      // Quick filter on first 2 records before full verification.
      const uint32_t id0 = fh1::load_be32(&pvs_bytes[p + 4]);
      const uint32_t id1 = fh1::load_be32(&pvs_bytes[p + 4 + stride]);
      const bool seq_idx =
          (stride >= 8 && fh1::load_be32(&pvs_bytes[p + 8]) == 0u && fh1::load_be32(&pvs_bytes[p + 8 + stride]) == 1u);
      if (!seq_idx && zip_tex_map.find(id0) == zip_tex_map.end() && zip_tex_map.find(id1) == zip_tex_map.end()) {
        continue;
      }
      const uint32_t sample_n = std::min<uint32_t>(n, 32u);
      size_t hits = 0;
      size_t seq_ok = 0;
      for (uint32_t k = 0; k < sample_n; ++k) {
        const size_t rec_off = p + 4 + size_t(k) * stride;
        const uint32_t id = fh1::load_be32(&pvs_bytes[rec_off]);
        if (zip_tex_map.find(id) != zip_tex_map.end()) ++hits;
        if (stride >= 8 && fh1::load_be32(&pvs_bytes[rec_off + 4]) == k) ++seq_ok;
      }
      const bool valid_table =
          (hits >= 4u && hits * 3u >= sample_n) || (seq_ok == sample_n && hits >= 2u);
      if (!valid_table) continue;
      // Count full-table hits.
      size_t total_hits = 0;
      std::vector<uint32_t> cand(n, 0u);
      for (uint32_t k = 0; k < n; ++k) {
        const uint32_t id = fh1::load_be32(&pvs_bytes[p + 4 + size_t(k) * stride]);
        cand[k] = id;
        if (zip_tex_map.find(id) != zip_tex_map.end()) ++total_hits;
      }
      if (total_hits > best_hits) {
        best_hits = total_hits;
        out = std::move(cand);
        if (best_hits >= 16u && best_hits * 2u >= n) return out;
      }
    }
  }
  return out;
}
std::string clean_effect_name(std::string_view path) {
  size_t start = path.find_last_of("\\/");
  start = (start == std::string_view::npos) ? 0 : start + 1;
  std::string name = upper_ascii(path.substr(start));
  if (name.size() > 6 && name.ends_with(".FXOBJ")) name.resize(name.size() - 6);
  else if (name.size() > 3 && name.ends_with(".FX")) name.resize(name.size() - 3);
  return name;
}
// Fallback material/effect/UV parser for FM3 kind == 4 .rmb.bin tails when FH1 kind == 6
// parse_render_materials() tag expectations differ.
bool parse_fm3_rmb_materials_fallback(std::span<const uint8_t> data, fh1::RenderModel& rmb,
                                      const std::unordered_map<uint32_t, std::string>& zip_tex_map) {
  if (rmb.geometry_end >= data.size()) return false;
  auto read_str_safe = [&](fh1::BeReader& r, std::string& s) -> bool {
    if (r.remaining() < 4) return false;
    const uint32_t len = r.u32();
    if (len == 0 || len > 512 || len > r.remaining()) return false;
    auto raw = r.raw(len);
    s.assign(reinterpret_cast<const char*>(raw.data()), raw.size());
    while (!s.empty() && s.back() == '\0') s.pop_back();
    if (s.empty()) return false;
    for (unsigned char c : s) {
      if (c < 32 || c > 126) return false;
    }
    return true;
  };

  // Pass 1: Structured material section variants (FM3 leads with 5 '1's, FH1/FH2 with 4).
  constexpr int kLeadCounts[] = {5, 4, 3, 2, 1, 0};
  constexpr uint32_t kMatTags[] = {3u, 2u, 1u};
  for (int lead : kLeadCounts) {
    for (uint32_t mtag : kMatTags) {
      for (bool has_word2 : {true, false}) {
        try {
          fh1::BeReader r(data, rmb.geometry_end);
          bool lead_ok = true;
          for (int i = 0; i < lead; ++i) {
            const uint32_t w = r.u32();
            if (w > 4u) {
              lead_ok = false;
              break;
            }
          }
          if (!lead_ok || r.remaining() < 4) continue;
          const uint32_t mat_count = r.u32();
          if (mat_count == 0u || mat_count > 2048u) continue;
          std::vector<fh1::RmbMaterial> mats(mat_count);
          bool ok = true;
          for (auto& mat : mats) {
            if (r.remaining() < 8 || r.u32() != mtag) {
              ok = false;
              break;
            }
            mat.effect = r.u32();
            if (has_word2) {
              if (r.remaining() < 4 || r.u32() > 4u) {
                ok = false;
                break;
              }
            }
            // Vertex constants: tag(1), count, float4[count]
            if (r.remaining() < 8 || r.u32() != 1u) {
              ok = false;
              break;
            }
            const uint32_t nvc = r.u32();
            if (nvc > 128u || size_t(nvc) * 16u > r.remaining()) {
              ok = false;
              break;
            }
            mat.vertex_constants.resize(nvc);
            for (auto& c : mat.vertex_constants)
              for (float& v : c) v = r.f32();
            // Pixel constants: tag(1), count, float4[count]
            if (r.remaining() < 8 || r.u32() != 1u) {
              ok = false;
              break;
            }
            const uint32_t npc = r.u32();
            if (npc > 128u || size_t(npc) * 16u > r.remaining()) {
              ok = false;
              break;
            }
            mat.pixel_constants.resize(npc);
            for (auto& c : mat.pixel_constants)
              for (float& v : c) v = r.f32();
            // Texture slots: tag(1), count, i32[count]
            if (r.remaining() < 8 || r.u32() != 1u) {
              ok = false;
              break;
            }
            const uint32_t nslots = r.u32();
            if (nslots > 32u || size_t(nslots) * 4u > r.remaining()) {
              ok = false;
              break;
            }
            mat.slots.resize(nslots);
            for (auto& s : mat.slots) s = int32_t(r.u32());
          }
          if (!ok || r.remaining() < 8 || r.u32() != 1u) continue;
          const uint32_t eff_count = r.u32();
          if (eff_count == 0u || eff_count > 1024u) continue;
          std::vector<std::string> effs;
          effs.reserve(eff_count);
          for (uint32_t i = 0; i < eff_count; ++i) {
            std::string ep;
            if (!read_str_safe(r, ep)) {
              ok = false;
              break;
            }
            effs.push_back(clean_effect_name(ep));
          }
          if (!ok) continue;
          for (const auto& mat : mats) {
            if (mat.effect >= effs.size()) {
              ok = false;
              break;
            }
          }
          if (!ok) continue;

          rmb.materials = std::move(mats);
          rmb.effects = std::move(effs);
          // Also scan remaining bytes for PM4 uvOffsetScale writes.
          size_t submeshes = 0;
          for (const auto& o : rmb.objects) submeshes += o.submeshes.size();
          for (size_t at = r.at(); at + 36 <= data.size() && rmb.uv_offset_scale.size() < submeshes; ++at) {
            const uint32_t hdr = fh1::load_be32(&data[at]);
            if (hdr != 0x000F4000u && hdr != 0x001F4000u) continue;
            bool ones = true;
            for (int k = 0; k < 4; ++k) ones = ones && (fh1::load_bef32(&data[at + 20 + 4 * size_t(k)]) == 1.0f);
            if (!ones) continue;
            rmb.uv_offset_scale.push_back({fh1::load_bef32(&data[at + 4]), fh1::load_bef32(&data[at + 8]),
                                           fh1::load_bef32(&data[at + 12]), fh1::load_bef32(&data[at + 16])});
            at += 35;
          }
          if (!rmb.uv_offset_scale.empty() && rmb.uv_offset_scale.size() < submeshes) {
            rmb.uv_offset_scale.resize(submeshes, {0.0f, 0.0f, 1.0f, 1.0f});
          }
          return true;
        } catch (...) {
          continue;
        }
      }
    }
  }

  // Pass 2: Scan tail for length-prefixed .fx/.fxobj effect paths, PM4 uvOffsetScale writes,
  // and direct texture ID hits present in this track's bin.zip.
  const size_t tail_start = rmb.geometry_end;
  size_t submeshes = 0;
  for (const auto& o : rmb.objects) submeshes += o.submeshes.size();
  for (size_t at = tail_start; at + 36 <= data.size() && rmb.uv_offset_scale.size() < submeshes; ++at) {
    const uint32_t hdr = fh1::load_be32(&data[at]);
    if (hdr != 0x000F4000u && hdr != 0x001F4000u) continue;
    bool ones = true;
    for (int k = 0; k < 4; ++k) ones = ones && (fh1::load_bef32(&data[at + 20 + 4 * size_t(k)]) == 1.0f);
    if (!ones) continue;
    rmb.uv_offset_scale.push_back({fh1::load_bef32(&data[at + 4]), fh1::load_bef32(&data[at + 8]),
                                   fh1::load_bef32(&data[at + 12]), fh1::load_bef32(&data[at + 16])});
    at += 35;
  }

  // Scan for length-prefixed `.fx` / `.fxobj` strings.
  for (size_t at = tail_start; at + 8 <= data.size(); ++at) {
    const uint32_t len = fh1::load_be32(&data[at]);
    if (len < 4 || len > 256 || at + 4 + len > data.size()) continue;
    std::string_view sv(reinterpret_cast<const char*>(&data[at + 4]), len);
    while (!sv.empty() && sv.back() == '\0') sv.remove_suffix(1);
    if (sv.size() < 4) continue;
    const std::string lo = lower_ascii(sv);
    if (!lo.ends_with(".fx") && !lo.ends_with(".fxobj")) continue;
    bool printable = true;
    for (unsigned char c : sv) {
      if (c < 32 || c > 126) {
        printable = false;
        break;
      }
    }
    if (printable) {
      rmb.effects.push_back(clean_effect_name(sv));
      at += 3 + len;
    }
  }

  // Scan for direct 32-bit texture hash IDs matching bin.zip _0x%08X.{bix,bin}.
  if (!zip_tex_map.empty() && rmb.materials.empty()) {
    std::vector<uint32_t> found_ids;
    std::unordered_set<uint32_t> seen;
    for (size_t at = tail_start; at + 4 <= data.size(); at += 4) {
      const uint32_t id = fh1::load_be32(&data[at]);
      if (id == 0u || is_placeholder_texture_id(id)) continue;
      if (zip_tex_map.find(id) != zip_tex_map.end() && seen.insert(id).second) {
        found_ids.push_back(id);
      }
    }
    if (!found_ids.empty()) {
      const size_t nmat = std::max<size_t>(submeshes, found_ids.size());
      rmb.materials.resize(nmat);
      for (size_t i = 0; i < nmat; ++i) {
        rmb.materials[i].effect = rmb.effects.empty() ? 0u : uint32_t(i % rmb.effects.size());
        rmb.materials[i].slots.push_back(int32_t(found_ids[i % found_ids.size()]));
      }
    }
  }

  return !rmb.materials.empty() || !rmb.effects.empty() || !rmb.uv_offset_scale.empty();
}

uint32_t classify_material_flags(std::string_view effect_name, std::string_view sub_material, std::string_view tex_hint,
                                 bool is_sky_model, bool has_texture) {
  uint32_t flags = 0;
  if (has_texture) flags |= kMatTextured;
  if (is_sky_model) flags |= kMatSky;

  std::string up = upper_ascii(effect_name);
  up.push_back(' ');
  up += upper_ascii(sub_material);
  if (!tex_hint.empty()) {
    up.push_back(' ');
    up += upper_ascii(tex_hint);
  }
  auto has_tok = [&](const char* tok) { return up.find(tok) != std::string::npos; };
  auto has_word = [&](std::string_view tok) {
    size_t pos = 0;
    while ((pos = up.find(tok, pos)) != std::string::npos) {
      const bool left_ok = (pos == 0) || !std::isalpha(static_cast<unsigned char>(up[pos - 1]));
      const size_t end = pos + tok.size();
      const bool right_ok = (end == up.size()) || !std::isalpha(static_cast<unsigned char>(up[end]));
      if (left_ok && right_ok) return true;
      pos += tok.size();
    }
    return false;
  };

  if (has_tok("SKY")) flags |= kMatSky;
  if (has_tok("H_ROAD") || has_tok("ROAD") || has_tok("ASPH") || has_tok("TARMAC") || has_tok("COBBLE") ||
      has_tok("PAVEMENT") || has_tok("TRACK_SURFACE") || has_tok("CURB") || has_tok("KERB") || has_tok("SIDEWALK") ||
      has_tok("STREET"))
    flags |= kMatRoad;
  const bool is_water_shader =
      has_tok("SEA_ANIM") || has_tok("LAKE_ANIM") || has_tok("H_WATER") || has_tok("WATER_SURF");
  const bool is_explicit_water =
      is_water_shader ||
      (effect_name.empty() && ((flags & kMatRoad) == 0u) && !has_tok("TERR") && !has_tok("WALL") &&
       !has_tok("BRIDGE") && !has_tok("BUILD") &&
       (has_tok("OCEAN") || has_tok("SEAWATER") || has_tok("DEEPSEA") || has_word("LAKE") || has_word("POND") ||
        has_word("RIVER") || has_word("SEA") || (has_word("WATER") && !has_tok("WATERMARK"))));
  if (is_explicit_water) flags |= kMatWater;
  if (has_tok("DECAL") || has_tok("_BIAS") || has_tok("SKID") || has_tok("MARKING") || has_tok("STRIPE") ||
      has_tok("LINE_MARK") || has_tok("CROSSWALK"))
    flags |= kMatDecal;
  const bool is_terrain_eff = up.rfind("H_BLND", 0) == 0 || up.rfind("H_VBLND", 0) == 0 || up.rfind("H_ROAD", 0) == 0 ||
                              up.rfind("TERR_", 0) == 0 || up.rfind("ROAD_", 0) == 0 || up.rfind("SHLDR_", 0) == 0 ||
                              up.rfind("RDEDG_", 0) == 0;
  const bool is_bark = has_tok("BARK") || has_tok("TRUNK") || has_tok("WOOD") || has_tok("LOG") || has_tok("STUMP");
  const bool is_foliage =
      !is_terrain_eff && !is_bark &&
      (has_tok("TREE") || has_tok("LEAF") || has_tok("LEAVES") || has_tok("FOLI") || has_tok("CYPRESS") ||
       has_tok("BUSH") || has_tok("SHRUB") || has_tok("VINE") || has_tok("HEDGE") || has_tok("BRANCH") ||
       has_tok("OLIVE") || has_tok("PINE") || has_tok("PALM") || has_tok("CANOPY") || has_tok("IVY") ||
       (has_tok("GRASS") && !has_tok("TERR")));
  if (is_foliage) flags |= (kMatFoliage | kMatCutout);
  const bool is_alpha_blend_eff =
      has_tok("ALPHABLEND") || has_tok("H_VBLND") || has_tok("DECAL") || has_tok("ADD_") || is_explicit_water;
  if (!is_alpha_blend_eff &&
      (has_tok("_OPAC") ||
       (!is_terrain_eff && (has_tok("ALPHATEST") || has_tok("CUTOUT") || has_tok("FENCE") || has_tok("CHAINLINK") ||
                            has_tok("GRATE") || has_tok("RAILING") || has_tok("BUNTING") || has_tok("ANIM_FLAG")))))
    flags |= kMatCutout;
  if (has_tok("DAYNIGHTEMISSIVE") || has_tok("TEXEMISSIVE") || has_tok("H_DIFF_EMISSIVE") ||
      has_tok("H_INT_DIFF_EMISSIVE") || has_tok("_EMISSIVE") || has_tok("EMIS") || has_tok("GLOW") ||
      has_tok("NEON") || has_tok("HEADLIGHT") || has_tok("LAMP") || has_tok("LED") || has_tok("COUNTDOWN") ||
      has_tok("FLIPBOOK")) {
    flags |= kMatEmissive;
  }
  return flags;
}

bool has_any_substr(std::string_view s, std::initializer_list<const char*> toks) {
  return std::any_of(toks.begin(), toks.end(), [s](const char* t) { return s.find(t) != std::string_view::npos; });
}
bool skipped_visual_object(std::string_view name, bool is_showroom) {
  return is_skipped_world_visual_object(name, is_showroom);
}

bool decode_xds_bytes_to_world_texture(std::span<const uint8_t> xds_bytes, fh1::WorldTexture& out, std::string* error) {
  fh1::XdsBlocks blocks;
  if (!fh1::extract_xds_blocks(xds_bytes, blocks, error)) return false;
  out.width = blocks.header.width;
  out.height = blocks.header.height;
  out.levels = blocks.header.levels;
  out.format.format = blocks.header.format;
  out.format.endian = blocks.header.endian;
  out.format.tiled = blocks.header.tiled;
  out.format.gamma = blocks.header.gamma;
  out.format.sign = blocks.header.sign;
  out.blocks = std::move(blocks);
  return out.width > 0 && out.height > 0 && !out.blocks.levels.empty();
}

bool decode_world_texture_from_zip(const shift::vfs::StreamingZipArchive* bin_zip,
                                   const fh1::PvsObjectTable& pvs_table,
                                   const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                                   uint32_t tex_record_id, std::string_view member_hint,
                                   fh1::WorldTexture& out, std::string* error) {
  out = fh1::WorldTexture{};
  if (!bin_zip || !bin_zip->is_open()) {
    if (error) *error = "world bin.zip is not open";
    return false;
  }

  auto try_decode_member = [&](std::string_view member_name) -> bool {
    if (member_name.empty()) return false;
    std::string resolved;
    if (bin_zip->has_member(member_name)) {
      resolved = shift::vfs::normalize_vpath(member_name);
    } else if (!bin_zip->find_by_basename(member_name, resolved)) {
      return false;
    }
    if (resolved.ends_with(".bix")) {
      std::string header_mem = resolved;
      std::string base_mem;
      if (resolved.ends_with("_b.bix")) {
        base_mem = resolved;
        header_mem = resolved.substr(0, resolved.size() - 6) + ".bix";
      } else {
        base_mem = resolved.substr(0, resolved.size() - 4) + "_b.bix";
      }
      std::vector<uint8_t> bix_bytes, base_bytes;
      if (!bin_zip->read_member(header_mem, bix_bytes, error)) return false;
      std::string resolved_base;
      if (bin_zip->has_member(base_mem)) {
        (void)bin_zip->read_member(base_mem, base_bytes, nullptr);
      } else if (bin_zip->find_by_basename(base_mem, resolved_base)) {
        (void)bin_zip->read_member(resolved_base, base_bytes, nullptr);
      }
      return decode_bix_safe(bix_bytes, base_bytes, out, error);
    }
    if (resolved.ends_with(".bin")) {
      std::vector<uint8_t> caff_bytes;
      if (!bin_zip->read_member(resolved, caff_bytes, error)) return false;
      return fh1::decode_caff(caff_bytes, out, error);
    }
    if (resolved.ends_with(".xds")) {
      std::vector<uint8_t> xds_bytes;
      if (!bin_zip->read_member(resolved, xds_bytes, error)) return false;
      return decode_xds_bytes_to_world_texture(xds_bytes, out, error);
    }
    return false;
  };

  if (!member_hint.empty()) {
    if (world_bundle::try_decode_bundle_hint(*bin_zip, member_hint, out, error)) return true;
    if (try_decode_member(member_hint)) return true;
  }

  auto try_decode_hex_id = [&](uint32_t hex_id) -> bool {
    if (hex_id == 0u || is_placeholder_texture_id(hex_id)) return false;
    auto it = zip_tex_map.find(hex_id);
    if (it != zip_tex_map.end() && try_decode_member(it->second)) return true;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "_0x%08x.bix", hex_id);
    if (try_decode_member(buf)) return true;
    std::snprintf(buf, sizeof(buf), "_0x%08x.bin", hex_id);
    if (try_decode_member(buf)) return true;
    return false;
  };

  if (tex_record_id != 0u && try_decode_hex_id(tex_record_id)) {
    return true;
  }

  if (tex_record_id < pvs_table.textures.size()) {
    const auto& pt = pvs_table.textures[tex_record_id];
    if (try_decode_hex_id(pt.id)) return true;
  }

  if (error && error->empty()) {
    *error = "world texture not found for id " + std::to_string(tex_record_id);
  }
  return false;
}

bool decode_world_texture_from_vfs(const shift::vfs::VirtualFileSystem* vfs,
                                   const std::unordered_map<std::string, std::string>& basename_map,
                                   const fh1::PvsObjectTable& pvs_table,
                                   const std::unordered_map<uint32_t, std::string>& zip_tex_map, uint32_t tex_record_id,
                                   std::string_view member_hint, fh1::WorldTexture& out, std::string* error,
                                   std::string_view track_dir = {}) {
  out = fh1::WorldTexture{};
  if (!vfs) {
    if (error) *error = "world VFS is not open";
    return false;
  }

  auto resolve_vpath = [&](std::string_view name, std::string& resolved) -> bool {
    if (name.empty()) return false;
    const std::string norm = shift::vfs::normalize_vpath(name);
    if (vfs->exists(norm)) {
      resolved = norm;
      return true;
    }
    const size_t slash = norm.rfind('/');
    const std::string leaf = (slash == std::string::npos) ? norm : norm.substr(slash + 1);
    auto it = basename_map.find(leaf);
    if (it != basename_map.end() && vfs->exists(it->second)) {
      resolved = it->second;
      return true;
    }
    return false;
  };

  auto try_decode_member = [&](std::string_view member_name) -> bool {
    std::string resolved;
    if (!resolve_vpath(member_name, resolved)) return false;
    if (resolved.ends_with(".bix")) {
      std::string header_mem = resolved;
      std::string base_mem;
      if (resolved.ends_with("_b.bix")) {
        base_mem = resolved;
        header_mem = resolved.substr(0, resolved.size() - 6) + ".bix";
      } else {
        base_mem = resolved.substr(0, resolved.size() - 4) + "_b.bix";
      }
      std::vector<uint8_t> bix_bytes, base_bytes;
      if (!vfs->read_file(header_mem, bix_bytes, error)) return false;
      std::string resolved_base;
      if (resolve_vpath(base_mem, resolved_base)) {
        (void)vfs->read_file(resolved_base, base_bytes, nullptr);
      }
      return decode_bix_safe(bix_bytes, base_bytes, out, error);
    }
    if (resolved.ends_with(".bin")) {
      std::vector<uint8_t> caff_bytes;
      if (!vfs->read_file(resolved, caff_bytes, error)) return false;
      return fh1::decode_caff(caff_bytes, out, error);
    }
    if (resolved.ends_with(".xds")) {
      std::vector<uint8_t> xds_bytes;
      if (!vfs->read_file(resolved, xds_bytes, error)) return false;
      return decode_xds_bytes_to_world_texture(xds_bytes, out, error);
    }
    return false;
  };

  auto try_decode_zip_member = [&](std::string_view archive_vpath, std::string_view inner_member) -> bool {
    if (archive_vpath.empty() || inner_member.empty()) return false;
    const std::string norm_arch = shift::vfs::normalize_vpath(archive_vpath);
    if (!vfs->exists(norm_arch)) return false;
    std::string resolved_inner = shift::vfs::normalize_vpath(inner_member);
    std::vector<uint8_t> bytes;
    bool got = vfs->read_nested_member(norm_arch, resolved_inner, bytes, nullptr);
    if (!got) {
      shift::vfs::StreamingZipArchive szip;
      if (!szip.open(*vfs, norm_arch, nullptr)) return false;
      std::string found;
      if (szip.has_member(resolved_inner)) {
        got = szip.read_member(resolved_inner, bytes, error);
      } else if (szip.find_by_basename(inner_member, found)) {
        resolved_inner = found;
        got = szip.read_member(resolved_inner, bytes, error);
      }
      if (!got) return false;
    }
    const std::string lo_inner = lower_ascii(resolved_inner);
    if (lo_inner.ends_with(".xds")) {
      return decode_xds_bytes_to_world_texture(bytes, out, error);
    }
    if (lo_inner.ends_with(".bin")) {
      return fh1::decode_caff(bytes, out, error);
    }
    if (lo_inner.ends_with(".bix")) {
      std::string header_mem = resolved_inner;
      std::string base_mem;
      if (lo_inner.ends_with("_b.bix")) {
        base_mem = resolved_inner;
        header_mem = resolved_inner.substr(0, resolved_inner.size() - 6) + ".bix";
        (void)vfs->read_nested_member(norm_arch, header_mem, bytes, nullptr);
      } else {
        base_mem = resolved_inner.substr(0, resolved_inner.size() - 4) + "_b.bix";
      }
      std::vector<uint8_t> base_bytes;
      (void)vfs->read_nested_member(norm_arch, base_mem, base_bytes, nullptr);
      return decode_bix_safe(bytes, base_bytes, out, error);
    }
    return false;
  };

  if (!member_hint.empty()) {
    if (world_bundle::try_decode_bundle_hint({nullptr, vfs, track_dir}, member_hint, out, error)) return true;
    const size_t sep = member_hint.find("::");
    if (sep != std::string_view::npos) {
      if (try_decode_zip_member(member_hint.substr(0, sep), member_hint.substr(sep + 2))) return true;
    } else {
      if (try_decode_member(member_hint)) return true;
      if (lower_ascii(member_hint).ends_with(".xds")) {
        if (try_decode_zip_member("media/animatedobjects.zip", member_hint)) return true;
        if (try_decode_zip_member("animatedobjects.zip", member_hint)) return true;
      }
    }
  }

  auto try_decode_hex_id = [&](uint32_t hex_id) -> bool {
    if (hex_id == 0u || is_placeholder_texture_id(hex_id)) return false;
    auto it = zip_tex_map.find(hex_id);
    if (it != zip_tex_map.end() && try_decode_member(it->second)) return true;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "_0x%08x.bix", hex_id);
    if (try_decode_member(buf)) return true;
    std::snprintf(buf, sizeof(buf), "_0x%08x.bin", hex_id);
    if (try_decode_member(buf)) return true;
    return false;
  };

  if (tex_record_id != 0u && try_decode_hex_id(tex_record_id)) return true;
  if (tex_record_id < pvs_table.textures.size()) {
    if (try_decode_hex_id(pvs_table.textures[tex_record_id].id)) return true;
  }
  if (error && error->empty()) {
    *error = "world texture not found in VFS for id " + std::to_string(tex_record_id);
  }
  return false;
}

void append_rmb_triangles(const fh1::RenderModel& rmb, bool negate_z, std::vector<WorldTriangle>& dst,
                          WorldBounds& bounds) {
  for (const auto& obj : rmb.objects) {
    if (obj.vertex_count == 0 || obj.stride < 12) continue;
    for (const auto& sub : obj.submeshes) {
      const auto col = material_debug_color(sub.material);
      const auto tris = fh1::rmb_triangle_list(sub);
      for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        const uint32_t i0 = tris[i], i1 = tris[i + 1], i2 = tris[i + 2];
        if (i0 >= obj.vertex_count || i1 >= obj.vertex_count || i2 >= obj.vertex_count) continue;
        if (i0 == i1 || i1 == i2 || i0 == i2) continue;
        auto a = obj.position(i0);
        auto b = obj.position(i1);
        auto c = obj.position(i2);
        if (negate_z) {
          a[2] = -a[2];
          b[2] = -b[2];
          c[2] = -c[2];
          std::swap(b, c);
        }
        WorldTriangle t;
        t.a = a;
        t.b = b;
        t.c = c;
        t.normal = tri_normal(a, b, c);
        t.color = col;
        dst.push_back(t);
        expand_bounds(bounds, a);
        expand_bounds(bounds, b);
        expand_bounds(bounds, c);
      }
    }
  }
}

void ensure_rmb_materials_parsed(std::span<const uint8_t> raw_bytes, fh1::RenderModel& rmb,
                                 const std::unordered_map<uint32_t, std::string>& zip_tex_map) {
  if (rmb.materials.empty() && rmb.effects.empty() && rmb.geometry_end < raw_bytes.size()) {
    if (!fh1::parse_render_materials(raw_bytes, rmb, nullptr)) {
      (void)parse_fm3_rmb_materials_fallback(raw_bytes, rmb, zip_tex_map);
    }
  }
}

void append_rmb_visual_batches(const fh1::RenderModel& rmb, std::span<const uint8_t> raw_bytes,
                               std::string_view member_name, bool negate_z, bool is_showroom,
                               const fh1::Placement* placement, const fh1::PvsObjectTable* pvs_table,
                               const std::vector<uint32_t>* fallback_pvs_tex_ids,
                               const std::unordered_map<uint32_t, std::string>& zip_tex_map,
                               const world_bundle::BundleSource& bundle_src, std::vector<WorldVisualBatch>& out_batches,
                               WorldBounds& bounds, size_t& total_tris, size_t max_tris,
                               const CircuitTrackLighting* lighting = nullptr,
                               const WorldBackendLodFilter* cross_chunk_lod = nullptr, bool is_secondary_chunk = false,
                               const PvsLodSpec* chunk_pvs_lod = nullptr) {
  const std::string mem_lo = lower_ascii(member_name);
  const bool is_sky_model = (mem_lo.find(".sky.") != std::string::npos);
  const uint32_t model_num = parse_rmb_model_number(member_name);

  const std::vector<uint32_t>* model_tex_list = nullptr;
  const std::vector<uint32_t>* model_eff_list = nullptr;
  if (pvs_table && is_sky_model && !pvs_table->sky_textures.empty()) {
    model_tex_list = &pvs_table->sky_textures;
  } else if (pvs_table && !is_sky_model) {
    const size_t list_idx = pvs_table->model_lists_zero_based ? size_t(model_num)
                                                              : (model_num >= 1u ? size_t(model_num - 1u) : size_t(-1));
    if (list_idx < pvs_table->model_textures.size()) model_tex_list = &pvs_table->model_textures[list_idx];
    if (list_idx < pvs_table->model_effects.size()) model_eff_list = &pvs_table->model_effects[list_idx];
  }

  bool flip_winding = negate_z;
  if (placement) {
    const auto& L = placement->linear;
    const double det = L[0][0] * (L[1][1] * L[2][2] - L[1][2] * L[2][1]) -
                       L[0][1] * (L[1][0] * L[2][2] - L[1][2] * L[2][0]) +
                       L[0][2] * (L[1][0] * L[2][1] - L[1][1] * L[2][0]);
    if (det < 0.0) flip_winding = !flip_winding;
  }

  const auto min_lod_by_family = compute_rmb_min_lod_by_family(rmb, is_sky_model, is_showroom, &skipped_visual_object);
  const auto uv_draw_index = world_bundle::compute_rmb_uv_draw_index(rmb);

  size_t sub_cursor = 0;
  for (const auto& obj : rmb.objects) {
    const size_t first_sub = sub_cursor;
    sub_cursor += obj.submeshes.size();
    if (obj.vertex_count == 0 || obj.stride < 12) continue;
    if (!is_sky_model && skipped_visual_object(obj.name, is_showroom)) continue;

    int lod_lvl = -1;
    const std::string lod_fam = extract_lod_family(obj.name, lod_lvl);
    if (lod_lvl >= 0) {
      if (auto it = min_lod_by_family.find(lod_fam); it != min_lod_by_family.end() && lod_lvl > it->second) continue;
    }
    std::array<float, 3> ob_min{}, ob_max{};
    const uint8_t obj_far_tier = (!placement && !is_showroom) ? far_terrain_tier(obj.name) : 0u;
    if (cross_chunk_lod && !placement && !is_showroom) {
      compute_rmb_object_bounds(obj, rmb, ob_min, ob_max);
      if (cross_chunk_lod->is_object_suppressed(lod_fam, lod_lvl, ob_min, ob_max, is_secondary_chunk,
                                                WorldBackendLodFilter::kDefaultColocateGap, obj_far_tier))
        continue;
    }
    const uint8_t lod_tier = (lod_lvl >= 0) ? static_cast<uint8_t>(std::clamp(lod_lvl, 0, 255)) : 0u;

    for (size_t si = 0; si < obj.submeshes.size(); ++si) {
      if (max_tris > 0 && total_tris >= max_tris) return;
      const auto& sub = obj.submeshes[si];
      const std::string sub_mlo = lower_ascii(sub.material);
      if (!is_showroom && (sub_mlo == "crowdterr" || sub_mlo == "occluder" || sub_mlo == "underground")) continue;
      const auto tris = fh1::rmb_triangle_list(sub);
      if (tris.size() < 3) continue;

      if (sub.material_index == 0xFFFFFFFFu) continue;
      const fh1::RmbMaterial* mat =
          (sub.material_index < rmb.materials.size()) ? &rmb.materials[sub.material_index] : nullptr;
      std::string eff_name;
      if (mat && mat->effect < rmb.effects.size()) {
        eff_name = rmb.effects[mat->effect];
      } else if (sub.material_index < rmb.effects.size()) {
        eff_name = rmb.effects[sub.material_index];
      } else if (model_eff_list && sub.material_index < model_eff_list->size() && pvs_table &&
                 !pvs_table->shaders.empty()) {
        const uint32_t eidx = (*model_eff_list)[sub.material_index];
        if (eidx < pvs_table->shaders.size()) {
          eff_name = clean_effect_name(pvs_table->shaders[eidx]);
        }
      }
      if (eff_name == "UNDERGROUND" || eff_name == "ERRORSHADER" || eff_name == "LIGHT_POLLUTION") continue;
      if (!is_showroom && !placement && cross_chunk_lod && is_uberlod_terrain_proxy(obj.name, eff_name) &&
          cross_chunk_lod->is_object_suppressed(lod_fam, lod_lvl, ob_min, ob_max, is_secondary_chunk,
                                                WorldBackendLodFilter::kDefaultColocateGap, 2u))
        continue;

      std::array<uint32_t, 8> slot_tokens{}, file_slot_tokens{}, slot_tex_ids{};
      std::array<std::string, 8> slot_tex_hints{};
      slot_tokens.fill(kNoTexture), file_slot_tokens.fill(kNoTexture);
      std::array<std::array<float, 4>, 8> slot_atlas_uv{};
      slot_atlas_uv.fill({1.0f, 1.0f, 0.0f, 0.0f});
      bool any_slot_bound = false;

      auto assign_slot = [&](size_t sl, uint32_t cand_id, std::string cand_hint, bool is_file_backed) {
        if (sl >= 8u) return;
        const uint32_t tok =
            (cand_id != 0u && cand_id != kNoTexture) ? cand_id : (0xF0000000u | static_cast<uint32_t>(sl));
        slot_tokens[sl] = tok;
        slot_tex_ids[sl] = cand_id;
        slot_tex_hints[sl] = std::move(cand_hint);
        if (is_file_backed) file_slot_tokens[sl] = tok;
        any_slot_bound = true;
      };

      auto try_bind_slot_id = [&](size_t sl, uint32_t cand_id, bool is_file_backed) -> bool {
        if (sl >= 8u || is_placeholder_texture_id(cand_id)) return false;
        auto it = zip_tex_map.find(cand_id);
        if (it != zip_tex_map.end()) {
          assign_slot(sl, cand_id, it->second, is_file_backed);
          return true;
        }
        return false;
      };

      auto try_bind_slot_pvs_record = [&](size_t sl, uint32_t rec) -> bool {
        if (sl >= 8u || !pvs_table || rec >= pvs_table->textures.size()) return false;
        const auto& pt = pvs_table->textures[rec];
        const bool rec_file_backed =
            (pt.type != fh1::kPvsTextureNone && pt.type != fh1::kPvsTexturePlaceholder);
        auto try_bundle = [&](size_t slot, uint32_t bid, uint32_t hex_id) {
          bool real_b = false;
          std::string hint;
          if (!world_bundle::resolve_bundle_slot(bundle_src, bid, hex_id, hint, real_b)) return false;
          assign_slot(slot, 0x80000000u | bid, std::move(hint), real_b);
          return true;
        };
        if (pt.is_atlas_sub && pt.base_index < pvs_table->textures.size()) {
          const auto& bp = pvs_table->textures[pt.base_index];
          const bool fb = (bp.type != fh1::kPvsTextureNone && bp.type != fh1::kPvsTexturePlaceholder);
          if (try_bind_slot_id(sl, bp.id, fb) || try_bundle(sl, pt.base_index, bp.id)) {
            slot_atlas_uv[sl] = pt.uv_rect;
            return true;
          }
        }
        return try_bind_slot_id(sl, pt.id, rec_file_backed) || try_bundle(sl, rec, pt.id);
      };

      bool is_placeholder_sub = false;
      if (mat) {
        const size_t nslots = std::min<size_t>(mat->slots.size(), 8u);
        // Priority 1: Resolve all 8 slots via PVS per-model texture list -> PVS 28-byte texture record -> bin.zip.
        if (model_tex_list && pvs_table) {
          for (size_t sl = 0; sl < nslots; ++sl) {
            const int32_t sv = mat->slots[sl];
            if (sv < 0 || size_t(sv) >= model_tex_list->size()) continue;
            const uint32_t rec = (*model_tex_list)[size_t(sv)];
            if (rec >= pvs_table->textures.size()) continue;
            const uint32_t id = pvs_table->textures[rec].id;
            if (sl == 0u && !pvs_table->model_lists_zero_based && !is_water_effect(eff_name) &&
                is_placeholder_texture_id(id) && id != 0u) {
              is_placeholder_sub = true;
              break;
            }
            (void)try_bind_slot_pvs_record(sl, rec);
          }
        }
        if (is_placeholder_sub) continue;

        // Priority 2: Direct index into PVS texture table (when model_tex_list yielded no bindings).
        if (!any_slot_bound && !model_tex_list && pvs_table && !pvs_table->textures.empty()) {
          for (size_t sl = 0; sl < nslots; ++sl) {
            const int32_t sv = mat->slots[sl];
            if (sv >= 0 && size_t(sv) < pvs_table->textures.size()) {
              (void)try_bind_slot_pvs_record(sl, uint32_t(sv));
            }
          }
        }

        // Priority 3: Fallback PVS texture table recovered for FM3 0x18 / FH2 0x33.
        if (!any_slot_bound && fallback_pvs_tex_ids && !fallback_pvs_tex_ids->empty()) {
          for (size_t sl = 0; sl < nslots; ++sl) {
            const int32_t sv = mat->slots[sl];
            if (sv >= 0 && size_t(sv) < fallback_pvs_tex_ids->size()) {
              (void)try_bind_slot_id(sl, (*fallback_pvs_tex_ids)[size_t(sv)], /*is_file_backed=*/true);
            }
          }
        }

        // Priority 4: Direct texture hash ID in slot value.
        if (!any_slot_bound) {
          for (size_t sl = 0; sl < nslots; ++sl) {
            const int32_t sv = mat->slots[sl];
            if (sv > 0) {
              (void)try_bind_slot_id(sl, static_cast<uint32_t>(sv), /*is_file_backed=*/true);
            }
          }
        }
      }

      // Zero silent fallbacks: never modulo-wrap missing material indices into unrelated textures.

      if (!any_slot_bound && bundle_src.zip && !sub.material.empty()) {
        std::string found;
        if (bundle_src.zip->find_by_basename(sub.material + ".xds", found) ||
            bundle_src.zip->find_by_basename(sub.material + ".bix", found) ||
            bundle_src.zip->find_by_basename(sub.material + ".bin", found)) {
          assign_slot(0u, 0u, std::move(found), /*is_file_backed=*/true);
        }
      }

      if (is_sky_model && !any_slot_bound && !is_showroom && pvs_table && !pvs_table->sky_textures.empty()) continue;
      TrackMaterialSettings track_settings{};
      if (lighting && lighting->parsed) {
        track_settings.road_specular_scale = lighting->road_specular;
        track_settings.road_glossiness = lighting->road_glossiness;
      }
      std::string norm_eff = upper_ascii(eff_name);
      if (norm_eff.size() > 5u && norm_eff.ends_with("_SUMO")) {
        norm_eff.resize(norm_eff.size() - 5u);
      }
      static const std::vector<std::array<float, 4>> kEmptyConsts;
      const auto& pixel_constants = mat ? mat->pixel_constants : kEmptyConsts;
      const auto& vertex_constants = mat ? mat->vertex_constants : kEmptyConsts;
      ResolvedMaterialSlots resolved = world::resolve_effect_material(
          norm_eff, slot_tokens, file_slot_tokens, pixel_constants, track_settings, slot_tex_ids[0], vertex_constants);
      MeshMaterial& mm = resolved.material;

      // FH2 Sumo & extended world effect refinements:
      // 1. Lightmap suffixes followed by variant tags (e.g. *_LM_SUMO_2).
      const bool eff_has_lm = norm_eff.ends_with("_LM") || norm_eff.find("_LM_") != std::string::npos;
      if (eff_has_lm && mm.light_map == kNoTexture && file_slot_tokens[7] != kNoTexture) {
        mm.light_map = file_slot_tokens[7];
        if (pixel_constants.size() > 3) {
          mm.emissive_force = std::clamp(pixel_constants[3][3], 0.0f, 1.0f);
        }
        mm.lightmap_scale = track_settings.lightmap_scale;
        mm.lightmap_ao_floor = track_settings.lightmap_ao_floor;
        mm.material_flags |= kMatFlagHasLmParams;
      }
      // 2. 3-layer Sumo vertex-blended terrain/road shaders (H_VBLND3_*_SUMO).
      const bool is_sumo_vblnd3 = (norm_eff.rfind("H_VBLND3", 0) == 0);
      if (is_sumo_vblnd3) {
        mm.layers = Layers::kVertexBlend;
        if (mm.layer_b == kNoTexture) mm.layer_b = file_slot_tokens[1];
        const bool is_sumo_road = (norm_eff.find("_MODULATE") != std::string::npos ||
                                   norm_eff.find("_MOD_") != std::string::npos);
        if (is_sumo_road) {
          mm.is_road = kRoadSurface;
          mm.decal_noise_c4 = {track_settings.road_specular_scale, track_settings.road_glossiness};
        }
        const bool has_noise_or_mask =
            (norm_eff.find("_NOISE") != std::string::npos || norm_eff.find("_MASK") != std::string::npos);
        uint32_t lc = file_slot_tokens[5];
        if (lc == kNoTexture && !has_noise_or_mask) lc = file_slot_tokens[2];
        if (lc != kNoTexture && lc != mm.albedo && lc != mm.layer_b) {
          mm.layer_c = lc;
          if (pixel_constants.size() > 1) {
            const auto& c1 = pixel_constants[1];
            const float cx = (std::fabs(c1[0]) > 1e-4f && std::fabs(c1[0]) <= 16.0f && std::isfinite(c1[0]))
                                 ? c1[0]
                                 : mm.tiling[2];
            const float cy = (std::fabs(c1[1]) > 1e-4f && std::fabs(c1[1]) <= 16.0f && std::isfinite(c1[1]))
                                 ? c1[1]
                                 : mm.tiling[3];
            mm.tiling_c = {cx, cy};
          } else {
            mm.tiling_c = {mm.tiling[2], mm.tiling[3]};
          }
        }
        if (norm_eff.find("_AO") != std::string::npos) {
          if (file_slot_tokens[6] != kNoTexture) {
            mm.ao_map = file_slot_tokens[6];
          } else if (mm.ao_map == mm.layer_c) {
            mm.ao_map = kNoTexture;
          }
        }
      }
      // 3. FH2 Mediterranean coastal water (SEA_ANIM*).
      if (!mm.is_water && norm_eff.find("SEA_ANIM") != std::string::npos) {
        mm.albedo = kNoTexture;
        mm.is_water = 1;
        mm.blend = Blend::kAlpha;
        mm.normal_map = file_slot_tokens[1];
        mm.layer_b = file_slot_tokens[2];
      }
      // 4. FH2 foliage effects (H_FOLIAGE*, DIFF_TREEBEND*, TREE_DIFF_*); keep bark/trunks opaque.
      if (norm_eff.find("FOLIAGE") != std::string::npos || norm_eff.find("TREE") != std::string::npos) {
        const bool is_bark = has_any_substr(sub_mlo, {"bark", "trunk", "wood", "log", "stump"});
        if (!is_bark && mm.blend == Blend::kOpaque) mm.blend = Blend::kCoverage;
        if (norm_eff.find("_NORM") != std::string::npos && mm.normal_map == kNoTexture &&
            file_slot_tokens[1] != kNoTexture)
          mm.normal_map = file_slot_tokens[1];
      }
      // 5. Day/night emissive effects: bind strictly from EmissiveMapSampler (slot 3),
      // never stealing slot 2 (Cube_MapSampler on H_DIFF_SPEC_REFL_EMISSIVE_AO_4_LM).
      if (norm_eff.find("EMIS") != std::string::npos && mm.is_emissive_map == kEmissiveNone) {
        const uint32_t em = file_slot_tokens[3];
        if (em != kNoTexture) {
          if (mm.light_map == kNoTexture) {
            mm.light_map = em;
            mm.is_emissive_map = kEmissiveOnly;
          } else if (mm.layer_c == kNoTexture) {
            mm.layer_c = em;
            mm.is_emissive_map = kEmissiveDualLm;
          }
          if (pixel_constants.size() > 3) {
            mm.emissive_force = std::clamp(pixel_constants[3][3], 0.0f, 1.0f);
          }
        }
      }

      auto resolve_token = [&](uint32_t tok, uint32_t& out_id, std::string& out_hint) {
        if (tok == kNoTexture) return;
        for (size_t sl = 0; sl < 8u; ++sl) {
          if (slot_tokens[sl] == tok) {
            out_id = slot_tex_ids[sl];
            out_hint = slot_tex_hints[sl];
            return;
          }
        }
      };

      const fh1::RmbVertexLayout layout = fh1::rmb_vertex_layout(eff_name, obj.stride);
      std::array<float, 4> uv_raw{0.0f, 0.0f, 1.0f, 1.0f};
      const size_t sub_idx = first_sub + si;
      const size_t uv_idx = (sub_idx < uv_draw_index.size()) ? uv_draw_index[sub_idx] : sub_idx;
      if (uv_idx < rmb.uv_offset_scale.size()) uv_raw = rmb.uv_offset_scale[uv_idx];

      WorldVisualBatch batch{};
      refine_fm3_material_and_batch(norm_eff, sub_mlo, file_slot_tokens, pixel_constants, track_settings, is_sky_model,
                                    mm, batch);
      if (mm.albedo != kNoTexture) {
        resolve_token(mm.albedo, batch.tex_record_id, batch.tex_member_hint);
      } else if (!mm.is_water && !mat) {
        for (size_t sl = 0; sl < 8u; ++sl) {
          const uint32_t tk = slot_tokens[sl];
          if (tk != kNoTexture && tk != mm.normal_map && tk != mm.ao_map && tk != mm.light_map && tk != mm.spec_map) {
            batch.tex_record_id = slot_tex_ids[sl];
            batch.tex_member_hint = slot_tex_hints[sl];
            break;
          }
        }
      }
      resolve_token(mm.layer_b, batch.layer_b_tex_id, batch.layer_b_tex_hint);
      resolve_token(mm.splat, batch.splat_tex_id, batch.splat_tex_hint);
      resolve_token(mm.light_map, batch.light_map_tex_id, batch.light_map_tex_hint);
      resolve_token(mm.normal_map, batch.normal_map_tex_id, batch.normal_map_tex_hint);
      resolve_token(mm.ao_map, batch.ao_map_tex_id, batch.ao_map_tex_hint);
      resolve_token(mm.layer_c, batch.layer_c_tex_id, batch.layer_c_tex_hint);
      resolve_token(mm.spec_map, batch.spec_map_tex_id, batch.spec_map_tex_hint);
      resolve_token(mm.mat_consts.cubemap_tex_record, batch.cubemap_tex_id, batch.cubemap_tex_hint);
      batch.mat_consts = mm.mat_consts;

      batch.layers = static_cast<uint8_t>(mm.layers);
      batch.blend_mode = static_cast<uint8_t>(mm.blend);
      for (size_t k = 0; k < 4u; ++k) batch.tiling[k] = mm.tiling[k];
      batch.tiling_c[0] = mm.tiling_c[0];
      batch.tiling_c[1] = mm.tiling_c[1];
      batch.decal_noise_c4[0] = mm.decal_noise_c4[0];
      batch.decal_noise_c4[1] = mm.decal_noise_c4[1];
      batch.emissive_force = mm.emissive_force;
      batch.is_emissive_map = mm.is_emissive_map;
      batch.is_road = mm.is_road;
      const bool use_world_road_uv = (mm.anim_flag == 6u || mm.anim_flag == 7u);
      batch.anim_flag = (mm.anim_flag == 7u) ? 0u : mm.anim_flag;
      batch.is_interior = (mm.material_flags & kMatFlagInterior) != 0u;
      batch.has_lm_params = (mm.material_flags & kMatFlagHasLmParams) != 0u;
      if (batch.is_interior) {
        // world_frag.glsl H_INT_* studio interior branch reads (c0.z, c2.x) from draw.params.w.
        batch.lm_scale = mm.decal_noise_c4[0];
        batch.ao_floor = mm.decal_noise_c4[1];
      } else if (batch.has_lm_params) {
        batch.lm_scale = mm.lightmap_scale;
        batch.ao_floor = mm.lightmap_ao_floor;
      }
      if (mm.is_road != 0u) {
        batch.road_spec_scale = mm.decal_noise_c4[0];
        batch.road_glossiness = mm.decal_noise_c4[1];
      }
      batch.refl_strength = mm.refl_strength;
      batch.has_water_normal_b =
          (mm.is_water != 0u) && (batch.layer_b_tex_id != 0u || !batch.layer_b_tex_hint.empty());
      batch.is_decal_noise =
          (mm.layers == Layers::kVertexFade) && (batch.splat_tex_id != 0u || !batch.splat_tex_hint.empty());
      batch.is_grass = (mm.is_grass != 0u);

      batch.effect_name = !eff_name.empty() ? eff_name : sub.material;
      const bool has_primary_tex = (batch.tex_record_id != 0u || !batch.tex_member_hint.empty());
      batch.material_flags =
          classify_material_flags(eff_name, sub.material, batch.tex_member_hint, is_sky_model, has_primary_tex);
      if (mm.is_water != 0u) batch.material_flags |= kMatWater;
      if (mm.is_road != 0u) batch.material_flags |= kMatRoad;
      if (mm.is_emissive_map != kEmissiveNone) batch.material_flags |= kMatEmissive;
      if (mm.blend == Blend::kAlpha && !mm.is_water) batch.material_flags |= kMatDecal;
      if (placement) {
        batch.material_flags |= kMatProp;
        const auto po = placement->apply({0.0f, 0.0f, 0.0f});
        batch.placement_origin = {float(po[0]), float(po[1]), float(negate_z ? -po[2] : po[2])};
        batch.has_placement_origin = true;
        batch.rmb_member = int32_t(model_num);
      }
      batch.uv_scale_offset = {1.0f, 1.0f, 0.0f, 0.0f};
      if (mm.anim_flag != 6u && !has_primary_tex && mm.is_water == 0u) {
        const auto dc = material_debug_color(!sub.material.empty() ? sub.material : eff_name);
        batch.tint_rgba = {dc[0], dc[1], dc[2], 1.0f};
      }
      batch.lod_tier = lod_tier;

      const bool is_road_mat = (mm.is_road != 0u);
      const bool has_splat_tex = (mm.splat != kNoTexture);
      const bool has_ao_or_lm = (batch.ao_map_tex_id != 0u || !batch.ao_map_tex_hint.empty() ||
                                 batch.light_map_tex_id != 0u || !batch.light_map_tex_hint.empty() ||
                                 eff_has_lm || norm_eff.find("_AO") != std::string::npos);
      const size_t alb_sl = find_slot_index_for_token(slot_tokens, mm.albedo, 0u);
      const size_t uv1_sl =
          find_slot_index_for_token(slot_tokens, (mm.is_road & kRoadModulate) ? mm.spec_map : mm.splat, 1u);
      const size_t lm_sl =
          find_slot_index_for_token(slot_tokens, (mm.light_map != kNoTexture) ? mm.light_map : mm.ao_map, 7u);
      apply_fm3_shldr_blend_uv_remap(slot_tokens, slot_atlas_uv, mm, lm_sl, batch);
      const int lightmap_slot = has_ao_or_lm ? layout.last_texcoord() : -1;

      constexpr uint32_t kUnmapped = std::numeric_limits<uint32_t>::max();
      std::vector<uint32_t> remap(obj.vertex_count, kUnmapped);
      batch.indices.reserve(tris.size());
      batch.vertices.reserve(std::min<size_t>(obj.vertex_count, tris.size()));

      auto map_vertex = [&](uint32_t vi) -> uint32_t {
        if (remap[vi] != kUnmapped) return remap[vi];
        const uint32_t out_idx = static_cast<uint32_t>(batch.vertices.size());
        remap[vi] = out_idx;
        const uint8_t* vp = &obj.vertices[size_t(vi) * obj.stride];
        WorldVisualVertex v{};
        auto p = obj.position(vi);
        if (placement) {
          const auto q = placement->apply(p);
          p = {static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2])};
        }
        if (negate_z) p[2] = -p[2];
        if (is_sky_model && lighting && lighting->parsed) p[1] += lighting->skybox_height_offset;
        v.pos = p;
        auto decode_dir = [&](int off) -> std::array<float, 3> {
          if (off < 0 || size_t(off) + 4u > obj.stride) return {0.0f, 0.0f, 0.0f};
          auto fn = fh1::rmb_normal(vp + off);
          std::array<double, 3> gn{fn[0], fn[1], fn[2]};
          if (placement) {
            const auto& L = placement->linear;
            for (int r = 0; r < 3; ++r)
              gn[size_t(r)] = L[size_t(r)][0] * fn[0] + L[size_t(r)][1] * fn[1] + L[size_t(r)][2] * fn[2];
          }
          if (negate_z) gn[2] = -gn[2];
          const double len = std::sqrt(gn[0] * gn[0] + gn[1] * gn[1] + gn[2] * gn[2]);
          return (len > 1e-6) ? std::array<float, 3>{float(gn[0] / len), float(gn[1] / len), float(gn[2] / len)}
                              : std::array<float, 3>{0.0f, 0.0f, 0.0f};
        };
        v.normal = decode_dir(layout.normal);
        v.tangent = decode_dir(layout.tangent);
        auto decode_uv = [&](int slot_idx, int atlas_slot = -1) -> std::array<float, 2> {
          if (slot_idx < 0 || slot_idx >= 3) return {0.0f, 0.0f};
          const int off = layout.texcoord[size_t(slot_idx)];
          if (off < 0 || size_t(off) + 4u > obj.stride) return {0.0f, 0.0f};
          const auto t = fh1::rmb_texcoord(vp + off);
          const std::array<float, 2> uv{uv_raw[0] + uv_raw[2] * t[0], uv_raw[1] + uv_raw[3] * t[1]};
          return (atlas_slot >= 0 && atlas_slot < 8) ? apply_uv_atlas_rect(uv, slot_atlas_uv[size_t(atlas_slot)]) : uv;
        };
        v.uv0 = use_world_road_uv ? std::array<float, 2>{p[0] * 1.25f, p[2] * 1.25f} : decode_uv(0, int(alb_sl));
        if (use_world_road_uv) {
          const int r_uv1 = ((mm.mat_consts.shader_flags & kWmfFm3Shldr4ClrMask) != 0u) ? 0 : layout.last_texcoord();
          v.uv1 = decode_uv(r_uv1, int(uv1_sl));
        } else if (resolved.splat_uv >= 0) {
          const int tc_idx =
              (resolved.splat_uv == 1 && layout.texcoord[1] >= 0 && (!is_road_mat || lightmap_slot != 1)) ? 1 : 0;
          const auto s = decode_uv(tc_idx);
          v.uv1 = apply_uv_atlas_rect({s[0] * resolved.splat_tiling[0], s[1] * resolved.splat_tiling[1]},
                                      slot_atlas_uv[uv1_sl]);
        } else {
          const int uv1_slot = resolve_fm3_uv1_slot(norm_eff, mm.mat_consts.shader_flags, lightmap_slot,
                                                    layout.texcoord[1], layout.texcoord[2], layout.last_texcoord());
          v.uv1 = (uv1_slot >= 0) ? decode_uv(uv1_slot, int(uv1_sl)) : v.uv0;
        }
        const int uv2_slot = (layout.texcoord[2] >= 0) ? 2 : (has_ao_or_lm ? layout.last_texcoord() : -1);
        if (uv2_slot >= 0) {
          auto uv2_dec = decode_uv(uv2_slot);
          if (has_ao_or_lm) {
            uv2_dec[0] = std::clamp(uv2_dec[0], 0.008f, 0.992f), uv2_dec[1] = std::clamp(uv2_dec[1], 0.008f, 0.992f);
            uv2_dec = apply_uv_atlas_rect(uv2_dec, slot_atlas_uv[lm_sl]);
          }
          v.uv2[0] = uv2_dec[0], v.uv2[1] = uv2_dec[1];
        } else {
          v.uv2[0] = v.uv1[0], v.uv2[1] = v.uv1[1];
        }
        auto c = (layout.colour >= 0 && size_t(layout.colour) + 4u <= obj.stride)
                     ? fh1::rmb_colour(vp + layout.colour)
                     : std::array<uint8_t, 4>{255, 255, 255, 255};
        if (resolved.vblend_opac) {
          if (!has_splat_tex) {
            const double g = resolved.weight_gain >= 0.0f ? double(resolved.weight_gain) : 1.0;
            const double w = 1.0 - std::clamp((c[0] / 255.0 - 0.5) * g + 0.5, 0.0, 1.0);
            c[0] = static_cast<uint8_t>(std::lround(w * 255.0));
          }
        } else if (resolved.weight_gain >= 0.0f && !(resolved.decal_fade && has_splat_tex)) {
          const uint8_t byte = resolved.decal_fade ? c[3] : c[0];
          const double w = std::clamp((byte / 255.0 - 0.5) * double(resolved.weight_gain) + 0.5, 0.0, 1.0);
          c[0] = static_cast<uint8_t>(std::lround(w * 255.0));
        } else if (resolved.decal_fade && !has_splat_tex) {
          c[0] = c[3];
        }
        if (is_sumo_vblnd3) c[3] = 255u;
        v.rgba = uint32_t(c[0]) | (uint32_t(c[1]) << 8) | (uint32_t(c[2]) << 16) | (uint32_t(c[3]) << 24);
        batch.vertices.push_back(v);
        return out_idx;
      };

      for (size_t t = 0; t + 2 < tris.size(); t += 3) {
        const uint32_t a = tris[t];
        const uint32_t b = tris[t + (flip_winding ? 2u : 1u)];
        const uint32_t c = tris[t + (flip_winding ? 1u : 2u)];
        if (a >= obj.vertex_count || b >= obj.vertex_count || c >= obj.vertex_count) continue;
        if (a == b || b == c || a == c) continue;
        batch.indices.push_back(map_vertex(a));
        batch.indices.push_back(map_vertex(b));
        batch.indices.push_back(map_vertex(c));
        ++total_tris;
        if (max_tris > 0 && total_tris >= max_tris) break;
      }

      if (batch.indices.size() < 3 || batch.vertices.empty()) continue;

      // Compute smooth vertex normals when the vertex buffer has no packed normal attribute.
      if (layout.normal < 0) {
        for (size_t t = 0; t + 2 < batch.indices.size(); t += 3) {
          const uint32_t i0 = batch.indices[t], i1 = batch.indices[t + 1], i2 = batch.indices[t + 2];
          const auto fn = tri_normal(batch.vertices[i0].pos, batch.vertices[i1].pos, batch.vertices[i2].pos);
          for (uint32_t idx : {i0, i1, i2}) {
            batch.vertices[idx].normal[0] += fn[0];
            batch.vertices[idx].normal[1] += fn[1];
            batch.vertices[idx].normal[2] += fn[2];
          }
        }
        for (auto& v : batch.vertices) {
          const float len = std::sqrt(v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] + v.normal[2] * v.normal[2]);
          if (len > 1e-6f) {
            v.normal = {v.normal[0] / len, v.normal[1] / len, v.normal[2] / len};
          } else {
            v.normal = {0.0f, 1.0f, 0.0f};
          }
        }
      }

      batch.aabb_min = batch.vertices[0].pos;
      batch.aabb_max = batch.vertices[0].pos;
      for (const auto& v : batch.vertices) {
        for (int k = 0; k < 3; ++k) {
          batch.aabb_min[size_t(k)] = std::min(batch.aabb_min[size_t(k)], v.pos[size_t(k)]);
          batch.aabb_max[size_t(k)] = std::max(batch.aabb_max[size_t(k)], v.pos[size_t(k)]);
        }
      }
      // Skip volumetric trigger/marker meshes (sumo_marker) and debug proxies; preserve festival lights & LED flipbooks.
      if (!is_showroom && !is_sky_model) {
        auto is_dbg = [](const std::string& s) {
          return has_any_substr(s, {"sumo_marker", "marker_states", "occluder", "underground", "light_pollution"}) ||
                 (s.find("area_") != std::string::npos && s.find("_cubemap") != std::string::npos);
        };
        if (is_dbg(lower_ascii(batch.effect_name)) || is_dbg(lower_ascii(sub.material))) continue;
      }

      if (!is_sky_model) {
        expand_bounds(bounds, batch.aabb_min);
        expand_bounds(bounds, batch.aabb_max);
      }
      if (chunk_pvs_lod && chunk_pvs_lod->valid()) batch.pvs_lod = *chunk_pvs_lod;
      out_batches.push_back(std::move(batch));
    }
  }
}

bool try_compute_showroom_floor_y(const std::vector<WorldVisualBatch>& batches, float& out_y,
                                  float min_y = -2.0f, float max_y = 1.5f) {
  bool found = false;
  float best_y = -std::numeric_limits<float>::infinity();
  for (const auto& b : batches) {
    if ((b.material_flags & kMatSky) != 0u) continue;
    for (size_t i = 0; i + 2 < b.indices.size(); i += 3) {
      const auto& p0 = b.vertices[b.indices[i]].pos;
      const auto& p1 = b.vertices[b.indices[i + 1]].pos;
      const auto& p2 = b.vertices[b.indices[i + 2]].pos;
      const auto n = tri_normal(p0, p1, p2);
      if (std::fabs(n[1]) < 0.70f) continue;
      const float cx = (p0[0] + p1[0] + p2[0]) / 3.0f;
      const float cy = (p0[1] + p1[1] + p2[1]) / 3.0f;
      const float cz = (p0[2] + p1[2] + p2[2]) / 3.0f;
      if (cy < min_y || cy > max_y) continue;
      const float min_x = std::min({p0[0], p1[0], p2[0]});
      const float max_x = std::max({p0[0], p1[0], p2[0]});
      const float min_z = std::min({p0[2], p1[2], p2[2]});
      const float max_z = std::max({p0[2], p1[2], p2[2]});
      const bool covers_origin = (min_x <= 1.5f && max_x >= -1.5f && min_z <= 1.5f && max_z >= -1.5f);
      const bool near_origin = covers_origin || (cx * cx + cz * cz <= 16.0f) ||
                               (p0[0] * p0[0] + p0[2] * p0[2] <= 16.0f) ||
                               (p1[0] * p1[0] + p1[2] * p1[2] <= 16.0f) ||
                               (p2[0] * p2[0] + p2[2] * p2[2] <= 16.0f);
      if (!near_origin) continue;
      if (!found || cy > best_y) {
        best_y = cy;
        found = true;
      }
    }
  }
  if (found && std::isfinite(best_y)) {
    out_y = best_y;
    return true;
  }
  return false;
}

float compute_showroom_floor_y(const std::vector<WorldVisualBatch>& batches) {
  float y = 0.0f;
  return try_compute_showroom_floor_y(batches, y) ? y : 0.0f;
}

bool try_load_crowd_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                             fh1::CrowdData& out) {
  out = fh1::CrowdData{};
  std::vector<uint8_t> bytes;
  if (!manifest.crowd_vpath.empty() && vfs.read_file(manifest.crowd_vpath, bytes, nullptr)) {
    if (fh1::parse_crowd_file(bytes, out, nullptr)) return true;
  }
  // Fallback: locate any .crowd file under media/tracks/<world_name> matching the ribbon.
  if (!manifest.world_name.empty()) {
    const std::string track_prefix = "media/tracks/" + lower_ascii(manifest.world_name);
    const std::string rib_prefix = track_prefix + "/" + lower_ascii(manifest.ribbon_name);
    std::string fallback_path;
    for (const auto& f : vfs.list_files(track_prefix)) {
      if (!f.ends_with(".crowd")) continue;
      if (f.rfind(rib_prefix, 0) == 0) {
        if (vfs.read_file(f, bytes, nullptr) && fh1::parse_crowd_file(bytes, out, nullptr) &&
            !out.spectators.empty()) {
          return true;
        }
      }
      if (fallback_path.empty()) fallback_path = f;
    }
    if (!fallback_path.empty() && vfs.read_file(fallback_path, bytes, nullptr)) {
      return fh1::parse_crowd_file(bytes, out, nullptr);
    }
  }
  return false;
}

template <typename Fn>
void for_each_xml_element_ci(std::string_view xml, std::string_view elem_name, Fn&& fn) {
  const std::string low_xml = lower_ascii(xml);
  const std::string open_needle = "<" + lower_ascii(elem_name);
  const std::string close_needle = "</" + lower_ascii(elem_name);
  size_t pos = 0;
  while ((pos = low_xml.find(open_needle, pos)) != std::string::npos) {
    const size_t after = pos + open_needle.size();
    if (after >= low_xml.size()) break;
    const unsigned char ch = static_cast<unsigned char>(low_xml[after]);
    if (!std::isspace(ch) && ch != '>' && ch != '/') {
      pos = after;
      continue;
    }
    size_t gt = after;
    char quote = 0;
    while (gt < xml.size()) {
      const char c = xml[gt];
      if (quote != 0) {
        if (c == quote) quote = 0;
      } else {
        if (c == '"' || c == '\'') quote = c;
        else if (c == '>') break;
      }
      ++gt;
    }
    if (gt >= xml.size()) break;

    size_t slash_check = gt;
    while (slash_check > after && std::isspace(static_cast<unsigned char>(xml[slash_check - 1]))) {
      --slash_check;
    }
    const bool self_closing = (slash_check > after && xml[slash_check - 1] == '/');
    const size_t body_end = self_closing ? (slash_check - 1) : gt;
    const std::string_view tag_body = xml.substr(after, body_end - after);
    std::string_view inner{};
    size_t next_pos = gt + 1;
    if (!self_closing) {
      size_t cpos = gt + 1;
      while ((cpos = low_xml.find(close_needle, cpos)) != std::string::npos) {
        size_t cafter = cpos + close_needle.size();
        while (cafter < low_xml.size() && std::isspace(static_cast<unsigned char>(low_xml[cafter]))) {
          ++cafter;
        }
        if (cafter < low_xml.size() && low_xml[cafter] == '>') {
          inner = xml.substr(gt + 1, cpos - (gt + 1));
          next_pos = cafter + 1;
          break;
        }
        cpos = cafter;
      }
    }
    fn(tag_body, inner);
    pos = next_pos;
  }
}

bool point_in_triangle_xz(double px, double pz, const std::array<float, 6>& t) {
  const double ax = double(t[0]), az = double(t[1]);
  const double bx = double(t[2]), bz = double(t[3]);
  const double cx = double(t[4]), cz = double(t[5]);
  const double area2 = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
  if (std::fabs(area2) < 1e-6) return false;
  const double d1 = (px - bx) * (az - bz) - (ax - bx) * (pz - bz);
  const double d2 = (px - cx) * (bz - cz) - (bx - cx) * (pz - cz);
  const double d3 = (px - ax) * (cz - az) - (cx - ax) * (pz - az);
  constexpr double kEps = 1e-6;
  const bool has_neg = (d1 < -kEps) || (d2 < -kEps) || (d3 < -kEps);
  const bool has_pos = (d1 > kEps) || (d2 > kEps) || (d3 > kEps);
  return !(has_neg && has_pos);
}

std::string lower_alnum_ascii(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) {
    if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
  }
  return out;
}

}  // namespace

WorldManifest make_fh1_colorado_manifest() {
  WorldManifest m;
  m.game_id = "fh1";
  m.world_name = "colorado";
  m.ribbon_name = "ribbon_00";
  m.kind = WorldKind::kOpenWorld;
  m.bin_zip_vpath = "media/tracks/colorado/bin.zip";
  m.col_vpath = "media/tracks/colorado/ribbon_00/colorado_track_00.col";
  m.pvs_vpath = "media/tracks/colorado/ribbon_00/colorado_00.pvs";
  m.hex_vpath = "media/tracks/colorado/ribbon_00/colorado_00.hex";
  m.pvsz_lookup_vpath = "media/tracks/colorado/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = "media/tracks/colorado/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = "media/tracks/colorado/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/colorado/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/colorado/ribbon_00/colorado_00.crowd";
  m.default_spawn = {2002.96f, 143.38f, 960.0f};
  m.default_heading_rad = 2.2007f;
  return m;
}

WorldManifest make_fh2_anthem_manifest() {
  WorldManifest m;
  m.game_id = "fh2";
  m.world_name = "anthem";
  m.ribbon_name = "ribbon_00";
  m.kind = WorldKind::kOpenWorld;
  m.bin_zip_vpath = "media/tracks/anthem/bin.zip";
  m.col_vpath = "media/tracks/anthem/ribbon_00/anthem_track_00.col";
  m.pvs_vpath = "media/tracks/anthem/ribbon_00/anthem_00.pvs";
  m.hex_vpath = "media/tracks/anthem/ribbon_00/anthem_00.hex";
  m.pvsz_lookup_vpath = "media/tracks/anthem/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = "media/tracks/anthem/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = "media/tracks/anthem/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/anthem/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/anthem/ribbon_00/anthem_00.crowd";
  // Default spawn at Nice coastal promenade (hex zone 686, Cote d'Azur coast).
  m.default_spawn = {-345.25f, 5.11f, -5812.53f};
  m.default_heading_rad = 1.3441f;
  return m;
}

bool try_hub_spawn_for_name(std::string_view hub_name, std::array<float, 3>& out_pos, float* out_heading_rad) {
  std::string key;
  key.reserve(hub_name.size());
  for (unsigned char c : hub_name) {
    if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));
  }
  if (key.empty()) return false;

  struct HubEntry {
    const char* alias;
    std::array<float, 3> pos;
    float heading_rad;
  };
  static constexpr std::array<HubEntry, 15> kHubs{{
      {"nice", {-345.25f, 5.11f, -5812.53f}, 1.3441f},
      {"westnice", {-345.25f, 5.11f, -5812.53f}, 1.3441f},
      {"nicemassena", {-345.25f, 5.11f, -5812.53f}, 1.3441f},
      {"sisteron", {-4150.0f, 67.8f, -1727.4f}, -1.506f},
      {"montellino", {8845.0f, 156.2f, -2810.0f}, -1.20f},
      {"montichello", {8845.0f, 156.2f, -2810.0f}, -1.20f},
      {"castelletto", {9544.5f, 3.8f, -7944.3f}, 0.45f},
      {"amalfi", {9544.5f, 3.8f, -7944.3f}, 0.45f},
      {"antrani", {9544.5f, 3.8f, -7944.3f}, 0.45f},
      {"sangiovanni", {5221.8f, 181.5f, -3423.0f}, 0.0f},
      {"sangimignano", {5221.8f, 181.5f, -3423.0f}, 0.0f},
      {"saintmartin", {1965.0f, 146.0f, -3075.0f}, -0.60f},
      {"eastnice", {1965.0f, 146.0f, -3075.0f}, -0.60f},
      {"festival", {6169.0f, 118.0f, -5935.0f}, 0.0f},
      {"horizonfestival", {6169.0f, 118.0f, -5935.0f}, 0.0f},
  }};
  for (const auto& h : kHubs) {
    if (key == h.alias) {
      out_pos = h.pos;
      if (out_heading_rad) *out_heading_rad = h.heading_rad;
      return true;
    }
  }
  return false;
}

std::array<float, 3> hub_spawn_for_name(std::string_view hub_name) {
  std::array<float, 3> pos{-345.25f, 5.11f, -5812.53f};
  (void)try_hub_spawn_for_name(hub_name, pos, nullptr);
  return pos;
}

WorldManifest make_fm3_circuit_manifest(std::string_view track_name, std::string_view ribbon) {
  const std::string tlo = lower_ascii(track_name);
  const std::string rlo = lower_ascii(ribbon);
  std::string rib_num = "00";
  if (const size_t us = rlo.rfind('_'); us != std::string::npos && us + 1 < rlo.size()) {
    rib_num = rlo.substr(us + 1);
  }
  WorldManifest m;
  m.game_id = "fm3";
  m.world_name = tlo;
  m.ribbon_name = rlo;
  m.kind = WorldKind::kCircuit;
  m.bin_zip_vpath = "media/tracks/" + tlo + "/bin.zip";
  m.col_vpath = "media/tracks/" + tlo + "/" + rlo + "/" + tlo + "_track_" + rib_num + ".col";
  m.pvs_vpath = "media/tracks/" + tlo + "/" + rlo + "/" + tlo + "_" + rib_num + ".pvs";
  m.pvsz_lookup_vpath = "media/tracks/" + tlo + "/" + rlo + "/pvszlookup_" + rib_num + ".dat";
  m.filename_map_vpath = "media/tracks/" + tlo + "/" + rlo + "/filenamemap_" + rib_num + ".dat";
  m.track_settings_vpath = "media/tracks/" + tlo + "/tracksettings.xml";
  m.cubemap_vpath = "media/tracks/" + tlo + "/staticcarcubemap.xpr";
  m.crowd_vpath = "media/tracks/" + tlo + "/" + rlo + "/" + tlo + "_" + rib_num + ".crowd";
  m.mlp_stem = std::string(track_name) + "_" + rib_num;
  return m;
}

bool parse_track_settings_xml(std::string_view xml, CircuitTrackLighting& out) {
  out = CircuitTrackLighting{};
  const std::string clean = strip_xml_comments(xml);
  bool any = false;
  std::string_view body, inner;

  if (find_xml_element_ci(clean, "SkyboxHeightOffset", body, inner)) {
    any |= xml_any_attr_float_ci(body, {"value", "val"}, out.skybox_height_offset);
  }
  if (find_xml_element_ci(clean, "LightAmbient", body, inner)) {
    any |= xml_attr_float_ci(body, "r", out.ambient_rgb[0]);
    any |= xml_attr_float_ci(body, "g", out.ambient_rgb[1]);
    any |= xml_attr_float_ci(body, "b", out.ambient_rgb[2]);
  }
  if (find_xml_element_ci(clean, "SHLighting", body, inner)) {
    any |= xml_attr_float_ci(body, "SHTopRed", out.sh_top_rgb[0]);
    any |= xml_attr_float_ci(body, "SHTopGreen", out.sh_top_rgb[1]);
    any |= xml_attr_float_ci(body, "SHTopBlue", out.sh_top_rgb[2]);
    any |= xml_attr_float_ci(body, "SHBottomRed", out.sh_bottom_rgb[0]);
    any |= xml_attr_float_ci(body, "SHBottomGreen", out.sh_bottom_rgb[1]);
    any |= xml_attr_float_ci(body, "SHBottomBlue", out.sh_bottom_rgb[2]);
    any |= xml_attr_float_ci(body, "SHDirRed", out.sh_dir_rgb[0]);
    any |= xml_attr_float_ci(body, "SHDirGreen", out.sh_dir_rgb[1]);
    any |= xml_attr_float_ci(body, "SHDirBlue", out.sh_dir_rgb[2]);
  }
  if (find_xml_element_ci(clean, "ShadowLightDirection", body, inner)) {
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
    const bool got_x = xml_attr_float_ci(body, "x", sx);
    const bool got_y = xml_attr_float_ci(body, "y", sy);
    const bool got_z = xml_attr_float_ci(body, "z", sz);
    if (got_x || got_y || got_z) {
      const float len = std::sqrt(sx * sx + sy * sy + sz * sz);
      if (len > 1e-6f) {
        // Forza's ShadowLightDirection points from the light downward (y < 0); flip to unit vector toward sun (+Y).
        if (sy < 0.0f) {
          sx = -sx;
          sy = -sy;
          sz = -sz;
        }
        out.sun_dir = {sx / len, sy / len, sz / len};
        out.has_sun_dir = true;
        any = true;
      }
    }
  }
  if (find_xml_element_ci(clean, "ShadowColor", body, inner)) {
    any |= xml_attr_float_ci(body, "r", out.shadow_color_rgb[0]);
    any |= xml_attr_float_ci(body, "g", out.shadow_color_rgb[1]);
    any |= xml_attr_float_ci(body, "b", out.shadow_color_rgb[2]);
  }
  if (find_xml_element_ci(clean, "LightColor", body, inner)) {
    any |= xml_attr_float_ci(body, "r", out.light_color_rgb[0]);
    any |= xml_attr_float_ci(body, "g", out.light_color_rgb[1]);
    any |= xml_attr_float_ci(body, "b", out.light_color_rgb[2]);
  }
  if (find_xml_element_ci(clean, "DarkColor", body, inner)) {
    any |= xml_attr_float_ci(body, "r", out.dark_color_rgb[0]);
    any |= xml_attr_float_ci(body, "g", out.dark_color_rgb[1]);
    any |= xml_attr_float_ci(body, "b", out.dark_color_rgb[2]);
  }

  // Fog / Settings0 (supports both <Fog><Settings0 .../></Fog> and standalone <Settings0 .../>).
  {
    std::string_view fog_body, fog_inner;
    std::string_view s0_body, s0_inner;
    bool have_s0 = false;
    if (find_xml_element_ci(clean, "Fog", fog_body, fog_inner)) {
      have_s0 = find_xml_element_ci(fog_inner, "Settings0", s0_body, s0_inner);
      if (!have_s0) {
        s0_body = fog_body;
        s0_inner = fog_inner;
        have_s0 = !s0_body.empty() || !s0_inner.empty();
      }
    } else {
      have_s0 = find_xml_element_ci(clean, "Settings0", s0_body, s0_inner);
    }
    if (have_s0) {
      bool got_fog = false;
      bool explicit_enabled = false;
      if (xml_attr_bool_ci(s0_body, {"Enabled", "Enable", "FogEnabled", "On"}, out.fog_enabled)) {
        explicit_enabled = true;
        got_fog = true;
      } else {
        float en_f = 0.0f;
        if (xml_child_float_ci(s0_inner, {"Enabled", "Enable", "FogEnabled"}, en_f)) {
          out.fog_enabled = (en_f != 0.0f);
          explicit_enabled = true;
          got_fog = true;
        }
      }
      bool got_rgb = false;
      got_rgb |= xml_any_attr_float_ci(s0_body, {"r", "ColorR", "Red", "FogColorR"}, out.fog_color_rgb[0]);
      got_rgb |= xml_any_attr_float_ci(s0_body, {"g", "ColorG", "Green", "FogColorG"}, out.fog_color_rgb[1]);
      got_rgb |= xml_any_attr_float_ci(s0_body, {"b", "ColorB", "Blue", "FogColorB"}, out.fog_color_rgb[2]);
      if (!got_rgb) {
        std::string_view col_b, col_i;
        if (find_xml_element_ci(s0_inner, "Color", col_b, col_i) ||
            find_xml_element_ci(s0_inner, "FogColor", col_b, col_i)) {
          got_rgb |= xml_any_attr_float_ci(col_b, {"r", "Red"}, out.fog_color_rgb[0]);
          got_rgb |= xml_any_attr_float_ci(col_b, {"g", "Green"}, out.fog_color_rgb[1]);
          got_rgb |= xml_any_attr_float_ci(col_b, {"b", "Blue"}, out.fog_color_rgb[2]);
        }
      }
      if (got_rgb && std::max({out.fog_color_rgb[0], out.fog_color_rgb[1], out.fog_color_rgb[2]}) > 2.0f) {
        for (float& c : out.fog_color_rgb) c = std::clamp(c / 255.0f, 0.0f, 1.0f);
      }
      got_fog |= got_rgb;
      got_fog |= xml_any_attr_float_ci(s0_body, {"Near", "NearDist", "Start", "StartDistance", "FogNear"}, out.fog_near) ||
                 xml_child_float_ci(s0_inner, {"Near", "NearDist", "Start", "StartDistance", "FogNear"}, out.fog_near);
      got_fog |= xml_any_attr_float_ci(s0_body, {"Far", "FarDist", "End", "EndDistance", "FogFar"}, out.fog_far) ||
                 xml_child_float_ci(s0_inner, {"Far", "FarDist", "End", "EndDistance", "FogFar"}, out.fog_far);
      got_fog |= xml_any_attr_float_ci(s0_body, {"FarDensity", "Density", "MaxDensity", "FogFarDensity"},
                                       out.fog_far_density) ||
                 xml_child_float_ci(s0_inner, {"FarDensity", "Density", "MaxDensity", "FogFarDensity"},
                                    out.fog_far_density);
      if (got_fog && !explicit_enabled && out.fog_far_density > 0.0f) {
        out.fog_enabled = true;
      }
      any |= got_fog;
    }
  }

  // Bloom cutoff & scale (supports both FM3 top-level <bloomCutoff>/<bloomScale> and FH <bloom><cutoff/><scale/></bloom>).
  if (find_xml_element_ci(clean, "bloomCutoff", body, inner)) {
    any |= xml_any_attr_float_ci(body, {"value", "val"}, out.bloom_cutoff) || parse_finite_float(inner, out.bloom_cutoff);
  }
  if (find_xml_element_ci(clean, "bloomScale", body, inner)) {
    any |= xml_any_attr_float_ci(body, {"value", "val"}, out.bloom_scale) || parse_finite_float(inner, out.bloom_scale);
  }
  if (find_xml_element_ci(clean, "bloom", body, inner)) {
    any |= xml_child_float_ci(inner, {"cutoff"}, out.bloom_cutoff);
    any |= xml_child_float_ci(inner, {"scale"}, out.bloom_scale);
  }

  // Road specular & glossiness.
  if (find_xml_element_ci(clean, "RoadSpecular", body, inner)) {
    any |= xml_any_attr_float_ci(body, {"RoadSpec", "RoadSpecular", "Specular", "Intensity", "Scale", "value"},
                                 out.road_specular) ||
           xml_child_float_ci(inner, {"RoadSpec", "RoadSpecular", "Specular", "Intensity", "Scale"},
                              out.road_specular);
    any |= xml_any_attr_float_ci(body, {"RoadGlossiness", "Glossiness", "Power", "Exponent"}, out.road_glossiness) ||
           xml_child_float_ci(inner, {"RoadGlossiness", "Glossiness", "Power", "Exponent"}, out.road_glossiness);
  }
  if (find_xml_element_ci(clean, "RoadGlossiness", body, inner)) {
    any |= xml_any_attr_float_ci(body, {"value", "val"}, out.road_glossiness) ||
           parse_finite_float(inner, out.road_glossiness);
  }

  // Crowds lighting & sprite distance.
  if (find_xml_element_ci(clean, "Crowds", body, inner)) {
    any |= xml_any_attr_float_ci(body, {"dark_x", "dark_r"}, out.crowd_dark_rgb[0]);
    any |= xml_any_attr_float_ci(body, {"dark_y", "dark_g"}, out.crowd_dark_rgb[1]);
    any |= xml_any_attr_float_ci(body, {"dark_z", "dark_b"}, out.crowd_dark_rgb[2]);
    any |= xml_any_attr_float_ci(body, {"light_x", "light_r"}, out.crowd_light_rgb[0]);
    any |= xml_any_attr_float_ci(body, {"light_y", "light_g"}, out.crowd_light_rgb[1]);
    any |= xml_any_attr_float_ci(body, {"light_z", "light_b"}, out.crowd_light_rgb[2]);
    any |= xml_any_attr_float_ci(body, {"SpriteDistance", "sprite_dist"}, out.crowd_sprite_dist);
  }

  out.parsed = any;
  return any;
}

bool parse_post_processing_zones_xml(std::string_view xml, std::vector<WorldPostZone>& out_zones) {
  out_zones.clear();
  const std::string clean = strip_xml_comments(xml);
  for_each_xml_element_ci(clean, "PostProcessingZone", [&](std::string_view zbody, std::string_view zinner) {
    WorldPostZone zone;
    (void)xml_attr_string_ci(zbody, "Name", zone.name);
    if (!xml_attr_string_ci(zbody, "ColorGradingMap", zone.color_grading_day)) {
      (void)xml_attr_string_ci(zbody, "ColorGradingMapDay", zone.color_grading_day);
    }
    (void)xml_attr_string_ci(zbody, "ColorGradingMapNight", zone.color_grading_night);
    if (!xml_attr_string_ci(zbody, "Fog", zone.fog_preset)) {
      (void)xml_attr_string_ci(zbody, "FogPreset", zone.fog_preset);
    }

    for_each_xml_element_ci(zinner, "PostProcessingZoneTriangle",
                            [&](std::string_view /*tbody*/, std::string_view tinner) {
      std::vector<std::array<float, 2>> pts;
      pts.reserve(3);
      for_each_xml_element_ci(tinner, "PostProcessingZoneTrianglePoint",
                              [&](std::string_view pbody, std::string_view /*pinner*/) {
        float px = 0.0f, pz = 0.0f;
        const bool has_x = xml_any_attr_float_ci(pbody, {"posX", "x"}, px);
        const bool has_z = xml_any_attr_float_ci(pbody, {"posZ", "z"}, pz);
        if (has_x && has_z) {
          pts.push_back({px, pz});
        }
      });
      if (pts.size() >= 3u) {
        for (size_t i = 1; i + 1 < pts.size(); ++i) {
          zone.triangles_xz.push_back(
              {pts[0][0], pts[0][1], pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1]});
        }
      }
    });

    if (!zone.name.empty() || !zone.triangles_xz.empty() || !zone.color_grading_day.empty() ||
        !zone.fog_preset.empty()) {
      out_zones.push_back(std::move(zone));
    }
  });
  return !out_zones.empty();
}

WorldPostGradingSample sample_post_processing_zones(std::span<const WorldPostZone> zones, double x, double z) {
  WorldPostGradingSample out{};
  if (!std::isfinite(x) || !std::isfinite(z)) return out;

  for (const auto& zone : zones) {
    bool hit = false;
    for (const auto& tri : zone.triangles_xz) {
      if (point_in_triangle_xz(x, z, tri)) {
        hit = true;
        break;
      }
    }
    if (!hit) continue;

    out.zone_name = zone.name;
    out.matched = true;

    const std::string key = lower_alnum_ascii(zone.name) + " " + lower_alnum_ascii(zone.color_grading_day) + " " +
                            lower_alnum_ascii(zone.color_grading_night) + " " + lower_alnum_ascii(zone.fog_preset);
    auto has = [&](const char* tok) { return key.find(tok) != std::string::npos; };

    if (has("amalfi") || has("nice") || has("coast") || has("harbour") || has("harbor") || has("castelletto") ||
        has("riviera")) {
      out.tint_rgb = {1.03f, 1.01f, 0.97f};
      out.fog_rgb = {0.72f, 0.87f, 0.96f};
      out.fog_density = 0.85f;
      out.warmth = 0.08f;
      out.saturation = 1.08f;
    } else if (has("sisteron") || has("alps") || has("alpine") || has("mountain") || has("pass") ||
               has("saintmartin")) {
      out.tint_rgb = {0.97f, 1.00f, 1.05f};
      out.fog_rgb = {0.70f, 0.82f, 0.96f};
      out.fog_density = 0.92f;
      out.warmth = -0.05f;
      out.saturation = 1.04f;
    } else if (has("montellino") || has("sangiovanni") || has("tuscany") || has("vineyard") || has("valley")) {
      out.tint_rgb = {1.06f, 1.01f, 0.93f};
      out.fog_rgb = {0.82f, 0.86f, 0.90f};
      out.fog_density = 0.95f;
      out.warmth = 0.12f;
      out.saturation = 1.10f;
    }

    if (has("fogsville") || has("tunnel") || has("industrial")) {
      out.fog_density = 1.25f;
    }
    return out;
  }
  return out;
}

bool parse_dds_3d_lut_rgba16(std::span<const uint8_t> dds_bytes, std::vector<uint8_t>& out_rgba16x16x16) {
  out_rgba16x16x16.clear();
  constexpr size_t kHeaderSize = 128u;
  constexpr size_t kVoxels = 16u * 16u * 16u;
  constexpr size_t kPayloadSize = kVoxels * 4u;
  if (dds_bytes.size() < kHeaderSize + kPayloadSize) return false;
  if (std::memcmp(dds_bytes.data(), "DDS ", 4) != 0) return false;

  auto load_le32 = [](const uint8_t* p) -> uint32_t {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8u) | (uint32_t(p[2]) << 16u) | (uint32_t(p[3]) << 24u);
  };

  const uint32_t dw_size = load_le32(&dds_bytes[4]);
  const uint32_t dw_height = load_le32(&dds_bytes[12]);
  const uint32_t dw_width = load_le32(&dds_bytes[16]);
  const uint32_t dw_depth = load_le32(&dds_bytes[24]);
  const uint32_t ddpf_size = load_le32(&dds_bytes[76]);
  const uint32_t ddpf_bitcount = load_le32(&dds_bytes[88]);
  if (dw_size != 124u || dw_height != 16u || dw_width != 16u || dw_depth != 16u ||
      ddpf_size != 32u || ddpf_bitcount != 32u) {
    return false;
  }

  uint32_t r_mask = load_le32(&dds_bytes[92]);
  uint32_t g_mask = load_le32(&dds_bytes[96]);
  uint32_t b_mask = load_le32(&dds_bytes[100]);
  const uint32_t a_mask = load_le32(&dds_bytes[104]);
  if (r_mask == 0u && g_mask == 0u && b_mask == 0u) {
    r_mask = 0x00FF0000u;
    g_mask = 0x0000FF00u;
    b_mask = 0x000000FFu;
  }

  struct MaskInfo {
    uint32_t mask = 0u;
    uint32_t shift = 0u;
    uint32_t max_val = 0u;
  };
  auto make_mask_info = [](uint32_t m) -> MaskInfo {
    MaskInfo info{m, 0u, 0u};
    if (m == 0u) return info;
    uint32_t tmp = m;
    while ((tmp & 1u) == 0u) {
      tmp >>= 1u;
      ++info.shift;
    }
    info.max_val = tmp;
    return info;
  };
  auto extract = [](uint32_t px, const MaskInfo& mi, uint8_t zero_default) -> uint8_t {
    if (mi.mask == 0u || mi.max_val == 0u) return zero_default;
    const uint32_t val = (px & mi.mask) >> mi.shift;
    if (mi.max_val == 0xFFu) return static_cast<uint8_t>(val);
    return static_cast<uint8_t>((uint64_t(val) * 255u + (mi.max_val / 2u)) / mi.max_val);
  };

  const MaskInfo rm = make_mask_info(r_mask);
  const MaskInfo gm = make_mask_info(g_mask);
  const MaskInfo bm = make_mask_info(b_mask);
  const MaskInfo am = make_mask_info(a_mask);

  out_rgba16x16x16.resize(kPayloadSize);
  const uint8_t* src = dds_bytes.data() + kHeaderSize;
  for (size_t i = 0; i < kVoxels; ++i) {
    const uint32_t px = load_le32(src + i * 4u);
    out_rgba16x16x16[i * 4u + 0u] = extract(px, rm, 0u);
    out_rgba16x16x16[i * 4u + 1u] = extract(px, gm, 0u);
    out_rgba16x16x16[i * 4u + 2u] = extract(px, bm, 0u);
    out_rgba16x16x16[i * 4u + 3u] = extract(px, am, 255u);
  }
  return true;
}

// ---- OpenWorldBackend (ARCH-18: FH1 Colorado & FH2 Anthem + Showrooms) ----

OpenWorldBackend::OpenWorldBackend() : stream_cache_(std::make_unique<OpenWorldStreamCache>()) {}
OpenWorldBackend::~OpenWorldBackend() {
  if (bin_zip_) bin_zip_->stop_extent_warming(), world_bundle::release_bundle_index(bin_zip_.get());
  world_batch_cache::erase(this), collision_residency::erase(this);
}

bool OpenWorldBackend::reload_collision_window(double focus_x, double focus_z, double radius_m,
                                               std::vector<fh1::FizTile>& out_tiles) {
  out_tiles.clear(), scenery_.clear(), loaded_tiles_ = 0;
  if (!have_col_ || !bin_zip_ || !bin_zip_->is_open() || col_index_.width == 0u || !stream_cache_) return false;
  std::vector<LoadedFizTile> loaded;
  std::shared_ptr<drive::MeshGround> ground;
  if (!stream_cache_->gather_collision_window(*bin_zip_, col_index_, focus_x, focus_z, radius_m, active_route_, loaded,
                                              ground, scenery_))
    return false;
  loaded_tiles_ = loaded.size();
  collision_residency::record_committed(this, focus_x, focus_z, radius_m, active_route_, ground);
  collision_.set_ground(std::move(ground));
  out_tiles.reserve(loaded.size());
  for (const auto& entry : loaded)
    if (entry.tile) out_tiles.push_back(*entry.tile);
  return true;
}

bool OpenWorldBackend::open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                                     double focus_x, double focus_z, double radius_m, std::string* error) {
  manifest_ = manifest;
  loaded_ = false;
  have_col_ = false;
  vfs_ = &vfs;
  bin_zip_.reset();
  col_index_ = fh1::ColIndex{};
  hex_grid_ = fh1data::HexGrid{};
  pvs_table_ = fh1::PvsObjectTable{};
  fallback_pvs_tex_ids_.clear();
  pvsz_lookup_ = fh1data::PvszLookup{};
  filename_map_ = fh1data::FilenameMap{};
  zip_tex_map_.clear();
  rmb_members_.clear();
  rmb_by_number_.clear();
  fpvs_version_ = 0;
  loaded_tiles_ = 0;
  floor_y_ = 0.0f;
  stream_focus_x_ = 0.0;
  stream_focus_z_ = 0.0;
  stream_radius_m_ = radius_m;
  has_stream_focus_ = false;
  visual_generation_ = 0;
  bounds_ = WorldBounds{};
  lighting_ = CircuitTrackLighting{};
  scenery_.clear();
  visual_batches_.clear();
  post_zones_.clear();
  crowd_ = fh1::CrowdData{};
  if (!stream_cache_) stream_cache_ = std::make_unique<OpenWorldStreamCache>();
  collision_.set_route_ground(nullptr);
  stream_cache_->clear();
  stream_cache_->load_surfaces(vfs);
  stream_cache_->set_active_route(active_route_);

  // 1. Parse .col lattice (optional for showrooms like uiautoshow).
  if (!manifest_.col_vpath.empty()) {
    std::vector<uint8_t> col_bytes;
    if (vfs.read_file(manifest_.col_vpath, col_bytes, manifest_.is_showroom ? nullptr : error)) {
      have_col_ = fh1::parse_col(col_bytes, col_index_, manifest_.is_showroom ? nullptr : error);
    }
  }
  if (!have_col_ && !manifest_.is_showroom) return false;
  if (have_col_) stream_cache_->set_occupied_cells(col_index_);

  // 2. Open bin.zip via StreamingZipArchive (works identically for folders, ISO, and MemoryMount).
  if (!manifest_.bin_zip_vpath.empty()) {
    auto szip = std::make_unique<shift::vfs::StreamingZipArchive>();
    if (szip->open(vfs, manifest_.bin_zip_vpath, nullptr)) {
      index_zip_textures(*szip, zip_tex_map_);
      rmb_members_ = szip->list_members_with_suffix(".rmb.bin");
      rmb_by_number_.reserve(rmb_members_.size());
      for (const auto& m : rmb_members_)
        if (const uint32_t num = parse_rmb_model_number(m); num > 0u) rmb_by_number_.emplace(num, m);
      bin_zip_ = std::move(szip);
    }
  }
  std::vector<uint8_t> hex_bytes;
  if (!manifest_.hex_vpath.empty() && vfs.read_file(manifest_.hex_vpath, hex_bytes, nullptr))
    (void)fh1data::HexGrid::parse(hex_bytes, hex_grid_, nullptr);
  std::vector<uint8_t> pvs_bytes;
  if (!manifest_.pvs_vpath.empty() && vfs.read_file(manifest_.pvs_vpath, pvs_bytes, nullptr)) {
    fpvs_version_ = read_fpvs_version(pvs_bytes);
    if (!fh1::parse_object_table(pvs_bytes, pvs_table_, nullptr))
      fallback_pvs_tex_ids_ = recover_fallback_pvs_textures(pvs_bytes, zip_tex_map_);
  }
  std::vector<uint8_t> lookup_bytes;
  if (!manifest_.pvsz_lookup_vpath.empty() && vfs.read_file(manifest_.pvsz_lookup_vpath, lookup_bytes, nullptr)) {
    (void)fh1data::PvszLookup::parse(lookup_bytes, pvsz_lookup_, nullptr);
  }
  std::vector<uint8_t> fmap_bytes;
  if (!manifest_.filename_map_vpath.empty() && vfs.read_file(manifest_.filename_map_vpath, fmap_bytes, nullptr)) {
    (void)fh1data::FilenameMap::parse(fmap_bytes, filename_map_, nullptr);
  }
  std::vector<uint8_t> ts_bytes;
  if (!manifest_.track_settings_vpath.empty() && vfs.read_file(manifest_.track_settings_vpath, ts_bytes, nullptr)) {
    parse_track_settings_xml(std::string_view(reinterpret_cast<const char*>(ts_bytes.data()), ts_bytes.size()),
                             lighting_);
  }
  if (!manifest_.world_name.empty()) {
    const std::string track_dir = "media/tracks/" + lower_ascii(manifest_.world_name);
    const std::string rib_dir =
        manifest_.ribbon_name.empty() ? track_dir : (track_dir + "/" + lower_ascii(manifest_.ribbon_name));
    const std::array<std::string, 4> pp_candidates = {
        rib_dir + "/postprocessingzones_safe.xml",
        rib_dir + "/postprocessingzones.xml",
        track_dir + "/postprocessingzones_safe.xml",
        track_dir + "/postprocessingzones.xml",
    };
    for (const auto& pp_vpath : pp_candidates) {
      std::vector<uint8_t> pp_bytes;
      if (vfs.read_file(pp_vpath, pp_bytes, nullptr)) {
        if (parse_post_processing_zones_xml(
                std::string_view(reinterpret_cast<const char*>(pp_bytes.data()), pp_bytes.size()), post_zones_)) {
          break;
        }
      }
    }
  }
  (void)try_load_crowd_from_vfs(vfs, manifest_, crowd_);

  // 4. Compute initial focus (honor manifest.default_spawn when caller passes default (0, 0)),
  //    bounds, and nearby .fiz collision tiles from bin_zip_.
  double eff_fx = focus_x, eff_fz = focus_z;
  if (!manifest_.is_showroom && focus_x == 0.0 && focus_z == 0.0 &&
      (manifest_.default_spawn[0] != 0.0f || manifest_.default_spawn[2] != 0.0f)) {
    eff_fx = double(manifest_.default_spawn[0]);
    eff_fz = double(manifest_.default_spawn[2]);
  }
  std::vector<fh1::FizTile> tiles;
  if (have_col_) {
    const float x0 = col_index_.x0;
    const float z0 = col_index_.z0;
    const float x1 = x0 + float(col_index_.width) * col_index_.cell_size;
    const float z1 = z0 + float(col_index_.height) * col_index_.cell_size;
    bounds_.min_pt = {x0, -50.0f, z0};
    bounds_.max_pt = {x1, 500.0f, z1};
    bounds_.valid = true;

    auto pick_focus = [&](double& fx, double& fz) {
      if (col_index_.width == 0u) return;
      for (const auto& rec : col_index_.records) {
        const uint32_t ci = rec.cell % col_index_.width;
        const uint32_t cj = rec.cell / col_index_.width;
        const double cx = double(x0) + (double(ci) + 0.5) * double(col_index_.cell_size);
        const double cz = double(z0) + (double(cj) + 0.5) * double(col_index_.cell_size);
        if (std::hypot(cx - fx, cz - fz) <= radius_m) return;
      }
      if (!col_index_.records.empty()) {
        const auto& mid = col_index_.records[col_index_.records.size() / 2];
        const uint32_t ci = mid.cell % col_index_.width;
        const uint32_t cj = mid.cell / col_index_.width;
        fx = double(x0) + (double(ci) + 0.5) * double(col_index_.cell_size);
        fz = double(z0) + (double(cj) + 0.5) * double(col_index_.cell_size);
        manifest_.default_spawn[0] = float(fx);
        manifest_.default_spawn[2] = float(fz);
      }
    };
    pick_focus(eff_fx, eff_fz);
    if (radius_m > 0.0) (void)reload_collision_window(eff_fx, eff_fz, radius_m, tiles);
  }

  if (!tiles.empty()) {
    bool found_flat = false;
    bool found_open_sky = false;
    double best_score = -1.0;
    double best_open_sky_score = -1.0;
    double spawn_x = eff_fx, spawn_z = eff_fz, spawn_y = 0.0;
    double open_sky_x = eff_fx, open_sky_z = eff_fz, open_sky_y = 0.0;
    static constexpr std::array<std::array<double, 2>, 4> kWheelFootprint{{
        {-1.2, -1.2},
        {1.2, -1.2},
        {-1.2, 1.2},
        {1.2, 1.2},
    }};
    bool any_tagged_tri = false;
    for (const auto& ft : tiles) {
      if (!ft.routes.empty()) any_tagged_tri = true;
      for (const auto& tri : ft.triangles) {
        if (tri.flags != 0u || tri.word != 0u || tri.surface == kCameraCollisionSurface) {
          any_tagged_tri = true;
          break;
        }
      }
      if (any_tagged_tri) break;
    }
    for (const auto& ft : tiles) {
      const uint16_t rmask = compute_fiz_route_mask(ft, active_route_);
      for (const auto& tri : ft.triangles) {
        if (any_tagged_tri && !fiz_triangle_collides_with_car(tri, rmask)) continue;
        if (tri.normal[1] < 0.95f) continue;
        if (tri.v[0] >= ft.vertices.size() || tri.v[1] >= ft.vertices.size() || tri.v[2] >= ft.vertices.size()) {
          continue;
        }
        const auto& a = ft.vertices[tri.v[0]];
        const auto& b = ft.vertices[tri.v[1]];
        const auto& c = ft.vertices[tri.v[2]];
        const double cx = (double(a[0]) + double(b[0]) + double(c[0])) / 3.0;
        const double tri_y = (double(a[1]) + double(b[1]) + double(c[1])) / 3.0;
        const double cz = (double(a[2]) + double(b[2]) + double(c[2])) / 3.0;
        const double dist = std::hypot(cx - eff_fx, cz - eff_fz);
        if (dist > 220.0) continue;
        const double area = 0.5 * std::fabs((double(b[0]) - double(a[0])) * (double(c[2]) - double(a[2])) -
                                            (double(c[0]) - double(a[0])) * (double(b[2]) - double(a[2])));
        if (area < 1.5) continue;
        const double clamped_area = std::min(area, 80.0);
        const double road_bonus = (tri.surface == 0u || tri.surface == 1u) ? 8.0 : 1.0;
        const double prox = 1.0 / (1.0 + dist / 35.0);
        const double score = clamped_area * road_bonus * prox;
        if (score <= best_score && (found_flat || score <= best_open_sky_score)) continue;
        double gy = 0.0;
        if (!collision_.sample_height(cx, cz, gy)) continue;
        // sample_height casts straight down from y = +2000 (always hitting the highest surface).
        // Skip any candidate triangle sitting underneath an overpass, courtyard deck, or plaza roof.
        if (std::fabs(gy - tri_y) >= 0.75) continue;

        bool footprint_clear = true;
        for (const auto& off : kWheelFootprint) {
          double wy = 0.0;
          if (!collision_.sample_height(cx + off[0], cz + off[1], wy) || std::fabs(wy - gy) > 0.12) {
            footprint_clear = false;
            break;
          }
        }
        if (footprint_clear && score > best_score) {
          best_score = score;
          spawn_x = cx;
          spawn_y = gy;
          spawn_z = cz;
          found_flat = true;
        } else if (!found_flat && score > best_open_sky_score) {
          best_open_sky_score = score;
          open_sky_x = cx;
          open_sky_y = gy;
          open_sky_z = cz;
          found_open_sky = true;
        }
      }
    }
    if (!found_flat && found_open_sky) {
      spawn_x = open_sky_x;
      spawn_y = open_sky_y;
      spawn_z = open_sky_z;
      found_flat = true;
    }
    if (found_flat) {
      manifest_.default_spawn[0] = float(spawn_x);
      manifest_.default_spawn[1] = float(spawn_y + 0.35);
      manifest_.default_spawn[2] = float(spawn_z);
      floor_y_ = float(spawn_y);
      eff_fx = spawn_x;
      eff_fz = spawn_z;
    } else {
      double ground_y = 0.0;
      if (collision_.sample_height(eff_fx, eff_fz, ground_y)) {
        manifest_.default_spawn[0] = float(eff_fx);
        manifest_.default_spawn[1] = float(ground_y + 0.35);
        manifest_.default_spawn[2] = float(eff_fz);
        floor_y_ = float(ground_y);
      }
    }
  }

  // 5. Stream textured GPU-ready visual batches around the focus point.
  if (radius_m > 0.0 && bin_zip_ && bin_zip_->is_open()) {
    (void)stream_visual_batches(eff_fx, eff_fz, radius_m);
  }

  // 6. Showroom / fallback collision ground when no .fiz tiles were loaded, OR when a showroom's
  //    .fiz bounding shell returns an overhead roof/ceiling height with no visual floor beneath it
  //    (e.g. FH2 uiworkshop / uipaintshop where the studio floor sits near y=0 under a 10m canopy).
  if (manifest_.is_showroom && !tiles.empty() && floor_y_ > 2.5f) {
    float near_fiz_floor = 0.0f;
    float low_studio_floor = 0.0f;
    const bool has_visual_floor_at_fiz =
        try_compute_showroom_floor_y(visual_batches_, near_fiz_floor, floor_y_ - 0.85f, floor_y_ + 0.85f);
    if (!has_visual_floor_at_fiz &&
        try_compute_showroom_floor_y(visual_batches_, low_studio_floor, -2.0f, 2.5f)) {
      floor_y_ = low_studio_floor;
      collision_.build_flat_fallback(200.0f, floor_y_);
      manifest_.default_spawn = {0.0f, floor_y_ + 0.35f, 0.0f};
    }
  }
  if (tiles.empty()) {
    if (manifest_.is_showroom) {
      floor_y_ = compute_showroom_floor_y(visual_batches_);
      collision_.build_flat_fallback(200.0f, floor_y_);
      manifest_.default_spawn = {0.0f, floor_y_ + 0.35f, 0.0f};
    } else {
      floor_y_ = 0.0f;
      collision_.build_flat_fallback(2000.0f, 0.0f);
      for (int gx = -10; gx < 10; ++gx) {
        for (int gz = -10; gz < 10; ++gz) {
          const float px = float(gx) * 20.0f;
          const float pz = float(gz) * 20.0f;
          const bool is_road = std::abs(gx) <= 1;
          const std::array<float, 3> col = is_road ? std::array<float, 3>{0.24f, 0.25f, 0.27f}
                                                   : ((gx + gz) & 1 ? std::array<float, 3>{0.28f, 0.44f, 0.24f}
                                                                    : std::array<float, 3>{0.25f, 0.40f, 0.22f});
          WorldTriangle t1{{px, 0.0f, pz}, {px + 20.0f, 0.0f, pz}, {px + 20.0f, 0.0f, pz + 20.0f}, {0, 1, 0}, col, 0};
          WorldTriangle t2{{px, 0.0f, pz}, {px + 20.0f, 0.0f, pz + 20.0f}, {px, 0.0f, pz + 20.0f}, {0, 1, 0}, col, 0};
          scenery_.push_back(t1);
          scenery_.push_back(t2);
        }
      }
    }
  }

  stream_focus_x_ = eff_fx;
  stream_focus_z_ = eff_fz;
  stream_radius_m_ = radius_m;
  has_stream_focus_ = true;
  if (stream_cache_) stream_cache_->set_floor_y(floor_y_);
  visual_generation_ = 1u;
  loaded_ = true;
  return true;
}

bool OpenWorldBackend::stream_visual_batches_into(
    double focus_x, double focus_z, double radius_m, double focus_y, int route,
    const std::vector<WorldTriangle>& scenery_ref, std::vector<WorldVisualBatch>& out_batches, WorldBounds& out_bounds,
    StreamedPgeoExtras* out_pgeo_extras, std::vector<std::shared_ptr<const CachedBatchGroup>>* out_batch_groups) const {
  if (!bin_zip_ || !bin_zip_->is_open() || !stream_cache_) return false;
  out_batches.clear();
  if (out_batch_groups) out_batch_groups->clear();
  const auto lim = compute_stream_visual_limits(detect_streaming_policy(), radius_m < 420.0, radius_m);
  const size_t kMaxWorldChunks = lim.max_world_chunks, kMaxPlacedProps = lim.max_placed_props;
  const size_t kMaxVisualTris = lim.max_visual_tris;
  const double prop_rad = lim.prop_radius_m, chunk_lim = lim.chunk_limit_m;
  size_t loaded_world_chunks = 0, loaded_placed_props = 0, total_tris = 0;
  std::unordered_set<std::string> loaded_world_names;
  auto load_rmb = [&](const std::string& p) {
    return stream_cache_->get_or_load_rmb(*bin_zip_, p, zip_tex_map_, parse_fm3_rmb_materials_fallback);
  };

  auto emit_rmb = [&](const std::string& member_path, const fh1::Placement* placement, bool require_ws,
                      bool check_radius, const WorldBackendLodFilter* lod_flt = nullptr,
                      bool is_secondary = false) -> bool {
    if (total_tris >= kMaxVisualTris) return false;
    if (!placement && (loaded_world_chunks >= kMaxWorldChunks || !loaded_world_names.insert(member_path).second)) {
      return false;
    }
    if (placement && loaded_placed_props >= kMaxPlacedProps) return false;
    auto cached = load_rmb(member_path);
    if (!cached || (require_ws && !placement && !manifest_.is_showroom && !cached->is_world_space)) return false;
    if (check_radius && !placement && !manifest_.is_showroom &&
        !rmb_within_radius(cached->model, focus_x, focus_z, chunk_lim))
      return false;
    const size_t before = out_batches.size();
    append_rmb_visual_batches(cached->model, cached->raw, member_path, /*negate_z=*/true, manifest_.is_showroom,
                              placement, &pvs_table_, &fallback_pvs_tex_ids_, zip_tex_map_, {bin_zip_.get()},
                              out_batches, out_bounds, total_tris, kMaxVisualTris, &lighting_, lod_flt, is_secondary);
    if (out_batches.size() <= before) return false;
    if (placement)
      ++loaded_placed_props;
    else
      ++loaded_world_chunks;
    return true;
  };

  if (!manifest_.is_showroom && !hex_grid_.empty()) {
    HexPvsGatherResult gather;
    stream_cache_->gather_hex_pvs_zones(*bin_zip_, hex_grid_, pvs_table_, pvsz_lookup_, filename_map_, focus_x, focus_y,
                                        focus_z, prop_rad, route, gather);
    prefetch_gather_rmbs(*stream_cache_, *bin_zip_, gather, rmb_by_number_, zip_tex_map_,
                         parse_fm3_rmb_materials_fallback, kMaxWorldChunks, kMaxPlacedProps);
    WorldBackendLodFilter lod_filter;
    struct DecodeJob {
      const std::string* mem = nullptr;
      std::shared_ptr<const CachedRmbData> cached;
      const fh1::Placement* placement = nullptr;
      bool is_secondary = false;
      uint64_t unit_key = 0;
      const PvsLodSpec* pvs_lod = nullptr;
      uint32_t world_oid = 0xFFFFFFFFu;
    };
    auto lod_sig = [&](const fh1::RenderModel& rmb, bool is_sec, const PvsLodSpec* pl) -> uint64_t {
      if (pl && pl->valid()) return static_cast<uint64_t>(pvs_lod_spec_hash(*pl)) ^ uint64_t { 0xA55A0001u };
      return world_batch_cache::compute_lod_suppression_hash(rmb, lod_filter, is_sec, skipped_visual_object,
                                                             extract_lod_family, compute_rmb_object_bounds);
    };
    auto find_wlod = [&](uint32_t mid) -> const PvsLodSpec* {
      auto wi = gather.world_lod_specs.find(mid);
      return (wi != gather.world_lod_specs.end() && wi->second.valid()) ? &wi->second : nullptr;
    };
    std::vector<DecodeJob> jobs;
    std::vector<std::tuple<const std::string*, std::shared_ptr<const CachedRmbData>, const PvsLodSpec*>> prim;
    for (uint32_t mid : gather.primary_world_ids) {
      if (prim.size() >= kMaxWorldChunks - 256u) break;
      auto it = rmb_by_number_.find(mid);
      if (it == rmb_by_number_.end() || !loaded_world_names.insert(it->second).second) continue;
      auto cached = load_rmb(it->second);
      if (!cached || !cached->is_world_space || !rmb_within_radius(cached->model, focus_x, focus_z, chunk_lim))
        continue;
      const PvsLodSpec* wlod = find_wlod(mid);
      if (!wlod) lod_filter.register_model(cached->model, true, false, &skipped_visual_object);
      prim.emplace_back(&it->second, std::move(cached), wlod);
    }
    for (auto& [mem, c, wlod] : prim) {
      const uint64_t k = make_world_chunk_unit_key(*mem, false, lod_sig(c->model, false, wlod));
      jobs.push_back({mem, std::move(c), nullptr, false, k, wlod});
      ++loaded_world_chunks;
    }
    for (uint32_t mid : gather.secondary_world_ids) {
      if (jobs.size() >= kMaxWorldChunks) break;
      auto it = rmb_by_number_.find(mid);
      if (it == rmb_by_number_.end() || !loaded_world_names.insert(it->second).second) continue;
      auto cached = load_rmb(it->second);
      if (!cached || !cached->is_world_space || !rmb_within_radius(cached->model, focus_x, focus_z, chunk_lim))
        continue;
      const PvsLodSpec* wlod = find_wlod(mid);
      if (!wlod && lod_filter.is_secondary_chunk_suppressed(cached->model)) continue;
      const uint64_t k = make_world_chunk_unit_key(it->second, true, lod_sig(cached->model, true, wlod));
      jobs.push_back({&it->second, std::move(cached), nullptr, true, k, wlod});
      ++loaded_world_chunks;
    }
    PlacedLodDeduplicator emit_dedup;
    for (size_t pj = 0; const auto& item : gather.placed_items) {
      if (pj >= kMaxPlacedProps) break;
      auto it = rmb_by_number_.find(item.mid);
      if (it == rmb_by_number_.end()) continue;
      auto cached = load_rmb(it->second);
      if (!cached || (!item.pvs_lod.valid() &&
                      !emit_dedup.accept_emitted_rmb(item.qx, item.qz, cached->model, false, &skipped_visual_object)))
        continue;
      const uint64_t k = make_placed_prop_unit_key(it->second, item.placement) ^
                         (item.pvs_lod.valid() ? pvs_lod_spec_hash(item.pvs_lod) : 0ull) ^
                         (uint64_t(item.oid) * 0x9e3779b97f4a7c15ull);
      jobs.push_back({&it->second, std::move(cached), &item.placement, false, k,
                      item.pvs_lod.valid() ? &item.pvs_lod : nullptr, item.oid});
      ++pj;
    }
    world_batch_cache::run_parallel_cached_decode(
        this, jobs, kMaxVisualTris,
        [&](const DecodeJob& j, std::vector<WorldVisualBatch>& dst) {
          WorldBounds lb{};
          size_t lt = 0;
          const size_t start = dst.size();
          const WorldBackendLodFilter* flt = (j.placement || (j.pvs_lod && j.pvs_lod->valid())) ? nullptr : &lod_filter;
          append_rmb_visual_batches(j.cached->model, j.cached->raw, *j.mem, true, false, j.placement, &pvs_table_,
                                    &fallback_pvs_tex_ids_, zip_tex_map_, {bin_zip_.get()}, dst, lb, lt, kMaxVisualTris,
                                    &lighting_, flt, j.is_secondary, j.pvs_lod);
          if (j.world_oid != 0xFFFFFFFFu) {
            for (size_t bi = start; bi < dst.size(); ++bi) dst[bi].world_oid = j.world_oid;
          }
        },
        out_batches, out_batch_groups, out_bounds, total_tris);
    for (auto& bb : gather.billboard_batches) out_batches.push_back(std::move(bb));
    if (gather.has_pgeo_extras) {
      if (out_pgeo_extras)
        *out_pgeo_extras = std::move(gather.pgeo_extras);
      else
        publish_streamed_pgeo_extras(std::move(gather.pgeo_extras));
    }
  }

  if (manifest_.is_showroom) {
    if (out_batches.empty() && !rmb_members_.empty()) {
      for (const auto& m : rmb_members_) {
        if (loaded_world_chunks >= kMaxWorldChunks || total_tris >= kMaxVisualTris) break;
        (void)emit_rmb(m, nullptr, false, false);
      }
    }
  } else {
    if (loaded_world_chunks < 8u && hex_grid_.empty() && !rmb_members_.empty()) {
      const size_t total = rmb_members_.size();
      const size_t max_probes = std::min<size_t>(total, 1200u);
      const size_t step = std::max<size_t>(1u, total / max_probes);
      for (size_t i = 0; i < total && loaded_world_chunks < kMaxWorldChunks && total_tris < kMaxVisualTris; i += step) {
        (void)emit_rmb(rmb_members_[i], nullptr, true, true);
      }
    }
    if (out_batches.empty() && (!out_batch_groups || out_batch_groups->empty()) && !scenery_ref.empty()) {
      WorldVisualBatch road_b{}, terrain_b{};
      road_b.aabb_min = terrain_b.aabb_min = {1e30f, 1e30f, 1e30f};
      road_b.aabb_max = terrain_b.aabb_max = {-1e30f, -1e30f, -1e30f};
      road_b.material_flags = kMatRoad;
      road_b.tint_rgba = {0.26f, 0.27f, 0.29f, 1.0f};
      terrain_b.tint_rgba = {0.36f, 0.44f, 0.26f, 1.0f};
      for (const auto& wt : scenery_ref) {
        auto& dst = (wt.surface == 0 || wt.surface == 1) ? road_b : terrain_b;
        const uint32_t base = uint32_t(dst.vertices.size());
        const uint8_t cr = uint8_t(std::clamp(wt.color[0] * 255.0f, 0.0f, 255.0f));
        const uint8_t cg = uint8_t(std::clamp(wt.color[1] * 255.0f, 0.0f, 255.0f));
        const uint8_t cb = uint8_t(std::clamp(wt.color[2] * 255.0f, 0.0f, 255.0f));
        const uint32_t rgba = uint32_t(cr) | (uint32_t(cg) << 8u) | (uint32_t(cb) << 16u) | 0xFF000000u;
        for (const auto& pt : {wt.a, wt.b, wt.c}) {
          WorldVisualVertex v{};
          v.pos = pt;
          v.normal = wt.normal;
          v.uv0 = {pt[0] * 0.08f, pt[2] * 0.08f};
          v.rgba = rgba;
          dst.vertices.push_back(v);
          for (int k = 0; k < 3; ++k) {
            dst.aabb_min[size_t(k)] = std::min(dst.aabb_min[size_t(k)], pt[size_t(k)]);
            dst.aabb_max[size_t(k)] = std::max(dst.aabb_max[size_t(k)], pt[size_t(k)]);
          }
        }
        dst.indices.insert(dst.indices.end(), {base, base + 1, base + 2});
      }
      if (!road_b.indices.empty()) out_batches.push_back(std::move(road_b));
      if (!terrain_b.indices.empty()) out_batches.push_back(std::move(terrain_b));
    }
  }
  return !out_batches.empty();
}

bool OpenWorldBackend::stream_visual_batches(double focus_x, double focus_z, double radius_m) {
  double focus_y = double(floor_y_);
  (void)collision_.sample_height(focus_x, focus_z, focus_y);
  const bool ok = stream_visual_batches_into(focus_x, focus_z, radius_m, focus_y, active_route_, scenery_,
                                             visual_batches_, bounds_);
  if (ok && !manifest_.is_showroom)
    world_bundle::append_textured_grass_batch(collision_.ground(), focus_x, focus_y, focus_z, zip_tex_map_,
                                              visual_batches_, bounds_);
  return ok;
}

bool OpenWorldBackend::needs_stream_recenter(double focus_x, double focus_z, double desired_radius_m) const {
  if (!loaded_ || manifest_.is_showroom) return false;
  if (!has_stream_focus_ || stream_radius_m_ + 32.0 < (desired_radius_m > 0.0 ? desired_radius_m : 420.0)) return true;
  return std::hypot(focus_x - stream_focus_x_, focus_z - stream_focus_z_) >=
         detect_streaming_policy().visual_recenter_m;
}

bool OpenWorldBackend::gather_stream_snapshot_async(double focus_x, double focus_z, double radius_m,
                                                    OpenWorldStreamSnapshot& out) const {
  out = OpenWorldStreamSnapshot{};
  if (!loaded_ || manifest_.is_showroom || !bin_zip_ || !bin_zip_->is_open() || !stream_cache_) return false;
  const double eff_radius = (radius_m > 0.0) ? radius_m : stream_radius_m_;
  const int route = stream_cache_->active_route();
  out.focus_x = focus_x, out.focus_z = focus_z, out.radius_m = eff_radius;
  out.origin_x = focus_x, out.origin_z = focus_z, out.active_route = route, out.bounds = bounds_;

  if (have_col_ && !collision_residency::is_fresh_near(this, focus_x, focus_z, route, 96.0)) {
    std::vector<LoadedFizTile> loaded;
    if (stream_cache_->gather_collision_window(*bin_zip_, col_index_, focus_x, focus_z, eff_radius, route, loaded,
                                               out.ground, out.scenery))
      out.loaded_fiz_tiles = loaded.size();
  }
  double focus_y = double(stream_cache_->floor_y());
  if (out.ground) {
    drive::Hit hit{};
    if (out.ground->raycast({focus_x, 2000.0, focus_z}, {0.0, -1.0, 0.0}, 4000.0, hit)) focus_y = 2000.0 - hit.distance;
  } else {
    (void)collision_residency::sample_height(this, focus_x, focus_z, focus_y);
  }
  (void)stream_visual_batches_into(focus_x, focus_z, eff_radius, focus_y, route, out.scenery, out.visual_batches,
                                   out.bounds, &out.pgeo_extras, &out.cached_batch_groups);
  const auto res_g = out.ground ? std::shared_ptr<const drive::MeshGround>{} : collision_residency::latest_ground(this);
  const drive::Ground* gg = out.ground ? static_cast<const drive::Ground*>(out.ground.get()) : res_g.get();
  world_bundle::append_textured_grass_batch(gg, focus_x, focus_y, focus_z, zip_tex_map_, out.visual_batches,
                                            out.bounds);
  out.has_pgeo_extras = true;
  out.valid = (out.ground != nullptr || !out.visual_batches.empty() || !out.cached_batch_groups.empty());
  return out.valid;
}

bool OpenWorldBackend::can_commit_stream_snapshot(const OpenWorldStreamSnapshot& snapshot) const {
  return loaded_ && snapshot.valid && snapshot.active_route == active_route_;
}

bool OpenWorldBackend::commit_stream_snapshot(OpenWorldStreamSnapshot&& snapshot) {
  if (!can_commit_stream_snapshot(snapshot)) return false;
  if (snapshot.ground) {
    collision_residency::record_committed(this, snapshot.focus_x, snapshot.focus_z, snapshot.radius_m,
                                          snapshot.active_route, snapshot.ground);
    snapshot.ground = collision_.swap_ground(std::move(snapshot.ground)), loaded_tiles_ = snapshot.loaded_fiz_tiles;
  }
  if (!snapshot.scenery.empty()) scenery_.swap(snapshot.scenery);
  visual_batches_.swap(snapshot.visual_batches);
  if (snapshot.bounds.valid) bounds_ = snapshot.bounds;
  if (snapshot.has_pgeo_extras) publish_streamed_pgeo_extras(std::move(snapshot.pgeo_extras));
  stream_focus_x_ = snapshot.focus_x, stream_focus_z_ = snapshot.focus_z, stream_radius_m_ = snapshot.radius_m;
  has_stream_focus_ = true, ++visual_generation_;
  return true;
}

bool OpenWorldBackend::update_visual_stream(double focus_x, double focus_z, double radius_m) {
  if (!stream_visual_batches(focus_x, focus_z, radius_m)) return false;
  stream_focus_x_ = focus_x, stream_focus_z_ = focus_z, stream_radius_m_ = radius_m;
  has_stream_focus_ = true, ++visual_generation_;
  return true;
}

bool OpenWorldBackend::update_streaming(double focus_x, double focus_z, double radius_m) {
  if (!loaded_ || manifest_.is_showroom) return false;
  const double recenter_m = std::max(kStreamRecenterDistanceM, detect_streaming_policy().visual_recenter_m);
  if (has_stream_focus_ && std::hypot(focus_x - stream_focus_x_, focus_z - stream_focus_z_) < recenter_m) return false;
  const double eff_radius = (radius_m > 0.0) ? radius_m : stream_radius_m_;
  if (have_col_ && bin_zip_ && bin_zip_->is_open()) {
    std::vector<fh1::FizTile> tiles;
    (void)reload_collision_window(focus_x, focus_z, eff_radius, tiles);
  }
  if (bin_zip_ && bin_zip_->is_open()) (void)stream_visual_batches(focus_x, focus_z, eff_radius);
  stream_focus_x_ = focus_x, stream_focus_z_ = focus_z, stream_radius_m_ = eff_radius;
  has_stream_focus_ = true, ++visual_generation_;
  return true;
}

void OpenWorldBackend::set_active_route(int route) {
  if (route == active_route_) return;
  collision_.set_route_ground(nullptr);
  active_route_ = route;
  collision_residency::invalidate_route(this, route);
  if (stream_cache_) stream_cache_->set_active_route(route);
  if (loaded_ && !manifest_.is_showroom) has_stream_focus_ = false;
}
bool OpenWorldBackend::start_background_extent_warming() {
  if (!loaded_ || manifest_.is_showroom || !bin_zip_) return false;
  if (const auto st = bin_zip_->extent_cache_stats(); st.active || st.complete) return true;
  const auto pol = detect_streaming_policy();
  return pol.allow_extent_warming && pol.extent_cache_budget_bytes > 0u &&
         bin_zip_->start_extent_warming(pol.extent_cache_budget_bytes);
}

bool OpenWorldBackend::read_world_texture(uint32_t tex_record_id, std::string_view member_hint,
                                          fh1::WorldTexture& out, std::string* error) const {
  if (vfs_ && member_hint.find("::") != std::string_view::npos) {
    static const std::unordered_map<std::string, std::string> kEmptyBasenameMap;
    return decode_world_texture_from_vfs(vfs_, kEmptyBasenameMap, pvs_table_, zip_tex_map_, tex_record_id, member_hint,
                                         out, error);
  }
  if (decode_world_texture_from_zip(bin_zip_.get(), pvs_table_, zip_tex_map_, tex_record_id, member_hint, out, error)) {
    return true;
  }
  if (vfs_ && !member_hint.empty()) {
    static const std::unordered_map<std::string, std::string> kEmptyBasenameMap;
    return decode_world_texture_from_vfs(vfs_, kEmptyBasenameMap, pvs_table_, zip_tex_map_, tex_record_id, member_hint,
                                         out, error);
  }
  return false;
}

std::string OpenWorldBackend::summary() const {
  char buf[320];
  std::snprintf(buf, sizeof(buf),
                "OpenWorld(%s/%s): col=%ux%u (%zu recs) hex=%ux%u (%u zones) fpvs=0x%X fiz_tiles=%zu tris=%zu batches=%zu crowd=%zu",
                manifest_.game_id.c_str(), manifest_.world_name.c_str(), col_index_.width, col_index_.height,
                col_index_.records.size(), hex_grid_.grid_cols, hex_grid_.grid_rows, hex_grid_.num_zones, fpvs_version_,
                loaded_tiles_, collision_.triangle_count(), visual_batches_.size(), crowd_.spectators.size());
  return buf;
}

// ---- CircuitTrackBackend (ARCH-19 & ARCH-20: FM3 & FM4 + Showrooms) ----

CircuitTrackBackend::~CircuitTrackBackend() {
  world_bundle::release_bundle_index(bin_zip_.get());
}

bool CircuitTrackBackend::open_from_vfs(const shift::vfs::VirtualFileSystem& vfs, const WorldManifest& manifest,
                                        size_t max_rmb_models, std::string* error) {
  manifest_ = manifest;
  loaded_ = false;
  vfs_ = &vfs;
  world_bundle::release_bundle_index(bin_zip_.get());
  bin_zip_.reset();
  loose_basename_map_.clear();
  col_index_ = fh1::ColIndex{};
  col_tiles_.clear();
  pvs_table_ = fh1::PvsObjectTable{};
  fallback_pvs_tex_ids_.clear();
  zip_tex_map_.clear();
  fpvs_version_ = 0;
  rmb_loaded_ = 0;
  floor_y_ = 0.0f;
  bounds_ = WorldBounds{};
  lighting_ = CircuitTrackLighting{};
  scenery_.clear();
  visual_batches_.clear();
  crowd_ = fh1::CrowdData{};

  // 1. Parse monolithic per-ribbon .col collision (optional/tiny allowed for showrooms).
  bool have_col = false;
  std::vector<uint8_t> col_bytes;
  if (!manifest_.col_vpath.empty() &&
      vfs.read_file(manifest_.col_vpath, col_bytes, manifest_.is_showroom ? nullptr : error)) {
    have_col = fh1::parse_monolithic_col(col_bytes, col_index_, col_tiles_, manifest_.is_showroom ? nullptr : error);
  }
  if (!have_col && !manifest_.is_showroom) return false;
  if (have_col && !col_tiles_.empty()) {
    collision_.build_from_tiles(col_tiles_);
    for (const auto& tile : col_tiles_) {
      for (const auto& tri : tile.triangles) {
        if (tri.v[0] >= tile.vertices.size() || tri.v[1] >= tile.vertices.size() || tri.v[2] >= tile.vertices.size()) {
          continue;
        }
        const WorldTriangle wt{tile.vertices[tri.v[0]],          tile.vertices[tri.v[1]],
                               tile.vertices[tri.v[2]],          tri.normal,
                               surface_debug_color(tri.surface), tri.surface};
        expand_bounds(bounds_, wt.a);
        expand_bounds(bounds_, wt.b);
        expand_bounds(bounds_, wt.c);
        const float min_y = std::min({wt.a[1], wt.b[1], wt.c[1]});
        const float max_y = std::max({wt.a[1], wt.b[1], wt.c[1]});
        if (std::fabs(wt.normal[1]) < 0.22f && (max_y - min_y) > 4.0f) continue;
        scenery_.push_back(wt);
      }
    }
  }

  // 2. Parse TrackSettings.xml static lighting + resolve per-ribbon/track/shared cubemap.
  std::vector<uint8_t> ts_bytes;
  if (!manifest_.track_settings_vpath.empty() && vfs.read_file(manifest_.track_settings_vpath, ts_bytes, nullptr)) {
    parse_track_settings_xml(std::string_view(reinterpret_cast<const char*>(ts_bytes.data()), ts_bytes.size()),
                             lighting_);
  }
  resolve_fm3_cubemap_vpath(vfs, manifest_);

  // 3. Open bin.zip via StreamingZipArchive, or index loose mounted VFS files for Disc 2 / DLC
  //    tracks where zipmount.xml mounts <Track>_pri_65.zip directly under media/tracks/<track>/bin/.
  std::vector<std::string> loose_rmb_list;
  if (!manifest_.bin_zip_vpath.empty()) {
    auto szip = std::make_unique<shift::vfs::StreamingZipArchive>();
    if (szip->open(vfs, manifest_.bin_zip_vpath, nullptr)) {
      index_zip_textures(*szip, zip_tex_map_);
      bin_zip_ = std::move(szip);
    }
  }
  const std::string track_dir = "media/tracks/" + manifest_.world_name;
  if (!bin_zip_ || !bin_zip_->is_open()) {
    const auto vfs_files = vfs.list_files(track_dir);
    if (!vfs_files.empty()) index_vfs_track_files(vfs_files, zip_tex_map_, loose_basename_map_, loose_rmb_list);
  }

  // 4. Parse FPVS header + object/texture table (0x18 in FM3).
  std::vector<uint8_t> pvs_bytes;
  if (!manifest_.pvs_vpath.empty() && vfs.read_file(manifest_.pvs_vpath, pvs_bytes, nullptr)) {
    fpvs_version_ = read_fpvs_version(pvs_bytes);
    if (!fh1::parse_object_table(pvs_bytes, pvs_table_, nullptr)) {
      fallback_pvs_tex_ids_ = recover_fallback_pvs_textures(pvs_bytes, zip_tex_map_);
    }
  }

  // 5. Parse .crowd spectator file.
  (void)try_load_crowd_from_vfs(vfs, manifest_, crowd_);

  // 6. Parse FM3 .rmb.bin visual chunks using FPVS 0x18 instance placements when available
  //    (world-space chunks apply diag(1,1,-1) game-frame transform; props apply full 3x3 + translation).
  const bool have_bin_zip = (bin_zip_ && bin_zip_->is_open());
  if (have_bin_zip || !loose_rmb_list.empty()) {
    const std::vector<std::string> rmb_list =
        have_bin_zip ? bin_zip_->list_members_with_suffix(".rmb.bin") : loose_rmb_list;
    const bool use_fm3_instances = !pvs_table_.fm3_instances.empty();
    const bool default_negate_z = (fpvs_version_ == 24u || fpvs_version_ == 27u ||
                                   lower_ascii(manifest_.game_id) == "fm3" ||
                                   lower_ascii(manifest_.game_id) == "fm4");

    std::unordered_map<uint16_t, std::vector<size_t>> inst_by_member;
    if (use_fm3_instances) {
      inst_by_member.reserve(pvs_table_.fm3_instances.size() / 2 + 16);
      for (size_t idx = 0; idx < pvs_table_.fm3_instances.size(); ++idx) {
        inst_by_member[pvs_table_.fm3_instances[idx].member].push_back(idx);
      }
    }

    size_t total_visual_tris = 0;
    constexpr size_t kMaxCircuitVisualTris = 3500000u;
    constexpr size_t kMaxPlacedPerModel = 256u;

    for (const auto& m : rmb_list) {
      const bool is_sky = (m.find(".sky.") != std::string::npos);
      const uint32_t model_num = parse_rmb_model_number(m);
      const std::vector<size_t>* inst_list = nullptr;
      if (use_fm3_instances && !is_sky) {
        auto it = inst_by_member.find(static_cast<uint16_t>(model_num));
        if (it == inst_by_member.end() || it->second.empty()) continue;
        inst_list = &it->second;
      }

      std::vector<uint8_t> bytes;
      const bool read_ok = have_bin_zip ? bin_zip_->read_member(m, bytes, nullptr) : vfs.read_file(m, bytes, nullptr);
      if (!read_ok) continue;
      fh1::RenderModel rmb;
      if (!fh1::parse_render_model(bytes, rmb, nullptr)) continue;
      ensure_rmb_materials_parsed(bytes, rmb, zip_tex_map_);

      bool has_any_verts = false;
      for (const auto& o : rmb.objects) {
        if (o.vertex_count > 0 && !o.submeshes.empty()) {
          has_any_verts = true;
          break;
        }
      }
      if (!has_any_verts) continue;

      const world_bundle::BundleSource bsrc{bin_zip_.get(), vfs_, track_dir};
      if (is_sky) {
        append_rmb_visual_batches(rmb, bytes, m, fpvs_version_ == 24u || fpvs_version_ == 27u, manifest_.is_showroom,
                                  nullptr, &pvs_table_, &fallback_pvs_tex_ids_, zip_tex_map_, bsrc, visual_batches_,
                                  bounds_, total_visual_tris, /*max_tris=*/0, &lighting_);
        ++rmb_loaded_;
      } else if (inst_list != nullptr) {
        size_t placed_emitted = 0;
        bool added_scenery = false;
        for (size_t inst_idx : *inst_list) {
          const auto& inst = pvs_table_.fm3_instances[inst_idx];
          if (!inst.is_world_origin && placed_emitted >= kMaxPlacedPerModel) break;
          if (!inst.is_world_origin && total_visual_tris >= kMaxCircuitVisualTris) break;
          if (!std::isfinite(inst.position[0]) || !std::isfinite(inst.position[1]) || !std::isfinite(inst.position[2]))
            continue;
          fh1::Placement pl{};
          for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
              const float v = inst.linear_col[size_t(3 * c + r)];
              pl.linear[size_t(r)][size_t(c)] = std::isfinite(v) ? double(v) : (r == c ? 1.0 : 0.0);
            }
            pl.offset[size_t(r)] = double(inst.position[size_t(r)]);
          }
          const auto& L = pl.linear;
          const double det = L[0][0] * (L[1][1] * L[2][2] - L[1][2] * L[2][1]) -
                             L[0][1] * (L[1][0] * L[2][2] - L[1][2] * L[2][0]) +
                             L[0][2] * (L[1][0] * L[2][1] - L[1][1] * L[2][0]);
          if (std::fabs(det) < 1e-4) continue;
          const size_t batch_start = visual_batches_.size();
          append_rmb_visual_batches(rmb, bytes, m, /*negate_z=*/false, manifest_.is_showroom, &pl, &pvs_table_,
                                    &fallback_pvs_tex_ids_, zip_tex_map_, bsrc, visual_batches_, bounds_,
                                    total_visual_tris, inst.is_world_origin ? 0u : kMaxCircuitVisualTris, &lighting_);
          for (size_t bi = batch_start; bi < visual_batches_.size(); ++bi)
            visual_batches_[bi].world_oid = uint32_t(inst_idx);
          if (!inst.is_world_origin) ++placed_emitted;
          if (inst.is_world_origin && !added_scenery) {
            append_rmb_triangles(rmb, /*negate_z=*/true, scenery_, bounds_);
            added_scenery = true;
          }
        }
        ++rmb_loaded_;
      } else {
        // Fallback path when FPVS 0x18 instance table is absent.
        const float cx = 0.5f * (rmb.box_min[0] + rmb.box_max[0]);
        const float cy = 0.5f * (rmb.box_min[1] + rmb.box_max[1]);
        const float cz = 0.5f * (rmb.box_min[2] + rmb.box_max[2]);
        const float dx = std::fabs(rmb.box_max[0] - rmb.box_min[0]);
        const float dy = std::fabs(rmb.box_max[1] - rmb.box_min[1]);
        const float dz = std::fabs(rmb.box_max[2] - rmb.box_min[2]);
        const bool origin_prop_template = (cx * cx + cz * cz < 4.0f) && (dx < 24.0f && dz < 24.0f && dy < 35.0f) &&
                                          (std::fabs(cy) < 20.0f);
        if ((!manifest_.is_showroom || have_col) && origin_prop_template) continue;

        append_rmb_visual_batches(rmb, bytes, m, default_negate_z, manifest_.is_showroom, nullptr, &pvs_table_,
                                  &fallback_pvs_tex_ids_, zip_tex_map_, bsrc, visual_batches_, bounds_,
                                  total_visual_tris, /*max_tris=*/0, &lighting_);
        append_rmb_triangles(rmb, default_negate_z, scenery_, bounds_);
        ++rmb_loaded_;
      }
      if (max_rmb_models > 0 && rmb_loaded_ >= max_rmb_models) break;
    }
  }

  // 7. Compute floor_y_ & showroom spawn (center on real .col stage when present, e.g. FM3 UITrack).
  if (manifest_.is_showroom) {
    if (have_col && collision_.triangle_count() >= 2u) {
      double sum_x = 0.0, sum_z = 0.0;
      size_t n_pts = 0;
      for (const auto& tile : col_tiles_) {
        for (const auto& v : tile.vertices) {
          sum_x += double(v[0]);
          sum_z += double(v[2]);
          ++n_pts;
        }
      }
      const float cx = n_pts > 0 ? float(sum_x / double(n_pts)) : 0.0f;
      const float cz = n_pts > 0 ? float(sum_z / double(n_pts)) : 0.0f;
      double gy = 0.0;
      if (collision_.sample_height(cx, cz, gy)) {
        floor_y_ = static_cast<float>(gy);
      } else if (!col_tiles_.empty() && !col_tiles_[0].vertices.empty()) {
        floor_y_ = col_tiles_[0].vertices[0][1];
      }
      manifest_.default_spawn = {cx, floor_y_ + 0.35f, cz};
    } else {
      floor_y_ = compute_showroom_floor_y(visual_batches_);
      if (collision_.triangle_count() < 2u) {
        collision_.build_flat_fallback(200.0f, floor_y_);
      }
      manifest_.default_spawn = {0.0f, floor_y_ + 0.35f, 0.0f};
    }
  } else {
    double gy = 0.0;
    if (collision_.sample_height(manifest_.default_spawn[0], manifest_.default_spawn[2], gy)) {
      floor_y_ = static_cast<float>(gy);
    }
  }

  loaded_ = true;
  return true;
}

bool CircuitTrackBackend::read_world_texture(uint32_t tex_record_id, std::string_view member_hint,
                                             fh1::WorldTexture& out, std::string* error) const {
  if (vfs_ && member_hint.find("::") != std::string_view::npos) {
    return decode_world_texture_from_vfs(vfs_, loose_basename_map_, pvs_table_, zip_tex_map_, tex_record_id,
                                         member_hint, out, error);
  }
  if (bin_zip_ && bin_zip_->is_open()) {
    if (decode_world_texture_from_zip(bin_zip_.get(), pvs_table_, zip_tex_map_, tex_record_id, member_hint, out,
                                      error)) {
      return true;
    }
    if (vfs_ && !member_hint.empty()) {
      return decode_world_texture_from_vfs(vfs_, loose_basename_map_, pvs_table_, zip_tex_map_, tex_record_id,
                                           member_hint, out, error);
    }
    return false;
  }
  return decode_world_texture_from_vfs(vfs_, loose_basename_map_, pvs_table_, zip_tex_map_, tex_record_id, member_hint,
                                       out, error, "media/tracks/" + manifest_.world_name);
}

std::string CircuitTrackBackend::summary() const {
  char buf[320];
  std::snprintf(buf, sizeof(buf),
                "CircuitTrack(%s/%s): col=%ux%u (%zu tiles, %zu col_tris) fpvs=0x%X rmb=%zu batches=%zu crowd=%zu total_tris=%zu lighting=%s",
                manifest_.game_id.c_str(), manifest_.world_name.c_str(), col_index_.width, col_index_.height,
                col_tiles_.size(), collision_.triangle_count(), fpvs_version_, rmb_loaded_, visual_batches_.size(),
                crowd_.spectators.size(), scenery_.size(), lighting_.parsed ? "TrackSettings.xml" : "default");
  return buf;
}

bool decode_world_texture_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view member_hint,
                                   ft360::WorldTexture& out, std::string* error) {
  static const std::unordered_map<std::string, std::string> kEmptyBasenameMap;
  static const fh1::PvsObjectTable kEmptyPvsTable;
  static const std::unordered_map<uint32_t, std::string> kEmptyZipTexMap;
  return decode_world_texture_from_vfs(&vfs, kEmptyBasenameMap, kEmptyPvsTable, kEmptyZipTexMap, 0u, member_hint, out,
                                       error);
}

bool load_animated_object_pgeo_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view pgeo_stem,
                                        std::vector<WorldVisualBatch>& out_batches, std::string* error) {
  out_batches.clear();
  std::string stem_clean = shift::vfs::normalize_vpath(pgeo_stem);
  if (stem_clean.empty()) {
    if (error) *error = "empty animated object .pgeo stem";
    return false;
  }
  if (stem_clean.ends_with(".pgeo")) {
    stem_clean.resize(stem_clean.size() - 5u);
  }
  const size_t stem_slash = stem_clean.rfind('/');
  const std::string leaf_stem = (stem_slash == std::string::npos) ? stem_clean : stem_clean.substr(stem_slash + 1u);
  const std::string target_pgeo = leaf_stem + ".pgeo";

  // 1. Locate `<pgeo_stem>.pgeo` inside `media/animatedobjects.zip` (or fallback VFS).
  shift::vfs::StreamingZipArchive anim_zip;
  std::string source_zip_vpath;
  std::string pgeo_member;
  std::vector<uint8_t> pgeo_bytes;
  for (std::string_view cand_zip : {"media/animatedobjects.zip", "animatedobjects.zip"}) {
    if (!vfs.exists(cand_zip)) continue;
    if (!anim_zip.open(vfs, cand_zip, nullptr)) continue;
    source_zip_vpath = std::string(cand_zip);
    if (anim_zip.has_member(stem_clean + ".pgeo")) {
      pgeo_member = stem_clean + ".pgeo";
    } else if (!anim_zip.find_by_basename(target_pgeo, pgeo_member)) {
      for (const auto& m : anim_zip.list_members_with_suffix(".pgeo")) {
        const size_t sl = m.rfind('/');
        const std::string leaf = lower_ascii((sl == std::string::npos) ? std::string_view(m)
                                                                       : std::string_view(m).substr(sl + 1u));
        if (leaf == target_pgeo || (leaf.size() > 5u && leaf.substr(0, leaf.size() - 5u) == leaf_stem)) {
          pgeo_member = m;
          break;
        }
      }
    }
    if (!pgeo_member.empty() && anim_zip.read_member(pgeo_member, pgeo_bytes, nullptr)) {
      break;
    }
    pgeo_member.clear();
    pgeo_bytes.clear();
  }

  if (pgeo_bytes.empty()) {
    // Fallback: loose VFS file under `media/animatedobjects/` or direct path.
    std::string loose_vpath;
    const std::array<std::string, 3> direct_cands = {
        stem_clean + ".pgeo",
        "media/animatedobjects/" + target_pgeo,
        "animatedobjects/" + target_pgeo,
    };
    for (const auto& cand : direct_cands) {
      if (vfs.exists(cand)) {
        loose_vpath = cand;
        break;
      }
    }
    if (loose_vpath.empty()) {
      for (const auto& f : vfs.list_files("media/animatedobjects")) {
        const size_t sl = f.rfind('/');
        const std::string leaf = lower_ascii((sl == std::string::npos) ? std::string_view(f)
                                                                       : std::string_view(f).substr(sl + 1u));
        if (leaf == target_pgeo) {
          loose_vpath = f;
          break;
        }
      }
    }
    if (loose_vpath.empty() || !vfs.read_file(loose_vpath, pgeo_bytes, error)) {
      if (error && error->empty()) {
        *error = "animated object .pgeo not found: " + std::string(pgeo_stem);
      }
      return false;
    }
    pgeo_member = loose_vpath;
    source_zip_vpath.clear();
  }

  const bool from_zip = (!source_zip_vpath.empty() && anim_zip.is_open());
  const std::string pgeo_dir = [&]() -> std::string {
    const size_t sl = pgeo_member.rfind('/');
    return (sl == std::string::npos) ? std::string{} : pgeo_member.substr(0, sl + 1u);
  }();

  auto format_hint = [&](const std::string& mem) -> std::string {
    if (mem.empty()) return {};
    if (from_zip && mem.find("::") == std::string::npos) {
      return source_zip_vpath + "::" + mem;
    }
    return mem;
  };

  const std::vector<std::string> zip_xds_members =
      from_zip ? anim_zip.list_members_with_suffix(".xds") : std::vector<std::string>{};

  auto resolve_xds_hint = [&](std::string_view raw_tex) -> std::string {
    if (raw_tex.empty()) return {};
    std::string norm = shift::vfs::normalize_vpath(raw_tex);
    const size_t sl = norm.rfind('/');
    std::string leaf = (sl == std::string::npos) ? norm : norm.substr(sl + 1u);
    std::string leaf_xds = leaf.ends_with(".xds") ? leaf : (leaf + ".xds");
    // Replace non-.xds extensions (e.g. .tga/.dds) with .xds as authored in .pgeo headers.
    const size_t dot = leaf.rfind('.');
    if (dot != std::string::npos && !leaf.ends_with(".xds")) {
      leaf_xds = leaf.substr(0, dot) + ".xds";
    }
    if (from_zip) {
      std::string found;
      if (!pgeo_dir.empty() && anim_zip.has_member(pgeo_dir + leaf_xds)) return format_hint(pgeo_dir + leaf_xds);
      if (anim_zip.has_member(norm)) return format_hint(norm);
      if (anim_zip.find_by_basename(leaf_xds, found)) return format_hint(found);
      if (anim_zip.find_by_basename(leaf, found)) return format_hint(found);
    } else {
      if (!pgeo_dir.empty() && vfs.exists(pgeo_dir + leaf_xds)) return pgeo_dir + leaf_xds;
      if (vfs.exists(norm)) return norm;
      if (vfs.exists("media/animatedobjects/" + leaf_xds)) return "media/animatedobjects/" + leaf_xds;
    }
    return {};
  };

  auto classify_xds_role = [](std::string_view path) -> int {
    // 0 = diffuse/albedo, 1 = normal, 2 = specular, 3 = emissive, 4 = aux/mask/ao
    const size_t sl = path.find_last_of("/:");
    std::string leaf = lower_ascii((sl == std::string_view::npos) ? path : path.substr(sl + 1u));
    if (leaf.ends_with(".xds")) leaf.resize(leaf.size() - 4u);
    if (leaf.ends_with("_n") || leaf.ends_with("_nrm") || leaf.ends_with("_norm") ||
        leaf.find("_normal") != std::string::npos || leaf.find("_bump") != std::string::npos) {
      return 1;
    }
    if (leaf.ends_with("_s") || leaf.ends_with("_spec") || leaf.find("_specular") != std::string::npos) {
      return 2;
    }
    if (leaf.ends_with("_e") || leaf.ends_with("_emis") || leaf.find("_emissive") != std::string::npos ||
        leaf.find("_glow") != std::string::npos) {
      return 3;
    }
    if (leaf.ends_with("_ao") || leaf.ends_with("_m") || leaf.ends_with("_mask")) {
      return 4;
    }
    return 0;
  };

  // Collect sibling `.xds` textures (same folder or matching stem prefix) as fallback hints.
  std::vector<std::string> sibling_diffuse;
  std::string sibling_normal;
  std::string sibling_spec;
  std::string sibling_emissive;
  auto consider_sibling = [&](const std::string& mem) {
    const size_t sl = mem.rfind('/');
    const std::string leaf = lower_ascii((sl == std::string::npos) ? std::string_view(mem)
                                                                   : std::string_view(mem).substr(sl + 1u));
    const bool same_dir = (!pgeo_dir.empty() && mem.rfind(pgeo_dir, 0) == 0);
    const bool matches_stem = (leaf.rfind(leaf_stem, 0) == 0);
    if (!same_dir && !matches_stem) return;
    const std::string hint = format_hint(mem);
    switch (classify_xds_role(hint)) {
      case 0: sibling_diffuse.push_back(hint); break;
      case 1:
        if (sibling_normal.empty()) sibling_normal = hint;
        break;
      case 2:
        if (sibling_spec.empty()) sibling_spec = hint;
        break;
      case 3:
        if (sibling_emissive.empty()) sibling_emissive = hint;
        break;
      default: break;
    }
  };
  if (from_zip) {
    for (const auto& m : zip_xds_members) consider_sibling(m);
  } else {
    const std::string search_prefix = !pgeo_dir.empty() ? pgeo_dir : "media/animatedobjects";
    for (const auto& f : vfs.list_files(search_prefix)) {
      if (lower_ascii(f).ends_with(".xds")) consider_sibling(f);
    }
  }

  // 2. Primary path: decode kind-4 `OEGP` animated `.pgeo` (supports both FH1 single-list n50
  //    and FH2 dual-list n50 + n54 draw tables, multi-draw shared meshes, and per-draw textures).
  {
    auto read_be16_u = [](const uint8_t* p) -> uint16_t { return uint16_t((uint16_t(p[0]) << 8u) | uint16_t(p[1])); };
    auto read_be32_u = [](const uint8_t* p) -> uint32_t {
      return (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) | (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
    };
    auto half_to_f32 = [](uint16_t h) -> float {
      const uint32_t sign = (uint32_t(h & 0x8000u)) << 16u;
      const uint32_t exp = (h >> 10u) & 0x1Fu;
      const uint32_t mant = h & 0x03FFu;
      uint32_t bits = 0u;
      if (exp == 0u) {
        if (mant == 0u) {
          bits = sign;
        } else {
          uint32_t m = mant;
          int e = -14;
          while ((m & 0x0400u) == 0u) {
            m <<= 1u;
            --e;
          }
          m &= 0x03FFu;
          bits = sign | (uint32_t(e + 127) << 23u) | (m << 13u);
        }
      } else if (exp == 31u) {
        bits = sign | 0x7F800000u | (mant << 13u);
      } else {
        bits = sign | ((exp + 112u) << 23u) | (mant << 13u);
      }
      float out_f = 0.0f;
      std::memcpy(&out_f, &bits, sizeof(out_f));
      return out_f;
    };

    if (pgeo_bytes.size() >= 0x60u && std::memcmp(pgeo_bytes.data(), "OEGP", 4) == 0) {
      const uint8_t* p = pgeo_bytes.data();
      const uint32_t kind = read_be32_u(p + 0x30u);
      const uint32_t name_len = read_be32_u(p + 0x3Cu);
      const uint32_t total_size = read_be32_u(p + 0x48u);
      const uint32_t gr2_size = read_be32_u(p + 0x4Cu);
      const uint32_t geom_size = read_be32_u(p + 0x50u);
      if (kind == 4u && total_size == pgeo_bytes.size() && name_len > 0u && name_len <= 512u &&
          0x60u + size_t(name_len) <= pgeo_bytes.size() &&
          size_t(gr2_size) + size_t(geom_size) <= pgeo_bytes.size() && geom_size >= 16u) {
        std::string obj_name(reinterpret_cast<const char*>(p + 0x60u), name_len);
        while (!obj_name.empty() && obj_name.back() == '\0') obj_name.pop_back();
        const size_t hdr_base = (0x60u + size_t(name_len) + 15u) & ~size_t(15u);
        const size_t geom_off = pgeo_bytes.size() - size_t(geom_size);
        const size_t gr2_off = geom_off - size_t(gr2_size);
        if (hdr_base + 0x64u <= gr2_off) {
          // Parse embedded texture table.
          std::vector<std::string> tex_names;
          const uint32_t ntex = read_be32_u(p + hdr_base + 0x44u);
          if (ntex > 0u && ntex <= 32u && hdr_base + 0x60u + size_t(ntex) * 4u <= gr2_off) {
            size_t str_pos = hdr_base + 0x60u + size_t(ntex) * 4u;
            for (uint32_t t = 0; t < ntex; ++t) {
              const uint32_t slen = read_be32_u(p + hdr_base + 0x60u + size_t(t) * 4u);
              if (slen == 0u || slen > 256u || str_pos + slen > gr2_off) break;
              std::string tn(reinterpret_cast<const char*>(p + str_pos), slen);
              while (!tn.empty() && tn.back() == '\0') tn.pop_back();
              tex_names.push_back(std::move(tn));
              str_pos += slen;
            }
          }
          std::vector<std::string> resolved_tex(tex_names.size());
          std::vector<std::string> diffuse_hints;
          std::string normal_hint = sibling_normal;
          std::string spec_hint = sibling_spec;
          std::string emissive_hint = sibling_emissive;
          for (size_t ti = 0; ti < tex_names.size(); ++ti) {
            const std::string h = resolve_xds_hint(tex_names[ti]);
            resolved_tex[ti] = h;
            if (h.empty()) continue;
            switch (classify_xds_role(h)) {
              case 0: diffuse_hints.push_back(h); break;
              case 1:
                if (normal_hint.empty()) normal_hint = h;
                break;
              case 2:
                if (spec_hint.empty()) spec_hint = h;
                break;
              case 3:
                if (emissive_hint.empty()) emissive_hint = h;
                break;
              default: break;
            }
          }
          if (diffuse_hints.empty()) diffuse_hints = sibling_diffuse;

          // FH2 kind-4 OEGP splits draw records into n50 (hdr+0x50) + n54 (hdr+0x54).
          const uint32_t n50 = read_be32_u(p + hdr_base + 0x50u);
          const uint32_t n54 = read_be32_u(p + hdr_base + 0x54u);
          const uint32_t ntotal_draws = n50 + n54;
          struct PgeoDrawRec {
            uint32_t tex_idx = 0xFFFFFFFFu;
            uint32_t start_tri = 0u;
            uint32_t num_tris = 0u;
          };
          std::vector<PgeoDrawRec> draws;
          if (ntotal_draws > 0u && ntotal_draws <= 128u && gr2_off >= hdr_base + size_t(ntotal_draws) * 0x2Cu) {
            const size_t draw_off = gr2_off - size_t(ntotal_draws) * 0x2Cu;
            bool ok_draws = true;
            draws.reserve(ntotal_draws);
            for (uint32_t k = 0; k < ntotal_draws; ++k) {
              const uint8_t* dp = p + draw_off + size_t(k) * 0x2Cu;
              PgeoDrawRec dr{};
              dr.tex_idx = read_be32_u(dp + 0u);
              dr.start_tri = read_be32_u(dp + 16u);
              dr.num_tris = read_be32_u(dp + 20u);
              if (dr.num_tris == 0u || dr.num_tris > 100000u) {
                ok_draws = false;
                break;
              }
              draws.push_back(dr);
            }
            if (ok_draws && !draws.empty()) {
              // Group consecutive draws that share one mesh buffer (start_tri == 0 starts a new mesh).
              struct MeshGroup {
                std::vector<size_t> draw_indices;
                uint32_t want_ni = 0u;
                uint32_t nv = 0u;
                uint32_t ni = 0u;
                bool matched = false;
              };
              std::vector<MeshGroup> groups;
              for (size_t di = 0; di < draws.size(); ++di) {
                if (draws[di].start_tri == 0u || groups.empty()) {
                  groups.emplace_back();
                }
                groups.back().draw_indices.push_back(di);
                const uint32_t end_ni = (draws[di].start_tri + draws[di].num_tris) * 3u;
                if (end_ni > groups.back().want_ni) groups.back().want_ni = end_ni;
              }

              // Match (nv, ni, flg) mesh descriptors sequentially in hdr_base + 0x60 .. draw_off.
              size_t scan = hdr_base + 0x60u;
              bool all_matched = true;
              for (auto& g : groups) {
                bool found = false;
                for (size_t off = scan; off + 8u <= draw_off; off += 4u) {
                  const uint32_t ni_cand = read_be32_u(p + off);
                  if (ni_cand == g.want_ni && off >= hdr_base + 4u) {
                    const uint32_t nv_cand = read_be32_u(p + off - 4u);
                    const uint32_t flg_cand = read_be32_u(p + off + 4u);
                    if (nv_cand >= 3u && nv_cand <= 65535u && flg_cand <= 8u) {
                      g.nv = nv_cand;
                      g.ni = ni_cand;
                      g.matched = true;
                      scan = off + 8u;
                      found = true;
                      break;
                    }
                  }
                }
                if (!found) {
                  // Fallback for padded multi-draw mesh buffers (e.g. Anim_WBTrain / CropDuster):
                  // allow slightly larger index buffer count (<= want_ni + 96) at 4-byte alignment.
                  for (size_t off = scan; off + 8u <= draw_off; off += 4u) {
                    const uint32_t ni_cand = read_be32_u(p + off);
                    if (ni_cand >= g.want_ni && ni_cand <= g.want_ni + 96u && (ni_cand % 3u) == 0u &&
                        off >= hdr_base + 4u) {
                      const uint32_t nv_cand = read_be32_u(p + off - 4u);
                      const uint32_t flg_cand = read_be32_u(p + off + 4u);
                      if (nv_cand >= 3u && nv_cand <= 65535u && flg_cand <= 8u) {
                        g.nv = nv_cand;
                        g.ni = ni_cand;
                        g.matched = true;
                        scan = off + 8u;
                        found = true;
                        break;
                      }
                    }
                  }
                }
                if (!found) {
                  all_matched = false;
                  break;
                }
              }

              // Compute total vertex/index bytes and verify exact vertex stride (12..32 bytes).
              size_t sum_v = 0u, sum_i = 0u;
              if (all_matched) {
                for (const auto& g : groups) {
                  sum_v += g.nv;
                  sum_i += g.ni;
                }
              }
              const size_t idx_bytes = sum_i * 2u;
              size_t stride = 0u;
              size_t pad = 0u;
              bool layout_valid = false;
              if (all_matched && sum_v > 0u && idx_bytes < size_t(geom_size)) {
                const size_t rem = size_t(geom_size) - idx_bytes;
                stride = rem / sum_v;
                pad = rem - stride * sum_v;
                if ((stride == 12u || stride == 16u || stride == 20u || stride == 24u || stride == 28u ||
                     stride == 32u) &&
                    pad <= 8u) {
                  layout_valid = true;
                }
              }

              if (layout_valid) {
                const size_t vb_base = geom_off + idx_bytes + (pad <= 4u ? pad : 0u);
                size_t cur_i = 0u;
                size_t cur_v = 0u;
                // Detect identical-bbox multi-jet formation (e.g. Red_Arrows 5 Hawk T1 jets centered at
                // local origin before GR2 animation bones) so all 5 jets fly in authentic V-formation!
                const bool is_red_arrows = (leaf_stem == "red_arrows" && groups.size() == 5u);
                static constexpr std::array<std::array<float, 3>, 5> kRedArrowsOffsets{{
                    {0.0f, 0.0f, 0.0f},
                    {-10.5f, 0.8f, -8.5f},
                    {10.5f, 0.8f, -8.5f},
                    {-21.0f, 1.6f, -17.0f},
                    {21.0f, 1.6f, -17.0f},
                }};

                std::vector<WorldVisualBatch> decoded_batches;
                decoded_batches.reserve(draws.size());
                for (size_t gi = 0; gi < groups.size(); ++gi) {
                  const auto& g = groups[gi];
                  std::vector<std::array<float, 3>> pos_list(g.nv);
                  std::vector<std::array<float, 2>> uv_list(g.nv, {0.0f, 0.0f});
                  bool verts_ok = true;
                  for (uint32_t vi = 0; vi < g.nv; ++vi) {
                    const size_t vp = vb_base + (cur_v + vi) * stride;
                    if (vp + 6u > pgeo_bytes.size()) {
                      verts_ok = false;
                      break;
                    }
                    const float vx = half_to_f32(read_be16_u(p + vp + 0u));
                    const float vy = half_to_f32(read_be16_u(p + vp + 2u));
                    const float vz = half_to_f32(read_be16_u(p + vp + 4u));
                    if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) ||
                        std::fabs(vx) > 20000.0f || std::fabs(vy) > 20000.0f || std::fabs(vz) > 20000.0f) {
                      verts_ok = false;
                      break;
                    }
                    pos_list[vi] = {vx, vy, vz};
                  }
                  if (verts_ok && stride >= 12u) {
                    // Try FLOAT16_2 UVs first (matching world_anim.cpp), fallback to big-endian UNORM16_2 at offset 8.
                    size_t best_uv_off = 0u;
                    float best_score = -1.0f;
                    const size_t cands[] = {stride - 4u, 8u, 12u, 16u, 20u, 24u};
                    const uint32_t sample_n = std::min<uint32_t>(g.nv, 256u);
                    for (size_t uoff : cands) {
                      if (uoff < 8u || uoff + 4u > stride) continue;
                      size_t valid_cnt = 0u, in01_cnt = 0u;
                      float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
                      for (uint32_t vi = 0; vi < sample_n; ++vi) {
                        const size_t vp = vb_base + (cur_v + vi) * stride + uoff;
                        if (vp + 4u > pgeo_bytes.size()) break;
                        const float u = half_to_f32(read_be16_u(p + vp + 0u));
                        const float v = half_to_f32(read_be16_u(p + vp + 2u));
                        if (!std::isfinite(u) || !std::isfinite(v) || std::fabs(u) > 8.0f || std::fabs(v) > 8.0f) {
                          continue;
                        }
                        ++valid_cnt;
                        if (u >= -0.05f && u <= 1.05f && v >= -0.05f && v <= 1.05f) ++in01_cnt;
                        min_u = std::min(min_u, u);
                        max_u = std::max(max_u, u);
                        min_v = std::min(min_v, v);
                        max_v = std::max(max_v, v);
                      }
                      if (valid_cnt * 10u >= sample_n * 9u && (max_u - min_u) > 0.02f && (max_v - min_v) > 0.02f) {
                        const float score = float(in01_cnt) / float(std::max<uint32_t>(sample_n, 1u)) +
                                            (uoff == stride - 4u ? 0.05f : 0.0f);
                        if (score > best_score) {
                          best_score = score;
                          best_uv_off = uoff;
                        }
                      }
                    }
                    if (best_uv_off >= 8u) {
                      for (uint32_t vi = 0; vi < g.nv; ++vi) {
                        const size_t vp = vb_base + (cur_v + vi) * stride + best_uv_off;
                        if (vp + 4u <= pgeo_bytes.size()) {
                          const float u = half_to_f32(read_be16_u(p + vp + 0u));
                          const float v = half_to_f32(read_be16_u(p + vp + 2u));
                          uv_list[vi] = {std::isfinite(u) ? u : 0.0f, std::isfinite(v) ? v : 0.0f};
                        }
                      }
                    } else {
                      // Fallback: big-endian u16/65535 texcoords at offset 8 (used in FH2 12-byte pgeo meshes).
                      for (uint32_t vi = 0; vi < g.nv; ++vi) {
                        const size_t vp = vb_base + (cur_v + vi) * stride + 8u;
                        if (vp + 4u <= pgeo_bytes.size()) {
                          uv_list[vi] = {float(read_be16_u(p + vp + 0u)) / 65535.0f,
                                         float(read_be16_u(p + vp + 2u)) / 65535.0f};
                        }
                      }
                    }
                  }

                  if (verts_ok) {
                    const std::array<float, 3> form_off =
                        is_red_arrows ? kRedArrowsOffsets[gi] : std::array<float, 3>{0.0f, 0.0f, 0.0f};
                    for (size_t di : g.draw_indices) {
                      const auto& dr = draws[di];
                      const size_t tri_begin = size_t(dr.start_tri) * 3u;
                      const size_t tri_end = std::min<size_t>(tri_begin + size_t(dr.num_tris) * 3u, size_t(g.ni));
                      if (tri_end <= tri_begin) continue;

                      WorldVisualBatch batch{};
                      std::vector<uint32_t> remap(g.nv, UINT32_MAX);
                      batch.aabb_min = {1e9f, 1e9f, 1e9f};
                      batch.aabb_max = {-1e9f, -1e9f, -1e9f};
                      for (size_t ii = tri_begin; ii + 2u < tri_end; ii += 3u) {
                        const size_t ip = geom_off + (cur_i + ii) * 2u;
                        if (ip + 6u > pgeo_bytes.size()) break;
                        const uint16_t i0 = read_be16_u(p + ip + 0u);
                        const uint16_t i1 = read_be16_u(p + ip + 2u);
                        const uint16_t i2 = read_be16_u(p + ip + 4u);
                        if (i0 >= g.nv || i1 >= g.nv || i2 >= g.nv || i0 == i1 || i1 == i2 || i0 == i2) continue;
                        uint32_t oidx[3];
                        const uint16_t raw[3] = {i0, i1, i2};
                        for (int k = 0; k < 3; ++k) {
                          const uint16_t rv = raw[k];
                          if (remap[rv] == UINT32_MAX) {
                            remap[rv] = uint32_t(batch.vertices.size());
                            WorldVisualVertex wv{};
                            wv.pos = {pos_list[rv][0] + form_off[0], pos_list[rv][1] + form_off[1],
                                      pos_list[rv][2] + form_off[2]};
                            wv.normal = {0.0f, 0.0f, 0.0f};
                            wv.uv0 = uv_list[rv];
                            wv.uv1 = uv_list[rv];
                            wv.uv2[0] = uv_list[rv][0];
                            wv.uv2[1] = uv_list[rv][1];
                            wv.rgba = 0xFFFFFFFFu;
                            for (int a = 0; a < 3; ++a) {
                              batch.aabb_min[size_t(a)] = std::min(batch.aabb_min[size_t(a)], wv.pos[size_t(a)]);
                              batch.aabb_max[size_t(a)] = std::max(batch.aabb_max[size_t(a)], wv.pos[size_t(a)]);
                            }
                            batch.vertices.push_back(wv);
                          }
                          oidx[k] = remap[rv];
                        }
                        batch.indices.push_back(oidx[0]);
                        batch.indices.push_back(oidx[1]);
                        batch.indices.push_back(oidx[2]);
                        const auto fn = tri_normal(batch.vertices[oidx[0]].pos, batch.vertices[oidx[1]].pos,
                                                   batch.vertices[oidx[2]].pos);
                        for (int k = 0; k < 3; ++k) {
                          batch.vertices[oidx[k]].normal[0] += fn[0];
                          batch.vertices[oidx[k]].normal[1] += fn[1];
                          batch.vertices[oidx[k]].normal[2] += fn[2];
                        }
                      }
                      if (batch.indices.size() < 3u || batch.vertices.empty()) continue;
                      for (auto& wv : batch.vertices) {
                        const float l = std::sqrt(wv.normal[0] * wv.normal[0] + wv.normal[1] * wv.normal[1] +
                                                  wv.normal[2] * wv.normal[2]);
                        if (l > 1e-6f) {
                          wv.normal = {wv.normal[0] / l, wv.normal[1] / l, wv.normal[2] / l};
                        } else {
                          wv.normal = {0.0f, 1.0f, 0.0f};
                        }
                      }
                      if (dr.tex_idx < resolved_tex.size() && !resolved_tex[dr.tex_idx].empty()) {
                        batch.tex_member_hint = resolved_tex[dr.tex_idx];
                      } else if (!diffuse_hints.empty()) {
                        batch.tex_member_hint = diffuse_hints[di % diffuse_hints.size()];
                      }
                      if (!normal_hint.empty()) batch.normal_map_tex_hint = normal_hint;
                      if (!spec_hint.empty()) batch.spec_map_tex_hint = spec_hint;
                      if (!emissive_hint.empty()) {
                        batch.light_map_tex_hint = emissive_hint;
                        batch.is_emissive_map = kEmissiveOnly;
                        batch.emissive_force = 1.0f;
                      }
                      batch.effect_name = !obj_name.empty() ? obj_name : leaf_stem;
                      const bool has_tex = !batch.tex_member_hint.empty();
                      batch.material_flags =
                          classify_material_flags(batch.effect_name, "", batch.tex_member_hint, false, has_tex);
                      if (batch.is_emissive_map != kEmissiveNone) batch.material_flags |= kMatEmissive;
                      batch.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
                      decoded_batches.push_back(std::move(batch));
                    }
                  }
                  cur_i += g.ni;
                  cur_v += g.nv;
                }

                if (!decoded_batches.empty()) {
                  // Recenter showcase models authored at world-space offsets (e.g. Attack Helicopter at y=-95m)
                  // back around local (0, 0, 0) so the showcase rival pose places them right in view.
                  std::array<float, 3> gmn{1e9f, 1e9f, 1e9f}, gmx{-1e9f, -1e9f, -1e9f};
                  for (const auto& b : decoded_batches) {
                    for (int a = 0; a < 3; ++a) {
                      gmn[size_t(a)] = std::min(gmn[size_t(a)], b.aabb_min[size_t(a)]);
                      gmx[size_t(a)] = std::max(gmx[size_t(a)], b.aabb_max[size_t(a)]);
                    }
                  }
                  const std::array<float, 3> gc{0.5f * (gmn[0] + gmx[0]), 0.5f * (gmn[1] + gmx[1]),
                                                0.5f * (gmn[2] + gmx[2])};
                  if (std::sqrt(gc[0] * gc[0] + gc[1] * gc[1] + gc[2] * gc[2]) > 10.0f && !is_red_arrows) {
                    for (auto& b : decoded_batches) {
                      for (auto& v : b.vertices) {
                        v.pos[0] -= gc[0];
                        v.pos[1] -= gc[1];
                        v.pos[2] -= gc[2];
                      }
                      for (int a = 0; a < 3; ++a) {
                        b.aabb_min[size_t(a)] -= gc[size_t(a)];
                        b.aabb_max[size_t(a)] -= gc[size_t(a)];
                      }
                    }
                  }
                  out_batches = std::move(decoded_batches);
                  return true;
                }
              }
            }
          }
        }
      }
    }
  }

  // 2b. Secondary path: parse kind-4 `OEGP` animated `.pgeo` via `world::parse_animated_pgeo`.
  AnimatedPgeoObject anim_obj;
  if (parse_animated_pgeo(pgeo_bytes, anim_obj, /*decode_geometry=*/true) && !anim_obj.submeshes.empty()) {
    std::vector<std::string> diffuse_hints;
    std::string normal_hint = sibling_normal;
    std::string spec_hint = sibling_spec;
    std::string emissive_hint = sibling_emissive;
    for (const auto& tn : anim_obj.textures) {
      const std::string h = resolve_xds_hint(tn);
      if (h.empty()) continue;
      switch (classify_xds_role(h)) {
        case 0: diffuse_hints.push_back(h); break;
        case 1:
          if (normal_hint.empty()) normal_hint = h;
          break;
        case 2:
          if (spec_hint.empty()) spec_hint = h;
          break;
        case 3:
          if (emissive_hint.empty()) emissive_hint = h;
          break;
        default: break;
      }
    }
    if (diffuse_hints.empty()) diffuse_hints = sibling_diffuse;

    out_batches.reserve(anim_obj.submeshes.size());
    for (size_t si = 0; si < anim_obj.submeshes.size(); ++si) {
      const auto& sm = anim_obj.submeshes[si];
      if (sm.vertices.empty() || sm.indices.size() < 3u) continue;
      WorldVisualBatch batch{};
      batch.vertices.reserve(sm.vertices.size());
      for (const auto& sv : sm.vertices) {
        WorldVisualVertex v{};
        v.pos = sv.pos;
        v.normal = sv.normal;
        v.uv0 = sv.uv;
        v.uv1 = sv.uv;
        v.uv2[0] = sv.uv[0];
        v.uv2[1] = sv.uv[1];
        v.rgba = 0xFFFFFFFFu;
        batch.vertices.push_back(v);
      }
      batch.indices.reserve(sm.indices.size());
      for (uint16_t idx : sm.indices) batch.indices.push_back(static_cast<uint32_t>(idx));
      batch.aabb_min = sm.box_min;
      batch.aabb_max = sm.box_max;
      if (!diffuse_hints.empty()) {
        batch.tex_member_hint = diffuse_hints[si % diffuse_hints.size()];
      }
      if (!normal_hint.empty()) batch.normal_map_tex_hint = normal_hint;
      if (!spec_hint.empty()) batch.spec_map_tex_hint = spec_hint;
      if (!emissive_hint.empty()) {
        batch.light_map_tex_hint = emissive_hint;
        batch.is_emissive_map = kEmissiveOnly;
        batch.emissive_force = 1.0f;
      }
      batch.effect_name = !anim_obj.name.empty() ? anim_obj.name : leaf_stem;
      const bool has_tex = !batch.tex_member_hint.empty();
      batch.material_flags = classify_material_flags(batch.effect_name, "", batch.tex_member_hint, false, has_tex);
      if (batch.is_emissive_map != kEmissiveNone) batch.material_flags |= kMatEmissive;
      batch.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
      out_batches.push_back(std::move(batch));
    }
    if (!out_batches.empty()) return true;
  }
  // 3. Fallback path: parse RMB-formatted geometry via existing RMB parser.
  fh1::RenderModel rmb;
  if (fh1::parse_render_model(pgeo_bytes, rmb, nullptr)) {
    static const std::unordered_map<uint32_t, std::string> kEmptyZipTexMap;
    ensure_rmb_materials_parsed(pgeo_bytes, rmb, kEmptyZipTexMap);
    WorldBounds local_bounds{};
    size_t total_tris = 0;
    append_rmb_visual_batches(rmb, pgeo_bytes, pgeo_member, /*negate_z=*/false, /*is_showroom=*/true, nullptr, nullptr,
                              nullptr, kEmptyZipTexMap, {from_zip ? &anim_zip : nullptr}, out_batches, local_bounds,
                              total_tris, /*max_tris=*/0, nullptr);
    for (size_t bi = 0; bi < out_batches.size(); ++bi) {
      auto& b = out_batches[bi];
      if (!b.tex_member_hint.empty()) {
        b.tex_member_hint = format_hint(b.tex_member_hint);
      } else if (!sibling_diffuse.empty()) {
        b.tex_member_hint = sibling_diffuse[bi % sibling_diffuse.size()];
        b.material_flags |= kMatTextured;
        b.tint_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
      }
      if (!b.layer_b_tex_hint.empty()) b.layer_b_tex_hint = format_hint(b.layer_b_tex_hint);
      if (!b.splat_tex_hint.empty()) b.splat_tex_hint = format_hint(b.splat_tex_hint);
      if (!b.light_map_tex_hint.empty()) b.light_map_tex_hint = format_hint(b.light_map_tex_hint);
      if (!b.normal_map_tex_hint.empty()) {
        b.normal_map_tex_hint = format_hint(b.normal_map_tex_hint);
      } else if (!sibling_normal.empty()) {
        b.normal_map_tex_hint = sibling_normal;
      }
      if (!b.ao_map_tex_hint.empty()) b.ao_map_tex_hint = format_hint(b.ao_map_tex_hint);
      if (!b.layer_c_tex_hint.empty()) b.layer_c_tex_hint = format_hint(b.layer_c_tex_hint);
      if (!b.spec_map_tex_hint.empty()) {
        b.spec_map_tex_hint = format_hint(b.spec_map_tex_hint);
      } else if (!sibling_spec.empty()) {
        b.spec_map_tex_hint = sibling_spec;
      }
    }
    if (!out_batches.empty()) return true;
  }

  if (error) *error = "failed to decode animated object geometry from " + pgeo_member;
  return false;
}

}  // namespace world
