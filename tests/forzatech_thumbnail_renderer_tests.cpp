// Pure unit tests and negative controls for native car-thumbnail math & world manifest mapping.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

#include "forzatech_content_mount.h"
#include "forzatech_thumbnail_renderer.h"

using namespace shift::forzatech_render;

namespace {

bool near_f(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}

uint16_t f32_to_f16(float v) {
  uint32_t bits = 0u;
  std::memcpy(&bits, &v, sizeof(bits));
  const uint32_t sign = (bits >> 16u) & 0x8000u;
  const int32_t exp = int32_t((bits >> 23u) & 0xFFu) - 127 + 15;
  const uint32_t mant = bits & 0x007FFFFFu;
  if (exp <= 0) return uint16_t(sign);
  if (exp >= 31) return uint16_t(sign | 0x7BFFu);
  return uint16_t(sign | (uint32_t(exp) << 10u) | (mant >> 13u));
}

uint32_t pack_b10g11r11(float r, float g, float b) {
  auto enc = [](float v, uint32_t mant_bits) -> uint32_t {
    if (v <= 0.0f) return 0u;
    uint32_t bits = 0u;
    std::memcpy(&bits, &v, sizeof(bits));
    const int32_t exp = int32_t((bits >> 23u) & 0xFFu) - 127 + 15;
    if (exp <= 0) return 0u;
    if (exp >= 31) return (31u << mant_bits);
    const uint32_t mant = (bits & 0x007FFFFFu) >> (23u - mant_bits);
    return (uint32_t(exp) << mant_bits) | mant;
  };
  return enc(r, 6u) | (enc(g, 6u) << 11u) | (enc(b, 5u) << 22u);
}

void project_point(const float vp[16], const float p[3], float out_ndc[3]) {
  const float x = vp[0] * p[0] + vp[4] * p[1] + vp[8] * p[2] + vp[12];
  const float y = vp[1] * p[0] + vp[5] * p[1] + vp[9] * p[2] + vp[13];
  const float z = vp[2] * p[0] + vp[6] * p[1] + vp[10] * p[2] + vp[14];
  const float w = vp[3] * p[0] + vp[7] * p[1] + vp[11] * p[2] + vp[15];
  assert(w > 0.0f);
  out_ndc[0] = x / w;
  out_ndc[1] = y / w;
  out_ndc[2] = z / w;
}

void test_world_manifest_mapping() {
  bool sr_big = false;
  const auto m_big = select_world_manifest("fh1", "uithumbig", sr_big);
  assert(sr_big);
  assert(m_big.is_showroom);
  assert(m_big.world_name == "uithumbig");
  assert(m_big.cubemap_vpath == "media/tracks/uithumbig/staticcarcubemap.xpr");

  bool sr_small = false;
  const auto m_small = select_world_manifest("fh1", "UIThumbnail", sr_small);
  assert(sr_small);
  assert(m_small.is_showroom);
  assert(m_small.world_name == "uithumbnail");
  assert(m_small.cubemap_vpath == "media/tracks/uithumbnail/staticcarcubemap.xpr");
}

void test_camera_vp_and_handedness() {
  ShiftCarThumbnailDesc d303{};
  d303.struct_size = sizeof(d303);
  d303.track_id = 303u;
  d303.width = 608u;
  d303.height = 288u;
  ThumbnailCameraSpec c303{};
  assert(build_thumbnail_camera_vp(d303, true, c303));
  assert(near_f(c303.eye[0], -3.895325f) && near_f(c303.eye[2], 4.743706f));
  assert(near_f(c303.fov_deg, 28.666201f));
  // LH car nose (+Z) projects LEFT of tail (-Z) from UIThumBig camera.
  float nose[3]{0.0f, 0.5f, 2.0f}, tail[3]{0.0f, 0.5f, -2.0f};
  float n_ndc[3]{}, t_ndc[3]{};
  project_point(c303.view_proj, nose, n_ndc);
  project_point(c303.view_proj, tail, t_ndc);
  assert(n_ndc[0] < t_ndc[0]);

  ShiftCarThumbnailDesc d302{};
  d302.struct_size = sizeof(d302);
  d302.track_id = 302u;
  d302.width = 288u;
  d302.height = 160u;
  ThumbnailCameraSpec c302{};
  assert(build_thumbnail_camera_vp(d302, true, c302));
  assert(near_f(c302.eye[0], 8.422455f) && near_f(c302.eye[2], 5.626522f));
  assert(near_f(c302.fov_deg, 16.383614f));
  // LH car nose (+Z) projects RIGHT of tail (-Z) from UIThumbnail camera (90° CCW puts nose UP).
  project_point(c302.view_proj, nose, n_ndc);
  project_point(c302.view_proj, tail, t_ndc);
  assert(n_ndc[0] > t_ndc[0]);

  // Explicit guest view matrix path + degenerate matrix negative control.
  d303.has_view_mat = 1u;
  const float good_view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 5, 1};
  std::memcpy(d303.view_mat_guest, good_view, sizeof(good_view));
  assert(build_thumbnail_camera_vp(d303, true, c303));
  assert(near_f(c303.eye[1], 1.0f) && near_f(c303.eye[2], -5.0f));

