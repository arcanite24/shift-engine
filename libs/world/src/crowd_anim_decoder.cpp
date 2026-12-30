#include "crowd_anim_decoder.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "world/world_anim.h"

namespace world {
namespace {

constexpr float kPi = 3.14159265358979323846f;

inline uint16_t read_be16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8u) | uint16_t(p[1]));
}

inline uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) | (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
}

inline float read_bef32(const uint8_t* p) {
  const uint32_t u = read_be32(p);
  float f = 0.0f;
  std::memcpy(&f, &u, sizeof f);
  return f;
}

inline uint16_t read_le16(const uint8_t* p) {
  return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8u));
}

inline uint32_t read_le32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8u) | (uint32_t(p[2]) << 16u) | (uint32_t(p[3]) << 24u);
}

struct BeWordBitReader {
  const uint8_t* base = nullptr;
  size_t len = 0;
  size_t word_off = 0;
  uint32_t bit_off = 0;

  void reset(const uint8_t* p, size_t n, size_t byte_off) {
    base = p;
    len = n;
    word_off = byte_off & ~size_t(3u);
    bit_off = uint32_t((byte_off & 3u) * 8u);
  }

  uint32_t read_bits(uint32_t nb) {
    if (nb == 0u) return 0u;
    const uint32_t w0 = (word_off + 4u <= len) ? read_be32(base + word_off) : 0u;
    const uint32_t w1 = (word_off + 8u <= len) ? read_be32(base + word_off + 4u) : 0u;
    const uint64_t combined = (uint64_t(w1) << 32u) | uint64_t(w0);
    const uint32_t mask = (nb >= 32u) ? 0xFFFFFFFFu : ((1u << nb) - 1u);
    const uint32_t val = uint32_t((combined >> bit_off) & uint64_t(mask));
    const uint32_t next_bit = bit_off + nb;
    bit_off = next_bit & 31u;
    word_off += size_t(next_bit >> 5u) * 4u;
    return val;
  }
};

struct FrameDecodeCtx {
  const uint8_t* p = nullptr;
  size_t p_len = 0;
  const float* scales = nullptr;
  const float* defaults = nullptr;
  uint8_t wide_mode = 0;
  size_t mask_pos = 0;
  size_t stat_pos = 0;
  size_t bw_pos = 0;
  uint32_t nib_toggle = 0;
  BeWordBitReader bits{};

  void decode_group(uint8_t m, uint32_t ch_base, float (&vals)[9]) {
    for (uint32_t k = 0; k < 3u; ++k) {
      const uint32_t ch = ch_base + k;
      const uint8_t present = uint8_t(0x80u >> k);
      const uint8_t is_const = uint8_t(present >> 3u);
      if ((m & present) == 0u) continue;
      int32_t base_v = 0;
      if (wide_mode == 0u) {
        if (stat_pos + 2u > p_len) return;
        base_v = int16_t(read_be16(p + stat_pos));
        stat_pos += 2u;
      } else {
        if (stat_pos + 4u > p_len) return;
        base_v = int32_t(read_be32(p + stat_pos));
        stat_pos += 4u;
      }
      if ((m & is_const) != 0u) {
        vals[ch] = float(base_v) * scales[ch];
        continue;
      }
      uint32_t nb = 1u;
      if (wide_mode == 0u) {
        if (bw_pos >= p_len) return;
        const uint32_t nib = (uint32_t(p[bw_pos]) >> (nib_toggle * 4u)) & 0xFu;
        bw_pos += nib_toggle;
        nib_toggle ^= 1u;
        nb = nib + 1u;
      } else {
        if (bw_pos >= p_len) return;
        nb = uint32_t(p[bw_pos++]) + 1u;
      }
      const uint32_t delta = bits.read_bits(nb);
      vals[ch] = float(base_v + int32_t(delta)) * scales[ch];
    }
  }
};

inline std::array<float, 4> quat_mul(const std::array<float, 4>& a, const std::array<float, 4>& b) {
  return {
      a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
      a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
      a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
      a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2],
  };
}

