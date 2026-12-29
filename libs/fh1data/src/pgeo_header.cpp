#include "fh1data/pgeo_header.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

#include "fh1data/bytes.h"
#include "fh1data/placements.h"
#include "fh1data/vegetation_pgeo.h"

namespace fh1 {
namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

size_t align_up(size_t at, size_t to) {
  return (at + to - 1u) / to * to;
}

bool is_printable_name_at(std::span<const uint8_t> d, size_t off, uint32_t name_size) {
  if (name_size == 0u || off + name_size > d.size()) return false;
  const uint8_t c = d[off];
  return c >= 32u && c <= 126u;
}

bool all_zero(std::span<const uint8_t> d, size_t start, size_t end) {
  if (end > d.size() || start > end) return false;
  for (size_t i = start; i < end; ++i) {
    if (d[i] != 0u) return false;
  }
  return true;
}

bool finite3(const std::array<float, 3>& v) {
  return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

void decode_kind3_crowds(std::span<const uint8_t> d, size_t after, PgeoTile& out) {
  if (after + 0x40u > d.size()) return;
  const std::array<float, 3> bmin{load_bef32(&d[after]), load_bef32(&d[after + 4u]), load_bef32(&d[after + 8u])};
  const std::array<float, 3> bmax{load_bef32(&d[after + 16u]), load_bef32(&d[after + 20u]),
                                  load_bef32(&d[after + 24u])};
  if (!finite3(bmin) || !finite3(bmax)) return;
  const uint32_t count = load_be32(&d[after + 0x20u]);
  const size_t rec_start = after + 0x40u;
  if (count == 0u || count > 4096u || rec_start + size_t(count) * 12u != d.size()) return;
  const float sx = bmax[0] - bmin[0];
  const float sy = bmax[1] - bmin[1];
  const float sz = bmax[2] - bmin[2];
  out.crowd_chars.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* p = &d[rec_start + size_t(i) * 12u];
    PgeoCrowdChar c{};
    c.position = {bmin[0] + float(load_be16(p)) * (1.0f / 65535.0f) * sx,
                  bmin[1] + float(load_be16(p + 2u)) * (1.0f / 65535.0f) * sy,
                  bmin[2] + float(load_be16(p + 4u)) * (1.0f / 65535.0f) * sz};
    c.yaw_rad = float(p[6]) * (kTwoPi / 255.0f);
    c.flags = p[7];
    c.extra_flag = p[8];
    c.lm_rgb = {p[9], p[10], p[11]};
    out.crowd_chars.push_back(c);
  }
}

bool parse_anim_instances_name_id(std::string_view name, uint32_t& out_id) {
  constexpr std::string_view kPrefix = "anim_instances(";
  if (name.size() <= kPrefix.size() + 1u) return false;
  size_t pos = std::string_view::npos;
  for (size_t i = 0; i + kPrefix.size() <= name.size(); ++i) {
    bool match = true;
    for (size_t k = 0; k < kPrefix.size(); ++k) {
      if (std::tolower(static_cast<unsigned char>(name[i + k])) != kPrefix[k]) {
        match = false;
        break;
      }
    }
    if (match) {
      pos = i + kPrefix.size();
      break;
    }
  }
  if (pos == std::string_view::npos || pos >= name.size()) return false;
  uint64_t val = 0u;
  size_t digits = 0u;
  while (pos < name.size() && std::isdigit(static_cast<unsigned char>(name[pos]))) {
    val = val * 10u + uint64_t(name[pos] - '0');
    if (val >= 1000000u) return false;
    ++pos;
    ++digits;
  }
  if (digits == 0u || pos >= name.size() || name[pos] != ')') return false;
  out_id = static_cast<uint32_t>(val);
  return true;
}

void decode_kind5_instances(std::span<const uint8_t> d, size_t start, size_t count,
                            const std::vector<uint32_t>& pgeo_ids, PgeoTile& out) {
  if (count == 0u || count > 1024u || pgeo_ids.empty() || start + count * 128u > d.size()) return;
  out.anim_instances.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const uint8_t* p = &d[start + i * 128u];
    const uint32_t raw_ref = load_be32(p + 0x40u);
    const uint32_t ref_idx = (raw_ref < pgeo_ids.size()) ? raw_ref : static_cast<uint32_t>(i % pgeo_ids.size());
    PgeoAnimInstance inst{};
    for (size_t r = 0; r < 3u; ++r) {
      inst.rows[r] = {load_bef32(p + r * 16u), load_bef32(p + r * 16u + 4u), load_bef32(p + r * 16u + 8u)};
    }
    inst.translation = {load_bef32(p + 0x30u), load_bef32(p + 0x34u), load_bef32(p + 0x38u)};
    if (!finite3(inst.translation)) continue;
    inst.pgeo_id = pgeo_ids[ref_idx];
    const float max_d = load_bef32(p + 0x4cu);
    inst.max_dist = (std::isfinite(max_d) && max_d > 20.0f && max_d < 10000.0f) ? max_d : 800.0f;
    out.anim_instances.push_back(inst);
  }
}

