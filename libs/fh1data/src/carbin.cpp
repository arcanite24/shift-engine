#include "fh1data/carbin.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

#include "fh1data/bytes.h"

namespace fh1 {
namespace {

constexpr uint32_t kPartMarker = 5;
constexpr uint32_t kPartMarkerFm3 = 2;
constexpr uint32_t kVertexStride = 28;
constexpr size_t kFooterSize = 24;
constexpr uint32_t kMaxListEntries = 4096;

template <size_t N>
void take(BeReader& r, std::array<uint8_t, N>& out) {
  auto bytes = r.raw(N);
  std::memcpy(out.data(), bytes.data(), N);
}

std::vector<uint8_t> take_vector(BeReader& r, size_t n) {
  auto bytes = r.raw(n);
  return {bytes.begin(), bytes.end()};
}

float decode_f16_be(const uint8_t* p) {
  const uint16_t bits = load_be16(p);
  const uint32_t sign = static_cast<uint32_t>(bits >> 15) << 31;
  const uint32_t exp = (bits >> 10) & 0x1Fu;
  const uint32_t mant = bits & 0x3FFu;
  if (exp == 0) return 0.0f;
  const uint32_t f32 = sign | ((exp + 112u) << 23) | (mant << 13);
  float out = 0.0f;
  std::memcpy(&out, &f32, 4);
  return out;
}

std::array<int16_t, 4> quat_from_normal_x(float nx, float ny, float nz) {
  const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
  if (!(len > 1e-6f)) return {0, 0, 0, 32767};
  nx /= len;
  ny /= len;
  nz /= len;
  // Build unit quaternion rotating +X (1, 0, 0) to (nx, ny, nz).
  float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
  if (nx < -0.9999f) {
    qy = 1.0f;
    qw = 0.0f;
  } else {
    qw = 1.0f + nx;
    qz = ny;
    qy = -nz;
    const float qlen = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    if (qlen > 1e-6f) {
      qx /= qlen;
      qy /= qlen;
      qz /= qlen;
      qw /= qlen;
    }
  }
  auto pack = [](float v) -> int16_t {
    return static_cast<int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
  };
  return {pack(qx), pack(qy), pack(qz), pack(qw)};
}

std::array<float, 3> decode_fm3_packed_normal(uint32_t w) {
  auto sx = [](uint32_t v, uint32_t b) {
    v &= (1u << b) - 1u;
    return std::max(-1.0f, float((v & (1u << (b - 1u))) ? int32_t(v | ~((1u << b) - 1u)) : int32_t(v)) /
                               float((1u << (b - 1u)) - 1u));
  };
  const float x = sx(w, 11u), y = sx(w >> 11, 11u), z = sx(w >> 22, 10u), l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-4f ? std::array<float, 3>{x / l, y / l, z / l} : std::array<float, 3>{0.0f, 1.0f, 0.0f};
}

CarbinPool read_pool_fm3(BeReader& r, std::array<float, 9>& part_bounds) {
  CarbinPool pool;
  pool.count = r.i32();
  pool.stride = r.u32();
  pool.buffer_flag = 0;
  if (pool.stride > 256) throw FormatError("fm3 pool stride " + std::to_string(pool.stride));
  const size_t count = pool.vertex_count();
  auto body = r.raw(count * pool.stride);
  pool.raw_bytes = body.size();
  pool.raw.assign(body.begin(), body.end());
  if (count == 0 || pool.stride < 16) return pool;
  // Determine bounding half-extent scale; if part_bounds has zero half-extents (e.g. rotors),
  // compute tight half-extents from the decoded FLOAT16_4 vertices so carbin_position() matches.
  float ex = part_bounds[6], ey = part_bounds[7], ez = part_bounds[8];
  float scale = std::sqrt(ex * ex + ey * ey + ez * ez);
  if (!(scale > 1e-6f) || !std::isfinite(scale) || scale > 1e4f) {
    float max_x = 0.0f, max_y = 0.0f, max_z = 0.0f;
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* p = body.data() + i * pool.stride;
      const float dx = decode_f16_be(p + 0);
      const float dy = decode_f16_be(p + 2);
      const float dz = decode_f16_be(p + 4);
      const float w = decode_f16_be(p + 6);
      max_x = std::max(max_x, std::fabs(dx * w));
      max_y = std::max(max_y, std::fabs(dy * w));
      max_z = std::max(max_z, std::fabs(dz * w));
    }
    if (max_x + max_y + max_z > 1e-6f) {
      part_bounds[3] = -max_x;
      part_bounds[4] = -max_y;
      part_bounds[5] = -max_z;
      part_bounds[6] = max_x;
      part_bounds[7] = max_y;
      part_bounds[8] = max_z;
      scale = std::sqrt(max_x * max_x + max_y * max_y + max_z * max_z);
    } else {
      scale = 1.0f;
    }
  }

