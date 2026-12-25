// Kind-4 animated `.pgeo` (OEGP) deterministic binary parser.
// Follows the exact big-endian serialized layout of animated `.pgeo` headers,
// object LOD buckets, 68-byte mesh descriptors, 44-byte opaque/alpha draw
// records, 4-byte-aligned index buffers, and 6 packed vertex formats (vfmt 0..5).
#include "world/world_anim.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "fh1data/archive.h"
#include "shift/core/string_utils.h"
#include "world/gr2_parser.h"

namespace world {

namespace {

uint16_t read_be16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

float read_bef32(const uint8_t* p) {
  const uint32_t bits = read_be32(p);
  float f = 0.0f;
  std::memcpy(&f, &bits, sizeof(f));
  return f;
}

size_t align4(size_t off) {
  return (off + 3u) & ~size_t(3u);
}

float half_to_float_be(uint16_t h) {
  const uint32_t sign = uint32_t(h >> 15) << 31;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x3FFu;
  uint32_t bits = 0;
  if (exp == 0) {
    if (mant == 0) {
      bits = sign;
    } else {
      const float v = std::ldexp(float(mant), -24);
      std::memcpy(&bits, &v, 4);
      bits |= sign;
    }
  } else if (exp == 31) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, 4);
  return out;
}

std::array<float, 3> vnorm(const std::array<float, 3>& a) {
  const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
  return l > 1e-6f ? std::array<float, 3>{a[0] / l, a[1] / l, a[2] / l} : std::array<float, 3>{0.0f, 1.0f, 0.0f};
}

AnimatedPgeoCategory classify_pgeo_name(const std::string& low_name) {
  if (low_name.find("balloon") != std::string::npos) return AnimatedPgeoCategory::kBalloon;
  if (low_name.find("ferris") != std::string::npos || low_name.find("equinox") != std::string::npos ||
      low_name.find("skymaster") != std::string::npos) {
    return AnimatedPgeoCategory::kFerrisWheel;
  }
  if (low_name.find("windmill") != std::string::npos || low_name.find("windturbine") != std::string::npos ||
      low_name.find("turbine") != std::string::npos) {
    return AnimatedPgeoCategory::kWindmill;
  }
  if (low_name.find("planebanner") != std::string::npos || low_name.find("biplane") != std::string::npos ||
      low_name.find("plane") != std::string::npos || low_name.find("helicopter") != std::string::npos ||
      low_name.find("mustang") != std::string::npos || low_name.find("p51") != std::string::npos ||
      low_name.find("timed_event") != std::string::npos || low_name.find("blimp") != std::string::npos ||
      low_name.find("red_arrow") != std::string::npos || low_name.find("redarrow") != std::string::npos ||
      low_name.find("crop_duster") != std::string::npos || low_name.find("aircraft") != std::string::npos ||
      low_name.find("jet") != std::string::npos) {
    return AnimatedPgeoCategory::kAircraft;
  }
  if (low_name.find("traffic") != std::string::npos) return AnimatedPgeoCategory::kTrafficLight;
  if (low_name.find("banner") != std::string::npos || low_name.find("flag") != std::string::npos) {
    return AnimatedPgeoCategory::kBannerOrFlag;
  }
  if (low_name.find("airwalker") != std::string::npos || low_name.find("airdancer") != std::string::npos) {
    return AnimatedPgeoCategory::kAirwalker;
  }
  if (low_name.find("stage") != std::string::npos || low_name.find("light") != std::string::npos ||
      low_name.find("laser") != std::string::npos || low_name.find("firework") != std::string::npos ||
      low_name.find("sparkcannon") != std::string::npos || low_name.find("constantglow") != std::string::npos) {
    return AnimatedPgeoCategory::kStageLight;
  }
  return AnimatedPgeoCategory::kOther;
}

struct PgeoDrawRec {
  uint32_t tex_idx = 0xFFFFFFFFu;
  uint32_t start_tri = 0u;
  uint32_t num_tris = 0u;
  bool is_alpha = false;
  bool is_additive_beam = false;
};

struct PgeoMeshDesc {
  uint32_t nv = 0u;
  uint32_t ni = 0u;
  uint32_t n_op = 0u;
  uint32_t n_al = 0u;
  uint32_t n_str = 0u;
  uint32_t n_ext = 0u;
  uint32_t vb_ptr = 0u;
  uint32_t ib_ptr = 0u;
  uint32_t vfmt = 5u;
  int16_t mesh_group = -1;
  size_t ib_off = 0u;
  size_t vb_off = 0u;
  std::vector<PgeoDrawRec> draws;
};

bool vfmt_layout(uint32_t vfmt, size_t& out_stride, size_t& out_norm_off) {
  switch (vfmt) {
    case 0u:
      out_stride = 24u;
      out_norm_off = 16u;
      return true;
    case 1u:
      out_stride = 20u;
      out_norm_off = 16u;
      return true;
    case 2u:
      out_stride = 20u;
      out_norm_off = 12u;
      return true;
    case 3u:
      out_stride = 16u;
      out_norm_off = 12u;
      return true;
    case 4u:
      out_stride = 16u;
      out_norm_off = 8u;
      return true;
    case 5u:
      out_stride = 12u;
      out_norm_off = 8u;
      return true;
    default:
      return false;
  }
}

bool skip_nul_string(const uint8_t* p, size_t data_size, size_t& cur, std::string* out = nullptr) {
  if (cur >= data_size) return false;
  const void* nul = std::memchr(p + cur, '\0', data_size - cur);
  if (!nul) return false;
  const size_t len = size_t(static_cast<const uint8_t*>(nul) - (p + cur));
  if (out) out->assign(reinterpret_cast<const char*>(p + cur), len);
  cur += len + 1u;
  return true;
}

bool skip_mesh_bucket_extras(const uint8_t* p, size_t data_size, const std::vector<PgeoMeshDesc>& meshes,
                             size_t first_idx, size_t count, size_t& cur) {
  for (size_t i = 0u; i < count; ++i) {
    const uint32_t n_str = meshes[first_idx + i].n_str;
    if (n_str == 0u) continue;
    cur = align4(cur);
    if (cur + size_t(n_str) * 4u > data_size) return false;
    cur += size_t(n_str) * 4u;
    for (uint32_t s = 0u; s < n_str; ++s) {
      if (!skip_nul_string(p, data_size, cur)) return false;
    }
  }
  for (size_t i = 0u; i < count; ++i) {
    const uint32_t n_ext = meshes[first_idx + i].n_ext;
    if (n_ext == 0u) continue;
    cur = align4(cur);
    if (cur + size_t(n_ext) * 20u > data_size) return false;
    std::vector<uint32_t> sub_counts(n_ext, 0u);
    for (uint32_t k = 0u; k < n_ext; ++k) {
      sub_counts[k] = read_be32(p + cur + size_t(k) * 20u + 8u);
    }
    cur += size_t(n_ext) * 20u;
    for (uint32_t k = 0u; k < n_ext; ++k) {
      cur = align4(cur);
      const size_t bytes = size_t(sub_counts[k]) * 56u;
      if (cur + bytes > data_size) return false;
      cur += bytes;
    }
  }
  return true;
}

bool parse_kind4_tables(const uint8_t* p, size_t data_size, size_t hdr_base, std::vector<std::string>& out_textures,
                        std::vector<PgeoMeshDesc>& out_meshes, size_t& out_gr2_off, uint32_t& out_gr2_size) {
  if (hdr_base + 0x60u > data_size) return false;
  out_gr2_size = read_be32(p + hdr_base + 0x24u);
  const uint32_t n_objs = read_be32(p + hdr_base + 0x3Cu);
  const uint32_t n_tex = read_be32(p + hdr_base + 0x44u);
  if (n_objs > 1024u || n_tex > 256u) return false;

  size_t cur = hdr_base + 0x60u;
  out_textures.clear();
  if (n_tex > 0u) {
    cur = align4(cur);
    if (cur + size_t(n_tex) * 4u > data_size) return false;
    cur += size_t(n_tex) * 4u;
    out_textures.reserve(n_tex);
    for (uint32_t t = 0u; t < n_tex; ++t) {
      std::string tn;
      if (!skip_nul_string(p, data_size, cur, &tn)) return false;
      out_textures.push_back(std::move(tn));
    }
  }

  std::vector<std::array<uint32_t, 3>> obj_buckets;
  if (n_objs > 0u) {
    cur = align4(cur);
    if (cur + size_t(n_objs) * 60u > data_size) return false;
    obj_buckets.resize(n_objs);
    for (uint32_t oi = 0u; oi < n_objs; ++oi) {
      const size_t ob = cur + size_t(oi) * 60u;
      for (uint32_t bi = 0u; bi < 3u; ++bi) {
        obj_buckets[oi][bi] = read_be32(p + ob + 20u + size_t(bi) * 16u);
      }
    }
    cur += size_t(n_objs) * 60u;
  }

  out_meshes.clear();
  uint32_t group_idx = 0u;
  for (uint32_t oi = 0u; oi < n_objs; ++oi) {
    for (uint32_t bi = 0u; bi < 3u; ++bi) {
      const uint32_t nm = obj_buckets[oi][bi];
      if (nm == 0u) continue;
      if (nm > 512u) return false;
      cur = align4(cur);
      if (cur + size_t(nm) * 68u > data_size) return false;
      const size_t first_idx = out_meshes.size();
      for (uint32_t m = 0u; m < nm; ++m) {
        const uint8_t* mb = p + cur + size_t(m) * 68u;
        PgeoMeshDesc md{};
        md.nv = read_be32(mb + 4u);
        md.ni = read_be32(mb + 8u);
        md.n_op = read_be32(mb + 12u);
        md.n_al = read_be32(mb + 16u);
        md.n_str = read_be32(mb + 24u);
        md.n_ext = read_be32(mb + 28u);
        md.vb_ptr = read_be32(mb + 44u);
        md.ib_ptr = read_be32(mb + 52u);
        md.vfmt = read_be32(mb + 64u);
        if (md.nv > 0u && md.ni > 0u) md.mesh_group = int16_t(group_idx++);
        out_meshes.push_back(std::move(md));
      }
      cur += size_t(nm) * 68u;
      if (!skip_mesh_bucket_extras(p, data_size, out_meshes, first_idx, nm, cur)) return false;
    }
  }

  for (auto& md : out_meshes) {
    for (int pass = 0; pass < 2; ++pass) {
      const uint32_t cnt = (pass == 0) ? md.n_op : md.n_al;
      if (cnt == 0u) continue;
      if (cnt > 256u) return false;
      cur = align4(cur);
      if (cur + size_t(cnt) * 44u > data_size) return false;
      for (uint32_t k = 0u; k < cnt; ++k) {
        const uint8_t* dp = p + cur + size_t(k) * 44u;
        PgeoDrawRec dr{};
        dr.tex_idx = read_be32(dp + 0u);
        dr.start_tri = read_be32(dp + 16u);
        dr.num_tris = read_be32(dp + 20u);
        dr.is_additive_beam = (read_be32(dp + 28u) != 0u);
        dr.is_alpha = (pass == 1) || (read_be32(dp + 24u) != 0u) || dr.is_additive_beam;
        md.draws.push_back(dr);
      }
      cur += size_t(cnt) * 44u;
    }
  }

  cur = align4(cur);
  if (cur + size_t(out_gr2_size) > data_size) return false;
  out_gr2_off = cur;
  cur = align4(cur + size_t(out_gr2_size));

  for (auto& md : out_meshes) {
    if (md.ni == 0u || md.ib_ptr == 0u) continue;
    cur = align4(cur);
    const size_t ib_bytes = size_t(md.ni) * 2u;
    if (cur + ib_bytes > data_size) return false;
    md.ib_off = cur;
    cur += ib_bytes;
  }

  for (auto& md : out_meshes) {
    if (md.nv == 0u || md.vb_ptr == 0u) continue;
    size_t stride = 0u, norm_off = 0u;
    if (!vfmt_layout(md.vfmt, stride, norm_off)) return false;
    cur = align4(cur);
    const size_t vb_bytes = size_t(md.nv) * stride;
    if (cur + vb_bytes > data_size) return false;
    md.vb_off = cur;
    cur += vb_bytes;
  }
  return true;
}

bool decode_packed_vertices(const uint8_t* p, size_t data_size, const PgeoMeshDesc& md,
                            std::vector<AnimatedPgeoSubmesh::Vertex>& out_verts) {
  size_t stride = 0u, norm_off = 0u;
  if (!vfmt_layout(md.vfmt, stride, norm_off) || md.nv == 0u || md.vb_off == 0u) return false;
  if (md.vb_off + size_t(md.nv) * stride > data_size) return false;
  out_verts.resize(md.nv);
  for (uint32_t vi = 0u; vi < md.nv; ++vi) {
    const uint8_t* vp = p + md.vb_off + size_t(vi) * stride;
    const float vx = half_to_float_be(read_be16(vp + 0u));
    const float vy = half_to_float_be(read_be16(vp + 2u));
    const float vz = half_to_float_be(read_be16(vp + 4u));
    const float u = half_to_float_be(read_be16(vp + 6u));
    if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) return false;
    const uint8_t* np = vp + norm_off;
    const float v = 0.5f + 0.5f * std::clamp(float(static_cast<int8_t>(np[0])) / 127.0f, -1.0f, 1.0f);
    const float nz = float(static_cast<int8_t>(np[1])) / 127.0f;
    const float ny = float(static_cast<int8_t>(np[2])) / 127.0f;
    const float nx = float(static_cast<int8_t>(np[3])) / 127.0f;
    AnimatedPgeoSubmesh::Vertex vert{};
    vert.pos = {vx, vy, vz};
    vert.normal = vnorm({nx, ny, nz});
    vert.uv = {std::isfinite(u) ? u : 0.0f, v};
    if (md.vfmt == 0u || md.vfmt == 1u) {
      vert.bone_weights = {vp[8], vp[9], vp[10], vp[11]};
      vert.bone_indices = {vp[12], vp[13], vp[14], vp[15]};
    } else if (md.vfmt == 2u || md.vfmt == 3u) {
      vert.bone_weights = {255u, 0u, 0u, 0u};
      vert.bone_indices = {vp[8], 0u, 0u, 0u};
    }
    out_verts[vi] = vert;
  }
  return true;
}

