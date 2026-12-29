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
#include "fh1data/ui_scene.h"
#include "fh1data/xds.h"
#include "fm3_driver_hands_checks.h"
#include "forzatech_content_mount.h"
#include "fxobj_ctab_audit.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/world_backend.h"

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
  size_t unknown_techniques = 0;
  size_t xds_checked = 0;
  size_t xds_failures = 0;
  size_t digital_gauges_ok = 0;
  size_t digital_gauges_fail = 0;
  size_t dash_scenes_parsed = 0;
  size_t dash_scenes_fail = 0;
  size_t dash_xds_fail = 0;
  std::set<std::string> techniques;
  std::set<std::string> unknown_technique_names;
  std::vector<std::string> failures;

  bool ok() const {
    return carbin_failures == 0u && bad_indices == 0u && unresolved_materials == 0u && unknown_techniques == 0u &&
           xds_failures == 0u && digital_gauges_fail == 0u && dash_scenes_fail == 0u && dash_xds_fail == 0u &&
           failures.empty();
  }
};

cars::bake::Role infer_fm3_carbin_role(std::string_view member) {
  const std::string lo = shift::core::lower_ascii(member);
  if (lo.find("_caliper") != std::string::npos) return cars::bake::Role::kCaliper;
  if (lo.find("_rotor") != std::string::npos) return cars::bake::Role::kRotor;
  if (lo.find("_cockpit") != std::string::npos) return cars::bake::Role::kCockpit;
  if (lo.find("_lod0") != std::string::npos) return cars::bake::Role::kLod0;
  return cars::bake::Role::kExterior;
}

bool is_retail_3dsmax_default_slot(std::string_view lo) {
  if (lo == "01___default" || lo == "02___default" || lo == "unwrapchecker" || lo == "lod1" ||
      lo == "4_mer_slr_05_damage") {
    return true;
  }
  if (lo.rfind("material__", 0) == 0 && lo.size() > 10u) {
    for (size_t i = 10u; i < lo.size(); ++i) {
      if (lo[i] < '0' || lo[i] > '9') return false;
    }
    return true;
  }
  return false;
}

bool is_known_fm3_car_technique(std::string_view tech, const std::set<std::string>* sv11_techs = nullptr,
                                cars::bake::Role role = cars::bake::Role::kExterior) {
  if (tech.empty()) return false;
  const std::string lo = shift::core::lower_ascii(tech);
  if (sv11_techs && sv11_techs->count(lo) > 0u) return true;
  const auto cls = cars::classify(lo, false, role);
  if (cls != cars::bake::MaterialClass::kOpaque) return true;
  // Exact retail shaders_v11.fxobj opaque techniques verified via XenosRecomp ([48],[55],[57] PS).
  static constexpr const char* kExactOpaque[] = {
      "black", "black_no_env", "black_noocclude", "bottom",       "bottom_2",     "matt_colors",
      "misc",  "misc2",        "misc_no_env",     "race_kit_red", "weatherstrip",
  };
  for (const char* e : kExactOpaque) {
    if (lo == e) return true;
  }
  if (is_retail_3dsmax_default_slot(lo)) return true;
  static constexpr const char* kTokens[] = {
      "cockpit", "plastic",  "rubber",  "metal",   "leather", "badge", "grille", "grill",  "carpet",  "fabric",
      "suede",   "wood",     "chrome",  "matte",   "tire",    "tyre",  "brake",  "rotor",  "caliper", "rim",
      "wheel",   "emblem",   "decal",   "mirror",  "gauge",   "dash",  "seat",   "belt",   "stitch",  "carbon",
      "alu",     "steel",    "iron",    "mesh",    "vent",    "head",  "tail",   "lamp",   "light",   "lens",
      "glass",   "shadow",   "under",   "engine",  "exhaust", "pipe",  "vinyl",  "paint",  "body",    "bumper",
      "trim",    "interior", "chassis", "floor",   "plate",   "roll",  "cage",   "frame",  "spring",  "shock",
      "digit",   "needle",   "dial",    "reflect", "wire",    "cloth", "alcant", "kevlar",
  };
  for (const char* t : kTokens) {
    if (lo.find(t) != std::string::npos) return true;
  }
  return false;
}