  pool.vertices.resize(count);
  const size_t norm_off = (pool.stride == 44u || pool.stride < 20u) ? 12u : 16u;
  for (size_t i = 0; i < count; ++i) {
    const uint8_t* p = body.data() + i * pool.stride;
    CarbinVertex& v = pool.vertices[i];
    const float dx = decode_f16_be(p + 0);
    const float dy = decode_f16_be(p + 2);
    const float dz = decode_f16_be(p + 4);
    const float w = decode_f16_be(p + 6);
    auto pack_s16 = [](float val) -> int16_t {
      return static_cast<int16_t>(std::lround(std::clamp(val, -1.0f, 1.0f) * 32767.0f));
    };
    auto pack_u16 = [](float val) -> uint16_t {
      return static_cast<uint16_t>(std::lround(std::clamp(val, 0.0f, 1.0f) * 65535.0f));
    };
    v.position = {pack_s16(dx), pack_s16(dy), pack_s16(dz), pack_s16(w / scale)};
    const float u0 = decode_f16_be(p + 8);
    const float v0 = decode_f16_be(p + 10);
    v.uv0 = {pack_u16(u0), pack_u16(v0)};
    v.uv1 = v.uv0;
    const auto n = decode_fm3_packed_normal(load_be32(p + norm_off));
    v.frame = quat_from_normal_x(n[0], n[1], n[2]);
    v.lighting = {160, 160, 160, 255};
  }
  return pool;
}

CarbinSubsection read_subsection_fm3(BeReader& r) {
  CarbinSubsection s;
  const uint32_t sub_ver = r.u32();
  s.version_words[0] = sub_ver;
  take(r, s.head);
  const uint32_t name_size = r.u32();
  if (name_size > 256) throw FormatError("fm3 sub-section name of " + std::to_string(name_size) + " bytes");
  auto name = r.raw(name_size);
  s.material.assign(name.begin(), name.end());
  s.lod = r.i32();
  s.index_type = r.u32();
  // 60-byte FM3 sub-section material/transform/version payload.
  take(r, s.unknown2);
  s.version_words[1] = r.u32();
  s.uv_transform = {0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f};
  const uint32_t count = r.u32();
  s.index_size = r.u32();
  if (s.index_size != 2 && s.index_size != 4)
    throw FormatError("fm3 index size " + std::to_string(s.index_size) + " in " + s.material);
  auto bytes = r.raw(size_t(count) * s.index_size);
  s.indices.resize(count);
  for (uint32_t i = 0; i < count; ++i)
    s.indices[i] = s.index_size == 2 ? load_be16(&bytes[2 * i]) : load_be32(&bytes[4 * i]);
  take(r, s.end);
  return s;
}

bool floats_sane(std::span<const uint8_t> data, size_t at, int count) {
  for (int i = 0; i < count; ++i) {
    const float v = load_bef32(&data[at + 4 * i]);
    // An empty part's bounds are +/-FLT_MAX (an empty box).
    if (std::isnan(v) || (std::fabs(v) >= 1e5f && std::fabs(v) != FLT_MAX)) return false;
  }
  return true;
}

CarbinPool read_pool_fm4(BeReader& r) {
  CarbinPool pool;
  pool.count = r.i32();
  pool.stride = r.u32();
  pool.buffer_flag = 0;
  if (pool.stride > 256) throw FormatError("fm4 pool stride " + std::to_string(pool.stride));
  const size_t count = pool.vertex_count();
  auto body = r.raw(count * pool.stride);
  pool.raw_bytes = body.size();
  if (pool.stride == kVertexStride || pool.stride == 32u) {
    pool.vertices.resize(count);
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* p = body.data() + i * pool.stride;
      CarbinVertex& v = pool.vertices[i];
      for (int k = 0; k < 4; ++k) v.position[k] = int16_t(load_be16(p + 2 * k));
      v.uv0 = {load_be16(p + 8), load_be16(p + 10)};
      v.uv1 = {load_be16(p + 12), load_be16(p + 14)};
      for (int k = 0; k < 4; ++k) v.frame[k] = int16_t(load_be16(p + 16 + 2 * k));
      for (int k = 0; k < 4; ++k) v.lighting[k] = p[24 + k];
    }
  } else {
    pool.raw.assign(body.begin(), body.end());
  }
  return pool;
}