inline std::array<float, 4> quat_nlerp(const std::array<float, 4>& a, const std::array<float, 4>& b, float t) {
  const float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  const float sign = (dot < 0.0f) ? -1.0f : 1.0f;
  const float u = 1.0f - t;
  const float v = t * sign;
  float x = a[0] * u + b[0] * v;
  float y = a[1] * u + b[1] * v;
  float z = a[2] * u + b[2] * v;
  float w = a[3] * u + b[3] * v;
  const float len2 = x * x + y * y + z * z + w * w;
  if (len2 > 1e-12f) {
    const float inv = 1.0f / std::sqrt(len2);
    x *= inv;
    y *= inv;
    z *= inv;
    w *= inv;
  } else {
    return {0.0f, 0.0f, 0.0f, 1.0f};
  }
  return {x, y, z, w};
}

inline std::array<float, 3> quat_rotate(const std::array<float, 4>& q, const std::array<float, 3>& v) {
  const float tx = 2.0f * (q[1] * v[2] - q[2] * v[1]);
  const float ty = 2.0f * (q[2] * v[0] - q[0] * v[2]);
  const float tz = 2.0f * (q[0] * v[1] - q[1] * v[0]);
  return {
      v[0] + q[3] * tx + (q[1] * tz - q[2] * ty),
      v[1] + q[3] * ty + (q[2] * tx - q[0] * tz),
      v[2] + q[3] * tz + (q[0] * ty - q[1] * tx),
  };
}

inline void quat_to_mat3(const std::array<float, 4>& q, float (&m)[3][3]) {
  const float xx = q[0] * q[0], yy = q[1] * q[1], zz = q[2] * q[2];
  const float xy = q[0] * q[1], xz = q[0] * q[2], yz = q[1] * q[2];
  const float wx = q[3] * q[0], wy = q[3] * q[1], wz = q[3] * q[2];
  m[0][0] = 1.0f - 2.0f * (yy + zz);
  m[0][1] = 2.0f * (xy - wz);
  m[0][2] = 2.0f * (xz + wy);
  m[1][0] = 2.0f * (xy + wz);
  m[1][1] = 1.0f - 2.0f * (xx + zz);
  m[1][2] = 2.0f * (yz - wx);
  m[2][0] = 2.0f * (xz - wy);
  m[2][1] = 2.0f * (yz + wx);
  m[2][2] = 1.0f - 2.0f * (xx + yy);
}

void unpack_rgb565(uint16_t c, uint8_t& r, uint8_t& g, uint8_t& b) {
  r = uint8_t(((c >> 11u) & 31u) * 255u / 31u);
  g = uint8_t(((c >> 5u) & 63u) * 255u / 63u);
  b = uint8_t((c & 31u) * 255u / 31u);
}

void decode_bc3_block(const uint8_t* blk, uint8_t* out_rgba, uint32_t bx, uint32_t by, uint32_t w, uint32_t h) {
  uint8_t a[8]{};
  a[0] = blk[0];
  a[1] = blk[1];
  if (a[0] > a[1]) {
    for (int i = 1; i <= 6; ++i) a[1 + i] = uint8_t(((7 - i) * a[0] + i * a[1]) / 7);
  } else {
    for (int i = 1; i <= 4; ++i) a[1 + i] = uint8_t(((5 - i) * a[0] + i * a[1]) / 5);
    a[6] = 0;
    a[7] = 255;
  }
  uint64_t a_bits = 0;
  for (int i = 0; i < 6; ++i) a_bits |= uint64_t(blk[2 + i]) << (8u * i);

  uint8_t c[4][3]{};
  const uint16_t c0 = read_le16(blk + 8);
  const uint16_t c1 = read_le16(blk + 10);
  unpack_rgb565(c0, c[0][0], c[0][1], c[0][2]);
  unpack_rgb565(c1, c[1][0], c[1][1], c[1][2]);
  for (int k = 0; k < 3; ++k) {
    c[2][k] = uint8_t((2u * c[0][k] + c[1][k]) / 3u);
    c[3][k] = uint8_t((c[0][k] + 2u * c[1][k]) / 3u);
  }
  const uint32_t c_bits = read_le32(blk + 12);

  for (uint32_t py = 0; py < 4u; ++py) {
    const uint32_t y = by + py;
    if (y >= h) continue;
    for (uint32_t px = 0; px < 4u; ++px) {
      const uint32_t x = bx + px;
      if (x >= w) continue;
      const uint32_t idx = py * 4u + px;
      const uint32_t ci = (c_bits >> (idx * 2u)) & 3u;
      const uint32_t ai = uint32_t((a_bits >> (idx * 3u)) & 7u);
      uint8_t* dst = out_rgba + (size_t(y) * w + x) * 4u;
      dst[0] = c[ci][0];
      dst[1] = c[ci][1];
      dst[2] = c[ci][2];
      dst[3] = a[ai];
    }
  }
}

}  // namespace