void decode_kind5_anim_scene(std::span<const uint8_t> d, size_t name_end, size_t after16, PgeoTile& out) {
  const uint32_t nrefs = (out.string_records > 0u) ? out.string_records : load_be32(&d[0x44u]);
  if (nrefs == 0u || nrefs > 256u) return;

  // Retail FH1 and FH2 kind-5 layout: immediately after align_up(header + name, 4) lie
  // `nrefs` 8-byte `(pgeo_id, 0)` reference records, a 28-byte class header beginning with
  // `inst_count`, and 16-byte-aligned 128-byte instance records through EOF.
  const size_t after4 = align_up(name_end, 4u);
  const size_t cls = after4 + size_t(nrefs) * 8u;
  if (cls + 28u <= d.size()) {
    const uint32_t inst_count = load_be32(&d[cls]);
    const size_t start = align_up(cls + 28u, 16u);
    if (inst_count > 0u && inst_count <= 1024u && start < d.size() && (d.size() - start) == size_t(inst_count) * 128u) {
      std::vector<uint32_t> pgeo_ids(nrefs, 0u);
      bool refs_ok = true;
      for (uint32_t i = 0; i < nrefs; ++i) {
        const uint32_t pid = load_be32(&d[after4 + size_t(i) * 8u]);
        const uint32_t pad = load_be32(&d[after4 + size_t(i) * 8u + 4u]);
        if (pid >= 1000000u || pad != 0u) {
          refs_ok = false;
          break;
        }
        pgeo_ids[i] = pid;
      }
      if (refs_ok) {
        decode_kind5_instances(d, start, inst_count, pgeo_ids, out);
        return;
      }
    }
  }

  // Fallback for 16-byte-aligned single-template `Anim_instances(<id>)` or `(0, pgeo_id)` tables.
  uint32_t single_id = 0u;
  if (nrefs == 1u && parse_anim_instances_name_id(out.name, single_id)) {
    const size_t start = align_up(after16 + 32u, 16u);
    if (start < d.size() && (d.size() - start) % 128u == 0u) {
      decode_kind5_instances(d, start, (d.size() - start) / 128u, {single_id}, out);
      return;
    }
  }

  if (after16 + size_t(nrefs) * 8u + 24u > d.size()) return;
  std::vector<uint32_t> pgeo_ids(nrefs, 0u);
  for (uint32_t i = 0; i < nrefs; ++i) {
    const uint32_t w0 = load_be32(&d[after16 + size_t(i) * 8u]);
    const uint32_t w1 = load_be32(&d[after16 + size_t(i) * 8u + 4u]);
    if (w0 == 0u && w1 < 1000000u) {
      pgeo_ids[i] = w1;
    } else if (w1 == 0u && w0 < 1000000u) {
      pgeo_ids[i] = w0;
    } else {
      return;
    }
  }
  size_t start = align_up(after16 + size_t(nrefs) * 8u + 24u, 16u);
  if (start >= d.size() || (d.size() - start) % 128u != 0u) {
    start = align_up(after16 + size_t(nrefs) * 8u + 32u, 16u);
  }
  if (start >= d.size() || (d.size() - start) % 128u != 0u) return;
  decode_kind5_instances(d, start, (d.size() - start) / 128u, pgeo_ids, out);
}

