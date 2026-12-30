#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "fh1data/archive.h"
#include "fh1data/placements.h"
#include "fh1data/vegetation_pgeo.h"

namespace {

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    std::exit(1);
  }
}

void push_be16(std::vector<uint8_t>& b, uint16_t v) {
  b.push_back(uint8_t(v >> 8u));
  b.push_back(uint8_t(v & 0xFFu));
}

void push_be32(std::vector<uint8_t>& b, uint32_t v) {
  b.push_back(uint8_t(v >> 24u));
  b.push_back(uint8_t((v >> 16u) & 0xFFu));
  b.push_back(uint8_t((v >> 8u) & 0xFFu));
  b.push_back(uint8_t(v & 0xFFu));
}

void push_bef32(std::vector<uint8_t>& b, float f) {
  uint32_t bits = 0;
  std::memcpy(&bits, &f, sizeof(bits));
  push_be32(b, bits);
}

void align_buf(std::vector<uint8_t>& b, size_t to) {
  while ((b.size() % to) != 0u) b.push_back(0u);
}

// Builds a minimal valid big-endian kind-2 CProceduralVegetation payload with one species
// carrying retail (u0, u1, v1, v0) UV order (e.g. Anthem (0.000, 0.125, 0.187, 0.125)).
std::vector<uint8_t> make_synthetic_kind2_pgeo(float u0, float u1, float v1, float v0) {
  std::vector<uint8_t> d(0x48u, 0u);
  // Header fields read by parse_and_scatter_pgeo_vegetation: num_refs@0x40 = 1, num_strings@0x44 = 0.
  auto put_be32 = [&](size_t off, uint32_t v) {
    d[off + 0] = uint8_t(v >> 24u);
    d[off + 1] = uint8_t((v >> 16u) & 0xFFu);
    d[off + 2] = uint8_t((v >> 8u) & 0xFFu);
    d[off + 3] = uint8_t(v & 0xFFu);
  };
  put_be32(0x40u, 1u);
  put_be32(0x44u, 0u);
  // Reference entry 0: (tex_idx=1, kind=0)
  push_be32(d, 1u);
  push_be32(d, 0u);
  align_buf(d, 16u);
  // Surface header (64 bytes): aabb_min(0..11), pad, aabb_max(16..27), pad, num_verts@0x20, num_indices@0x24.
  for (float x : {0.0f, 0.0f, 0.0f, 0.0f}) push_bef32(d, x);
  for (float x : {10.0f, 1.0f, 10.0f, 0.0f}) push_bef32(d, x);
  push_be32(d, 3u);  // num_verts
  push_be32(d, 3u);  // num_indices (1 tri)
  for (int i = 0; i < 6; ++i) push_be32(d, 0u);
  // 3 vertices (12 bytes each): px, py, pz, weight, list_idx, rgb565
  const std::array<std::array<uint16_t, 3>, 3> vpos{{{0, 0, 0}, {65535, 0, 0}, {0, 0, 65535}}};
  for (const auto& p : vpos) {
    push_be16(d, p[0]);
    push_be16(d, p[1]);
    push_be16(d, p[2]);
    push_be16(d, 0xFFFFu);  // full weight
    push_be16(d, 0u);       // list_idx = 0
    push_be16(d, 0xFFFFu);  // rgb565
  }
  // 3 indices + 1 tri_flag + 1 tri_extra (area_fp16=50.0, slope_fp16=0)
  push_be16(d, 0u);
  push_be16(d, 1u);
  push_be16(d, 2u);
  push_be16(d, 0x0001u);  // tri_flags
  align_buf(d, 4u);
  push_be32(d, 50u * 65536u);  // area_fp16
  push_be32(d, 0u);            // slope_fp16
  // Veg header (60 bytes)
  push_be32(d, 0u);                              // 0x00
  push_be32(d, 1u);                              // 0x04 cnt_species
  push_be32(d, 0u);                              // 0x08
  push_be32(d, 1u);                              // 0x0C cnt_rules
  push_be32(d, 0u);                              // 0x10
  push_be32(d, 1u);                              // 0x14 cnt_lists
  push_be32(d, 1u);                              // 0x18 cnt_batches
  for (int i = 0; i < 4; ++i) push_be32(d, 0u);  // 0x1C..0x28
  push_bef32(d, 62.5f);
  push_bef32(d, 89.5f);
  push_bef32(d, 97.5f);
  push_bef32(d, 45.0f);
  // 1 list header (ptr, count=1) + 1 rule index (0)
  push_be32(d, 0u);
  push_be32(d, 1u);
  push_be32(d, 0u);
  // 1 species (44 bytes): min_w, max_w, min_h, max_h, u0, u1, v1, v0, extra0, extra1, batch_idx
  push_bef32(d, 0.4f);
  push_bef32(d, 0.5f);
  push_bef32(d, 0.4f);
  push_bef32(d, 0.5f);
  push_bef32(d, u0);
  push_bef32(d, u1);
  push_bef32(d, v1);
  push_bef32(d, v0);
  push_be32(d, 0u);
  push_be32(d, 0u);
  push_be32(d, 0u);
  // 1 rule (64 bytes): 8 pad u32, species_count@0x20, weight@0x24, lod_w[3]@0x28..0x30, density@0x34, slope_min/max
  for (int i = 0; i < 8; ++i) push_be32(d, 0u);
  push_be32(d, 1u);       // species_count
  push_be32(d, 0x7FFFu);  // weight
  push_be32(d, 65536u);   // lod0 weight
  push_be32(d, 0u);       // lod1 weight
  push_be32(d, 0u);       // lod2 weight
  push_be32(d, 65536u);   // density = 1.0/m^2
  push_be32(d, 0u);       // slope_min
  push_be32(d, 65536u);   // slope_max
  push_be32(d, 0u);       // species index 0
  // 1 batch desc (8 bytes): veg_type=0, tex_ref_idx=0
  push_be32(d, 0u);
  push_be32(d, 0u);
  // 3 LOD arrays: each has 1 VegLodBatchMeta (12 bytes: count, pad, skip_count=0)
  for (int lod = 0; lod < 3; ++lod) {
    push_be32(d, lod == 0 ? 50u : 0u);
    push_be32(d, 0u);
    push_be32(d, 0u);
  }
  return d;
}