CarbinSubsection read_subsection_fm4(BeReader& r) {
  CarbinSubsection s;
  take(r, s.head);  // 4-byte sub_ver (3) + 1-byte flag
  for (float& f : s.uv_transform) f = r.f32();
  take(r, s.unknown1);
  // FM4 subsection v3: validate [u32 name_size][ASCII material][i32 lod 0..6][u32 index_type 4|6].
  // Some FM4 parts (e.g. 2013 SRT Viper interior/exterior parts with extra UV/bone metadata) insert
  // additional bytes before name_size; verify at delta=0 first, then scan forward up to 48 bytes.
  const size_t at_name = r.at();
  auto try_mat_at = [&](size_t off, uint32_t& out_len) -> bool {
    if (off + 12 > r.size()) return false;
    r.seek(off);
    const uint32_t len = r.u32();
    if (len == 0 || len > 96 || off + 4 + len + 8 > r.size()) return false;
    const auto nm = r.raw(len);
    for (uint8_t c : nm) {
      if (c < 0x20 || c > 0x7E) return false;
    }
    const int32_t lod = r.i32();
    const uint32_t itype = r.u32();
    if (lod < 0 || lod > 8) return false;
    if (itype != 4u && itype != 6u) return false;
    out_len = len;
    return true;
  };
  uint32_t name_size = 0;
  size_t found_off = at_name;
  bool matched = try_mat_at(at_name, name_size);
  if (!matched) {
    for (size_t delta = 1; delta <= 48; ++delta) {
      if (try_mat_at(at_name + delta, name_size)) {
        found_off = at_name + delta;
        matched = true;
        break;
      }
    }
  }
  r.seek(found_off);
  name_size = r.u32();
  if (name_size > 256) throw FormatError("fm4 sub-section name of " + std::to_string(name_size) + " bytes");
  auto name = r.raw(name_size);
  s.material.assign(name.begin(), name.end());
  s.lod = r.i32();
  s.index_type = r.u32();
  take(r, s.unknown2);
  s.version_words = {r.u32(), r.u32()};
  // FM4 subsection index header: check if version_words[1] is already index_count (1 version word) or 2 version words.
  const size_t at_idx = r.at();
  uint32_t count = r.u32();
  uint32_t idx_size = r.u32();
  if (idx_size != 2 && idx_size != 4) {
    r.seek(at_idx - 4u);
    count = r.u32();
    idx_size = r.u32();
  }
  s.index_size = idx_size;
  if (s.index_size != 2 && s.index_size != 4)
    throw FormatError("fm4 index size " + std::to_string(s.index_size) + " in " + s.material);
  auto bytes = r.raw(size_t(count) * s.index_size);
  s.indices.resize(count);
  for (uint32_t i = 0; i < count; ++i)
    s.indices[i] = s.index_size == 2 ? load_be16(&bytes[2 * i]) : load_be32(&bytes[4 * i]);
  take(r, s.end);
  return s;
}

CarbinPool read_pool(BeReader& r) {
  CarbinPool pool;
  pool.count = r.i32();
  pool.stride = r.u32();
  pool.buffer_flag = r.u32();
  if (pool.buffer_flag) pool.buffer_id = r.u32();
  if (pool.stride > 256) throw FormatError("pool stride " + std::to_string(pool.stride));
  const size_t count = pool.vertex_count();
  auto body = r.raw(count * pool.stride);
  pool.raw_bytes = body.size();
  if (pool.stride == kVertexStride) {
    pool.vertices.resize(count);
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* p = body.data() + i * kVertexStride;
      CarbinVertex& v = pool.vertices[i];
      for (int k = 0; k < 4; ++k) v.position[k] = int16_t(load_be16(p + 2 * k));
      v.uv0 = {load_be16(p + 8), load_be16(p + 10)};
      v.uv1 = {load_be16(p + 12), load_be16(p + 14)};
      for (int k = 0; k < 4; ++k) v.frame[k] = int16_t(load_be16(p + 16 + 2 * k));
      for (int k = 0; k < 4; ++k) v.lighting[k] = p[24 + k];
    }
  } else {
    pool.raw.assign(body.begin(), body.end());
  }
  return pool;
}

CarbinSubsection read_subsection(BeReader& r) {
  CarbinSubsection s;
  take(r, s.head);
  for (float& f : s.uv_transform) f = r.f32();
  take(r, s.unknown1);
  const uint32_t name_size = r.u32();
  if (name_size > 256) throw FormatError("sub-section name of " + std::to_string(name_size) + " bytes");
  auto name = r.raw(name_size);
  s.material.assign(name.begin(), name.end());
  s.lod = r.i32();
  s.index_type = r.u32();
  take(r, s.unknown2);
  s.version_words = {r.u32(), r.u32()};
  const uint32_t count = r.u32();
  s.index_size = r.u32();
  if (s.index_size != 2 && s.index_size != 4)
    throw FormatError("index size " + std::to_string(s.index_size) + " in " + s.material);
  auto bytes = r.raw(size_t(count) * s.index_size);
  s.indices.resize(count);
  for (uint32_t i = 0; i < count; ++i)
    s.indices[i] = s.index_size == 2 ? load_be16(&bytes[2 * i]) : load_be32(&bytes[4 * i]);
  take(r, s.end);
  return s;
}

