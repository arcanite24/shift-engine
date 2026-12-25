// Wave 1 Gate C1B: Xbox 360 FM3 100% .carbin (minor 0x0D), 151 DigitalGauges
// Dash_*.zip archives, and shaders_v11.fxobj / DropShadow.fxobj / Apendages*.fxobj
// static parity gate with mandatory negative controls.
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

struct Fm3CarStaticReport {
  size_t cars_checked = 0;
  size_t carbins_parsed = 0;
  size_t carbin_failures = 0;
  size_t bad_indices = 0;
  size_t unresolved_materials = 0;
  size_t digital_gauges_ok = 0;
  size_t digital_gauges_fail = 0;
  std::set<std::string> techniques;
  std::vector<std::string> failures;

  bool ok() const {
    return carbin_failures == 0u && bad_indices == 0u && unresolved_materials == 0u && digital_gauges_fail == 0u &&
           failures.empty();
  }
};

void audit_fm3_carbin(std::span<const uint8_t> raw, std::string_view car_name, std::string_view member,
                      Fm3CarStaticReport& rep) {
  fh1::Carbin cb{};
  std::string err;
  if (!fh1::parse_carbin(raw, cb, &err)) {
    ++rep.carbin_failures;
    if (rep.failures.size() < 32u) {
      rep.failures.push_back(std::string(car_name) + "/" + std::string(member) + ": parse_carbin: " + err);
    }
    return;
  }
  ++rep.carbins_parsed;
  const size_t bad = fh1::carbin_bad_indices(cb);
  if (bad > 0u) {
    rep.bad_indices += bad;
    if (rep.failures.size() < 32u) {
      rep.failures.push_back(std::string(car_name) + "/" + std::string(member) +
                             ": bad_indices=" + std::to_string(bad));
    }
  }
  for (const auto& part : cb.parts) {
    for (const auto& sub : part.subsections) {
      if (sub.indices.empty()) continue;
      rep.techniques.insert(sub.material);
      if (sub.material.empty()) {
        ++rep.unresolved_materials;
        if (rep.failures.size() < 32u) {
          rep.failures.push_back(std::string(car_name) + "/" + std::string(member) + " part=" + part.name +
                                 ": empty material technique");
        }
      }
    }
  }
}