void decode_glow_record(const uint8_t* p, bool is_halo, std::vector<PgeoLightGlow>& out) {
  const std::array<float, 3> pos{load_bef32(p), load_bef32(p + 4u), load_bef32(p + 8u)};
  if (!finite3(pos)) return;
  const std::array<float, 3> dir{load_bef32(p + 12u), load_bef32(p + 16u), load_bef32(p + 20u)};
  // Group A (60B bulb core): +24 inner_cone, +28 outer_cone, +40 bulb radius, +56 ARGB.
  // Group B (52B cylindrical shaft / outer halo): +28 shaft width radius, +32 axial length, +48 packed ARGB.
  const float rad = load_bef32(p + (is_halo ? 28u : 40u));
  const float outer = is_halo ? load_bef32(p + 32u) : 0.0f;
  const float inner_cone = is_halo ? 0.0f : load_bef32(p + 24u);
  const float outer_cone = is_halo ? 0.0f : load_bef32(p + 28u);
  const uint32_t argb = load_be32(p + (is_halo ? 48u : 56u));
  float r = float((argb >> 16u) & 0xFFu) * (1.0f / 255.0f);
  float g = float((argb >> 8u) & 0xFFu) * (1.0f / 255.0f);
  float b = float(argb & 0xFFu) * (1.0f / 255.0f);
  if (is_halo && outer >= 4.0f) {
    // Retail PS 6165e98068 modulates Group B shafts by the bright 1D s1 ramp (230..239/255) rather
    // than the packed +48 bytes (which are dark/phase-packed, e.g. 0x0d0f1406).
    r = 0.90f;
    g = 0.89f;
    b = 0.92f;
  } else if (!is_halo && std::max({r, g, b}) < 0.08f) {
    r = 1.0f;
    g = 0.80f;
    b = 0.45f;
  }
  PgeoLightGlow gl{};
  gl.position = pos;
  gl.direction = finite3(dir) ? dir : std::array<float, 3>{0.0f, -1.0f, 0.0f};
  gl.color = {r, g, b};
  gl.radius = (std::isfinite(rad) && rad > 0.05f && rad < 20.0f) ? rad : 0.70f;
  gl.outer_radius = (std::isfinite(outer) && outer > 0.05f && outer < 60.0f) ? outer : 0.0f;
  gl.is_halo = is_halo;
  gl.inner_cone_rad = (std::isfinite(inner_cone) && inner_cone > 0.01f && inner_cone < 3.15f) ? inner_cone : 0.0f;
  gl.outer_cone_rad = (std::isfinite(outer_cone) && outer_cone > 0.01f && outer_cone < 3.15f) ? outer_cone : 0.0f;
  out.push_back(gl);
}

void decode_kind6_light_glows(std::span<const uint8_t> d, size_t after, PgeoTile& out) {
  const uint32_t refs = load_be32(&d[0x40u]);
  const size_t hdr_off = after + size_t(refs) * 8u;
  if (hdr_off + 20u > d.size()) return;
  const uint32_t count_a = load_be32(&d[hdr_off + 8u]);
  const uint32_t count_b = load_be32(&d[hdr_off + 12u]);
  if (count_a > 256u || count_b > 256u) return;
  const size_t grp_a_off = hdr_off + 20u;
  const size_t grp_b_off = grp_a_off + size_t(count_a) * 20u;
  const size_t rec_start = grp_b_off + size_t(count_b) * 16u;
  if (rec_start > d.size()) return;
  uint64_t tot_a = 0u;
  uint64_t tot_b = 0u;
  for (uint32_t g = 0; g < count_a; ++g) tot_a += load_be32(&d[grp_a_off + size_t(g) * 20u + 8u]);
  for (uint32_t g = 0; g < count_b; ++g) tot_b += load_be32(&d[grp_b_off + size_t(g) * 16u + 8u]);
  if (tot_a > 4096u || tot_b > 4096u || rec_start + size_t(tot_a) * 60u + size_t(tot_b) * 52u != d.size()) return;
  out.light_glows.reserve(size_t(tot_a + tot_b));
  size_t off = rec_start;
  for (uint64_t i = 0; i < tot_a; ++i, off += 60u) decode_glow_record(&d[off], false, out.light_glows);
  for (uint64_t i = 0; i < tot_b; ++i, off += 52u) decode_glow_record(&d[off], true, out.light_glows);
}

}  // namespace

