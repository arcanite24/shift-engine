#include "fh1data/pgeo_header.h"

#include <algorithm>
#include <cmath>

#include "fh1data/bytes.h"
#include "fh1data/placements.h"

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
    c.yaw_rad = float(p[6]) * (kTwoPi / 256.0f);
    c.flags = p[7];
    out.crowd_chars.push_back(c);
  }
}

void decode_kind5_anim_scene(std::span<const uint8_t> d, size_t after, PgeoTile& out) {
  const uint32_t nrefs = out.string_records;
  if (nrefs == 0u || nrefs > 256u || after + size_t(nrefs) * 8u + 24u > d.size()) return;
  std::vector<uint32_t> pgeo_ids(nrefs, 0u);
  for (uint32_t i = 0; i < nrefs; ++i) {
    pgeo_ids[i] = load_be32(&d[after + size_t(i) * 8u + 4u]);
  }
  const size_t start = align_up(after + size_t(nrefs) * 8u + 24u, 16u);
  if (start >= d.size() || (d.size() - start) % 128u != 0u) return;
  const size_t n = (d.size() - start) / 128u;
  if (n == 0u || n > 1024u) return;
  out.anim_instances.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    const uint8_t* p = &d[start + i * 128u];
    const uint32_t ref_idx = load_be32(p + 0x40u);
    if (ref_idx >= pgeo_ids.size()) continue;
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

void decode_glow_record(const uint8_t* p, size_t radius_off, size_t argb_off, std::vector<PgeoLightGlow>& out) {
  const std::array<float, 3> pos{load_bef32(p), load_bef32(p + 4u), load_bef32(p + 8u)};
  if (!finite3(pos)) return;
  const float rad = load_bef32(p + radius_off);
  const uint32_t argb = load_be32(p + argb_off);
  float r = float((argb >> 16u) & 0xFFu) * (1.0f / 255.0f);
  float g = float((argb >> 8u) & 0xFFu) * (1.0f / 255.0f);
  float b = float(argb & 0xFFu) * (1.0f / 255.0f);
  if (std::max({r, g, b}) < 0.08f) {
    r = 1.0f;
    g = 0.80f;
    b = 0.45f;
  }
  PgeoLightGlow gl{};
  gl.position = pos;
  gl.color = {r, g, b};
  gl.radius = (std::isfinite(rad) && rad > 0.05f && rad < 20.0f) ? rad : 0.70f;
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
  for (uint64_t i = 0; i < tot_a; ++i, off += 60u) decode_glow_record(&d[off], 28u, 56u, out.light_glows);
  for (uint64_t i = 0; i < tot_b; ++i, off += 52u) decode_glow_record(&d[off], 24u, 48u, out.light_glows);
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
  // leaving bytes 0x98..0xAB zero-padded before the ASCII tile name at 0xAC.
  const bool is_fh2_long = d.size() >= 0xACu && !is_printable_name_at(d, 0x98u, name_size) &&
                           all_zero(d, 0x98u, 0xACu) && (name_size == 0u || is_printable_name_at(d, 0xACu, name_size));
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
  const size_t after = align_up(out.header_size + size_t(name_size), 16u);
  if (out.kind == 3u) {
    decode_kind3_crowds(d, after, out);
  } else if (out.kind == 5u) {
    decode_kind5_anim_scene(d, after, out);
  } else if (out.kind == 6u) {
    decode_kind6_light_glows(d, after, out);
  }
}

}  // namespace fh1