bool build_draw_submesh(const uint8_t* p, size_t data_size, const PgeoMeshDesc& md, const PgeoDrawRec& dr,
                        const std::vector<AnimatedPgeoSubmesh::Vertex>& verts, const std::vector<std::string>& textures,
                        AnimatedPgeoSubmesh& sm) {
  if (md.ib_off == 0u || dr.num_tris == 0u) return false;
  const size_t tri_begin = size_t(dr.start_tri) * 3u;
  const size_t tri_end = std::min<size_t>(tri_begin + size_t(dr.num_tris) * 3u, size_t(md.ni));
  if (tri_end <= tri_begin || md.ib_off + tri_end * 2u > data_size) return false;

  sm = AnimatedPgeoSubmesh{};
  sm.has_uvs = true;
  sm.tex_index = (dr.tex_idx <= 32767u) ? int16_t(dr.tex_idx) : int16_t(-1);
  sm.mesh_group = md.mesh_group;
  bool alpha = dr.is_alpha;
  if (!alpha && sm.tex_index >= 0 && static_cast<size_t>(sm.tex_index) < textures.size()) {
    const std::string& tn = textures[static_cast<size_t>(sm.tex_index)];
    alpha = shift::core::icontains_ascii(tn, "_opac") || shift::core::icontains_ascii(tn, "propeller");
  }
  sm.alpha_blend = alpha;
  sm.additive_beam = dr.is_additive_beam;
  sm.is_skinned = (md.vfmt <= 3u);
  sm.box_min = {1e9f, 1e9f, 1e9f};
  sm.box_max = {-1e9f, -1e9f, -1e9f};
  sm.indices.reserve(tri_end - tri_begin);

  const uint32_t nv = uint32_t(verts.size());
  std::vector<uint32_t> remap(nv, UINT32_MAX);
  for (size_t ii = tri_begin; ii + 2u < tri_end; ii += 3u) {
    const uint8_t* ip = p + md.ib_off + ii * 2u;
    const uint16_t raw[3] = {read_be16(ip + 0u), read_be16(ip + 2u), read_be16(ip + 4u)};
    if (raw[0] >= nv || raw[1] >= nv || raw[2] >= nv || raw[0] == raw[1] || raw[1] == raw[2] || raw[0] == raw[2]) {
      continue;
    }
    uint16_t oidx[3]{};
    bool ok_tri = true;
    for (int k = 0; k < 3; ++k) {
      const uint16_t rv = raw[k];
      if (remap[rv] == UINT32_MAX) {
        if (sm.vertices.size() >= 65535u) {
          ok_tri = false;
          break;
        }
        remap[rv] = uint32_t(sm.vertices.size());
        const auto& v = verts[rv];
        for (int a = 0; a < 3; ++a) {
          sm.box_min[size_t(a)] = std::min(sm.box_min[size_t(a)], v.pos[size_t(a)]);
          sm.box_max[size_t(a)] = std::max(sm.box_max[size_t(a)], v.pos[size_t(a)]);
        }
        sm.vertices.push_back(v);
      }
      oidx[k] = uint16_t(remap[rv]);
    }
    if (!ok_tri) break;
    sm.indices.push_back(oidx[0]);
    sm.indices.push_back(oidx[1]);
    sm.indices.push_back(oidx[2]);
  }
  return sm.indices.size() >= 3u && !sm.vertices.empty();
}