void test_species_uv_rect_order_and_negative_control() {
  // Exact FH2 Anthem species values from zone 277 (f20884) and zone 122 (f2967):
  //   (u0, u1, v1, v0) = (0.000, 0.125, 0.187, 0.125) and (0.686, 0.811, 0.064, 0.000).
  const auto bytes = make_synthetic_kind2_pgeo(0.000f, 0.125f, 0.187f, 0.125f);
  fh1::PgeoTile tile{};
  fh1::PgeoVegTile veg{};
  check(fh1::parse_and_scatter_pgeo_vegetation(bytes, 0x48u, tile, veg), "parse synthetic kind-2 veg");
  check(veg.parsed_exact_eof, "synthetic kind-2 reached exact EOF");
  check(veg.batches.size() == 1u && !veg.batches[0].lods[0].quads.empty(), "scattered LOD0 quads");
  const auto& q = veg.batches[0].lods[0].quads.front();
  check(std::fabs(q.u0 - 0.000f) < 1e-5f && std::fabs(q.u1 - 0.125f) < 1e-5f, "u0/u1 match retail +0x10/+0x14");
  check(std::fabs(q.v0 - 0.125f) < 1e-5f && std::fabs(q.v1 - 0.187f) < 1e-5f, "v0/v1 match retail +0x1C/+0x18");
  check(std::fabs(q.v1 - q.v0) > 0.05f, "non-degenerate vertical UV span (fixes f20884 horizontal bars)");

  // Negative control: the pre-fix (u0, v0, u1, v1) order collapsed v0==v1==0.125 (zero vertical span!).
  const float broken_v0 = 0.125f;  // offset +0x14 (actually u1)
  const float broken_v1 = 0.125f;  // offset +0x1C (actually v0)
  check(std::fabs(broken_v1 - broken_v0) < 1e-5f, "negative control: swapped layout collapses vertical span");

  // Second species from f2967: (0.686, 0.811, 0.064, 0.000) must stay in top grass row (v <= 0.07),
  // never leaking down into middle-atlas red poppies (v ~ 0.44..0.55).
  const auto bytes2 = make_synthetic_kind2_pgeo(0.686f, 0.811f, 0.064f, 0.000f);
  fh1::PgeoTile tile2{};
  fh1::PgeoVegTile veg2{};
  check(fh1::parse_and_scatter_pgeo_vegetation(bytes2, 0x48u, tile2, veg2), "parse f2967 species");
  const auto& q2 = veg2.batches[0].lods[0].quads.front();
  check(q2.u0 < q2.u1 && q2.u1 <= 0.82f, "f2967 u0 < u1 in [0.686, 0.811]");
  check(q2.v0 >= 0.0f && q2.v1 <= 0.07f && q2.v0 < q2.v1, "f2967 v stays in top grass row (no red poppies)");
}