bool parse_pgeo_header_layout(std::span<const uint8_t> d, uint32_t name_size, size_t& out_header_size,
                              bool& out_has_routes, std::vector<uint8_t>& out_routes, bool strict_routes,
                              std::vector<uint16_t>* out_routes_u16) {
  out_header_size = 0x60u;
  out_has_routes = false;
  out_routes.clear();
  if (out_routes_u16) out_routes_u16->clear();
  if (d.size() < 0x60u) return false;
  if (load_be32(&d[0x58]) == 0u) return true;
  if (d.size() < 0x98u) return false;

  // FH2 (FPVS 0x33) long .pgeo headers extend to 0xAC bytes to hold u16 route IDs at +0x86..+0xAB,
  // leaving any bytes after the route table (0x86 + 2*n .. 0xAC) zero-padded before the ASCII tile name at 0xAC.
  const size_t routes_end_u16 = (d.size() >= 0xACu) ? (0x86u + size_t(d[0x84]) * 2u) : 0xADu;
  const bool is_fh2_long = d.size() >= 0xACu && routes_end_u16 <= 0xACu && !is_printable_name_at(d, 0x98u, name_size) &&
                           all_zero(d, routes_end_u16, 0xACu) &&
                           (name_size == 0u || is_printable_name_at(d, 0xACu, name_size));
  if (is_fh2_long) {
    out_header_size = 0xACu;
    const uint8_t n = d[0x84];
    if (0x86u + size_t(n) * 2u <= 0xACu) {
      out_has_routes = true;
      out_routes.reserve(n);
      if (out_routes_u16) out_routes_u16->reserve(n);
      for (uint8_t i = 0; i < n; ++i) {
        const uint16_t rid = load_be16(&d[0x86u + size_t(i) * 2u]);
        out_routes.push_back(static_cast<uint8_t>(std::min<uint16_t>(rid, 255u)));
        if (out_routes_u16) out_routes_u16->push_back(rid);
      }
    } else if (strict_routes) {
      return false;
    }
    return true;
  }

  out_header_size = 0x98u;
  const uint8_t n = d[0x84];
  if (0x85u + size_t(n) > 0x98u) {
    return !strict_routes;
  }
  out_has_routes = true;
  out_routes.assign(d.begin() + 0x85, d.begin() + 0x85 + n);
  if (out_routes_u16) out_routes_u16->assign(out_routes.begin(), out_routes.end());
  return true;
}

void decode_pgeo_extra_kind(std::span<const uint8_t> d, PgeoTile& out) {
  if (d.size() < 0x60u) return;
  const uint32_t name_size = load_be32(&d[0x3Cu]);
  if (out.header_size + size_t(name_size) > d.size()) return;
  const size_t name_end = out.header_size + size_t(name_size);
  const size_t after = align_up(name_end, 16u);
  if (out.kind == 2u) {
    auto veg = std::make_shared<PgeoVegTile>();
    if (parse_and_scatter_pgeo_vegetation(d, name_end, out, *veg)) out.vegetation = std::move(veg);
  } else if (out.kind == 3u) {
    decode_kind3_crowds(d, after, out);
  } else if (out.kind == 5u) {
    decode_kind5_anim_scene(d, name_end, after, out);
  } else if (out.kind == 6u) {
    decode_kind6_light_glows(d, after, out);
  } else if (out.kind == 8u) {
    decode_kind8_light_maps(d, after, out);
  }
}

}  // namespace fh1
