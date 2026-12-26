// Wave 1 Gate L1B: Xbox 360 FH2 100% .carbin (minor 0x11), livery masks, and
// car .fxobj technique static parity gate with mandatory negative controls.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "cars/bake.h"
#include "cars/livery.h"
#include "fh1data/carbin.h"
#include "fh1data/xds.h"
#include "fxobj_ctab_audit.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

struct CarStaticAuditReport {
  size_t cars_checked = 0;
  size_t carbins_parsed = 0;
  size_t carbin_failures = 0;
  size_t bad_index_count = 0;
  size_t unresolved_materials = 0;
  size_t unknown_techniques = 0;
  size_t draw_list_coverage_fail = 0;
  size_t xds_checked = 0;
  size_t xds_failures = 0;
  size_t livery_masks_loaded = 0;
  std::set<std::string> techniques;
  std::set<std::string> unknown_technique_names;
  std::vector<std::string> failures;

  bool ok() const {
    return carbin_failures == 0u && bad_index_count == 0u && unresolved_materials == 0u && unknown_techniques == 0u &&
           draw_list_coverage_fail == 0u && xds_failures == 0u && failures.empty();
  }
};

bool is_known_car_technique(std::string_view tech) {
  if (tech.empty()) return false;
  const std::string lo = shift::core::lower_ascii(tech);
  const auto cls = cars::classify(lo, false, cars::bake::Role::kExterior);
  if (cls != cars::bake::MaterialClass::kOpaque) return true;
  static constexpr const char* kKnownOpaqueTokens[] = {
      "cockpit", "plastic", "rubber", "metal",    "leather", "badge",   "grille",  "grill",   "carpet",  "fabric",
      "suede",   "wood",    "chrome", "matte",    "tire",    "tyre",    "brake",   "rotor",   "caliper", "rim",
      "wheel",   "emblem",  "decal",  "mirror",   "gauge",   "dash",    "seat",    "belt",    "stitch",  "carbon",
      "kevlar",  "alu",     "steel",  "iron",     "mesh",    "vent",    "head",    "tail",    "lamp",    "light",
      "lens",    "glass",   "shadow", "under",    "engine",  "exhaust", "muffler", "pipe",    "vinyl",   "paint",
      "body",    "bumper",  "trim",   "interior", "chassis", "floor",   "plate",   "license", "roll",    "cage",
      "frame",   "spring",  "shock",  "strut",
  };
  for (const char* tok : kKnownOpaqueTokens) {
    if (lo.find(tok) != std::string::npos) return true;
  }
  return false;
}

void audit_carbin_bytes(std::span<const uint8_t> bytes, std::string_view car_name, std::string_view member_name,
                        CarStaticAuditReport& report) {
  fh1::Carbin carbin{};
  std::string err;
  if (!fh1::parse_carbin(bytes, carbin, &err)) {
    ++report.carbin_failures;
    if (report.failures.size() < 48u) {
      report.failures.push_back(std::string(car_name) + "/" + std::string(member_name) + ": parse_carbin: " + err);
    }
    return;
  }
  ++report.carbins_parsed;
  const size_t bad = fh1::carbin_bad_indices(carbin);
  if (bad > 0u) {
    report.bad_index_count += bad;
    if (report.failures.size() < 48u) {
      report.failures.push_back(std::string(car_name) + "/" + std::string(member_name) +
                                ": bad_indices=" + std::to_string(bad));
    }
  }
  const std::string ml = shift::core::lower_ascii(member_name);
  if (ml.find("cockpit") != std::string::npos && !carbin.parts.empty() && !fh1::carbin_draw_lists_cover(carbin)) {
    ++report.draw_list_coverage_fail;
    if (report.failures.size() < 48u) {
      report.failures.push_back(std::string(car_name) + "/" + std::string(member_name) +
                                ": cockpit draw-list visibility coverage incomplete");
    }
  }
  for (const auto& part : carbin.parts) {
    for (const auto& sub : part.subsections) {
      if (sub.indices.empty()) continue;
      report.techniques.insert(sub.material);
      if (sub.material.empty()) {
        ++report.unresolved_materials;
        if (report.failures.size() < 48u) {
          report.failures.push_back(std::string(car_name) + "/" + std::string(member_name) + " part=" + part.name +
                                    ": empty material technique");
        }
      } else if (!is_known_car_technique(sub.material)) {
        ++report.unknown_techniques;
        report.unknown_technique_names.insert(sub.material);
        if (report.failures.size() < 48u) {
          report.failures.push_back(std::string(car_name) + "/" + std::string(member_name) + " part=" + part.name +
                                    ": unknown car technique '" + sub.material + "'");
        }
      }
    }
  }
}

