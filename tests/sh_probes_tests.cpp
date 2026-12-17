// Unit tests for FH1 Spherical Harmonics light probes (.sh) and renderscenarios.zip XML parser.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "fh1data/render_scenarios.h"
#include "fh1data/sh_probes.h"

namespace {

void push_be32(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(uint8_t((v >> 24) & 0xFFu));
  b.push_back(uint8_t((v >> 16) & 0xFFu));
  b.push_back(uint8_t((v >> 8) & 0xFFu));
  b.push_back(uint8_t(v & 0xFFu));
}

void push_bef32(std::vector<uint8_t>& b, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, 4);
  push_be32(b, u);
}

void push_be16(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(uint8_t((v >> 8) & 0xFFu));
  b.push_back(uint8_t(v & 0xFFu));
}

int test_sh_probe_roundtrip() {
  // 2 probes, 1 grid cell (spacing 8 m, 6 TOD keys), half 0x3C00 = 1.0f, 0x3800 = 0.5f.
  std::vector<uint8_t> buf;
  push_be32(buf, 8u);  // spacing
  push_be32(buf, 6u);  // tod_key_count
  push_bef32(buf, 0.0f);
  push_bef32(buf, 0.0f);
  push_bef32(buf, 0.0f);
  push_bef32(buf, 1.0f);
  push_be32(buf, 1u);  // grid_nx
  push_be32(buf, 2u);  // probe_count
  for (int p = 0; p < 2; ++p) {
    push_bef32(buf, float(p * 8));
    push_bef32(buf, 0.0f);
    push_bef32(buf, 0.0f);
    push_bef32(buf, 1.0f);
    for (int tk = 0; tk < 6; ++tk) {
      for (int ch = 0; ch < 3; ++ch) {
        push_be16(buf, p == 0 ? 0x3800u : 0x3C00u);  // L0: 0.5 vs 1.0
        push_be16(buf, 0x0000u);                     // L1y
        push_be16(buf, 0x0000u);                     // L1z
        push_be16(buf, 0x0000u);                     // L1x
      }
    }
  }
  push_be32(buf, 1u);  // cell_count
  push_be16(buf, 0u);  // SW
  push_be16(buf, 1u);  // SE
  push_be16(buf, 1u);  // NE
  push_be16(buf, 0u);  // NW

  fh1::ShProbeTile tile{};
  std::string err;
  if (!fh1::parse_sh_probe_tile(buf, tile, &err)) {
    std::fprintf(stderr, "parse_sh_probe_tile failed: %s\n", err.c_str());
    return 1;
  }
  fh1::ShL1Rgb sh{};
  if (!fh1::sample_sh_probe_tile(tile, 4.0f, 4.0f, 12.0f, sh) || !sh.valid) {
    std::fprintf(stderr, "sample_sh_probe_tile failed\n");
    return 2;
  }
  const auto irr = fh1::evaluate_sh_irradiance(sh, {0.0f, 1.0f, 0.0f});
  if (std::fabs(irr[0] - 0.75f) > 0.01f || std::fabs(irr[1] - 0.75f) > 0.01f) {
    std::fprintf(stderr, "unexpected SH irradiance %.3f %.3f %.3f (expected 0.75)\n", irr[0], irr[1], irr[2]);
    return 3;
  }
  return 0;
}

int test_render_scenarios() {
  fh1::RenderScenarioTable tbl;
  tbl.parse_xml_entry("Global",
                      "<DynamicRenderSettings><MotionBlur>true</MotionBlur>"
                      "<ExposureShiftScale>1.0</ExposureShiftScale></DynamicRenderSettings>");
  tbl.parse_xml_entry("Showroom",
                      "<DynamicRenderSettings><MotionBlur>false</MotionBlur>"
                      "<CarKeepLOD0>true</CarKeepLOD0>"
                      "<ExposureShiftScale>1.15</ExposureShiftScale></DynamicRenderSettings>");
  const auto fr = tbl.resolve("FreeRoam");
  const auto sr = tbl.resolve("Showroom");
  if (!fr.motion_blur || sr.motion_blur || !sr.car_keep_lod0 || std::fabs(sr.exposure_shift_scale - 1.15f) > 0.01f) {
    std::fprintf(stderr, "render scenario merge failed\n");
    return 4;
  }
  return 0;
}

int test_sh_filename_parsing() {
  int32_t x = 0, z = 0;
  bool world_m = false;
  if (!fh1::parse_sh_tile_world_xz("Colorado__shdata__n2550x_n1645z.sh", x, z, world_m) || !world_m || x != -2550 ||
      z != -1645) {
    std::fprintf(stderr, "hex-grid negative .sh parse failed (%d, %d, %d)\n", x, z, int(world_m));
    return 5;
  }
  if (!fh1::parse_sh_tile_world_xz("Colorado__shdata__300x_n1732z.sh", x, z, world_m) || !world_m || x != 300 ||
      z != -1732) {
    std::fprintf(stderr, "hex-grid mixed .sh parse failed (%d, %d, %d)\n", x, z, int(world_m));
    return 6;
  }
  if (!fh1::parse_sh_tile_world_xz("legacy_x12_z-5.sh", x, z, world_m) || world_m || x != 12 || z != -5) {
    std::fprintf(stderr, "legacy grid .sh parse failed (%d, %d, %d)\n", x, z, int(world_m));
    return 7;
  }
  return 0;
}

}  // namespace

int main() {
  if (int rc = test_sh_probe_roundtrip(); rc != 0) return rc;
  if (int rc = test_render_scenarios(); rc != 0) return rc;
  if (int rc = test_sh_filename_parsing(); rc != 0) return rc;
  return 0;
}