bool decode_spectator_anim_tracks(std::span<const uint8_t> data, CrowdAnimTrackData& out) {
  out = {};
  if (data.size() < 0x190u + 0x94u || std::memcmp(data.data(), "CAFF", 4) != 0) return false;
  const uint32_t payload_off = read_be32(data.data() + 0x48u);
  const size_t base = (payload_off >= 0x80u && payload_off + 0x94u <= data.size()) ? payload_off : 0x190u;
  const uint8_t* p = data.data() + base;
  const size_t p_len = data.size() - base;

  const float dur = read_bef32(p + 0x1cu);
  const uint16_t nbones = read_be16(p + 0x20u);
  const uint16_t nframes = read_be16(p + 0x22u);
  const uint32_t quat_off = read_be32(p + 0x24u);
  const uint32_t bone_off = read_be32(p + 0x2cu);
  if (nbones == 0u || nbones > 64u || nframes == 0u || nframes > 8192u) return false;
  if (size_t(bone_off) + size_t(nbones) * 0x34u > p_len) return false;
  if (size_t(quat_off) + 0x44u > p_len) return false;

  const uint8_t* q = p + quat_off;
  if (std::memcmp(q, "QUAT_BITSTREAM", 14) != 0) return false;

  const uint32_t scales_off = read_be32(q + 0x20u);
  const uint32_t defaults_off = read_be32(q + 0x24u);
  const uint32_t masks_off = read_be32(q + 0x28u);
  const uint32_t static_off = read_be32(q + 0x2cu);
  const uint32_t bitw_off = read_be32(q + 0x30u);
  const uint16_t static_sz = read_be16(q + 0x34u);
  const uint16_t bitw_sz = read_be16(q + 0x36u);
  const uint16_t frame_stride = read_be16(q + 0x38u);
  const uint16_t num_channels = read_be16(q + 0x3au);
  const uint8_t wide_mode = q[0x42u];
  if (num_channels != 9u) return false;
  if (size_t(scales_off) + 36u > p_len || size_t(defaults_off) + 36u > p_len) return false;

  float scales[9]{};
  float defaults[9]{};
  for (uint32_t i = 0; i < 9u; ++i) {
    scales[i] = read_bef32(p + scales_off + size_t(i) * 4u);
    defaults[i] = read_bef32(p + defaults_off + size_t(i) * 4u);
  }

  out.duration_sec = (dur > 0.01f && dur < 600.0f) ? dur : float(std::max<uint16_t>(1u, nframes - 1u)) / 30.0f;
  out.num_bones = nbones;
  out.num_frames = nframes;
  out.bones.resize(nbones);
  for (uint16_t b = 0; b < nbones; ++b) {
    const uint8_t* bp = p + bone_off + size_t(b) * 0x34u;
    out.bones[b].bind_local = {read_bef32(bp + 0u), read_bef32(bp + 4u), read_bef32(bp + 8u)};
    out.bones[b].bind_world = {read_bef32(bp + 12u), read_bef32(bp + 16u), read_bef32(bp + 20u)};
    out.bones[b].parent = int16_t(read_be16(bp + 0x28u));
  }

  // Reject empty bind/T-pose clips (e.g. Stand_Idle_01.anim.bin where static_off==0 || bitw_off==0)
  // so crowd builder selects a real animated clip instead of freezing spectators in T-pose.
  if (static_off == 0u || bitw_off == 0u) return false;
  const size_t stream_base = size_t(static_off) + size_t(static_sz) + size_t(bitw_sz);
  if (masks_off >= p_len || stream_base + size_t(nframes) * size_t(frame_stride) > p_len) return false;

  out.keys.resize(size_t(nframes) * size_t(nbones));
  for (uint16_t fi = 0; fi < nframes; ++fi) {
    FrameDecodeCtx ctx{};
    ctx.p = p;
    ctx.p_len = p_len;
    ctx.scales = scales;
    ctx.defaults = defaults;
    ctx.wide_mode = wide_mode;
    ctx.mask_pos = masks_off;
    ctx.stat_pos = static_off;
    ctx.bw_pos = bitw_off;
    ctx.bits.reset(p, p_len, stream_base + size_t(fi) * size_t(frame_stride));

    CrowdAnimPoseKey* dst_frame = out.keys.data() + size_t(fi) * size_t(nbones);
    for (uint16_t b = 0; b < nbones; ++b) {
      float vals[9]{};
      std::memcpy(vals, defaults, sizeof vals);
      if (ctx.mask_pos >= p_len) break;
      const uint8_t m0 = p[ctx.mask_pos++];
      ctx.decode_group(m0, 0u, vals);
      const uint8_t cont = m0 & 0x03u;
      if ((cont & 2u) != 0u && ctx.mask_pos < p_len) {
        ctx.decode_group(p[ctx.mask_pos++], 3u, vals);
      }
      if ((cont & 1u) != 0u && ctx.mask_pos < p_len) {
        ctx.decode_group(p[ctx.mask_pos++], 6u, vals);
      }

      float qx = vals[0], qy = vals[1], qz = vals[2];
      const float q2 = qx * qx + qy * qy + qz * qz;
      float qw = 0.0f;
      if (q2 < 1.0f) {
        qw = std::sqrt(1.0f - q2);
      } else if (q2 > 1e-12f) {
        const float inv = 1.0f / std::sqrt(q2);
        qx *= inv;
        qy *= inv;
        qz *= inv;
      } else {
        qw = 1.0f;
      }
      dst_frame[b].quat = {qx, qy, qz, qw};
      dst_frame[b].trans = {vals[3], vals[4], vals[5]};
    }
  }
  return true;
}