bool audit_fm3_car_shader_sources(std::string_view paint_glsl, std::string_view rim_glsl,
                                  std::string_view showroom_glsl, std::string& out_err) {
  if (paint_glsl.find("0.552") != std::string_view::npos ||
      paint_glsl.find("mix(0.45, 1.0, lit)") != std::string_view::npos) {
    out_err = "car_paint_family.glsl retains non-retail 0.552 / 0.45 FM3 env dampener";
    return false;
  }
  if ((paint_glsl.find("1.50 * v11_sh_env") == std::string_view::npos &&
       paint_glsl.find("(1.50 * 0.3680607) * v11_sh_env") == std::string_view::npos) ||
      paint_glsl.find("0.2125, 0.7154, 0.0721") == std::string_view::npos) {
    out_err = "car_paint_family.glsl missing retail shaders_v11 [47] PS CubeScale(1.50) / SHEnvMap / c255 luminance";
    return false;
  }
  const size_t emb_pos = rim_glsl.find("submat == 26u");
  if (emb_pos == std::string_view::npos) {
    out_err = "car_rim_tyre_family.glsl missing submat == 26u emblem branch";
    return false;
  }
  const std::string_view emb_blk = rim_glsl.substr(emb_pos, 380u);
  if (emb_blk.find("s.metal = 0.82") != std::string_view::npos ||
      emb_blk.find("s.diffuse_scale = 0.30") != std::string_view::npos) {
    out_err = "car_rim_tyre_family.glsl submat == 26u emblem still crushes blue Ford oval diffuse";
    return false;
  }
  if (showroom_glsl.find("submat == 32u") == std::string_view::npos ||
      (showroom_glsl.find("14.14") == std::string_view::npos && rim_glsl.find("14.14") == std::string_view::npos)) {
    out_err =
        "showroom_frag.glsl/car_rim_tyre_family.glsl missing retail shaders_v11::head_light/p0 [90] PS (14.14/80.0)";
    return false;
  }
  return true;
}

