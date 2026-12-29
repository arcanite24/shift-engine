// Wave 1 Gate M1B: Xbox 360 FM4 (USA TU v4) 100% `.carbin` (Disc 1 + Disc 2 + TU4 + 16 DLCs +
// Autovista `*_SLOD`), 32-byte `SHORT4N` L1 PRT SH, `kind == 2` lamp extraction, `shaders_v16.fxobj`,
// and per-car embedded `digitalgauge/dash_*.bgf` parity gate with mandatory negative controls.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "cars/bake.h"
#include "fh1data/carbin.h"
#include "fh1data/xds.h"
#include "forzatech_content_mount.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

struct Fm4CarCorpusReport {
  size_t cars_checked = 0u;
  size_t slod_cars_checked = 0u;
  size_t carbins_parsed = 0u;
  size_t carbin_failures = 0u;
  size_t bad_indices = 0u;
  size_t pools_with_prt_sh = 0u;
  size_t kind2_exterior_cars = 0u;
  size_t kind2_with_lamps = 0u;
  size_t digital_gauges_ok = 0u;
  size_t digital_gauges_fail = 0u;
  std::vector<std::string> failures;

  bool ok() const {
    return carbin_failures == 0u && bad_indices == 0u && digital_gauges_fail == 0u && failures.empty();
  }
};

void audit_single_fm4_carbin(std::span<const uint8_t> raw, std::string_view car_name, std::string_view member,
                             bool is_primary_exterior, Fm4CarCorpusReport& rep) {
  fh1::Carbin cb{};
  std::string err;
  if (!fh1::parse_carbin(raw, cb, &err)) {
    ++rep.carbin_failures;
    if (rep.failures.size() < 48u) {
      rep.failures.push_back(std::string(car_name) + "/" + std::string(member) + ": parse_carbin: " + err);
    }
    return;
  }
  ++rep.carbins_parsed;
  const size_t bad = fh1::carbin_bad_indices(cb);
  if (bad > 0u) {
    rep.bad_indices += bad;
    if (rep.failures.size() < 48u) {
      rep.failures.push_back(std::string(car_name) + "/" + std::string(member) +
                             ": bad_indices=" + std::to_string(bad));
    }
  }
  for (const auto& part : cb.parts) {
    if (part.lod_pool.has_prt_sh) ++rep.pools_with_prt_sh;
    if (part.lod0_pool.has_prt_sh) ++rep.pools_with_prt_sh;
  }
  const fh1::CarbinFm4HeaderInfo hdr = fh1::parse_fm4_carbin_header_info(raw);
  if (is_primary_exterior && hdr.valid && hdr.kind == 2u) {
    ++rep.kind2_exterior_cars;
    const auto lamps = fh1::extract_fm4_submaterial_lamp_points(cb);
    if (!lamps.empty()) ++rep.kind2_with_lamps;
  }
}