CarbinPart read_part(BeReader& r) {
  const uint32_t marker = r.u32();
  if (marker != kPartMarker && marker != kPartMarkerFm3)
    throw FormatError("no part marker at " + std::to_string(r.at() - 4));
  CarbinPart part;
  part.part_marker = marker;
  for (float& f : part.bounds) f = r.f32();
  take(r, part.unknown1);
  {
    const size_t start = r.at();
    const uint32_t n = r.u32();
    if (n > (1u << 20)) throw FormatError("record count " + std::to_string(n));
    r.skip(size_t(n) * 16);
    r.seek(start);
    part.records = take_vector(r, 4 + size_t(n) * 16);
  }
  take(r, part.unknown2);
  {
    const size_t start = r.at();
    const uint32_t n = r.u32();
    if (n > (1u << 20)) throw FormatError("short count " + std::to_string(n));
    r.skip(size_t(n) * 2);
    r.seek(start);
    part.shorts = take_vector(r, 4 + size_t(n) * 2);
  }
  if (marker == kPartMarkerFm3) {
    auto u3 = r.raw(5);
    std::memcpy(part.unknown3.data(), u3.data(), 5);
    const uint32_t nlen = r.u32();
    if (nlen > 128) throw FormatError("fm3 part name length " + std::to_string(nlen));
    auto name = r.raw(nlen);
    part.name.assign(name.begin(), name.end());
    part.version = r.u32();
    part.lod_pool = read_pool_fm3(r, part.bounds);
    take(r, part.unknown4);
    const uint32_t count = r.u32();
    if (count > 4096) throw FormatError(std::to_string(count) + " sub-sections in " + part.name);
    part.subsections.reserve(count);
    for (uint32_t i = 0; i < count; ++i) part.subsections.push_back(read_subsection_fm3(r));
    take(r, part.unknown5);
    part.lod0_pool = read_pool_fm3(r, part.bounds);
    return part;
  }
  take(r, part.unknown3);
  auto name = r.raw(r.u8());
  part.name.assign(name.begin(), name.end());
  part.version = r.u32();
  if (part.version == 2u) {
    // FM4 .carbin (part_marker == 5, part_version == 2): no buffer_flag/buffer_id, 32-byte vertices, sub_ver 3.
    part.lod_pool = read_pool_fm4(r);
    take(r, part.unknown4);
    const uint32_t count = r.u32();
    if (count > 4096) throw FormatError(std::to_string(count) + " fm4 sub-sections in " + part.name);
    part.subsections.reserve(count);
    for (uint32_t i = 0; i < count; ++i) part.subsections.push_back(read_subsection_fm4(r));
    take(r, part.unknown5);
    part.lod0_pool = read_pool_fm4(r);
    // FM4 damage tail: tail_word (u32), damage_flag (u8), and two 3-word damage blocks (kind, count, stride, table).
    if (r.remaining() > 24u) {
      const size_t at_tail = r.at();
      const uint32_t peek = r.u32();
      r.seek(at_tail);
      if (peek == 1u && r.remaining() > 29u) {
        part.tail_word = r.u32();
        part.damage_flag = r.u8();
        for (int block = 0; block < 2; ++block) {
          CarbinDamageBlock d;
          d.kind = r.u32();
          d.count = r.u32();
          d.stride = r.u32();
          d.extra = 0;
          if (d.count > (1u << 22) || d.stride > 64) {
            r.seek(at_tail);
            part.damage.clear();
            break;
          }
          d.table = take_vector(r, size_t(d.count) * d.stride);
          part.damage.push_back(std::move(d));
        }
      }
    }
    return part;
  }
  part.lod_pool = read_pool(r);
  take(r, part.unknown4);
  const uint32_t count = r.u32();
  if (count > 4096) throw FormatError(std::to_string(count) + " sub-sections in " + part.name);
  part.subsections.reserve(count);
  for (uint32_t i = 0; i < count; ++i) part.subsections.push_back(read_subsection(r));
  take(r, part.unknown5);
  part.lod0_pool = read_pool(r);
  part.tail_word = r.u32();
  part.damage_flag = r.u8();
  for (int block = 0; block < 2; ++block) {  // LOD, then LOD0
    CarbinDamageBlock d;
    d.kind = r.u32();
    d.count = r.u32();
    d.stride = r.u32();
    d.extra = r.u32();
    if (d.count > (1u << 22) || d.stride > 64 || d.extra > (1u << 16))
      throw FormatError("damage block " + std::to_string(d.count) + "x" + std::to_string(d.stride) +
                        " in " + part.name);
    d.table = take_vector(r, size_t(d.count) * d.stride);
    d.words = take_vector(r, size_t(d.extra) * 4);
    part.damage.push_back(std::move(d));
  }
  return part;
}

