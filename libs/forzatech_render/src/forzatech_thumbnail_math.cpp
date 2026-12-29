// Pure math for native car thumbnails (UIThumBig 303 / UIThumbnail 302).
#include "forzatech_thumbnail_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace shift::forzatech_render {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kVkFmtRgba8Unorm = 37u;
constexpr uint32_t kVkFmtBgra8Unorm = 44u;
constexpr uint32_t kVkFmtBgra8Srgb = 50u;
constexpr uint32_t kVkFmtA2b10g10r10Unorm = 64u;
constexpr uint32_t kVkFmtRgba16Sfloat = 97u;
constexpr uint32_t kVkFmtB10g11r11Ufloat = 122u;

struct RetailThumbCam {
  float pos[3];
  float face[3];
  float fov_deg;
  float roll_deg;
};

// Exact retail FH1 media/ThumbnailCamSettings.xml defaults (ordinal="-1").
constexpr RetailThumbCam kThumbCam303 = {
    {-3.895325f, 0.778423f, 4.743706f}, {0.661972f, 0.051638f, -0.747748f}, 28.666201f, -0.580674f};
constexpr RetailThumbCam kThumbCam302 = {
    {8.422455f, 1.271755f, 5.626522f}, {-0.835921f, -0.035124f, -0.547725f}, 16.383614f, -0.217202f};

// Exact retail FH2 media/thumbnailcamsettings.xml defaults (ordinal="-1").
constexpr RetailThumbCam kFh2ThumbCam303 = {
    {3.461639f, 0.747780f, 5.878082f}, {-0.539021f, 0.0f, -0.842292f}, 20.000000f, 0.0f};
constexpr RetailThumbCam kFh2ThumbCam302 = {
    {11.101906f, 1.077774f, 1.148407f}, {-0.995442f, 0.0f, -0.095370f}, 17.500000f, 0.0f};

const RetailThumbCam& select_default_thumb_cam(uint32_t track_id, ShiftTitleId title_id) {
  const bool is_small = (track_id == 302u || track_id == 10302u);
  if (title_id == SHIFT_TITLE_FH2) {
    return is_small ? kFh2ThumbCam302 : kFh2ThumbCam303;
  }
  return is_small ? kThumbCam302 : kThumbCam303;
}

bool is_finite_vec3(const float v[3]) {
  return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

bool is_valid_basis3(float x, float y, float z) {
  const float len2 = x * x + y * y + z * z;
  return std::isfinite(len2) && len2 > 0.25f && len2 < 2.25f;
}

void cross3(const float a[3], const float b[3], float out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

float dot3(const float a[3], const float b[3]) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

bool normalize3(float v[3]) {
  const float len = std::sqrt(dot3(v, v));
  if (!std::isfinite(len) || len < 1e-6f) return false;
  const float inv = 1.0f / len;
  v[0] *= inv;
  v[1] *= inv;
  v[2] *= inv;
  return true;
}

void mat4_mul_cm(const float a[16], const float b[16], float out[16]) {
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      out[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1] + a[2 * 4 + r] * b[c * 4 + 2] +
                       a[3 * 4 + r] * b[c * 4 + 3];
    }
  }
}