void decode_kind4_meshes(const uint8_t* p, size_t data_size, const std::vector<PgeoMeshDesc>& meshes,
                         AnimatedPgeoObject& out) {
  std::vector<AnimatedPgeoSubmesh::Vertex> verts;
  for (const auto& md : meshes) {
    if (md.nv == 0u || md.ni == 0u || md.draws.empty()) continue;
    if (!decode_packed_vertices(p, data_size, md, verts)) continue;
    for (const auto& dr : md.draws) {
      AnimatedPgeoSubmesh sm;
      if (build_draw_submesh(p, data_size, md, dr, verts, out.textures, sm)) {
        out.submeshes.push_back(std::move(sm));
      }
    }
  }
}

}  // namespace

bool parse_animated_pgeo(std::span<const uint8_t> data, AnimatedPgeoObject& out, bool decode_geometry) {
  out = AnimatedPgeoObject{};
  if (data.size() < 0x60u || std::memcmp(data.data(), "OEGP", 4) != 0) return false;
  const uint8_t* p = data.data();
  out.box_min = {read_bef32(p + 0x10u), read_bef32(p + 0x14u), read_bef32(p + 0x18u)};
  out.box_max = {read_bef32(p + 0x20u), read_bef32(p + 0x24u), read_bef32(p + 0x28u)};
  for (int i = 0; i < 3; ++i) {
    if (!std::isfinite(out.box_min[size_t(i)]) || !std::isfinite(out.box_max[size_t(i)])) return false;
  }
  out.kind = read_be32(p + 0x30u);
  const uint32_t name_len = read_be32(p + 0x3Cu);
  const uint32_t n_tex_refs = read_be32(p + 0x40u);
  const uint32_t total_size = read_be32(p + 0x48u);
  const uint32_t gr2_size = read_be32(p + 0x4Cu);
  const uint32_t geom_size = read_be32(p + 0x50u);
  if (total_size != data.size()) return false;
  if (name_len == 0u || name_len > 512u || 0x60u + size_t(name_len) > data.size()) return false;
  if (size_t(gr2_size) + size_t(geom_size) > data.size()) return false;

  std::string name(reinterpret_cast<const char*>(p + 0x60u), name_len);
  while (!name.empty() && name.back() == '\0') name.pop_back();
  out.name = std::move(name);
  out.gr2_bytes = gr2_size;
  out.geom_bytes = geom_size;
  out.category = classify_pgeo_name(shift::core::lower_ascii(out.name));
  out.is_world_space = (std::fabs(out.box_min[0]) > 50.0f || std::fabs(out.box_min[2]) > 50.0f ||
                        std::fabs(out.box_max[0]) > 50.0f || std::fabs(out.box_max[2]) > 50.0f);
  out.anim_period_sec = (out.category == AnimatedPgeoCategory::kBalloon)     ? 14.0f
                        : (out.category == AnimatedPgeoCategory::kWindmill)  ? 6.5f
                        : (out.category == AnimatedPgeoCategory::kAirwalker) ? 3.2f
                                                                             : 9.0f;

  const size_t geom_off = data.size() - size_t(geom_size);
  const size_t gr2_off_tail = geom_off - size_t(gr2_size);
  size_t after_refs = align4(0x60u + size_t(name_len));
  if (out.kind == 4u && n_tex_refs > 0u && n_tex_refs <= 512u && after_refs + size_t(n_tex_refs) * 8u <= gr2_off_tail) {
    out.world_tex_ids.reserve(n_tex_refs);
    for (uint32_t i = 0u; i < n_tex_refs; ++i) {
      out.world_tex_ids.push_back(read_be32(p + after_refs + size_t(i) * 8u));
    }
    after_refs += size_t(n_tex_refs) * 8u;
  }

  size_t hdr_base = (after_refs + 15u) & ~size_t(15u);
  if (hdr_base + 0x20u <= gr2_off_tail && std::memcmp(p + hdr_base, p + 0x10u, 0x20u) != 0) {
    const size_t scan_end = std::min(gr2_off_tail, hdr_base + 0x400u);
    for (size_t off = hdr_base + 4u; off + 0x58u <= scan_end; off += 4u) {
      if (std::memcmp(p + off, p + 0x10u, 0x20u) == 0) {
        hdr_base = off;
        break;
      }
    }
  }

  std::vector<PgeoMeshDesc> meshes;
  size_t parsed_gr2_off = gr2_off_tail;
  uint32_t parsed_gr2_size = gr2_size;
  const bool parsed_tables = (out.kind == 4u) && parse_kind4_tables(p, data.size(), hdr_base, out.textures, meshes,
                                                                    parsed_gr2_off, parsed_gr2_size);
  const size_t gr2_off = parsed_tables ? parsed_gr2_off : gr2_off_tail;
  const uint32_t gr2_sz = parsed_tables ? parsed_gr2_size : gr2_size;
  if (gr2_sz >= 0x68u && gr2_off + size_t(gr2_sz) <= data.size()) {
    Gr2AnimationSummary gr2{};
    if (parse_gr2_v7_summary(data.subspan(gr2_off, gr2_sz), gr2) && gr2.duration_sec > 0.05f &&
        gr2.duration_sec < 600.0f) {
      out.anim_period_sec = gr2.duration_sec;
    }
  }

  if (decode_geometry && parsed_tables && geom_size >= 16u) {
    decode_kind4_meshes(p, data.size(), meshes, out);
  }
  return true;
}