bool plausible_part(std::span<const uint8_t> data, size_t at) {
  if (at + 4 + 36 + 28 > data.size()) return false;
  const uint32_t marker = load_be32(&data[at]);
  if (marker != kPartMarker && marker != kPartMarkerFm3) return false;
  if (!floats_sane(data, at + 4, 9)) return false;
  try {
    BeReader r(data, at);
    CarbinPart part = read_part(r);
    if (part.name.empty() || part.name.size() > 64) return false;
    for (char c : part.name)
      if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) return false;
    return part.version == 2 || part.version == 3;
  } catch (const FormatError&) {
    return false;
  }
}

// After the lists of a draw-list block starting at `at`: the offset of the
// word 1, or SIZE_MAX when the lists do not parse.
size_t lists_end(std::span<const uint8_t> data, size_t at, uint32_t lods) {
  size_t p = at + 12;
  for (uint32_t i = 0; i < 2 * lods; ++i) {
    if (p + 4 > data.size()) return SIZE_MAX;
    const uint32_t count = load_be32(&data[p]);
    if (count > kMaxListEntries || p + 4 + size_t(count) * 4 > data.size()) return SIZE_MAX;
    p += 4 + size_t(count) * 4;
  }
  return p;
}

class BeWriter {
 public:
  std::vector<uint8_t> out;
  void u8(uint8_t v) { out.push_back(v); }
  void u16(uint16_t v) {
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
  }
  void u32(uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
  }
  void f32(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    u32(bits);
  }
  void bytes(std::span<const uint8_t> b) { out.insert(out.end(), b.begin(), b.end()); }
};

void write_pool(BeWriter& w, const CarbinPool& pool) {
  w.u32(uint32_t(pool.count));
  w.u32(pool.stride);
  w.u32(pool.buffer_flag);
  if (pool.buffer_flag) w.u32(pool.buffer_id.value_or(0));
  if (pool.stride == kVertexStride) {
    for (const CarbinVertex& v : pool.vertices) {
      for (int16_t c : v.position) w.u16(uint16_t(c));
      w.u16(v.uv0[0]);
      w.u16(v.uv0[1]);
      w.u16(v.uv1[0]);
      w.u16(v.uv1[1]);
      for (int16_t c : v.frame) w.u16(uint16_t(c));
      w.bytes(v.lighting);
    }
  } else {
    w.bytes(pool.raw);
  }
}

void write_part(BeWriter& w, const CarbinPart& part) {
  w.u32(kPartMarker);
  for (float f : part.bounds) w.f32(f);
  w.bytes(part.unknown1);
  w.bytes(part.records);
  w.bytes(part.unknown2);
  w.bytes(part.shorts);
  w.bytes(part.unknown3);
  w.u8(uint8_t(part.name.size()));
  w.bytes({reinterpret_cast<const uint8_t*>(part.name.data()), part.name.size()});
  w.u32(part.version);
  write_pool(w, part.lod_pool);
  w.bytes(part.unknown4);
  w.u32(uint32_t(part.subsections.size()));
  for (const CarbinSubsection& s : part.subsections) {
    w.bytes(s.head);
    for (float f : s.uv_transform) w.f32(f);
    w.bytes(s.unknown1);
    w.u32(uint32_t(s.material.size()));
    w.bytes({reinterpret_cast<const uint8_t*>(s.material.data()), s.material.size()});
    w.u32(uint32_t(s.lod));
    w.u32(s.index_type);
    w.bytes(s.unknown2);
    w.u32(s.version_words[0]);
    w.u32(s.version_words[1]);
    w.u32(uint32_t(s.indices.size()));
    w.u32(s.index_size);
    for (uint32_t i : s.indices) s.index_size == 2 ? w.u16(uint16_t(i)) : w.u32(i);
    w.bytes(s.end);
  }
  w.bytes(part.unknown5);
  write_pool(w, part.lod0_pool);
  w.u32(part.tail_word);
  w.u8(part.damage_flag);
  for (const CarbinDamageBlock& d : part.damage) {
    w.u32(d.kind);
    w.u32(d.count);
    w.u32(d.stride);
    w.u32(d.extra);
    w.bytes(d.table);
    w.bytes(d.words);
  }
}

}  // namespace

bool CarbinPart::empty_box() const {
  for (float f : bounds)
    if (std::fabs(f) == FLT_MAX) return true;
  return false;
}

std::vector<size_t> carbin_scan_part_count(std::span<const uint8_t> data) {
  std::vector<size_t> found;
  for (size_t at = 0; at + 12 <= data.size(); at += 4) {
    if (load_be32(&data[at]) != 4 || load_be32(&data[at + 4]) != 4) continue;
    const uint32_t lods = load_be32(&data[at + 8]);
    if (lods > 8) continue;
    const size_t p = lists_end(data, at, lods);
    if (p == SIZE_MAX || p + 8 > data.size() || load_be32(&data[p]) != 1) continue;
    const uint32_t count = load_be32(&data[p + 4]);
    if ((count == 0 && data.size() - (p + 8) == kFooterSize) ||
        (count > 0 && count <= 4096 && plausible_part(data, p + 8)))
      found.push_back(p + 4);
  }
  return found;
}