float half_bits_to_float(uint16_t h) {
  const uint32_t sign = uint32_t(h & 0x8000u) << 16u;
  const uint32_t exp = (h >> 10u) & 0x1Fu;
  uint32_t mant = h & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) return 0.0f;
    int32_t e = -14;
    while ((mant & 0x0400u) == 0u) {
      mant <<= 1u;
      --e;
    }
    mant &= 0x03FFu;
    bits = sign | (uint32_t(e + 127) << 23u) | (mant << 13u);
  } else if (exp == 31u) {
    return 0.0f;
  } else {
    bits = sign | ((exp + 112u) << 23u) | (mant << 13u);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

float ufloat_to_float(uint32_t bits, uint32_t mant_bits) {
  const uint32_t exp = (bits >> mant_bits) & 0x1Fu;
  const uint32_t mant = bits & ((1u << mant_bits) - 1u);
  if (exp == 31u) return 0.0f;
  if (exp == 0u) return std::ldexp(float(mant), -14 - int(mant_bits));
  return std::ldexp(1.0f + std::ldexp(float(mant), -int(mant_bits)), int(exp) - 15);
}

void decode_pixel_rgb(uint32_t vk_format, const uint8_t* bytes, size_t idx, float out_rgb[3], bool& out_already_sdr) {
  out_already_sdr = false;
  if (vk_format == kVkFmtRgba16Sfloat) {
    uint16_t h[4]{};
    std::memcpy(h, bytes + idx * 8u, sizeof(h));
    for (int c = 0; c < 3; ++c) {
      const float v = half_bits_to_float(h[c]);
      out_rgb[c] = (std::isfinite(v) && v > 0.0f) ? v : 0.0f;
    }
    return;
  }
  if (vk_format == kVkFmtB10g11r11Ufloat) {
    uint32_t packed = 0u;
    std::memcpy(&packed, bytes + idx * 4u, sizeof(packed));
    out_rgb[0] = ufloat_to_float(packed & 0x7FFu, 6u);
    out_rgb[1] = ufloat_to_float((packed >> 11u) & 0x7FFu, 6u);
    out_rgb[2] = ufloat_to_float((packed >> 22u) & 0x3FFu, 5u);
    return;
  }
  out_already_sdr = true;
  if (vk_format == kVkFmtA2b10g10r10Unorm) {
    uint32_t packed = 0u;
    std::memcpy(&packed, bytes + idx * 4u, sizeof(packed));
    out_rgb[0] = float(packed & 0x3FFu) / 1023.0f;
    out_rgb[1] = float((packed >> 10u) & 0x3FFu) / 1023.0f;
    out_rgb[2] = float((packed >> 20u) & 0x3FFu) / 1023.0f;
    return;
  }
  const uint8_t* p = bytes + idx * 4u;
  if (vk_format == kVkFmtBgra8Unorm || vk_format == kVkFmtBgra8Srgb) {
    out_rgb[0] = float(p[2]) / 255.0f;
    out_rgb[1] = float(p[1]) / 255.0f;
    out_rgb[2] = float(p[0]) / 255.0f;
  } else {
    (void)kVkFmtRgba8Unorm;
    out_rgb[0] = float(p[0]) / 255.0f;
    out_rgb[1] = float(p[1]) / 255.0f;
    out_rgb[2] = float(p[2]) / 255.0f;
  }
}

float hable_scalar(float x, const float p[6]) {
  const float a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], f = p[5];
  if (std::fabs(f) < 1e-6f) return x;
  return ((x * (a * x + c * b) + d * e) / (x * (a * x + b) + d * f)) - (e / f);
}

float sample_ground_shadow_alpha(float ndc_x, float ndc_y, const float inv_vp[16], const float bmin[3],
                                 const float bmax[3], bool reverse_z) {
  auto unproject = [&](float z_ndc, float out[3]) -> bool {
    const float w = inv_vp[3] * ndc_x + inv_vp[7] * ndc_y + inv_vp[11] * z_ndc + inv_vp[15];
    if (!std::isfinite(w) || std::fabs(w) < 1e-6f) return false;
    const float inv_w = 1.0f / w;
    out[0] = (inv_vp[0] * ndc_x + inv_vp[4] * ndc_y + inv_vp[8] * z_ndc + inv_vp[12]) * inv_w;
    out[1] = (inv_vp[1] * ndc_x + inv_vp[5] * ndc_y + inv_vp[9] * z_ndc + inv_vp[13]) * inv_w;
    out[2] = (inv_vp[2] * ndc_x + inv_vp[6] * ndc_y + inv_vp[10] * z_ndc + inv_vp[14]) * inv_w;
    return is_finite_vec3(out);
  };
  float p0[3]{}, p1[3]{};
  if (!unproject(reverse_z ? 1.0f : 0.0f, p0) || !unproject(reverse_z ? 0.0f : 1.0f, p1)) return 0.0f;
  const float dy = p1[1] - p0[1];
  if (std::fabs(dy) < 1e-5f) return 0.0f;
  const float ground_y = std::isfinite(bmin[1]) ? bmin[1] : 0.0f;
  const float t_hit = (ground_y - p0[1]) / dy;
  if (!std::isfinite(t_hit) || t_hit <= 0.0f) return 0.0f;
  const float hx = p0[0] + (p1[0] - p0[0]) * t_hit;
  const float hz = p0[2] + (p1[2] - p0[2]) * t_hit;
  const float cx = 0.5f * (bmin[0] + bmax[0]);
  const float cz = 0.5f * (bmin[2] + bmax[2]);
  const float ex = std::max(0.55f, 0.5f * (bmax[0] - bmin[0]));
  const float ez = std::max(1.20f, 0.5f * (bmax[2] - bmin[2]));
  const float kCornerR = std::min(0.65f, std::min(ex, ez));
  constexpr float kPenumbra = 0.42f;
  const float qx = std::fabs(hx - cx) - std::max(0.0f, ex - kCornerR);
  const float qz = std::fabs(hz - cz) - std::max(0.0f, ez - kCornerR);
  const float ox = std::max(qx, 0.0f);
  const float oz = std::max(qz, 0.0f);
  const float sd = std::sqrt(ox * ox + oz * oz) + std::min(std::max(qx, qz), 0.0f) - kCornerR;
  const float u = std::clamp(-sd / kPenumbra, 0.0f, 1.0f);
  return u * u * (3.0f - 2.0f * u) * 0.82f;
}

