#include <cmath>
#include <cstdio>
#include <cstdlib>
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
  test_colorado_kind2_census_if_available();
  std::printf("vegetation_pgeo_tests: PASS\n");
  return 0;
}