  std::memset(d303.view_mat_guest, 0, sizeof(d303.view_mat_guest));
  assert(!build_thumbnail_camera_vp(d303, true, c303));

  // FH2 retail media/thumbnailcamsettings.xml fallback defaults (302/10302 & 303/10303).
  ShiftCarThumbnailDesc fh2_303{};
  fh2_303.struct_size = sizeof(fh2_303);
  fh2_303.track_id = 303u;
  fh2_303.width = 608u;
  fh2_303.height = 288u;
  ThumbnailCameraSpec c_fh2_303{};
  assert(build_thumbnail_camera_vp(fh2_303, true, c_fh2_303, SHIFT_TITLE_FH2));
  assert(near_f(c_fh2_303.eye[0], 3.461639f) && near_f(c_fh2_303.eye[1], 0.747780f) &&
         near_f(c_fh2_303.eye[2], 5.878082f));
  assert(near_f(c_fh2_303.fov_deg, 20.0f));
  // FH2 303 camera sits on +X side (opposite FH1 -X): car nose (+Z) projects RIGHT of tail (-Z).
  project_point(c_fh2_303.view_proj, nose, n_ndc);
  project_point(c_fh2_303.view_proj, tail, t_ndc);
  assert(n_ndc[0] > t_ndc[0]);

  ShiftCarThumbnailDesc fh2_302{};
  fh2_302.struct_size = sizeof(fh2_302);
  fh2_302.track_id = 10302u;
  fh2_302.width = 288u;
  fh2_302.height = 160u;
  ThumbnailCameraSpec c_fh2_302{};
  assert(build_thumbnail_camera_vp(fh2_302, true, c_fh2_302, SHIFT_TITLE_FH2));
  assert(near_f(c_fh2_302.eye[0], 11.101906f) && near_f(c_fh2_302.eye[1], 1.077774f) &&
         near_f(c_fh2_302.eye[2], 1.148407f));
  assert(near_f(c_fh2_302.fov_deg, 17.5f));
  project_point(c_fh2_302.view_proj, nose, n_ndc);
  project_point(c_fh2_302.view_proj, tail, t_ndc);
  assert(n_ndc[0] > t_ndc[0]);
}