namespace {

struct Kind4ScanEntry {
  std::string stem;
  std::string key_name;
  std::string key_norm;
  AnimatedPgeoObject obj;
};

struct Kind4AsyncState {
  std::mutex mtx;
  std::atomic<bool> allow_start{false};
  std::atomic<bool> stop{false};
  std::atomic<bool> done{false};
  std::atomic<uint64_t> gen{1u};
  std::string world_key;
  std::thread worker;
  std::vector<Kind4ScanEntry> found;
  bool in_flight = false;
  bool merged = false;
  ~Kind4AsyncState() {
    allow_start.store(false, std::memory_order_release);
    stop.store(true, std::memory_order_release);
    // On abnormal process exit (e.g. Windows DLL_PROCESS_DETACH without shutdown),
    // detach rather than join to avoid loader-lock deadlocks and std::terminate.
    if (worker.joinable()) worker.detach();
  }
};

std::string normalize_kind4_key(std::string_view name) {
  std::string norm(name);
  if (norm.size() > 5u && shift::core::iequals_ascii(norm.substr(0, 5), "Anim_")) {
    norm = norm.substr(5u);
    while (!norm.empty() && std::isdigit(static_cast<unsigned char>(norm.back()))) norm.pop_back();
  }
  return shift::core::lower_ascii(norm);
}

Kind4AsyncState& kind4_async_state() {
  static Kind4AsyncState s;
  return s;
}

void scan_world_kind4_pgeos_worker(std::filesystem::path bin_zip, Kind4AsyncState* st) {
#if defined(_WIN32)
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
  std::vector<Kind4ScanEntry> found;
  std::unordered_set<std::string> seen_names;
  std::string err;
  auto ar = fh1::Archive::open_shared(bin_zip, &err);
  if (ar && !st->stop.load(std::memory_order_acquire)) {
    size_t seen = 0u;
    for (const auto& entry : ar->members()) {
      if (st->stop.load(std::memory_order_acquire)) break;
      const std::string low = shift::core::lower_ascii(entry.name);
      if (!low.ends_with(".pgeo")) continue;
      if ((++seen & 63u) == 0u) std::this_thread::yield();
      const auto rd = ar->read(entry);
      if (!rd.ok() || rd.data.size() < 0x60u || std::memcmp(rd.data.data(), "OEGP", 4) != 0) continue;
      if (read_be32(rd.data.data() + 0x30u) != 4u) continue;
      AnimatedPgeoObject obj{};
      if (!parse_animated_pgeo(rd.data, obj, true) || obj.submeshes.empty()) continue;
      std::string key_name = shift::core::lower_ascii(obj.name);
      if (!seen_names.insert(key_name).second) continue;
      std::string key_norm = normalize_kind4_key(obj.name);
      std::string stem = entry.name;
      const size_t slash = stem.find_last_of("/\\");
      if (slash != std::string::npos) stem = stem.substr(slash + 1u);
      if (stem.size() > 5u) stem.resize(stem.size() - 5u);
      obj.file_stem = stem;
      found.push_back({std::move(stem), std::move(key_name), std::move(key_norm), std::move(obj)});
    }
  }
  std::lock_guard<std::mutex> lk(st->mtx);
  if (!st->stop.load(std::memory_order_acquire)) st->found = std::move(found);
  st->in_flight = false;
  st->done.store(true, std::memory_order_release);
}

size_t merge_kind4_entries(std::vector<Kind4ScanEntry>& found, SpectatorCatalog& catalog) {
  std::unordered_map<std::string, size_t> existing_by_name;
  existing_by_name.reserve(catalog.pgeo_objects.size() + found.size());
  for (size_t i = 0; i < catalog.pgeo_objects.size(); ++i) {
    existing_by_name.emplace(shift::core::lower_ascii(catalog.pgeo_objects[i].name), i);
  }
  size_t added = 0u;
  for (auto& j : found) {
    auto it = existing_by_name.find(j.key_name);
    if (it == existing_by_name.end() && !j.key_norm.empty()) it = existing_by_name.find(j.key_norm);
    if (it != existing_by_name.end()) {
      auto& ex = catalog.pgeo_objects[it->second];
      if (ex.file_stem.empty()) ex.file_stem = j.stem;
      continue;
    }
    const size_t new_idx = catalog.pgeo_objects.size();
    existing_by_name.emplace(j.key_name, new_idx);
    catalog.pgeo_objects.push_back(std::move(j.obj));
    ++added;
  }
  return added;
}

}  // namespace