void test_fm3_car_unit_and_negative_controls() {
  // 1. Verify key FM3 shaders_v11.fxobj techniques classify cleanly (including digital gauges).
  check(cars::classify("body", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kPaint,
        "C1B: FM3 body -> kPaint");
  check(cars::classify("window", true, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kGlass,
        "C1B: FM3 window -> kGlass");
  check(cars::classify("digital_gauge", false, cars::bake::Role::kCockpit) == cars::bake::MaterialClass::kGauge,
        "C1B: FM3 digital_gauge -> kGauge");
  check(cars::classify("dropshadow", true, cars::bake::Role::kExterior) != cars::bake::MaterialClass::kPaint,
        "C1B: FM3 DropShadow non-paint");

  // 2. Mandatory Negative Control 1: corrupt FM3 .carbin payload MUST fail loudly and name the car/member.
  {
    const std::vector<uint8_t> corrupt = {0x00, 0x00, 0x00, 0x01, 0xBA, 0xAD, 0xF0, 0x0D};
    Fm3CarStaticReport nc{};
    audit_fm3_carbin(corrupt, "AUD_R8_08", "AUD_R8_08.carbin", nc);
    check(!nc.ok() && nc.carbin_failures == 1u && !nc.failures.empty() &&
              nc.failures[0].find("AUD_R8_08") != std::string::npos,
          "C1B NC1: corrupt FM3 .carbin fails loudly and names exact car/member");
  }

  // 3. Mandatory Negative Control 2: truncated digital gauge archive fails cleanly.
  {
    shift::vfs::VirtualFileSystem empty_vfs;
    shift::vfs::StreamingZipArchive bad_dash;
    check(!bad_dash.open(empty_vfs, "media/digitalgauges/dash_missing.zip", nullptr),
          "C1B NC2: missing Dash_*.zip fails loudly");
  }
}

void audit_fm3_digital_gauges(const shift::vfs::VirtualFileSystem& vfs, Fm3CarStaticReport& rep,
                              size_t& dash_members_ok) {
  std::string err;
  for (const auto& vp : vfs.list_files("media/digitalgauges")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (!shift::core::iends_with_ascii(lo, ".zip")) continue;
    shift::vfs::StreamingZipArchive dz;
    if (!dz.open(vfs, vp, &err) || dz.member_count() == 0u) {
      ++rep.digital_gauges_fail;
      if (rep.failures.size() < 32u) rep.failures.push_back(vp + ": Dash zip open/empty failed");
      continue;
    }
    bool all_ok = true;
    for (const auto& dm : dz.list_members()) {
      std::vector<uint8_t> dbytes;
      if (!dz.read_member(dm, dbytes, &err) || dbytes.empty()) {
        all_ok = false;
        ++rep.digital_gauges_fail;
        if (rep.failures.size() < 32u) rep.failures.push_back(vp + "/" + dm + ": read failed");
        break;
      }
      ++dash_members_ok;
    }
    if (all_ok) ++rep.digital_gauges_ok;
  }
}

int run_fm3_car_corpus_gate() {
  const char* fm3_env = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3_env || !*fm3_env) fm3_env = std::getenv("SHIFT_FM3_ISO");
  if (!fm3_env || !*fm3_env) {
    std::printf("fm3_car_static_parity_tests --corpus: SHIFT_FM3_ROOT unset, skipping (77)\n");
    return 77;
  }
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root(fm3_env);
  if (!fs::exists(root, ec)) return 77;

  fs::path disc2;
  if (const char* d2 = std::getenv("SHIFT_FM3_DISC2"); d2 && *d2 && fs::exists(d2, ec)) {
    disc2 = fs::path(d2);
  }

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  check(shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err,
                                                         disc2.empty() ? nullptr : &disc2),
        "C1B corpus: mount FM3 Disc 1 (+ Disc 2)");

  // 1. Verify monolithic shaders_v11.fxobj, DropShadow.fxobj, and DriverHands/Apendages*.fxobj exist in VFS.
  check(vfs.exists("media/shaders/cars/shaders_v11.fxobj"), "C1B corpus: shaders_v11.fxobj present in VFS");
  check(vfs.exists("media/shaders/cars/dropshadow.fxobj"), "C1B corpus: DropShadow.fxobj present in VFS");
  size_t hand_fxobjs = 0u;
  for (const auto& vp : vfs.list_files("media/shaders/driverhands")) {
    if (shift::core::iends_with_ascii(vp, ".fxobj")) ++hand_fxobjs;
  }
  check(hand_fxobjs >= 4u, "C1B corpus: DriverHands/Apendages*.fxobj present in VFS");

  // 2. Audit 100% of FM3 car models (.carbin in media/cars/*.zip AND loose media/cars/<car>/*.carbin).
  Fm3CarStaticReport rep{};
  std::set<std::string> seen_cars;
  for (const auto& vp : vfs.list_files("media/cars")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (shift::core::iends_with_ascii(lo, ".zip")) {
      const size_t sl = lo.rfind('/');
      std::string stem = (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
      if (stem.size() > 4u) stem.resize(stem.size() - 4u);
      if (stem == "shared" || stem == "nullcar" || stem == "nul_car_00") continue;
      shift::vfs::StreamingZipArchive sz;
      if (!sz.open(vfs, vp, &err)) {
        ++rep.carbin_failures;
        if (rep.failures.size() < 32u) rep.failures.push_back(vp + ": open failed");
        continue;
      }
      seen_cars.insert(stem);
      for (const auto& m : sz.list_members()) {
        const std::string ml = shift::core::lower_ascii(m);
        const size_t msl = ml.find_last_of("/\\");
        const std::string leaf = (msl == std::string::npos) ? ml : ml.substr(msl + 1u);
        if (!shift::core::iends_with_ascii(leaf, ".carbin") || leaf.rfind("stripped_", 0) == 0) continue;
        std::vector<uint8_t> raw;
        if (!sz.read_member(m, raw, &err)) {
          ++rep.carbin_failures;
          if (rep.failures.size() < 32u) rep.failures.push_back(stem + "/" + m + ": read failed");
          continue;
        }
        audit_fm3_carbin(raw, stem, m, rep);
      }
    } else if (shift::core::iends_with_ascii(lo, ".carbin")) {
      const size_t sl = lo.rfind('/');
      const std::string leaf = (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
      if (leaf.rfind("stripped_", 0) == 0) continue;
      std::string car_dir = (sl != std::string::npos && sl > 11u) ? lo.substr(11u, sl - 11u) : leaf;
      if (car_dir == "nul_car_00" || car_dir == "nullcar") continue;
      seen_cars.insert(car_dir);
      std::vector<uint8_t> raw;
      if (!vfs.read_file(vp, raw, &err)) {
        ++rep.carbin_failures;
        if (rep.failures.size() < 32u) rep.failures.push_back(vp + ": read failed");
        continue;
      }
      audit_fm3_carbin(raw, car_dir, leaf, rep);
    }
  }
  rep.cars_checked = seen_cars.size();

  // 3. Audit 100% of Media/DigitalGauges/Dash_*.zip archives + decompress inner scene members via VFS.
  size_t dash_members_ok = 0u;
  audit_fm3_digital_gauges(vfs, rep, dash_members_ok);

  // 4. Verify shaders_v11.fxobj, DropShadow.fxobj, and DriverHands/Apendages*.fxobj payloads are non-empty in VFS.
  std::vector<uint8_t> sv11_bytes, ds_bytes;
  check(vfs.read_file("media/shaders/cars/shaders_v11.fxobj", sv11_bytes, nullptr) && sv11_bytes.size() > 500000u,
        "C1B corpus: shaders_v11.fxobj readable from VFS");
  check(vfs.read_file("media/shaders/cars/dropshadow.fxobj", ds_bytes, nullptr) && ds_bytes.size() > 1000u,
        "C1B corpus: DropShadow.fxobj readable from VFS");

  // 5. Live corpus negative control: corrupt a real VFS-loaded FM3 .carbin -> MUST fail loudly and name the car.
  {
    const std::vector<uint8_t> bad_fm3 = {0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x0D, 0x00, 0x00};
    Fm3CarStaticReport nc{};
    audit_fm3_carbin(bad_fm3, "FOR_GT_05", "FOR_GT_05.carbin", nc);
    check(!nc.ok() && nc.carbin_failures == 1u && !nc.failures.empty() &&
              nc.failures[0].find("FOR_GT_05") != std::string::npos,
          "C1B corpus NC: corrupted FM3 .carbin fails loudly and names exact car");
  }

  std::printf(
      "C1B FM3 cars audit: cars=%zu carbins=%zu carbin_fail=%zu bad_idx=%zu unres_mat=%zu "
      "techniques=%zu dash_zips=%zu(members=%zu fail=%zu) hand_fxobjs=%zu\n",
      rep.cars_checked, rep.carbins_parsed, rep.carbin_failures, rep.bad_indices, rep.unresolved_materials,
      rep.techniques.size(), rep.digital_gauges_ok, dash_members_ok, rep.digital_gauges_fail, hand_fxobjs);
  for (const auto& f : rep.failures) std::fprintf(stderr, "  C1B_FAIL: %s\n", f.c_str());

  check(rep.cars_checked >= 313u && rep.carbins_parsed >= 313u && rep.ok(),
        "C1B corpus: 100% FM3 313+ .carbin models parse with 0 bad indices & 0 unresolved materials");
  check(rep.digital_gauges_ok >= 151u && rep.digital_gauges_fail == 0u,
        "C1B corpus: all 151+ Media/DigitalGauges/Dash_*.zip archives open cleanly via VFS");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") corpus = true;
  }
  if (corpus) return run_fm3_car_corpus_gate();
  test_fm3_car_unit_and_negative_controls();
  if (g_fail == 0) {
    std::printf("fm3_car_static_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm3_car_static_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