std::vector<CarbinLampPoint> parse_carbin_lamp_points(std::span<const uint8_t> data) {
  std::vector<CarbinLampPoint> out;
  if (data.size() < 344) return out;
  const uint32_t kind = load_be32(data.data());
  if (kind != 5) return out;
  // Bound lamp-point table against the draw-list / part-count block so corrupt
  // or short headers never read into node/draw-list data.
  size_t limit = data.size();
  const auto found = carbin_scan_part_count(data);
  if (!found.empty()) {
    size_t draw_start = found[0];
    for (size_t at = 0; at + 12 <= found[0]; at += 4) {
      if (load_be32(&data[at]) != 4 || load_be32(&data[at + 4]) != 4) continue;
      const uint32_t lods = load_be32(&data[at + 8]);
      if (lods <= 8 && lists_end(data, at, lods) + 4 == found[0]) {
        draw_start = at;
        break;
      }
    }
    limit = std::min(limit, draw_start);
  }
  if (limit < 344) return out;
  const uint32_t count = load_be32(&data[340]);
  if (count == 0 || count > 128 || 344 + size_t(count) * 32 > limit) return out;
  out.reserve(count);
  auto be_f32 = [](const uint8_t* p) -> float {
    const uint32_t bits = load_be32(p);
    float f = 0.0f;
    std::memcpy(&f, &bits, 4);
    return f;
  };
  auto be_i16 = [](const uint8_t* p) -> int16_t {
    return static_cast<int16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]));
  };
  auto norm_i16 = [](int16_t v) -> float { return std::max(-1.0f, float(v) / 32767.0f); };
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* p = &data[344 + size_t(i) * 32];
    CarbinLampPoint lp;
    lp.position = {be_f32(p + 0), be_f32(p + 4), be_f32(p + 8)};
    lp.direction = {norm_i16(be_i16(p + 12)), norm_i16(be_i16(p + 14)), norm_i16(be_i16(p + 16))};
    lp.sub_group = p[18];
    lp.lamp_kind = p[19];
    lp.side_flags = p[20];
    lp.channel_mask = p[21];
    lp.rgb = {p[22], p[23], p[24]};
    lp.size_raw = p[25];
    lp.texture_index = p[26];
    lp.crush_offset = {static_cast<int8_t>(p[27]), static_cast<int8_t>(p[28]), static_cast<int8_t>(p[29])};
    lp.inner_cone_deg = p[30];
    lp.outer_cone_deg = p[31];
    out.push_back(lp);
  }
  return out;
}

bool parse_carbin(std::span<const uint8_t> data, Carbin& out, std::string* error) {
  out = Carbin{};
  auto fail = [&](const std::string& why) {
    if (error) *error = why;
    return false;
  };
  if (data.size() < 4) return fail("shorter than a header");
  const auto found = carbin_scan_part_count(data);
  if (found.size() != 1)
    return fail("the draw-list scan finds " + std::to_string(found.size()) + " positions");
  const size_t count_at = found[0];
  out.kind = load_be32(data.data());
  out.head.assign(data.begin(), data.begin() + std::ptrdiff_t(count_at));
  out.head_size = count_at;
  // Walk the draw-list block again from its start, which ends at count_at.
  for (size_t at = 0; at + 12 <= count_at; at += 4) {
    if (load_be32(&data[at]) != 4 || load_be32(&data[at + 4]) != 4) continue;
    const uint32_t lods = load_be32(&data[at + 8]);
    if (lods > 8 || lists_end(data, at, lods) + 4 != count_at) continue;
    out.draw_list_lods = lods;
    BeReader r(data, at + 12);
    for (uint32_t i = 0; i < 2 * lods; ++i) {
      std::vector<uint32_t> list(r.u32());
      for (uint32_t& e : list) e = r.u32();
      (i < lods ? out.transparent_lists : out.opaque_lists).push_back(std::move(list));
    }
    break;
  }
  const uint32_t count = load_be32(&data[count_at]);
  try {
    BeReader r(data, count_at + 4);
    out.parts.reserve(count);
    for (uint32_t i = 0; i < count; ++i) out.parts.push_back(read_part(r));
    if (!out.parts.empty()) out.format_version = out.parts.front().part_marker;
    out.footer = take_vector(r, r.remaining());
  } catch (const FormatError& e) {
    return fail("part " + std::to_string(out.parts.size()) + ": " + e.what());
  }
  out.footer_size = out.footer.size();
  return true;
}

std::vector<uint8_t> encode_carbin(const Carbin& carbin) {
  BeWriter w;
  w.bytes(carbin.head);
  w.u32(uint32_t(carbin.parts.size()));
  for (const CarbinPart& part : carbin.parts) write_part(w, part);
  w.bytes(carbin.footer);
  return std::move(w.out);
}

