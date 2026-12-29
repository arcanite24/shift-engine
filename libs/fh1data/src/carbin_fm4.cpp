// Exact FM4 TU v4 `.carbin` binary loader (part_marker == 5, part_version == 2, sub_ver == 3).
// Spec: 32-byte vertices with SHORT4N L1 PRT SH in bytes [24..31], strictly one u32 ib_ver
// before (index_count, index_size), kind==2 offset-352 anchor count, and sub-material lamp extraction.
#include "carbin_fm4_internal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>

#include "shift/core/string_utils.h"

namespace fh1 {
namespace {

constexpr uint32_t kVertexStrideFh1 = 28u;
constexpr uint32_t kVertexStrideFm4 = 32u;

template <size_t N>
void take_bytes(BeReader& r, std::array<uint8_t, N>& out) {
  auto bytes = r.raw(N);
  std::memcpy(out.data(), bytes.data(), N);
}

std::vector<uint8_t> take_vec(BeReader& r, size_t n) {
  auto bytes = r.raw(n);
  return {bytes.begin(), bytes.end()};
}

uint8_t prt_l0_snorm16_to_ao_u8(int16_t raw) {
  // Verified Cars/shaders_v16.fxobj VS[13]: TEXCOORD3 is SHORT4N unpacked as
  // (raw * 0.5 + 0.5) * c126.y + c126.x (c126 ~= [-0.334, 0.665]), so open-sky L0
  // (1/(2*sqrt(pi)) = 0.28209) corresponds to raw ~= +0.848. showroom.vert expects
  // in_light.x in [0..100] (occ = clamp(in_light.x * 255 / 100, 0, 1)).
  const float norm = static_cast<float>(raw) / 32767.0f;
  const float ao01 = std::clamp(norm / 0.848f, 0.0f, 1.0f);
  return static_cast<uint8_t>(std::lround(ao01 * 100.0f));
}

uint8_t prt_l1_snorm16_to_i8_bits(int16_t raw) {
  // showroom.vert decodes bytes 1..3 as two's-complement int8 (-ny, +nz, -nx) / 90.0.
  const float norm = std::clamp(static_cast<float>(raw) / 32767.0f, -1.0f, 1.0f);
  const int v = std::clamp(static_cast<int>(std::lround(norm * 90.0f)), -127, 127);
  return static_cast<uint8_t>(static_cast<int8_t>(v));
}

struct LampMatRule {
  uint8_t channel_mask = 0;
  uint8_t lamp_kind = 1;
  std::array<uint8_t, 3> rgb{255, 255, 255};
};

bool classify_fm4_lamp_material(std::string_view material, LampMatRule& out) {
  const std::string low = shift::core::lower_ascii(material);
  if (low.find("head_light") != std::string::npos || low.find("headlight") != std::string::npos) {
    out = {0x01u, 2u, {255u, 248u, 232u}};
    return true;
  }
  if (low.find("reverse_light") != std::string::npos || low.find("reverselight") != std::string::npos) {
    out = {0x10u, 1u, {255u, 255u, 245u}};
    return true;
  }
  if (low.find("tail_light") != std::string::npos || low.find("taillight") != std::string::npos ||
      low.find("lights_red") != std::string::npos || low.find("brake_light") != std::string::npos) {
    out = {0x06u, 1u, {255u, 28u, 16u}};
    return true;
  }
  if (low.find("lights_amber") != std::string::npos || low.find("indicator") != std::string::npos ||
      low.find("blinker") != std::string::npos) {
    out = {0x08u, 1u, {255u, 150u, 20u}};
    return true;
  }
  if (low.find("lights_glass") != std::string::npos || low.find("lights_white") != std::string::npos ||
      low.find("fog_light") != std::string::npos || low.find("foglight") != std::string::npos ||
      low.find("reflector") != std::string::npos) {
    out = {0x01u, 1u, {255u, 244u, 224u}};
    return true;
  }
  return false;
}

}  // namespace

namespace detail {

CarbinPool read_pool_fm4(BeReader& r) {
  CarbinPool pool;
  pool.count = r.i32();
  pool.stride = r.u32();
  pool.buffer_flag = 0u;
  if (pool.stride > 256u) throw FormatError("fm4 pool stride " + std::to_string(pool.stride));
  const size_t count = pool.vertex_count();
  auto body = r.raw(count * pool.stride);
  pool.raw_bytes = body.size();
  if (pool.stride == kVertexStrideFh1 || pool.stride == kVertexStrideFm4) {
    pool.has_prt_sh = (pool.stride == kVertexStrideFm4);
    pool.vertices.resize(count);
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* p = body.data() + i * pool.stride;
      CarbinVertex& v = pool.vertices[i];
      for (int k = 0; k < 4; ++k) v.position[k] = static_cast<int16_t>(load_be16(p + 2 * k));
      v.uv0 = {load_be16(p + 8), load_be16(p + 10)};
      v.uv1 = {load_be16(p + 12), load_be16(p + 14)};
      for (int k = 0; k < 4; ++k) v.frame[k] = static_cast<int16_t>(load_be16(p + 16 + 2 * k));
      if (pool.stride == kVertexStrideFm4) {
        for (int k = 0; k < 4; ++k) v.prt_sh[k] = static_cast<int16_t>(load_be16(p + 24 + 2 * k));
        // Verified Cars/shaders_v16.fxobj VS[13] (double .wzyx = original xyzw):
        // prt_sh[0..3] = (L0, -ny, +nz, -nx). Flat unbaked pools (~0) keep open-sky default.
        const bool unbaked = std::abs(int(v.prt_sh[0])) <= 512 && std::abs(int(v.prt_sh[1])) <= 512 &&
                             std::abs(int(v.prt_sh[2])) <= 512 && std::abs(int(v.prt_sh[3])) <= 512;
        if (unbaked) {
          v.lighting = {100u, 0u, 0u, 0u};
        } else {
          v.lighting = {prt_l0_snorm16_to_ao_u8(v.prt_sh[0]), prt_l1_snorm16_to_i8_bits(v.prt_sh[1]),
                        prt_l1_snorm16_to_i8_bits(v.prt_sh[2]), prt_l1_snorm16_to_i8_bits(v.prt_sh[3])};
        }
      } else {
        for (int k = 0; k < 4; ++k) v.lighting[k] = p[24 + k];
      }
    }
  } else {
    pool.raw.assign(body.begin(), body.end());
  }
  return pool;
}

CarbinSubsection read_subsection_fm4(BeReader& r) {
  CarbinSubsection s;
  take_bytes(r, s.head);  // u32 sub_ver (3) + u8 flag
  for (float& f : s.uv_transform) f = r.f32();
  take_bytes(r, s.unknown1);  // 36 bytes
  const uint32_t name_size = r.u32();
  if (name_size > 256u) throw FormatError("fm4 sub-section name of " + std::to_string(name_size) + " bytes");
  auto name = r.raw(name_size);
  s.material.assign(name.begin(), name.end());
  s.lod = r.i32();
  s.index_type = r.u32();
  take_bytes(r, s.unknown2);  // 56 bytes
  // Verified FM4 TU4 layout (part_marker == 5, part_version == 2, sub_ver == 3):
  // strictly ONE u32 ib_ver (3) precedes (u32 index_count, u32 index_size).
  const uint32_t ib_ver = r.u32();
  s.version_words = {ib_ver, 0u};
  const uint32_t count = r.u32();
  s.index_size = r.u32();
  if (s.index_size != 2u && s.index_size != 4u) {
    throw FormatError("fm4 index size " + std::to_string(s.index_size) + " in " + s.material);
  }
  auto bytes = r.raw(size_t(count) * s.index_size);
  s.indices.resize(count);
  for (uint32_t i = 0; i < count; ++i) {
    s.indices[i] = (s.index_size == 2u) ? load_be16(&bytes[2 * i]) : load_be32(&bytes[4 * i]);
  }
  take_bytes(r, s.end);
  return s;
}

void read_part_fm4_body(BeReader& r, CarbinPart& part) {
  part.lod_pool = read_pool_fm4(r);
  take_bytes(r, part.unknown4);
  const uint32_t count = r.u32();
  if (count > 4096u) throw FormatError(std::to_string(count) + " fm4 sub-sections in " + part.name);
  part.subsections.reserve(count);
  for (uint32_t i = 0; i < count; ++i) part.subsections.push_back(read_subsection_fm4(r));
  take_bytes(r, part.unknown5);
  part.lod0_pool = read_pool_fm4(r);
  if (r.remaining() <= 24u) return;
  const size_t at_tail = r.at();
  const uint32_t peek = r.u32();
  r.seek(at_tail);
  if (peek != 1u || r.remaining() <= 29u) return;
  part.tail_word = r.u32();
  part.damage_flag = r.u8();
  for (int block = 0; block < 2; ++block) {
    CarbinDamageBlock d;
    d.kind = r.u32();
    d.count = r.u32();
    d.stride = r.u32();
    d.extra = 0u;
    if (d.count > (1u << 22) || d.stride > 64u) {
      r.seek(at_tail);
      part.damage.clear();
      return;
    }
    d.table = take_vec(r, size_t(d.count) * d.stride);
    part.damage.push_back(std::move(d));
  }
}

std::vector<CarbinLampPoint> parse_fm4_carbin_lamp_points(std::span<const uint8_t> data) {
  Carbin carbin;
  if (!parse_carbin(data, carbin, nullptr) || carbin.kind != 2u) return {};
  return extract_fm4_submaterial_lamp_points(carbin);
}

}  // namespace detail