bool evaluate_spectator_clip_fk(const CrowdAnimTrackData& track, float time_sec, float min_y,
                                SpectatorSkinBone* out_bones, size_t max_bones) {
  if (!track.valid() || !out_bones || track.num_bones > max_bones) return false;
  const uint16_t nb = track.num_bones;
  const uint16_t nf = track.num_frames;

  uint16_t f0 = 0u;
  uint16_t f1 = 0u;
  float alpha = 0.0f;
  if (nf > 1u && track.duration_sec > 1e-4f) {
    float t = std::fmod(time_sec, track.duration_sec);
    if (t < 0.0f) t += track.duration_sec;
    const float f = (t / track.duration_sec) * float(nf - 1u);
    const int i0 = std::clamp(int(std::floor(f)), 0, int(nf) - 1);
    f0 = uint16_t(i0);
    f1 = uint16_t((i0 + 1) % int(nf));
    alpha = std::clamp(f - float(i0), 0.0f, 1.0f);
  }

  const CrowdAnimPoseKey* k0 = track.keys.data() + size_t(f0) * nb;
  const CrowdAnimPoseKey* k1 = track.keys.data() + size_t(f1) * nb;
  std::array<std::array<float, 4>, 64> world_rot{};
  std::array<std::array<float, 3>, 64> world_pos{};

  for (uint16_t b = 0; b < nb; ++b) {
    const auto q = (f0 == f1) ? k0[b].quat : quat_nlerp(k0[b].quat, k1[b].quat, alpha);
    const std::array<float, 3> tr = {
        k0[b].trans[0] + (k1[b].trans[0] - k0[b].trans[0]) * alpha,
        k0[b].trans[1] + (k1[b].trans[1] - k0[b].trans[1]) * alpha,
        k0[b].trans[2] + (k1[b].trans[2] - k0[b].trans[2]) * alpha,
    };
    const auto& bd = track.bones[b];
    const int16_t par = bd.parent;
    if (par < 0 || uint16_t(par) >= b) {
      world_rot[b] = q;
      world_pos[b] = {bd.bind_local[0] + tr[0], bd.bind_local[1] - min_y + tr[1], bd.bind_local[2] + tr[2]};
    } else {
      const std::array<float, 3> lp{bd.bind_local[0] + tr[0], bd.bind_local[1] + tr[1], bd.bind_local[2] + tr[2]};
      const auto rp = quat_rotate(world_rot[size_t(par)], lp);
      world_rot[b] = quat_mul(world_rot[size_t(par)], q);
      world_pos[b] = {world_pos[size_t(par)][0] + rp[0], world_pos[size_t(par)][1] + rp[1],
                      world_pos[size_t(par)][2] + rp[2]};
    }

    float (&rm)[3][3] = out_bones[b].r;
    quat_to_mat3(world_rot[b], rm);
    const float bx = bd.bind_world[0];
    const float by = bd.bind_world[1] - min_y;
    const float bz = bd.bind_world[2];
    const float rbx = rm[0][0] * bx + rm[0][1] * by + rm[0][2] * bz;
    const float rby = rm[1][0] * bx + rm[1][1] * by + rm[1][2] * bz;
    const float rbz = rm[2][0] * bx + rm[2][1] * by + rm[2][2] * bz;
    out_bones[b].t[0] = world_pos[b][0] - rbx;
    out_bones[b].t[1] = world_pos[b][1] - rby;
    out_bones[b].t[2] = world_pos[b][2] - rbz;
  }
  return true;
}