size_t carbin_bad_indices(const Carbin& carbin) {
  size_t bad = 0;
  for (const CarbinPart& part : carbin.parts) {
    for (const CarbinSubsection& s : part.subsections) {
      const CarbinPool& pool = s.lod == 0 ? part.lod0_pool : part.lod_pool;
      const uint32_t restart = s.index_size == 2 ? 0xFFFFu : 0x00FFFFFFu;
      const uint32_t limit = uint32_t(pool.vertex_count());
      for (uint32_t i : s.indices) {
        if (s.index_type == uint32_t(CarbinIndexType::kTriangleStrip) && i == restart) continue;
        if (i >= limit) ++bad;
      }
    }
  }
  return bad;
}

bool carbin_draw_lists_cover(const Carbin& carbin) {
  std::vector<std::vector<int>> seen(carbin.parts.size());
  for (size_t p = 0; p < carbin.parts.size(); ++p) seen[p].assign(carbin.parts[p].subsections.size(), 0);
  const uint32_t n = carbin.draw_list_lods;
  const int lod_base = n == 5 ? 1 : 0;
  for (int kind = 0; kind < 2; ++kind) {
    const auto& lists = kind == 0 ? carbin.transparent_lists : carbin.opaque_lists;
    for (size_t k = 0; k < lists.size(); ++k) {
      for (uint32_t e : lists[k]) {
        const uint32_t part = e >> 16, sub = e & 0xFFFF;
        if (part >= carbin.parts.size() || sub >= carbin.parts[part].subsections.size()) return false;
        if (carbin.parts[part].subsections[sub].lod != int32_t(k) + lod_base) return false;
        ++seen[part][sub];
      }
    }
  }
  for (const auto& part : seen)
    for (int s : part)
      if (s != 1) return false;
  return true;
}

std::vector<std::vector<bool>> carbin_transparent_flags(const Carbin& carbin) {
  std::vector<std::vector<bool>> flags(carbin.parts.size());
  for (size_t p = 0; p < carbin.parts.size(); ++p) flags[p].assign(carbin.parts[p].subsections.size(), false);
  for (const auto& list : carbin.transparent_lists)
    for (uint32_t e : list) {
      const uint32_t part = e >> 16, sub = e & 0xFFFF;
      if (part < flags.size() && sub < flags[part].size()) flags[part][sub] = true;
    }
  return flags;
}

std::array<float, 3> carbin_position(const CarbinPart& part, const CarbinVertex& v) {
  auto norm_i16 = [](int16_t x) -> float { return std::max(-1.0f, float(x) / 32767.0f); };
  const float ex = part.bounds[6], ey = part.bounds[7], ez = part.bounds[8];
  const float scale = std::sqrt(ex * ex + ey * ey + ez * ez);
  const float length = norm_i16(v.position[3]) * scale;
  std::array<float, 3> p;
  for (int a = 0; a < 3; ++a) p[a] = norm_i16(v.position[a]) * length + part.bounds[a];
  return p;
}

std::array<float, 3> carbin_normal(const CarbinVertex& v) {
  auto norm_i16 = [](int16_t x) -> float { return std::max(-1.0f, float(x) / 32767.0f); };
  const float x = norm_i16(v.frame[0]), y = norm_i16(v.frame[1]), z = norm_i16(v.frame[2]),
              w = norm_i16(v.frame[3]);
  // The rotated +X axis of the quaternion (x, y, z, w).
  std::array<float, 3> n = {1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)};
  const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (len > 0)
    for (float& c : n) c /= len;
  return n;
}

std::array<float, 2> carbin_uv(const CarbinSubsection& s, const CarbinVertex& v, int set) {
  const auto& uv = set == 0 ? v.uv0 : v.uv1;
  const float* t = &s.uv_transform[set == 0 ? 0 : 4];
  return {uv[0] / 65535.0f * t[1] + t[0], uv[1] / 65535.0f * t[3] + t[2]};
}

std::vector<uint32_t> carbin_triangle_list(const CarbinSubsection& s) {
  std::vector<uint32_t> out;
  const auto& idx = s.indices;
  if (s.index_type != uint32_t(CarbinIndexType::kTriangleStrip)) {
    out.assign(idx.begin(), idx.end() - std::ptrdiff_t(idx.size() % 3));
    return out;
  }
  const uint32_t restart = s.index_size == 2 ? 0xFFFFu : 0x00FFFFFFu;
  out.reserve(idx.size() * 3);
  size_t run = 0;  // index of the first vertex of the current strip
  for (size_t i = 0; i < idx.size(); ++i) {
    if (idx[i] == restart) {
      run = i + 1;
      continue;
    }
    if (i - run < 2) continue;
    const uint32_t a = idx[i - 2], b = idx[i - 1], c = idx[i];
    if (a == b || b == c || a == c) continue;
    if ((i - run) % 2 == 0) {
      out.insert(out.end(), {a, b, c});
    } else {
      out.insert(out.end(), {b, a, c});
    }
  }
  return out;
}