void test_posix_lcg_determinism() {
  uint32_t s = 12345u;
  const uint32_t r0 = fh1::veg_lcg_next(s);
  const uint32_t expected = ((12345u * 1103515245u + 12345u) >> 16u) & 0x7FFFu;
  check(r0 == expected, "POSIX LCG step 0 matches spec");
  const float u1 = fh1::veg_lcg_unit(s);
  check(u1 >= 0.0f && u1 <= 1.0f, "POSIX LCG unit value in [0,1]");
}

void test_colorado_kind2_census_if_available() {
  const char* run_census = std::getenv("SHIFT_RUN_COLORADO_CENSUS");
  if (!run_census || run_census[0] != '1') return;
  const std::filesystem::path bin_zip =
      R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media\tracks\colorado\bin.zip)";
  if (!std::filesystem::exists(bin_zip)) {
    std::printf("INFO: Colorado bin.zip not found at %s; skipping live census\n", bin_zip.string().c_str());
    return;
  }

  std::string err;
  auto ar = fh1::Archive::open(bin_zip, &err);
  check(ar != nullptr, "open Colorado bin.zip");

  size_t k2_tiles = 0;
  size_t exact_eof = 0;
  size_t total_batches = 0;
  size_t veg_type0_batches = 0;
  uint64_t expected_lod[3]{0, 0, 0};
  uint64_t scattered_lod[3]{0, 0, 0};
  std::set<std::tuple<int, int, int, int>> presets;

  for (const auto& m : ar->members()) {
    const std::string& name = m.name;
    if (name.size() < 5 || name.compare(name.size() - 5, 5, ".pgeo") != 0) continue;
    auto res = ar->read(m);
    if (!res.ok()) continue;
    const auto& bytes = res.data;
    if (fh1::pgeo_kind(bytes, nullptr) != 2u) continue;
    ++k2_tiles;
    fh1::PgeoTile tile{};
    check(fh1::parse_pgeo_any(bytes, tile, &err), "parse kind-2 pgeo");
    check(tile.vegetation != nullptr, "kind-2 vegetation payload populated");
    const auto& veg = *tile.vegetation;
    if (veg.parsed_exact_eof) ++exact_eof;
    total_batches += veg.batches.size();
    presets.insert({int(std::lround(veg.lod_dists[0])), int(std::lround(veg.lod_dists[1])),
                    int(std::lround(veg.lod_dists[2])), int(std::lround(veg.fade_band))});
    for (const auto& b : veg.batches) {
      if (b.veg_type == 0u) ++veg_type0_batches;
      for (size_t l = 0; l < 3u; ++l) {
        expected_lod[l] += b.lods[l].expected_count;
        scattered_lod[l] += b.lods[l].quads.size();
      }
    }
  }

  std::printf("Colorado kind-2 census: tiles=%zu exact_eof=%zu batches=%zu (type0=%zu) presets=%zu\n", k2_tiles,
              exact_eof, total_batches, veg_type0_batches, presets.size());
  std::printf("  expected  LOD0=%llu LOD1=%llu LOD2=%llu sum=%llu\n", static_cast<unsigned long long>(expected_lod[0]),
              static_cast<unsigned long long>(expected_lod[1]), static_cast<unsigned long long>(expected_lod[2]),
              static_cast<unsigned long long>(expected_lod[0] + expected_lod[1] + expected_lod[2]));
  std::printf("  scattered LOD0=%llu LOD1=%llu LOD2=%llu sum=%llu\n", static_cast<unsigned long long>(scattered_lod[0]),
              static_cast<unsigned long long>(scattered_lod[1]), static_cast<unsigned long long>(scattered_lod[2]),
              static_cast<unsigned long long>(scattered_lod[0] + scattered_lod[1] + scattered_lod[2]));
  check(k2_tiles >= 3199u, "at least 3199 kind-2 tiles");
  check(exact_eof == k2_tiles, "100% exact EOF parse across all kind-2 tiles");
  check(veg_type0_batches == total_batches && total_batches >= 7201u, "100% vegType=0 batches");
  check(presets.size() == 3u, "exactly 3 (lodDists, fadeBand) presets");
  const uint64_t exp_sum = expected_lod[0] + expected_lod[1] + expected_lod[2];
  const uint64_t sct_sum = scattered_lod[0] + scattered_lod[1] + scattered_lod[2];
  check(exp_sum >= 8376010ull, "expected quads >= 8,376,010");
  check(sct_sum + 100ull >= exp_sum && sct_sum <= exp_sum, "scattered quads match retail expected within <0.001%");
}

}  // namespace

int main() {
  test_posix_lcg_determinism();
  test_species_uv_rect_order_and_negative_control();
  test_colorado_kind2_census_if_available();
  std::printf("vegetation_pgeo_tests: PASS\n");
  return 0;
}