void test_fh2_car_unit_and_negative_controls() {
  // 1. Verify FH2 car shader techniques classify cleanly.
  check(cars::classify("body", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kPaint,
        "L1B: body -> kPaint");
  check(cars::classify("Bentley_paint", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kPaint,
        "L1B: Bentley_paint -> kPaint");
  check(cars::classify("window", true, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kGlass,
        "L1B: window -> kGlass");
  check(cars::classify("cockpit_anodized_aluminum", false, cars::bake::Role::kCockpit) !=
            cars::bake::MaterialClass::kPaint,
        "L1B: cockpit_anodized_aluminum is non-paint interior");
  check(is_known_car_technique("cockpit_bump_leather"), "L1B: cockpit_bump_leather recognized");

  // 2. Mandatory Negative Control 1: corrupt .carbin payload MUST fail loudly and name the car/member.
  {
    const std::vector<uint8_t> corrupt = {0x00, 0x00, 0x00, 0x05, 0xDE, 0xAD, 0xBE, 0xEF};
    CarStaticAuditReport nc{};
    audit_carbin_bytes(corrupt, "LAM_Huracan_15", "LAM_Huracan_15.carbin", nc);
    check(!nc.ok() && nc.carbin_failures == 1u && !nc.failures.empty() &&
              nc.failures[0].find("LAM_Huracan_15") != std::string::npos,
          "L1B NC1: corrupt .carbin fails loudly and names exact car/member");
  }

  // 3. Mandatory Negative Control 2: empty or unmapped technique name MUST be rejected.
  check(!is_known_car_technique(""), "L1B NC2a: empty technique fails loudly");
  check(!is_known_car_technique("unmapped_fxobj_xyz_99"), "L1B NC2b: unknown car technique fails loudly");
}

void audit_fh2_car_zip(const shift::vfs::VirtualFileSystem& vfs, const std::string& zp, CarStaticAuditReport& rep,
                       std::vector<uint8_t>& first_carbin_raw, std::string& first_car_name) {
  const size_t sl = zp.rfind('/');
  std::string car_stem = (sl == std::string::npos) ? zp : zp.substr(sl + 1u);
  if (car_stem.size() > 4u) car_stem.resize(car_stem.size() - 4u);
  if (car_stem == "shared" || car_stem == "nullcar" || car_stem == "nul_car_00") return;

  std::string err;
  shift::vfs::StreamingZipArchive sz;
  if (!sz.open(vfs, zp, &err)) {
    ++rep.carbin_failures;
    rep.failures.push_back(zp + ": open failed: " + err);
    return;
  }
  ++rep.cars_checked;
  for (const auto& m : sz.list_members()) {
    const std::string ml = shift::core::lower_ascii(m);
    const size_t msl = ml.find_last_of("/\\");
    const std::string leaf = (msl == std::string::npos) ? ml : ml.substr(msl + 1u);
    if (shift::core::iends_with_ascii(leaf, ".carbin") && leaf.rfind("stripped_", 0) != 0) {
      std::vector<uint8_t> raw;
      if (!sz.read_member(m, raw, &err)) {
        ++rep.carbin_failures;
        if (rep.failures.size() < 48u) rep.failures.push_back(car_stem + "/" + m + ": read failed");
        continue;
      }
      if (first_carbin_raw.empty()) {
        first_carbin_raw = raw;
        first_car_name = car_stem;
      }
      audit_carbin_bytes(raw, car_stem, m, rep);
    } else if (shift::core::iends_with_ascii(leaf, ".xds")) {
      std::vector<uint8_t> raw;
      fh1::XdsBlocks blocks{};
      if (!sz.read_member(m, raw, nullptr) || raw.empty()) continue;
      ++rep.xds_checked;
      if (!fh1::extract_xds_blocks(raw, blocks, nullptr) || blocks.levels.empty() || blocks.header.width == 0u ||
          blocks.header.height == 0u) {
        ++rep.xds_failures;
        if (rep.failures.size() < 48u) rep.failures.push_back(car_stem + "/" + m + ": XDS block decode failed");
      }
    }
  }
  if (rep.livery_masks_loaded < 25u) {
    cars::LiveryMaskSet masks;
    if (cars::load_livery_masks_for_car_from_vfs(vfs, car_stem, masks, nullptr) && !masks.empty()) {
      ++rep.livery_masks_loaded;
    }
  }
}

int run_fh2_car_corpus_gate() {
  const char* iso_env = std::getenv("SHIFT_FH2_ISO");
  if (!iso_env || !*iso_env) iso_env = std::getenv("SHIFT_FH2_ROOT");
  if (!iso_env || !*iso_env) {
    std::printf("fh2_car_static_parity_tests --corpus: SHIFT_FH2_ISO/SHIFT_FH2_ROOT unset, skipping (77)\n");
    return 77;
  }
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root(iso_env);
  if (!fs::exists(root, ec)) return 77;

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (fs::is_regular_file(root, ec) && shift::core::iends_with_ascii(root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(root, &err);
    check(iso != nullptr, "L1B corpus: open FH2 ISO");
    if (!iso) return 1;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc, 0);
  } else {
    auto dm = shift::vfs::DirectoryMount::open(root, &err);
    check(dm != nullptr, "L1B corpus: open FH2 directory");
    if (!dm) return 1;
    vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);
  }
  if (const char* tu_env = std::getenv("SHIFT_FH2_TU"); tu_env && *tu_env && fs::exists(tu_env, ec)) {
    shift::vfs::TitleUpdateMountStats st{};
    (void)shift::vfs::mount_title_update_path(vfs, fs::path(tu_env), st, 30, nullptr);
  }

  CarStaticAuditReport rep{};
  std::vector<std::string> car_zips;
  for (const auto& vp : vfs.list_files("media/cars")) {
    if (shift::core::iends_with_ascii(vp, ".zip")) car_zips.push_back(vp);
  }
  check(!car_zips.empty(), "L1B corpus: discovered FH2 car zips in VFS");

  std::vector<uint8_t> first_carbin_raw;
  std::string first_car_name;
  for (const auto& zp : car_zips) audit_fh2_car_zip(vfs, zp, rep, first_carbin_raw, first_car_name);

  // Live corpus negative control: corrupt a real VFS-loaded FH2 .carbin -> MUST fail loudly and name the car.
  if (!first_carbin_raw.empty()) {
    std::vector<uint8_t> bad_raw(first_carbin_raw.begin(),
                                 first_carbin_raw.begin() + std::min<size_t>(first_carbin_raw.size(), 16u));
    bad_raw[0] ^= 0xFFu;
    CarStaticAuditReport nc{};
    audit_carbin_bytes(bad_raw, first_car_name, first_car_name + ".carbin", nc);
    check(!nc.ok() && nc.carbin_failures == 1u && !nc.failures.empty() &&
              nc.failures[0].find(first_car_name) != std::string::npos,
          "L1B corpus NC: corrupted real FH2 .carbin fails loudly and names exact car");
  }

  // Verify FH2 car + DriverHands .fxobj CTAB contracts in VFS.
  shift::parity_audit::FxobjContractMap car_fx, hand_fx;
  const size_t fh2_car_fxobjs = shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/shaders/cars", car_fx);
  const size_t fh2_hand_fxobjs =
      shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/shaders/driverhands", hand_fx);

  std::printf(
      "L1B FH2 cars audit: zips=%zu cars=%zu carbins=%zu carbin_fail=%zu bad_idx=%zu unres_mat=%zu "
      "unk_tech=%zu draw_cov_fail=%zu techniques=%zu xds=%zu(fail=%zu) livery_masks=%zu car_fx=%zu hand_fx=%zu\n",
      car_zips.size(), rep.cars_checked, rep.carbins_parsed, rep.carbin_failures, rep.bad_index_count,
      rep.unresolved_materials, rep.unknown_techniques, rep.draw_list_coverage_fail, rep.techniques.size(),
      rep.xds_checked, rep.xds_failures, rep.livery_masks_loaded, fh2_car_fxobjs, fh2_hand_fxobjs);
  for (const auto& ut : rep.unknown_technique_names) std::fprintf(stderr, "  L1B_UNK_TECH: %s\n", ut.c_str());
  for (const auto& f : rep.failures) std::fprintf(stderr, "  L1B_FAIL: %s\n", f.c_str());
  check(rep.cars_checked >= 200u && rep.carbins_parsed >= 400u && rep.ok(),
        "L1B corpus: 100% FH2 .carbin models, techniques, cockpit draw-lists & XDS blocks pass with 0 defects");
  check(rep.livery_masks_loaded > 0u && fh2_car_fxobjs >= 100u && fh2_hand_fxobjs >= 2u,
        "L1B corpus: VFS livery masks loaded and FH2 car + DriverHands .fxobj CTAB contracts parsed");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--corpus" || arg == "--strict-v2") corpus = true;
  }
  if (corpus) return run_fh2_car_corpus_gate();
  test_fh2_car_unit_and_negative_controls();
  if (g_fail == 0) {
    std::printf("fh2_car_static_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_car_static_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