CarbinFm4HeaderInfo parse_fm4_carbin_header_info(std::span<const uint8_t> data) {
  CarbinFm4HeaderInfo info{};
  if (data.size() < 356u) return info;
  info.kind = load_be32(data.data());
  if (info.kind != 2u) return info;
  const auto found = carbin_scan_part_count(data);
  if (found.size() != 1u || found[0] < 356u) return info;
  info.anchor_count = load_be32(&data[352]);
  info.draw_list_offset = found[0];
  info.valid = true;
  return info;
}

std::vector<CarbinLampPoint> extract_fm4_submaterial_lamp_points(const Carbin& carbin) {
  std::vector<CarbinLampPoint> out;
  if (carbin.kind != 2u) return out;
  for (const CarbinPart& part : carbin.parts) {
    for (const CarbinSubsection& sub : part.subsections) {
      if (sub.lod > 1 || sub.indices.empty()) continue;
      LampMatRule rule{};
      if (!classify_fm4_lamp_material(sub.material, rule)) continue;
      const CarbinPool& pool = (sub.lod == 0) ? part.lod0_pool : part.lod_pool;
      if (pool.vertices.empty()) continue;
      const uint32_t restart = (sub.index_size == 2u) ? 0xFFFFu : 0x00FFFFFFu;

      // Split left (x < 0) and right (x >= 0) clusters so paired headlights/taillights emit both sides.
      std::array<double, 3> sum_pos[2]{};
      std::array<double, 3> sum_nrm[2]{};
      size_t cnt[2] = {0u, 0u};
      for (uint32_t idx : sub.indices) {
        if (sub.index_type == uint32_t(CarbinIndexType::kTriangleStrip) && idx == restart) continue;
        if (idx >= pool.vertices.size()) continue;
        const auto pos = carbin_position(part, pool.vertices[idx]);
        const auto nrm = carbin_normal(pool.vertices[idx]);
        const int side = (pos[0] >= 0.0f) ? 1 : 0;
        for (int a = 0; a < 3; ++a) {
          sum_pos[side][a] += pos[a];
          sum_nrm[side][a] += nrm[a];
        }
        ++cnt[side];
      }
      for (int side = 0; side < 2; ++side) {
        if (cnt[side] == 0u) continue;
        CarbinLampPoint lp{};
        const float inv = 1.0f / static_cast<float>(cnt[side]);
        lp.position = {static_cast<float>(sum_pos[side][0]) * inv, static_cast<float>(sum_pos[side][1]) * inv,
                       static_cast<float>(sum_pos[side][2]) * inv};
        const float nx = static_cast<float>(sum_nrm[side][0]);
        const float ny = static_cast<float>(sum_nrm[side][1]);
        const float nz = static_cast<float>(sum_nrm[side][2]);
        const float nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nlen > 1e-4f) {
          lp.direction = {nx / nlen, ny / nlen, nz / nlen};
        } else {
          lp.direction = {0.0f, 0.0f, (rule.channel_mask & 0x01u) ? 1.0f : -1.0f};
        }
        // Refine generic reflector/lights_glass channel by body-frame Z sign (+Z forward, -Z rear).
        uint8_t ch = rule.channel_mask;
        std::array<uint8_t, 3> rgb = rule.rgb;
        if (ch == 0x01u && rule.lamp_kind == 1u && lp.position[2] < -0.35f) {
          ch = 0x02u;
          rgb = {255u, 28u, 16u};
        }
        lp.lamp_kind = rule.lamp_kind;
        lp.side_flags = (side == 0) ? 0x01u : 0x02u;
        lp.channel_mask = ch;
        lp.rgb = rgb;
        out.push_back(lp);
      }
    }
  }
  return out;
}

}  // namespace fh1