CarbinPartDamageMeta carbin_part_damage_meta(const CarbinPart& part) {
  CarbinPartDamageMeta meta{};
  const uint8_t* p = part.unknown1.data();
  meta.mass_kg = load_bef32(p + 0);
  meta.center_of_mass = {load_bef32(p + 4), load_bef32(p + 8), load_bef32(p + 12)};
  meta.detach_damage_threshold = load_bef32(p + 16);
  meta.flags = {load_be32(p + 20), load_be32(p + 24)};
  return meta;
}

CarbinGlassShardMesh carbin_glass_shard_mesh(const CarbinPart& part) {
  CarbinGlassShardMesh mesh{};
  if (part.records.size() >= 4) {
    const uint32_t vcount = load_be32(part.records.data());
    const size_t max_v = (part.records.size() - 4u) / 16u;
    const size_t n = std::min(size_t(vcount), max_v);
    mesh.vertices.resize(n);
    for (size_t i = 0; i < n; ++i) {
      const uint8_t* vp = part.records.data() + 4u + i * 16u;
      mesh.vertices[i] = {load_bef32(vp + 0), load_bef32(vp + 4), load_bef32(vp + 8)};
    }
  }
  if (part.shorts.size() >= 4) {
    const uint32_t icount = load_be32(part.shorts.data());
    const size_t max_i = (part.shorts.size() - 4u) / 2u;
    const size_t n = std::min(size_t(icount), max_i);
    mesh.indices.resize(n);
    for (size_t i = 0; i < n; ++i) {
      mesh.indices[i] = load_be16(part.shorts.data() + 4u + i * 2u);
    }
  }
  return mesh;
}

std::optional<uint32_t> carbin_damage_buffer_id(const CarbinDamageBlock& block) {
  if (block.extra == 0) return std::nullopt;
  const size_t total = block.table.size() + block.words.size();
  if (total < 4) return std::nullopt;
  uint8_t b[4]{};
  for (size_t i = 0; i < 4; ++i) {
    b[i] = (i < block.table.size()) ? block.table[i] : block.words[i - block.table.size()];
  }
  return load_be32(b);
}

std::vector<uint32_t> carbin_damage_words(const CarbinDamageBlock& block) {
  std::vector<uint32_t> out;
  if (block.count == 0 || block.stride != 4 || block.extra == 3) return out;
  const size_t skip = size_t(block.extra) * 4u;  // buffer_id precedes the `count` words when extra == 1
  const size_t payload = size_t(block.count) * 4u;
  const size_t total = block.table.size() + block.words.size();
  if (total < skip + payload) return out;

  auto byte_at = [&](size_t idx) -> uint8_t {
    return idx < block.table.size() ? block.table[idx] : block.words[idx - block.table.size()];
  };
  out.resize(block.count);
  for (size_t i = 0; i < size_t(block.count); ++i) {
    const size_t off = skip + i * 4u;
    out[i] = (uint32_t(byte_at(off + 0)) << 24) | (uint32_t(byte_at(off + 1)) << 16) |
             (uint32_t(byte_at(off + 2)) << 8) | uint32_t(byte_at(off + 3));
  }
  return out;
}

std::array<float, 3> decode_k10_11_11_snorm(uint32_t word) {
  auto sign_extend = [](uint32_t v, int bits) -> int32_t {
    const uint32_t sign_bit = 1u << (bits - 1);
    return int32_t((v ^ sign_bit) - sign_bit);
  };
  const int32_t sx = sign_extend(word & 0x7FFu, 11);
  const int32_t sy = sign_extend((word >> 11) & 0x7FFu, 11);
  const int32_t sz = sign_extend((word >> 22) & 0x3FFu, 10);
  return {
      std::max(-1.0f, float(sx) / 1023.0f),
      std::max(-1.0f, float(sy) / 1023.0f),
      std::max(-1.0f, float(sz) / 511.0f),
  };
}

std::array<float, 3> decode_k10_11_11_morph_meters(uint32_t word) {
  const auto n = decode_k10_11_11_snorm(word);
  return {2.0f * n[0], 2.0f * n[1], 2.0f * n[2]};
}

uint32_t encode_k10_11_11_snorm(float x, float y, float z) {
  const int32_t sx = int32_t(std::lround(std::clamp(x, -1.0f, 1.0f) * 1023.0f));
  const int32_t sy = int32_t(std::lround(std::clamp(y, -1.0f, 1.0f) * 1023.0f));
  const int32_t sz = int32_t(std::lround(std::clamp(z, -1.0f, 1.0f) * 511.0f));
  return (uint32_t(sx) & 0x7FFu) | ((uint32_t(sy) & 0x7FFu) << 11) | ((uint32_t(sz) & 0x3FFu) << 22);
}

}  // namespace fh1