void build_proj_and_vp(const float view[16], float fov_deg, float aspect, float zn, float zf, bool reverse_z,
                       float out_vp[16]) {
  const float f = float(1.0 / std::tan(double(fov_deg) * (kPi / 360.0)));
  float proj[16]{};
  proj[0] = f / aspect;
  proj[5] = -f;
  proj[11] = -1.0f;
  if (reverse_z) {
    proj[10] = zn / (zf - zn);
    proj[14] = (zf * zn) / (zf - zn);
  } else {
    proj[10] = -zf / (zf - zn);
    proj[14] = -(zf * zn) / (zf - zn);
  }
  mat4_mul_cm(proj, view, out_vp);
}

}  // namespace

bool build_thumbnail_camera_vp(const ShiftCarThumbnailDesc& desc, bool reverse_z, ThumbnailCameraSpec& out,
                               ShiftTitleId title_id) {
  out = {};
  if (desc.width == 0u || desc.height == 0u) return false;
  const float aspect = float(desc.width) / float(desc.height);
  if (!(aspect > 0.1f && aspect < 16.0f)) return false;

  const RetailThumbCam& def = select_default_thumb_cam(desc.track_id, title_id);
  const float zn = (desc.near_z > 0.001f && desc.near_z < 50.0f) ? desc.near_z : 0.1f;
  const float zf = (desc.far_z > zn + 1.0f && desc.far_z <= 100000.0f) ? desc.far_z : 20000.0f;
  const float fov_deg = (desc.fov_deg > 1.0f && desc.fov_deg < 170.0f) ? desc.fov_deg : def.fov_deg;
  float view[16]{};

  if (desc.has_view_mat != 0u) {
    const float* m = desc.view_mat_guest;
    for (int i = 0; i < 16; ++i) {
      if (!std::isfinite(m[i])) return false;
    }
    const float rx = m[0], ry = m[4], rz = m[8], rt = m[12];
    const float ux = m[1], uy = m[5], uz = m[9], ut = m[13];
    const float fx = m[2], fy = m[6], fz = m[10], ft = m[14];
    if (!is_valid_basis3(rx, ry, rz) || !is_valid_basis3(ux, uy, uz) || !is_valid_basis3(fx, fy, fz)) return false;
    out.eye[0] = -(rt * rx + ut * ux + ft * fx);
    out.eye[1] = -(rt * ry + ut * uy + ft * fy);
    out.eye[2] = -(rt * rz + ut * uz + ft * fz);
    view[0] = rx, view[4] = ry, view[8] = rz, view[12] = rt;
    view[1] = ux, view[5] = uy, view[9] = uz, view[13] = ut;
    view[2] = -fx, view[6] = -fy, view[10] = -fz, view[14] = -ft;
    view[15] = 1.0f;
  } else {
    float fwd[3]{def.face[0], def.face[1], def.face[2]};
    if (!normalize3(fwd)) return false;
    float up0[3]{0.0f, 1.0f, 0.0f};
    float right0[3]{};
    cross3(up0, fwd, right0);
    if (!normalize3(right0)) return false;
    float up1[3]{};
    cross3(fwd, right0, up1);
    const float roll = float(double(def.roll_deg) * (kPi / 180.0));
    const float cr = std::cos(roll), sr = std::sin(roll);
    const float right[3]{cr * right0[0] + sr * up1[0], cr * right0[1] + sr * up1[1], cr * right0[2] + sr * up1[2]};
    const float up[3]{-sr * right0[0] + cr * up1[0], -sr * right0[1] + cr * up1[1], -sr * right0[2] + cr * up1[2]};
    std::memcpy(out.eye, def.pos, sizeof(out.eye));
    view[0] = right[0], view[4] = right[1], view[8] = right[2], view[12] = -dot3(out.eye, right);
    view[1] = up[0], view[5] = up[1], view[9] = up[2], view[13] = -dot3(out.eye, up);
    view[2] = -fwd[0], view[6] = -fwd[1], view[10] = -fwd[2], view[14] = dot3(out.eye, fwd);
    view[15] = 1.0f;
  }

  out.near_z = zn;
  out.far_z = zf;
  out.fov_deg = fov_deg;
  build_proj_and_vp(view, fov_deg, aspect, zn, zf, reverse_z, out.view_proj);
  return true;
}

