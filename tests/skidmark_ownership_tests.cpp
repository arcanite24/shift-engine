// P5 structural + grounding verification tests for guest-authoritative skidmarks,
// zero floating/double-lift geometry, 4-column treadmark.xds UV mapping,
// rewind/reset clearing, stretched-quad rejection, and mandatory negative controls.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "fh1data/xds.h"
#include "forzatech_skid_reconcile.h"
#include "world/vfx.h"

namespace {

using shift::forzatech_render::reconcile_guest_skidmarks;
using shift::forzatech_render::SkidReconcileDiag;

int g_fails = 0;

void fail_msg(const char* name, const std::string& detail) {
  std::fprintf(stderr, "FAIL [%s]: %s\n", name, detail.c_str());
  ++g_fails;
}

ShiftSkidQuadState make_quad(float x0, float z0, float x1, float z1, float y, float u_lo, float u_hi, uint32_t argb) {
  ShiftSkidQuadState q{};
  const float hw = 0.14f;
  // Matches TU4 D3DPT_QUADLIST corner order: [new_R, new_L, prev_L, prev_R].
  q.v[0] = {{x1 + hw, y, z1}, u_hi, 1.0f, argb};
  q.v[1] = {{x1 - hw, y, z1}, u_lo, 1.0f, argb};
  q.v[2] = {{x0 - hw, y, z0}, u_lo, 0.0f, argb};
  q.v[3] = {{x0 + hw, y, z0}, u_hi, 0.0f, argb};
  return q;
}

bool verify_skids_grounded(const std::vector<world::SkidVertex>& tris, float road_y, float max_lift_m,
                           std::string& out_err) {
  for (size_t i = 0; i < tris.size(); ++i) {
    const float dy = tris[i].pos[1] - road_y;
    if (dy > max_lift_m || dy < -0.05f) {
      out_err = "floating/sunken skid vertex #" + std::to_string(i) + " dy=" + std::to_string(dy) +
                " m (road_y=" + std::to_string(road_y) + ")";
      return false;
    }
  }
  return true;
}

bool verify_no_stretched_skids(const std::vector<world::SkidVertex>& tris, float max_edge_m, std::string& out_err) {
  for (size_t i = 0; i + 2 < tris.size(); i += 3) {
    for (int e = 0; e < 3; ++e) {
      const auto& a = tris[i + size_t(e)].pos;
      const auto& b = tris[i + size_t((e + 1) % 3)].pos;
      const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
      const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (len > max_edge_m) {
        out_err = "stretched skid triangle #" + std::to_string(i / 3) + " edge_len=" + std::to_string(len) + " m";
        return false;
      }
    }
  }
  return true;
}

void test_guest_authority_grounding_and_columns() {
  // Pre-seed stale floating heuristic skidmark vertices at y = +50 m.
  world::SkidVertex rogue{};
  rogue.pos = {0.0f, 150.0f, 0.0f};
  rogue.rgba = {20, 20, 20, 200};
  std::vector<world::SkidVertex> asphalt(6, rogue), rut(6, rogue);

  // 1. Rewind / reset (0 guest quads under SHIFT_FRAME_FLAG_AUTH_SKIDMARKS) must clear both buffers completely.
  ShiftFrameDesc empty_frame{};
  empty_frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_SKIDMARKS;
  empty_frame.skid_quad_count = 0u;
  SkidReconcileDiag d0{};
  reconcile_guest_skidmarks(empty_frame, asphalt, rut, &d0);
  if (!asphalt.empty() || !rut.empty()) {
    fail_msg("auth_empty_clears_stale", "expected 0 asphalt and 0 rut verts on reset, got " +
                                            std::to_string(asphalt.size()) + " / " + std::to_string(rut.size()));
  }

  // 2. Guest emits 2 asphalt quads (col 0: u in [1/512, 127/512]), 1 dirt rut quad (col 1: u in [129/512, 255/512]),
  //    and 1 corrupt cross-map stretched quad (100 m long) that must be rejected loudly.
  const float road_y = 100.0f;
  const float guest_y = road_y + 0.012f;  // TU4 already includes exact retail lift.
  ShiftSkidQuadState quads[4] = {
      make_quad(0.0f, 0.0f, 0.0f, 0.6f, guest_y, 1.0f / 512.0f, 127.0f / 512.0f, 0xCC181A1Cu),
      make_quad(0.0f, 0.6f, 0.0f, 1.2f, guest_y, 1.0f / 512.0f, 127.0f / 512.0f, 0xB0181A1Cu),
      make_quad(2.0f, 0.0f, 2.0f, 0.7f, guest_y, 129.0f / 512.0f, 255.0f / 512.0f, 0x99705A42u),
      make_quad(0.0f, 0.0f, 100.0f, 0.0f, guest_y, 1.0f / 512.0f, 127.0f / 512.0f, 0xFF101010u),
  };
  ShiftFrameDesc f{};
  f.frame_flags = SHIFT_FRAME_FLAG_AUTH_SKIDMARKS;
  f.skid_quad_count = 4u;
  f.skid_quads = quads;

  SkidReconcileDiag diag{};
  reconcile_guest_skidmarks(f, asphalt, rut, &diag);

  if (asphalt.size() != 12u || rut.size() != 6u || diag.rejected_quad_count != 1u) {
    fail_msg("auth_reconcile_counts", "expected asphalt=12 rut=6 rejected=1, got " + std::to_string(asphalt.size()) +
                                          " / " + std::to_string(rut.size()) + " / " +
                                          std::to_string(diag.rejected_quad_count));
    return;
  }

  // Verify zero double-lift (exact guest Y preserved) & exact ARGB -> RGBA unpacking & upward normal.
  for (const auto& v : asphalt) {
    if (std::fabs(v.pos[1] - guest_y) > 1e-4f) {
      fail_msg("zero_double_lift",
               "expected exact guest Y=" + std::to_string(guest_y) + ", got " + std::to_string(v.pos[1]));
      break;
    }
    if (v.normal[1] < 0.95f) {
      fail_msg("upward_quad_normal", "expected upward normal.y >= 0.95, got " + std::to_string(v.normal[1]));
      break;
    }
    if (v.uv[0] < 0.0f || v.uv[0] > 1.0f) {
      fail_msg("asphalt_uv_range", "out-of-range mapped U=" + std::to_string(v.uv[0]));
      break;
    }
  }
  if (asphalt[0].rgba[0] != 0x18u || asphalt[0].rgba[1] != 0x1Au || asphalt[0].rgba[2] != 0x1Cu ||
      asphalt[0].rgba[3] != 0xCCu) {
    fail_msg("argb_unpack", "unexpected RGBA unpack from 0xCC181A1C");
  }
  if (rut[0].rgba[0] != 0x70u || rut[0].rgba[1] != 0x5Au || rut[0].rgba[2] != 0x42u || rut[0].rgba[3] != 0x99u) {
    fail_msg("rut_argb_unpack", "unexpected rut RGBA unpack from 0x99705A42");
  }

  std::string err;
  if (!verify_skids_grounded(asphalt, road_y, 0.04f, err)) fail_msg("grounded_positive", err);
  if (!verify_no_stretched_skids(asphalt, 10.0f, err)) fail_msg("no_stretch_positive", err);

  // NEGATIVE CONTROL 1: inject a floating parking-brake skidmark (+0.35 m above road) -> verifier MUST FAIL naming it.
  auto poisoned_float = asphalt;
  poisoned_float[3].pos[1] = road_y + 0.35f;
  std::string neg_float_err;
  if (verify_skids_grounded(poisoned_float, road_y, 0.04f, neg_float_err)) {
    fail_msg("neg_control_floating_skid", "negative control failed to detect floating parking-brake skidmark");
  } else if (neg_float_err.find("#3") == std::string::npos) {
    fail_msg("neg_control_floating_skid_name", "negative control did not name floating vertex #3: " + neg_float_err);
  }

  // NEGATIVE CONTROL 2: inject a stretched cross-map triangle -> verifier MUST FAIL naming it.
  auto poisoned_stretch = asphalt;
  poisoned_stretch[1].pos[0] += 80.0f;
  std::string neg_stretch_err;
  if (verify_no_stretched_skids(poisoned_stretch, 10.0f, neg_stretch_err)) {
    fail_msg("neg_control_stretched_skid", "negative control failed to detect stretched skid triangle");
  } else if (neg_stretch_err.find("#0") == std::string::npos) {
    fail_msg("neg_control_stretched_skid_name", "negative control did not name triangle #0: " + neg_stretch_err);
  }
}

void test_retail_treadmark_xds_4columns() {
  const std::filesystem::path tm_path =
      R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media\tracks\treadmark.xds)";
  if (!std::filesystem::exists(tm_path)) {
    std::printf("SKIP retail treadmark.xds 4-column contract (file not present)\n");
    return;
  }
  std::ifstream f(tm_path, std::ios::binary | std::ios::ate);
  const auto sz = f.tellg();
  std::vector<uint8_t> raw(static_cast<size_t>(sz));
  f.seekg(0);
  f.read(reinterpret_cast<char*>(raw.data()), sz);
  const auto dec = fh1::decode_xds(raw, false);
  if (dec.levels.empty()) {
    fail_msg("decode_treadmark_xds", "failed to decode retail treadmark.xds");
    return;
  }
  const auto& img = dec.levels[0];
  std::printf("RETAIL_TREADMARK: %ux%u (mips=%zu)\n", img.width, img.height, dec.levels.size());
  if (img.width < 256u || (img.width % 4u) != 0u) {
    fail_msg("treadmark_dimensions", "unexpected treadmark.xds width=" + std::to_string(img.width));
    return;
  }
  const uint32_t col_w = img.width / 4u;
  uint32_t col_nz[4] = {0, 0, 0, 0};
  for (uint32_t y = 0; y < img.height; ++y) {
    for (uint32_t x = 0; x < img.width; ++x) {
      const uint8_t a = img.rgba[(size_t(y) * img.width + x) * 4u + 3u];
      if (a > 16u) ++col_nz[x / col_w];
    }
  }
  std::printf("RETAIL_TREADMARK_COLS_NZ_ALPHA: c0=%u c1=%u c2=%u c3=%u\n", col_nz[0], col_nz[1], col_nz[2], col_nz[3]);
  if (col_nz[0] == 0u || col_nz[1] == 0u) {
    fail_msg("treadmark_col0_col1_alpha", "expected non-zero alpha in columns 0 (asphalt) and 1 (rut)");
  }
}

}  // namespace

int main() {
  test_guest_authority_grounding_and_columns();
  test_retail_treadmark_xds_4columns();
  if (g_fails > 0) {
    std::fprintf(stderr, "skidmark_ownership_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("skidmark_ownership_tests PASS\n");
  return 0;
}