void allow_world_kind4_pgeo_scan(bool allow) {
  kind4_async_state().allow_start.store(allow, std::memory_order_release);
}

void stop_world_kind4_pgeo_scan() {
  auto& st = kind4_async_state();
  std::thread to_join;
  {
    std::lock_guard<std::mutex> lk(st.mtx);
    st.allow_start.store(false, std::memory_order_release);
    st.stop.store(true, std::memory_order_release);
    to_join = std::move(st.worker);
    st.in_flight = false;
    st.world_key.clear();
    st.found.clear();
    st.done.store(false, std::memory_order_release);
    st.merged = false;
    st.gen.fetch_add(1u, std::memory_order_release);
  }
  if (to_join.joinable()) to_join.join();
}

size_t load_world_kind4_pgeos(const std::filesystem::path& world_dir, SpectatorCatalog& catalog) {
  if (world_dir.empty()) return 0u;
  auto& st = kind4_async_state();
  if (!st.allow_start.load(std::memory_order_acquire)) return 0u;
  const uint64_t cur_gen = st.gen.load(std::memory_order_acquire);
  thread_local uint64_t t_done_gen = 0u;
  thread_local const SpectatorCatalog* t_done_catalog = nullptr;
  thread_local std::filesystem::path t_done_world_dir;
  if (t_done_gen == cur_gen && t_done_catalog == &catalog && t_done_world_dir == world_dir) return 0u;
  const auto bin_zip = world_dir / "bin.zip";
  std::error_code ec;
  if (!std::filesystem::exists(bin_zip, ec)) {
    t_done_gen = cur_gen;
    t_done_catalog = &catalog;
    t_done_world_dir = world_dir;
    return 0u;
  }
  const std::string key = shift::core::lower_ascii(bin_zip.generic_string());
  std::thread old_worker;
  std::vector<Kind4ScanEntry> ready;
  bool mark_done = false;
  uint64_t active_gen = cur_gen;
  {
    std::lock_guard<std::mutex> lk(st.mtx);
    if (st.world_key != key) {
      // Launch a single low-priority background thread after gameplay starts so mount_content(),
      // intro FMVs, and guest threads never experience all-core LZX contention.
      st.stop.store(true, std::memory_order_release);
      old_worker = std::move(st.worker);
      st.world_key = key;
      st.found.clear();
      st.merged = false;
      st.done.store(false, std::memory_order_release);
      st.in_flight = true;
      active_gen = st.gen.fetch_add(1u, std::memory_order_release) + 1u;
    } else if (!st.merged && st.done.load(std::memory_order_acquire)) {
      old_worker = std::move(st.worker);
      ready.swap(st.found);
      st.merged = true;
      mark_done = true;
    } else if (st.merged) {
      t_done_gen = cur_gen;
      t_done_catalog = &catalog;
      t_done_world_dir = world_dir;
      return 0u;
    } else {
      return 0u;
    }
  }
  if (old_worker.joinable()) old_worker.join();
  if (mark_done) {
    t_done_gen = active_gen;
    t_done_catalog = &catalog;
    t_done_world_dir = world_dir;
    return ready.empty() ? 0u : merge_kind4_entries(ready, catalog);
  }
  std::lock_guard<std::mutex> lk(st.mtx);
  if (st.in_flight && !st.worker.joinable() && st.world_key == key) {
    st.stop.store(false, std::memory_order_release);
    st.worker = std::thread(scan_world_kind4_pgeos_worker, bin_zip, &st);
  }
  return 0u;
}

}  // namespace world