bool decode_dds_dxt5_rgba(std::span<const uint8_t> data, uint32_t& out_w, uint32_t& out_h,
                          std::vector<uint8_t>& out_rgba) {
  out_w = out_h = 0;
  out_rgba.clear();
  if (data.size() < 128u || std::memcmp(data.data(), "DDS ", 4) != 0) return false;
  const uint32_t h = read_le32(data.data() + 12u);
  const uint32_t w = read_le32(data.data() + 16u);
  if (w == 0u || h == 0u || w > 2048u || h > 2048u) return false;
  if (std::memcmp(data.data() + 84u, "DXT5", 4) != 0) return false;
  const uint32_t bw = (w + 3u) / 4u;
  const uint32_t bh = (h + 3u) / 4u;
  if (128u + size_t(bw) * size_t(bh) * 16u > data.size()) return false;

  out_w = w;
  out_h = h;
  out_rgba.assign(size_t(w) * size_t(h) * 4u, 0u);
  const uint8_t* src = data.data() + 128u;
  for (uint32_t by = 0; by < bh; ++by) {
    for (uint32_t bx = 0; bx < bw; ++bx) {
      decode_bc3_block(src, out_rgba.data(), bx * 4u, by * 4u, w, h);
      src += 16u;
    }
  }
  return true;
}

CrowdSpriteUv select_spectator_sprite_uv(uint32_t model_index, bool is_sitting, float rel_azimuth_rad) {
  const uint32_t m = model_index % 20u;
  const float abs_az = std::fabs(rel_azimuth_rad);
  uint32_t subcell = 1u;
  bool flip_u = false;
  if (!is_sitting) {
    if (abs_az < kPi * 0.25f) {
      subcell = 1u;  // Standing Front (0 deg)
    } else if (abs_az > kPi * 0.75f) {
      subcell = 0u;  // Standing Back (180 deg)
    } else {
      subcell = 2u;  // Standing Side (90 deg)
      flip_u = (rel_azimuth_rad < 0.0f);
    }
  } else {
    if (abs_az > kPi * 0.75f) {
      subcell = 3u;  // Sitting Back (180 deg)
    } else {
      const int step = std::clamp(int(std::lround(abs_az / (kPi * 0.125f))), 0, 4);
      subcell = 4u + uint32_t(step);  // 4=Front, 5=22.5, 6=45, 7=67.5, 8=90
      flip_u = (step > 0 && rel_azimuth_rad < 0.0f);
    }
  }
  const uint32_t cell = m * 9u + subcell;
  const uint32_t col = cell % 32u;
  const uint32_t row = cell / 32u;
  constexpr float kInvCols = 1.0f / 32.0f;
  constexpr float kInvRows = 1.0f / 6.0f;
  constexpr float kPadU = 0.5f / 2048.0f;
  constexpr float kPadV = 0.5f / 768.0f;
  CrowdSpriteUv uv{};
  uv.u0 = float(col) * kInvCols + kPadU;
  uv.u1 = float(col + 1u) * kInvCols - kPadU;
  if (flip_u) std::swap(uv.u0, uv.u1);
  uv.v0 = float(row) * kInvRows + kPadV;
  uv.v1 = float(row + 1u) * kInvRows - kPadV;
  return uv;
}

}  // namespace world