void downsample_thumbnail_2x_with_alpha(uint32_t out_w, uint32_t out_h, uint32_t color_vk_format,
                                        const uint8_t* color_bytes_2x, const float* depth_2x, const float inv_vp[16],
                                        const float car_bmin[3], const float car_bmax[3],
                                        const ThumbnailTonemapParams& tonemap, uint8_t* out_rgba) {
  if (!color_bytes_2x || !depth_2x || !inv_vp || !out_rgba || out_w == 0u || out_h == 0u) return;
  const uint32_t src_w = out_w * 2u;
  const uint32_t src_h = out_h * 2u;
  const float white_tm = std::max(hable_scalar(tonemap.white_point, tonemap.hable), 1e-4f);
  for (uint32_t y = 0u; y < out_h; ++y) {
    for (uint32_t x = 0u; x < out_w; ++x) {
      float acc_r = 0.0f, acc_g = 0.0f, acc_b = 0.0f, acc_a = 0.0f;
      bool already_sdr = false;
      for (uint32_t dy = 0u; dy < 2u; ++dy) {
        for (uint32_t dx = 0u; dx < 2u; ++dx) {
          const uint32_t sx = x * 2u + dx;
          const uint32_t sy = y * 2u + dy;
          const size_t si = size_t(sy) * size_t(src_w) + size_t(sx);
          float rgb[3]{};
          decode_pixel_rgb(color_vk_format, color_bytes_2x, si, rgb, already_sdr);
          const float d = depth_2x[si];
          const bool is_body = tonemap.reverse_z ? (d > 1e-6f) : (d < 1.0f - 1e-6f);
          const float max_c = std::max({rgb[0], rgb[1], rgb[2]});
          if (is_body) {
            acc_r += rgb[0], acc_g += rgb[1], acc_b += rgb[2], acc_a += 1.0f;
          } else if (max_c > 1e-4f) {
            acc_r += rgb[0], acc_g += rgb[1], acc_b += rgb[2];
            acc_a += std::clamp(0.45f + 0.55f * std::min(max_c, 1.0f), 0.45f, 0.85f);
          } else {
            const float ndc_x = ((float(sx) + 0.5f) / float(src_w)) * 2.0f - 1.0f;
            const float ndc_y = ((float(sy) + 0.5f) / float(src_h)) * 2.0f - 1.0f;
            acc_a += sample_ground_shadow_alpha(ndc_x, ndc_y, inv_vp, car_bmin, car_bmax, tonemap.reverse_z);
          }
        }
      }
      uint8_t* dst = out_rgba + (size_t(y) * size_t(out_w) + size_t(x)) * 4u;
      const float avg_a = acc_a * 0.25f;
      if (avg_a <= 1e-4f) {
        dst[0] = dst[1] = dst[2] = dst[3] = 0u;
        continue;
      }
      const float inv_a = 1.0f / std::max(acc_a, 1e-4f);
      for (int c = 0; c < 3; ++c) {
        const float ch = std::max((c == 0 ? acc_r : (c == 1 ? acc_g : acc_b)) * inv_a, 0.0f);
        float out_v = ch;
        if (!already_sdr) {
          const float tm = hable_scalar(ch * tonemap.exposure_mul, tonemap.hable) / white_tm;
          out_v = std::sqrt(std::clamp(tm, 0.0f, 1.0f));
        }
        dst[c] = uint8_t(std::lround(std::clamp(out_v, 0.0f, 1.0f) * 255.0f));
      }
      dst[3] = uint8_t(std::lround(std::clamp(avg_a, 0.0f, 1.0f) * 255.0f));
    }
  }
}

}  // namespace shift::forzatech_render