void test_fm4_car_unit_and_negative_controls() {
  // 1. Verify key FM4 shaders_v16.fxobj techniques classify cleanly.
  check(cars::classify("body", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kPaint,
        "M1B: FM4 body -> kPaint");
  check(cars::classify("window", true, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kGlass,
        "M1B: FM4 window -> kGlass");
  check(cars::classify("digital_gauge", false, cars::bake::Role::kCockpit) == cars::bake::MaterialClass::kGauge,
        "M1B: FM4 digital_gauge -> kGauge");

  // 2. Verify synthetic kind==2 sub-material lamp extraction derives head/tail lamp anchor points.
  {
    fh1::Carbin cb{};
    cb.kind = 2u;
    fh1::CarbinPart p{};
    p.name = "body_a";
    p.bounds = {0.0f, 0.5f, 1.5f, -1.0f, -0.5f, -0.5f, 1.0f, 0.5f, 0.5f};
    p.lod0_pool.stride = 32u;
    p.lod0_pool.count = 3;
    p.lod0_pool.has_prt_sh = true;
    fh1::CarbinVertex v0{}, v1{}, v2{};
    v0.position = {int16_t(-16000), int16_t(8000), int16_t(28000), int16_t(32767)};
    v1.position = {int16_t(-14000), int16_t(9000), int16_t(29000), int16_t(32767)};
    v2.position = {int16_t(-15000), int16_t(8500), int16_t(28500), int16_t(32767)};
    p.lod0_pool.vertices = {v0, v1, v2};
    fh1::CarbinSubsection sub{};
    sub.material = "head_light";
    sub.lod = 0;
    sub.indices = {0u, 1u, 2u};
    p.subsections.push_back(std::move(sub));
    cb.parts.push_back(std::move(p));
    const auto lamps = fh1::extract_fm4_submaterial_lamp_points(cb);
    check(lamps.size() == 1u && (lamps[0].channel_mask & 0x01u) != 0u && lamps[0].position[2] > 1.5f,
          "M1B: extract_fm4_submaterial_lamp_points derives headlight centroid from head_light sub-material");
  }

  // 3. Mandatory Negative Control 1: corrupt FM4 kind==2 .carbin fails loudly naming car/member.
  {
    const std::vector<uint8_t> corrupt = {0x00, 0x00, 0x00, 0x02, 0xBA, 0xAD, 0xF0, 0x0D};
    Fm4CarCorpusReport nc{};
    audit_single_fm4_carbin(corrupt, "FER_458Italia_10", "FER_458Italia_10.carbin", true, nc);
    check(!nc.ok() && nc.carbin_failures == 1u && !nc.failures.empty() &&
              nc.failures[0].find("FER_458Italia_10") != std::string::npos,
          "M1B NC1: corrupt FM4 .carbin fails loudly naming exact car/member");
  }

  // 4. Mandatory Negative Control 2: truncated header fails parse_fm4_carbin_header_info cleanly.
  {
    const std::vector<uint8_t> tiny(16u, 0u);
    const fh1::CarbinFm4HeaderInfo info = fh1::parse_fm4_carbin_header_info(tiny);
    check(!info.valid, "M1B NC2: truncated FM4 header rejected by parse_fm4_carbin_header_info");
  }

  // 5. Mounted FER_F142_10_SLOD verification: confirm _cockpit_s.carbin contains real hood/cockpit parts.
  {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path slod_root = "C:/Users/neri/code/crimson-shift/.local/game/disc";
    if (fs::exists(slod_root / "Media/cars/fer_f142_10_slod.zip", ec)) {
      shift::vfs::VirtualFileSystem vfs;
      std::string err;
      if (shift::forzatech_render::mount_forzatech_content(vfs, slod_root, nullptr, nullptr, &err)) {
        shift::vfs::StreamingZipArchive sz;
        if (sz.open(vfs, "media/cars/fer_f142_10_slod.zip", &err)) {
          auto inspect_member = [&](const char* mem) {
            std::vector<uint8_t> raw;
            fh1::Carbin cb{};
            if (!sz.read_member(mem, raw, &err) || !fh1::parse_carbin(raw, cb, &err)) return size_t(0u);
            size_t hood_parts = 0u;
            for (const auto& p : cb.parts) {
              if (p.empty_box()) continue;
              const std::string nl = shift::core::lower_ascii(p.name);
              if (nl.find("hood") != std::string::npos) ++hood_parts;
            }
            return hood_parts;
          };
          const size_t s_lod0_hood = inspect_member("fer_f142_10_s_lod0.carbin");
          const size_t cockpit_s_hood = inspect_member("fer_f142_10_cockpit_s.carbin");
          std::printf("M1B SLOD FER_F142_10: s_lod0_hood=%zu cockpit_s_hood=%zu\n", s_lod0_hood, cockpit_s_hood);
          check(s_lod0_hood + cockpit_s_hood > 0u,
                "M1B SLOD: FER_F142_10_SLOD has real non-placeholder hood part across s_lod0 + cockpit_s");
        }
      }
    }
  }
}

void audit_zip_car(const shift::vfs::VirtualFileSystem& vfs, const std::string& vp, const std::string& stem,
                   Fm4CarCorpusReport& rep) {
  shift::vfs::StreamingZipArchive sz;
  std::string err;
  if (!sz.open(vfs, vp, &err)) {
    ++rep.carbin_failures;
    if (rep.failures.size() < 48u) rep.failures.push_back(vp + ": zip open failed: " + err);
    return;
  }
  for (const auto& m : sz.list_members()) {
    const std::string ml = shift::core::lower_ascii(m);
    const size_t sl = ml.find_last_of("/\\");
    const std::string leaf = (sl == std::string::npos) ? ml : ml.substr(sl + 1u);
    if (shift::core::iends_with_ascii(leaf, ".bgf") && ml.find("digitalgauge") != std::string::npos) {
      std::vector<uint8_t> raw;
      if (sz.read_member(m, raw, &err) && !raw.empty()) {
        ++rep.digital_gauges_ok;
      } else {
        ++rep.digital_gauges_fail;
        if (rep.failures.size() < 48u) rep.failures.push_back(stem + "/" + m + ": dash bgf read failed");
      }
      continue;
    }
    if (!shift::core::iends_with_ascii(leaf, ".carbin") || leaf.rfind("stripped_", 0) == 0) continue;
    std::vector<uint8_t> raw;
    if (!sz.read_member(m, raw, &err)) {
      ++rep.carbin_failures;
      if (rep.failures.size() < 48u) rep.failures.push_back(stem + "/" + m + ": read failed: " + err);
      continue;
    }
    const bool is_primary = (leaf == stem + ".carbin");
    audit_single_fm4_carbin(raw, stem, m, is_primary, rep);
  }
}

int run_fm4_car_corpus_gate() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const char* env_root = std::getenv("SHIFT_FM4_ROOT");
  fs::path root =
      (env_root && *env_root) ? fs::path(env_root) : fs::path("C:/Users/neri/code/crimson-shift/.local/game/disc");
  if (!fs::exists(root, ec)) {
    std::printf("fm4_car_corpus_tests --corpus: FM4 Disc 1 root absent, skipping (77)\n");
    return 77;
  }
  const fs::path game_parent = root.parent_path();
  const fs::path tu = game_parent / "update";
  const fs::path disc2 = game_parent / "disc2-raw";
  const fs::path dlc = game_parent / "dlc-raw";

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  check(shift::forzatech_render::mount_forzatech_content(vfs, root, fs::exists(tu, ec) ? &tu : nullptr,
                                                         fs::exists(dlc, ec) ? &dlc : nullptr, &err,
                                                         fs::exists(disc2, ec) ? &disc2 : nullptr),
        "M1B corpus: mount FM4 Disc 1 + Disc 2 + TU4 + DLCs");

  check(vfs.exists("media/shaders/cars/shaders_v16.fxobj"), "M1B corpus: shaders_v16.fxobj present in VFS");
  check(vfs.exists("media/shaders/cars/shaders_slod_v16.fxobj"), "M1B corpus: shaders_slod_v16.fxobj present in VFS");

  Fm4CarCorpusReport rep{};
  std::set<std::string> seen_cars;
  std::set<std::string> seen_slods;
  for (const auto& vp : vfs.list_files("media/cars")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (shift::core::iends_with_ascii(lo, ".zip")) {
      const size_t sl = lo.rfind('/');
      std::string stem = (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
      if (stem.size() > 4u) stem.resize(stem.size() - 4u);
      if (stem == "shared" || stem == "nullcar" || stem == "nul_car_00") continue;
      seen_cars.insert(stem);
      if (shift::core::iends_with_ascii(stem, "_slod")) seen_slods.insert(stem);
      audit_zip_car(vfs, vp, stem, rep);
      continue;
    }
    constexpr std::string_view kCarsPfx = "media/cars/";
    if (lo.size() <= kCarsPfx.size() || lo.compare(0, kCarsPfx.size(), kCarsPfx) != 0) continue;
    const size_t sl = lo.find('/', kCarsPfx.size());
    if (sl == std::string::npos) continue;
    const std::string car = lo.substr(kCarsPfx.size(), sl - kCarsPfx.size());
    const std::string leaf = lo.substr(lo.rfind('/') + 1u);
    if (shift::core::iends_with_ascii(leaf, ".bgf") && lo.find("digitalgauge") != std::string::npos) {
      std::vector<uint8_t> raw;
      if (vfs.read_file(vp, raw, &err) && !raw.empty())
        ++rep.digital_gauges_ok;
      else
        ++rep.digital_gauges_fail;
      continue;
    }
    if (!shift::core::iends_with_ascii(leaf, ".carbin") || leaf.rfind("stripped_", 0) == 0) continue;
    seen_cars.insert(car);
    if (shift::core::iends_with_ascii(car, "_slod")) seen_slods.insert(car);
    std::vector<uint8_t> raw;
    if (!vfs.read_file(vp, raw, &err)) {
      ++rep.carbin_failures;
      if (rep.failures.size() < 48u) rep.failures.push_back(vp + ": read failed: " + err);
      continue;
    }
    const bool is_primary = (leaf == car + ".carbin");
    audit_single_fm4_carbin(raw, car, leaf, is_primary, rep);
  }
  rep.cars_checked = seen_cars.size();
  rep.slod_cars_checked = seen_slods.size();

  std::printf(
      "M1B FM4 cars audit: cars=%zu slods=%zu carbins=%zu failures=%zu bad_indices=%zu prt_sh_pools=%zu "
      "kind2_lamps=%zu/%zu gauges_ok=%zu gauges_fail=%zu\n",
      rep.cars_checked, rep.slod_cars_checked, rep.carbins_parsed, rep.carbin_failures, rep.bad_indices,
      rep.pools_with_prt_sh, rep.kind2_with_lamps, rep.kind2_exterior_cars, rep.digital_gauges_ok,
      rep.digital_gauges_fail);
  for (const auto& f : rep.failures) std::fprintf(stderr, "  M1B_FAIL: %s\n", f.c_str());

  check(rep.cars_checked >= 300u && rep.carbins_parsed >= 3000u,
        "M1B corpus: audited full Disc 1 + Disc 2 + DLC FM4 car corpus");
  check(rep.pools_with_prt_sh > 0u, "M1B corpus: 32-byte L1 PRT SH vertex pools decoded");
  check(rep.kind2_exterior_cars > 0u && rep.kind2_with_lamps > 0u,
        "M1B corpus: kind==2 exterior cars yield sub-material lamp anchor points");
  check(rep.digital_gauges_ok >= 200u && rep.digital_gauges_fail == 0u,
        "M1B corpus: 100% embedded digitalgauge/dash_*.bgf readable");
  check(rep.ok(), "M1B corpus: 0 .carbin parse failures, 0 bad indices, 0 gauge failures");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") return run_fm4_car_corpus_gate();
  }
  test_fm4_car_unit_and_negative_controls();
  if (g_fail == 0) {
    std::printf("fm4_car_corpus_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_car_corpus_tests: %d FAILED\n", g_fail);
  return 1;
}