void test_downsample_rgba16f_b10g11r11_and_negative_control() {
  constexpr uint32_t kVkRgba16f = 97u;
  constexpr uint32_t kVkB10g11r11 = 122u;
  // Identity inv_vp looking straight down y = 0 at NDC (0,0) -> (0,0,0).
  const float inv_vp[16] = {
      2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 1.0f,
  };
  const float bmin[3]{-0.9f, 0.0f, -2.1f};
  const float bmax[3]{0.9f, 1.3f, 2.1f};
  ThumbnailTonemapParams tm{};
  tm.reverse_z = true;

  // 4x2 output -> 8x4 source. Pixels: (0,0)=body, (1,0)=glass-only, (2,0)=shadow(center), (3,0)=bg(corner).
  const uint32_t out_w = 4u, out_h = 2u;
  std::vector<uint16_t> hdr16(8u * 4u * 4u, 0u);
  std::vector<uint32_t> hdr11(8u * 4u, 0u);
  std::vector<float> depth(8u * 4u, 0.0f);
  for (uint32_t sy = 0u; sy < 2u; ++sy) {
    for (uint32_t sx = 0u; sx < 2u; ++sx) {
      const size_t idx = size_t(sy) * 8u + size_t(sx);
      depth[idx] = 0.5f;  // Car body hit.
      hdr16[idx * 4u + 0u] = f32_to_f16(0.2f);
      hdr16[idx * 4u + 1u] = f32_to_f16(0.5f);
      hdr16[idx * 4u + 2u] = f32_to_f16(1.2f);
      hdr11[idx] = pack_b10g11r11(0.2f, 0.5f, 1.2f);
    }
    for (uint32_t sx = 2u; sx < 4u; ++sx) {
      const size_t idx = size_t(sy) * 8u + size_t(sx);
      depth[idx] = 0.0f;  // Glass-only over background.
      hdr16[idx * 4u + 0u] = f32_to_f16(0.3f);
      hdr16[idx * 4u + 1u] = f32_to_f16(0.3f);
      hdr16[idx * 4u + 2u] = f32_to_f16(0.3f);
      hdr11[idx] = pack_b10g11r11(0.3f, 0.3f, 0.3f);
    }
  }
  uint8_t out16[4u * 2u * 4u]{};
  downsample_thumbnail_2x_with_alpha(out_w, out_h, kVkRgba16f, reinterpret_cast<const uint8_t*>(hdr16.data()),
                                     depth.data(), inv_vp, bmin, bmax, tm, out16);
  assert(out16[3] == 255u && out16[2] > out16[0]);  // Opaque blue body.
  assert(out16[7] > 100u && out16[7] < 240u);       // Semi-transparent glass.

  uint8_t out11[4u * 2u * 4u]{};
  downsample_thumbnail_2x_with_alpha(out_w, out_h, kVkB10g11r11, reinterpret_cast<const uint8_t*>(hdr11.data()),
                                     depth.data(), inv_vp, bmin, bmax, tm, out11);
  assert(out11[3] == 255u && out11[2] > out11[0]);  // B10G11R11 body matches.
  assert(out11[7] > 100u && out11[7] < 240u);       // B10G11R11 glass matches.

  // Under-car shadow check using a simple camera-to-ground inv_vp mapping NDC (0,0) -> (0,0,0).
  const float shadow_inv_vp[16] = {
      1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f,
  };
  std::fill(hdr16.begin(), hdr16.end(), uint16_t(0u));
  std::fill(depth.begin(), depth.end(), 0.0f);
  // 2x2 output -> 4x4 source, negative control: zero geometry, only background + shadow check.
  uint8_t out_empty[4u * 4u]{};
  const float far_bmin[3]{50.0f, 0.0f, 50.0f};
  const float far_bmax[3]{52.0f, 1.3f, 54.0f};
  downsample_thumbnail_2x_with_alpha(2u, 2u, kVkRgba16f, reinterpret_cast<const uint8_t*>(hdr16.data()), depth.data(),
                                     shadow_inv_vp, far_bmin, far_bmax, tm, out_empty);
  for (size_t i = 0; i < sizeof(out_empty); ++i) assert(out_empty[i] == 0u);

  downsample_thumbnail_2x_with_alpha(2u, 2u, kVkRgba16f, reinterpret_cast<const uint8_t*>(hdr16.data()), depth.data(),
                                     shadow_inv_vp, bmin, bmax, tm, out_empty);
  assert(out_empty[3] > 0u && out_empty[0] == 0u && out_empty[1] == 0u && out_empty[2] == 0u);

  // Footprint negative control: a point >= 0.15 m outside bmax must have alpha 0,
  // while interior center has alpha > 0.
  const float footprint_inv_vp[16] = {
      1.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f,
  };
  const float tight_bmin[3]{-0.60f, 0.0f, -2.1f};
  const float tight_bmax[3]{0.60f, 1.3f, 2.1f};
  uint8_t out_fp[4u * 2u * 4u]{};
  downsample_thumbnail_2x_with_alpha(4u, 2u, kVkRgba16f, reinterpret_cast<const uint8_t*>(hdr16.data()), depth.data(),
                                     footprint_inv_vp, tight_bmin, tight_bmax, tm, out_fp);
  // Output pixel (1,0) is well inside [-0.60, 0.60]; pixel (3,0) samples x >= 0.75 (0.15 m outside bmax[0]).
  assert(out_fp[1u * 4u + 3u] > 0u);
  assert(out_fp[3u * 4u + 3u] == 0u);
}

}  // namespace

int main() {
  test_world_manifest_mapping();
  test_camera_vp_and_handedness();
  test_downsample_rgba16f_b10g11r11_and_negative_control();
  std::cout << "forzatech_thumbnail_renderer_tests: ALL PASS\n";
  return 0;
}