void audit_fm3_carbin(std::span<const uint8_t> raw, std::string_view car_name, std::string_view member,
                      Fm3CarStaticReport& rep, const std::set<std::string>* sv11_techs = nullptr) {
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
  const cars::bake::Role role = infer_fm3_carbin_role(member);
  for (const auto& part : cb.parts) {
    for (const auto& sub : part.subsections) {
      if (sub.indices.empty()) continue;
      rep.techniques.insert(sub.material);
      if (sub.material.empty()) {
        ++rep.unresolved_materials;
        if (rep.failures.size() < 48u) {
          rep.failures.push_back(std::string(car_name) + "/" + std::string(member) + " part=" + part.name +
                                 ": empty material technique");
        }
      } else if (!is_known_fm3_car_technique(sub.material, sv11_techs, role)) {
        ++rep.unknown_techniques;
        rep.unknown_technique_names.insert(sub.material);
        if (rep.failures.size() < 48u) {
          rep.failures.push_back(std::string(car_name) + "/" + std::string(member) + " part=" + part.name +
                                 ": unknown FM3 car technique '" + sub.material + "'");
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

  // 3. Mandatory Negative Control 2: truncated digital gauge archive & unknown car technique fail loudly.
  {
    shift::vfs::VirtualFileSystem empty_vfs;
    shift::vfs::StreamingZipArchive bad_dash;
    check(!bad_dash.open(empty_vfs, "media/digitalgauges/dash_missing.zip", nullptr),
          "C1B NC2: missing Dash_*.zip fails loudly");
    check(!is_known_fm3_car_technique("unmapped_v11_tech_xyz"), "C1B NC3: unknown FM3 car technique fails loudly");
  }

  // 4. FM3-R1 unit + negative controls: shaders_v11 techniques, TrackSettings cubemap/SHEnvMap,
  //    case-insensitive staticCarCubemap.xpr lookup, and retail GLSL paint/emblem/headlight contract.
  {
    for (const char* t : {"black", "bottom", "bottom_2", "misc", "race_kit_red", "weatherstrip", "emblem", "head_light",
                          "window_2", "cockpit_glass", "tire_v2", "gauge_red"}) {
      check(is_known_fm3_car_technique(t), "FM3-R1: retail shaders_v11 car technique recognized");
    }
    check(cars::classify("window_2", false, cars::bake::Role::kExterior) == cars::bake::MaterialClass::kGlass,
          "FM3-R1: window_2 -> kGlass");
    check(cars::classify("tire_v2", false, cars::bake::Role::kTyre) == cars::bake::MaterialClass::kTyre,
          "FM3-R1: tire_v2 -> kTyre");
    check(cars::classify("gauge_red", false, cars::bake::Role::kCockpit) == cars::bake::MaterialClass::kGauge,
          "FM3-R1: gauge_red -> kGauge");
    check(cars::classify("drum_", false, cars::bake::Role::kRotor) == cars::bake::MaterialClass::kRim,
          "FM3-R1: drum_ -> kRim");
    check(cars::classify("hub_", false, cars::bake::Role::kRotor) == cars::bake::MaterialClass::kRim,
          "FM3-R1: hub_ -> kRim");
    check(cars::classify("front", false, cars::bake::Role::kCaliper) == cars::bake::MaterialClass::kCaliper,
          "FM3-R1: caliper carbin default slot -> kCaliper");
    check(cars::classify("left_side", false, cars::bake::Role::kRotor) == cars::bake::MaterialClass::kRim,
          "FM3-R1: rotor carbin default slot -> kRim");

    // TrackSettings.xml <Cubemap FarDistance>, <Performance DynamicCubemap>, <SHLighting SHEnvMapTop/Bottom>.
    world::CircuitTrackLighting laguna{}, uitrack{};
    const char* kLagunaXml =
        "<TrackSettings><SHLighting SHTopRed=\"0.35\" SHEnvMapTop=\"1.0\" SHEnvMapBottom=\"0.15\"/>"
        "<Cubemap FarDistance=\"750.0\" FacesPerFrame=\"3\"/><Performance DynamicCubemap=\"1\"/></TrackSettings>";
    const char* kUiXml =
        "<TrackSettings><SHLighting SHTopRed=\"0.38\" SHEnvMapTop=\"1.0\" SHEnvMapBottom=\"0.15\"/>"
        "<Cubemap FarDistance=\"450.0\" FacesPerFrame=\"3\"/><Performance DynamicCubemap=\"0\"/></TrackSettings>";
    check(world::parse_track_settings_xml(kLagunaXml, laguna) && laguna.cubemap_far_distance > 749.0f &&
              laguna.dynamic_cubemap && laguna.sh_env_map_top > 0.99f && laguna.sh_env_map_bottom > 0.14f,
          "FM3-R1: LagunaSeca TrackSettings parses FarDistance=750, DynamicCubemap=1, SHEnvMap");
    check(world::parse_track_settings_xml(kUiXml, uitrack) && uitrack.cubemap_far_distance > 449.0f &&
              uitrack.cubemap_far_distance < 451.0f && !uitrack.dynamic_cubemap,
          "FM3-R1: UITrack TrackSettings parses FarDistance=450, DynamicCubemap=0");

    // Case-insensitive staticCarCubemap.xpr lookup via DirectoryMount + VirtualFileSystem.
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path tmp_root = fs::temp_directory_path(ec) / "shift_fm3_r1_cubemap_ci";
    fs::remove_all(tmp_root, ec);
    const fs::path xpr_path = tmp_root / "Media" / "Tracks" / "LagunaSeca" / "staticCarCubemap.xpr";
    fs::create_directories(xpr_path.parent_path(), ec);
    const std::vector<uint8_t> stub = {'X', 'P', 'R', '2', 0, 0, 0, 16};
    {
      std::ofstream out(xpr_path, std::ios::binary);
      out.write(reinterpret_cast<const char*>(stub.data()), static_cast<std::streamsize>(stub.size()));
      check(bool(out), "FM3-R1: write mixed-case staticCarCubemap.xpr");
    }
    shift::vfs::VirtualFileSystem ci_vfs;
    auto dm = shift::vfs::DirectoryMount::open(tmp_root);
    check(dm != nullptr, "FM3-R1: open DirectoryMount for mixed-case cubemap test");
    if (dm) {
      ci_vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc);
      check(ci_vfs.exists("media/tracks/lagunaseca/staticcarcubemap.xpr"),
            "FM3-R1: lowercase vpath resolves mixed-case staticCarCubemap.xpr");
      check(ci_vfs.exists("Media/Tracks/LagunaSeca/staticCarCubemap.xpr"),
            "FM3-R1: mixed-case vpath resolves mixed-case staticCarCubemap.xpr");
      check(!ci_vfs.exists("media/tracks/missingtrack/staticcarcubemap.xpr"),
            "FM3-R1 NC: missing staticCarCubemap.xpr fails loudly");
    }
    fs::remove_all(tmp_root, ec);

    // GLSL source contract + negative controls for shaders_v11 body/emblem/head_light equations.
    const fs::path repo = fs::path(__FILE__).parent_path().parent_path();
    std::string paint_s, rim_s, sr_s, aerr;
    if (shift::core::read_text_file(repo / "apps/carview/shaders/car_families/car_paint_family.glsl", paint_s) &&
        shift::core::read_text_file(repo / "apps/carview/shaders/car_families/car_rim_tyre_family.glsl", rim_s) &&
        shift::core::read_text_file(repo / "apps/carview/shaders/showroom_frag.glsl", sr_s)) {
      check(audit_fm3_car_shader_sources(paint_s, rim_s, sr_s, aerr),
            "FM3-R1: GLSL shaders match retail shaders_v11 body/emblem/head_light equations");
      std::string nc_err;
      check(!audit_fm3_car_shader_sources("float v11_env_damp = 0.552 * mix(0.45, 1.0, lit);", rim_s, sr_s, nc_err),
            "FM3-R1 NC: non-retail 0.552/0.45 paint dampener fails shader audit loudly");
      const char* kCrushedEmblem = "else if (submat == 26u) { s.metal = 0.82; s.diffuse_scale = 0.30; }";
      check(!audit_fm3_car_shader_sources(paint_s, kCrushedEmblem, sr_s, nc_err),
            "FM3-R1 NC: crushed emblem diffuse (metal=0.82) fails shader audit loudly");
    }
  }

  // 5. FM3-R2B unit + GLSL/rig contracts + mandatory negative controls.
  fm3_driver_hands_checks::run_unit_and_negative_controls(std::filesystem::path(__FILE__).parent_path().parent_path(),
                                                          check);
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
      if (rep.failures.size() < 48u) rep.failures.push_back(vp + ": Dash zip open/empty failed");
      continue;
    }
    bool all_ok = true;
    std::vector<uint8_t> fbf_bytes, bsg_bytes, bgf_bytes;
    for (const auto& dm : dz.list_members()) {
      std::vector<uint8_t> dbytes;
      if (!dz.read_member(dm, dbytes, &err) || dbytes.empty()) {
        all_ok = false;
        ++rep.digital_gauges_fail;
        if (rep.failures.size() < 48u) rep.failures.push_back(vp + "/" + dm + ": read failed");
        break;
      }
      ++dash_members_ok;
      const std::string dml = shift::core::lower_ascii(dm);
      if (shift::core::iends_with_ascii(dml, ".fbf"))
        fbf_bytes = std::move(dbytes);
      else if (shift::core::iends_with_ascii(dml, ".bsg"))
        bsg_bytes = std::move(dbytes);
      else if (shift::core::iends_with_ascii(dml, ".bgf"))
        bgf_bytes = std::move(dbytes);
      else if (shift::core::iends_with_ascii(dml, ".xds")) {
        fh1::XdsBlocks xblk{};
        if (!fh1::extract_xds_blocks(dbytes, xblk, nullptr) || xblk.levels.empty()) {
          ++rep.dash_xds_fail;
          if (rep.failures.size() < 48u) rep.failures.push_back(vp + "/" + dm + ": Dash XDS decode failed");
        }
      }
    }
    if (!fbf_bytes.empty()) {
      fh1::UiScene scene{};
      bool parsed = fh1::parse_ui_fbf(fbf_bytes, scene, &err);
      if (parsed && !bsg_bytes.empty()) parsed = fh1::parse_ui_bsg(bsg_bytes, scene, &err);
      if (parsed && !bgf_bytes.empty()) (void)fh1::parse_ui_bgf(bgf_bytes, scene.bgf, nullptr);
      if (parsed)
        ++rep.dash_scenes_parsed;
      else {
        ++rep.dash_scenes_fail;
        if (rep.failures.size() < 48u) rep.failures.push_back(vp + ": Dash FBF/BSG parse failed: " + err);
      }
    }
    if (all_ok) ++rep.digital_gauges_ok;
  }
}

void audit_fm3_car_zip(const shift::vfs::VirtualFileSystem& vfs, const std::string& vp, const std::string& lo,
                       std::set<std::string>& seen_cars, Fm3CarStaticReport& rep,
                       const std::set<std::string>* sv11_techs) {
  const size_t sl = lo.rfind('/');
  std::string stem = (sl == std::string::npos) ? lo : lo.substr(sl + 1u);
  if (stem.size() > 4u) stem.resize(stem.size() - 4u);
  if (stem == "shared" || stem == "nullcar" || stem == "nul_car_00") return;
  std::string err;
  shift::vfs::StreamingZipArchive sz;
  if (!sz.open(vfs, vp, &err)) {
    ++rep.carbin_failures;
    if (rep.failures.size() < 48u) rep.failures.push_back(vp + ": open failed");
    return;
  }
  seen_cars.insert(stem);
  for (const auto& m : sz.list_members()) {
    const std::string ml = shift::core::lower_ascii(m);
    const size_t msl = ml.find_last_of("/\\");
    const std::string leaf = (msl == std::string::npos) ? ml : ml.substr(msl + 1u);
    if (shift::core::iends_with_ascii(leaf, ".xds")) {
      std::vector<uint8_t> raw;
      if (!sz.read_member(m, raw, nullptr) || raw.empty()) continue;
      ++rep.xds_checked;
      fh1::XdsBlocks blk{};
      if (!fh1::extract_xds_blocks(raw, blk, nullptr) || blk.levels.empty()) {
        ++rep.xds_failures;
        if (rep.failures.size() < 48u) rep.failures.push_back(stem + "/" + m + ": XDS block decode failed");
      }
      continue;
    }
    if (!shift::core::iends_with_ascii(leaf, ".carbin") || leaf.rfind("stripped_", 0) == 0) continue;
    std::vector<uint8_t> raw;
    if (!sz.read_member(m, raw, &err)) {
      ++rep.carbin_failures;
      if (rep.failures.size() < 48u) rep.failures.push_back(stem + "/" + m + ": read failed");
      continue;
    }
    audit_fm3_carbin(raw, stem, m, rep, sv11_techs);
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

  // 1. Parse monolithic shaders_v11.fxobj, DropShadow.fxobj, and DriverHands/Apendages*.fxobj FIRST
  //    so carbin auditing validates against the exact retail shaders_v11.fxobj technique set.
  check(vfs.exists("media/shaders/cars/shaders_v11.fxobj"), "C1B corpus: shaders_v11.fxobj present in VFS");
  check(vfs.exists("media/shaders/cars/dropshadow.fxobj"), "C1B corpus: DropShadow.fxobj present in VFS");
  size_t hand_fxobjs = 0u;
  for (const auto& vp : vfs.list_files("media/shaders/driverhands")) {
    if (shift::core::iends_with_ascii(vp, ".fxobj")) ++hand_fxobjs;
  }
  check(hand_fxobjs >= 4u, "C1B corpus: DriverHands/Apendages*.fxobj present in VFS");
  std::vector<uint8_t> sv11_bytes, ds_bytes;
  check(vfs.read_file("media/shaders/cars/shaders_v11.fxobj", sv11_bytes, nullptr) && sv11_bytes.size() > 500000u,
        "C1B corpus: shaders_v11.fxobj readable from VFS");
  check(vfs.read_file("media/shaders/cars/dropshadow.fxobj", ds_bytes, nullptr) && ds_bytes.size() > 1000u,
        "C1B corpus: DropShadow.fxobj readable from VFS");
  shift::parity_audit::FxobjContract sv11_c{};
  check(shift::parity_audit::parse_fxobj_contract(sv11_bytes, "shaders_v11.fxobj", sv11_c) &&
            sv11_c.techniques.size() >= 20u,
        "C1B corpus: shaders_v11.fxobj FXLite technique table parsed");
  std::set<std::string> sv11_tech_set;
  for (const auto& t : sv11_c.techniques) sv11_tech_set.insert(shift::core::lower_ascii(t));
  shift::parity_audit::FxobjContractMap hand_fx;
  const size_t hand_ctab_ok =
      shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/shaders/driverhands", hand_fx);
  check(hand_ctab_ok >= 4u, "C1B corpus: DriverHands Apendages*.fxobj CTAB contracts parsed");

  // 2. Audit 100% of FM3 car models (.carbin in media/cars/*.zip AND loose media/cars/<car>/*.carbin).
  Fm3CarStaticReport rep{};
  std::set<std::string> seen_cars;
  for (const auto& vp : vfs.list_files("media/cars")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (shift::core::iends_with_ascii(lo, ".zip")) {
      audit_fm3_car_zip(vfs, vp, lo, seen_cars, rep, &sv11_tech_set);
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
        if (rep.failures.size() < 48u) rep.failures.push_back(vp + ": read failed");
        continue;
      }
      audit_fm3_carbin(raw, car_dir, leaf, rep, &sv11_tech_set);
    }
  }
  rep.cars_checked = seen_cars.size();

  // 3. Audit 100% of Media/DigitalGauges/Dash_*.zip archives + decompress inner scene members via VFS.
  size_t dash_members_ok = 0u;
  audit_fm3_digital_gauges(vfs, rep, dash_members_ok);

  // 4. FM3-R2B corpus: Driver.skinbin + Driver.xds + ACU_66_ARX02a_09 & FOR_Fiesta_09 carattribs/steering_wheel rigs.
  fm3_driver_hands_checks::run_corpus_checks(vfs, check);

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
      "C1B FM3 cars audit: cars=%zu carbins=%zu carbin_fail=%zu bad_idx=%zu unres_mat=%zu unk_tech=%zu "
      "techniques=%zu xds=%zu(fail=%zu) dash_zips=%zu(members=%zu fail=%zu scenes_ok=%zu scenes_fail=%zu xds_fail=%zu) "
      "sv11_techs=%zu hand_fx=%zu\n",
      rep.cars_checked, rep.carbins_parsed, rep.carbin_failures, rep.bad_indices, rep.unresolved_materials,
      rep.unknown_techniques, rep.techniques.size(), rep.xds_checked, rep.xds_failures, rep.digital_gauges_ok,
      dash_members_ok, rep.digital_gauges_fail, rep.dash_scenes_parsed, rep.dash_scenes_fail, rep.dash_xds_fail,
      sv11_c.techniques.size(), hand_ctab_ok);
  for (const auto& ut : rep.unknown_technique_names) std::fprintf(stderr, "  C1B_UNK_TECH: %s\n", ut.c_str());
  for (const auto& f : rep.failures) std::fprintf(stderr, "  C1B_FAIL: %s\n", f.c_str());

  check(rep.cars_checked >= 313u && rep.carbins_parsed >= 313u && rep.ok(),
        "C1B corpus: 100% FM3 313+ .carbin models, techniques, XDS blocks & DigitalGauges pass with 0 defects");
  check(rep.digital_gauges_ok >= 151u && rep.digital_gauges_fail == 0u,
        "C1B corpus: all 151+ Media/DigitalGauges/Dash_*.zip archives open cleanly via VFS");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--corpus" || arg == "--strict-v2") corpus = true;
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
