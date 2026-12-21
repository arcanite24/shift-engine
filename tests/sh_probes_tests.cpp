// Unit tests for FH1 Spherical Harmonics light probes (.sh) and renderscenarios.zip XML parser.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "fh1data/pgeo_header.h"
#include "fh1data/placements.h"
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

  // Retail FH1 6-key SH timestamps: {7.5, 9.0, 11.0, 16.0, 18.0, 20.0} with cyclic wrap.
  // Verify 12-key uniform fallback still works cleanly.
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
  const float exp_l0 = 0.75f * fh1::kShBasisL0;
  if (std::fabs(irr[0] - exp_l0) > 0.01f || std::fabs(irr[1] - exp_l0) > 0.01f) {
    std::fprintf(stderr, "unexpected SH irradiance %.3f %.3f %.3f (expected %.3f)\n", irr[0], irr[1], irr[2], exp_l0);
    return 3;
  }
  return 0;
}

int test_sh_probe_12_tod_keys() {
  std::vector<uint8_t> buf;
  push_be32(buf, 8u);   // spacing
  push_be32(buf, 12u);  // tod_key_count (full 12 keys, 2h each)
  push_bef32(buf, 0.0f);
  push_bef32(buf, 0.0f);
  push_bef32(buf, 0.0f);
  push_bef32(buf, 1.0f);
  push_be32(buf, 1u);  // grid_nx
  push_be32(buf, 1u);  // probe_count
  push_bef32(buf, 0.0f);
  push_bef32(buf, 0.0f);
  push_bef32(buf, 0.0f);
  push_bef32(buf, 1.0f);
  for (int tk = 0; tk < 12; ++tk) {
    // Key 9 (18:00) carries L0 = 0.5, L1y = -0.25 (so -2.0449 * 1.0 * -0.25 > 0 upward).
    const uint16_t l0 = (tk == 9) ? 0x3800u : 0x3400u;   // 0.5 vs 0.25
    const uint16_t l1y = (tk == 9) ? 0xB400u : 0x0000u;  // -0.25 vs 0.0
    for (int ch = 0; ch < 3; ++ch) {
      push_be16(buf, l0);
      push_be16(buf, l1y);
      push_be16(buf, 0x0000u);
      push_be16(buf, 0x0000u);
    }
  }
  // Retail FH1 6-key SH timestamps: {7.5, 9.0, 11.0, 16.0, 18.0, 20.0} with cyclic wrap.
  // Verify 12-key uniform fallback still works cleanly.
  fh1::ShProbeTile tile{};
  if (!fh1::parse_sh_probe_tile(buf, tile) || tile.tod_key_count != 12u) {
    std::fprintf(stderr, "12-key .sh parse failed (keys=%u)\n", tile.tod_key_count);
    return 8;
  }
  fh1::ShL1Rgb sh{};
  if (!fh1::sample_sh_probe_tile(tile, 0.0f, 0.0f, 18.0f, sh) || !sh.valid) {
    std::fprintf(stderr, "12-key .sh sample failed\n");
    return 9;
  }
  const auto irr = fh1::evaluate_sh_irradiance(sh, {0.0f, 1.0f, 0.0f});
  const float expected = 0.5f * fh1::kShBasisL0 + 0.25f * fh1::kShBasisL1;
  if (std::fabs(irr[0] - expected) > 0.02f) {
    std::fprintf(stderr, "12-key SH irradiance %.3f != %.3f\n", irr[0], expected);
    return 10;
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

int test_kind8_lightmaps() {
  // Synthetic kind-8 CProceduralLightMaps tile matching Colorado LightMap_97_53 (168 bytes).
  std::vector<uint8_t> d(168u, 0u);
  auto put_u32 = [&](size_t off, uint32_t v) {
    d[off + 0] = uint8_t((v >> 24) & 0xFFu);
    d[off + 1] = uint8_t((v >> 16) & 0xFFu);
    d[off + 2] = uint8_t((v >> 8) & 0xFFu);
    d[off + 3] = uint8_t(v & 0xFFu);
  };
  auto put_f32 = [&](size_t off, float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, 4);
    put_u32(off, u);
  };
  d[0] = 'P';
  d[1] = 'G';
  d[2] = 'E';
  d[3] = 'O';
  put_u32(0x30u, 8u);   // kind = 8
  put_u32(0x3Cu, 15u);  // name_size
  put_u32(0x48u, 168u);
  const char name[] = "LightMap_97_53";
  std::memcpy(&d[0x60u], name, 15u);
  const size_t p = 0x70u;
  put_f32(p + 0x00u, -6080.0f);
  put_f32(p + 0x04u, -6208.0f);
  put_f32(p + 0x08u, 1.0f);
  put_u32(p + 0x0Cu, 102u);
  put_u32(p + 0x10u, 80u);
  put_u32(p + 0x14u, 128u);
  put_f32(p + 0x18u, 6336.0f);
  put_f32(p + 0x1Cu, 576.0f);
  put_u32(p + 0x20u, 97u);
  put_u32(p + 0x24u, 53u);
  put_u32(p + 0x2Cu, 1u);
  put_u32(p + 0x30u, 0xFFFF0001u);

  fh1::PgeoTile tile{};
  tile.kind = 8u;
  tile.header_size = 0x60u;
  fh1::decode_pgeo_extra_kind(d, tile);
  if (tile.light_maps.size() != 1u || tile.light_maps[0].tile_ix != 97u || tile.light_maps[0].tile_iz != 53u ||
      tile.light_maps[0].cell_size_m != 128u || tile.light_maps[0].tex_ref != 1u) {
    std::fprintf(stderr, "kind-8 lightmap decode failed (count=%zu)\n", tile.light_maps.size());
    return 11;
  }
  return 0;
}

int main() {
  if (int rc = test_sh_probe_roundtrip(); rc != 0) return rc;
  if (int rc = test_sh_probe_12_tod_keys(); rc != 0) return rc;
  if (int rc = test_render_scenarios(); rc != 0) return rc;
  if (int rc = test_sh_filename_parsing(); rc != 0) return rc;
  if (int rc = test_kind8_lightmaps(); rc != 0) return rc;
  return 0;
}
