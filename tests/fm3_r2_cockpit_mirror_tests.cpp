// Wave P1-C Slice FM3-R2 regression + corpus tests & negative controls:
// 1. Exterior-vs-cockpit interior part split (FOR_Fiesta_09 & FM3 cars): prevents
//    `_cockpit.carbin` bright console geometry from leaking into exterior chase/showroom views
//    while preserving full high-detail cockpit rendering in cockpit camera and FH1/FH2 interiors.
// 2. Cockpit rearview & side mirror camera handedness normalization + RDLINE_* road marking
//    preservation in world_draw_grid::query_env_radius (with negative controls).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "fh1data/carbin.h"
#include "forzatech_content_mount.h"
#include "render/showroom_cockpit_vis.h"
#include "render/showroom_mirror_override.h"
#include "render/world_draw_grid.h"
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

struct FakePart {
  std::string name;
  bool is_placeholder = false;
};

void test_cockpit_exterior_partition_unit() {
  // Synthetic FM3 car (like FOR_Fiesta_09): _lod0 omits `interior`, while both `_cockpit`
  // (bright white console) and exterior `.carbin` (dark exterior tub) provide real `interior`.
  const std::set<std::string> body_names = {"body", "glassf", "glassr", "hood"};
  const std::set<std::string> body_real = body_names;
  const std::vector<FakePart> cockpit_parts = {
      {"interior", false},  {"steering_wheel", false}, {"speed_min", false},   {"speed_mid", false},
      {"speed_max", false}, {"mirrorMiddle", false},   {"placeholderX", true},
  };
  const std::vector<FakePart> exterior_parts = {
      {"body", false},
      {"interior", false},
      {"glassr", false},
  };
  std::vector<std::string> skipped;
  const auto split = carview::partition_cockpit_exterior_parts(
      cockpit_parts, &exterior_parts, body_names, body_real, [](const FakePart& p) { return p.is_placeholder; },
      [](const std::string&) { return false; }, &skipped, "FOR_Fiesta_09_cockpit");

  check(split.cockpit_only_parts.size() == 1u && split.cockpit_only_parts[0] == "interior",
        "FM3-R2 unit: cockpit interior routed to cockpit_only_parts (lod_group=4)");
  check(split.exterior_only_parts.size() == 1u && split.exterior_only_parts[0] == "interior",
        "FM3-R2 unit: exterior dark interior routed to exterior_only_parts (lod_group=5)");
  check(split.split_lower_names.count("interior") == 1u,
        "FM3-R2 unit: interior recorded in split_lower_names to prevent stand-in duplication");
  check(std::find(split.shared_cockpit_parts.begin(), split.shared_cockpit_parts.end(), "interior") ==
            split.shared_cockpit_parts.end(),
        "FM3-R2 unit: cockpit interior NOT leaked into shared_cockpit_parts");
  check(std::find(split.shared_cockpit_parts.begin(), split.shared_cockpit_parts.end(), "mirrorMiddle") !=
            split.shared_cockpit_parts.end(),
        "FM3-R2 unit: cockpit-only mirrorMiddle stays in shared_cockpit_parts");

  // Exterior chase view (!cockpit_camera_active): cockpit-only (4) skipped, exterior-only (5) drawn.
  check(carview::showroom_lod_group_skipped(carview::kLodGroupCockpitOnly, false, false, false),
        "FM3-R2 unit: exterior chase skips kLodGroupCockpitOnly (4)");
  check(!carview::showroom_lod_group_skipped(carview::kLodGroupExteriorOnly, false, false, false),
        "FM3-R2 unit: exterior chase draws kLodGroupExteriorOnly (5)");
  // Cockpit camera (cockpit_camera_active): cockpit-only (4) drawn, exterior-only (5) skipped.
  check(!carview::showroom_lod_group_skipped(carview::kLodGroupCockpitOnly, false, false, true),
        "FM3-R2 unit: cockpit camera draws kLodGroupCockpitOnly (4)");
  check(carview::showroom_lod_group_skipped(carview::kLodGroupExteriorOnly, false, false, true),
        "FM3-R2 unit: cockpit camera skips kLodGroupExteriorOnly (5)");
  // Android drive LOD1 mode already draws full exterior at group 2 -> skip group 5 to avoid double draw.
  check(carview::showroom_lod_group_skipped(carview::kLodGroupExteriorOnly, true, true, false),
        "FM3-R2 unit: Android LOD1 drive mode skips kLodGroupExteriorOnly (5)");

  // Negative control: if cockpit interior were wrongly tagged kLodGroupShared (0), exterior chase would NOT skip it.
  check(!carview::showroom_lod_group_skipped(carview::kLodGroupShared, false, false, false),
        "FM3-R2 NC: tagging cockpit interior as kLodGroupShared leaks into exterior chase view");

  // FH1/FH2 regression guard: when body (_lod0) ALREADY has real `interior`, cockpit's `interior` is skipped
  // and neither cockpit_only_parts nor exterior_only_parts steals it.
  const std::set<std::string> fh1_body = {"body", "interior", "glassr"};
  const auto fh1_split = carview::partition_cockpit_exterior_parts(
      cockpit_parts, &exterior_parts, fh1_body, fh1_body, [](const FakePart& p) { return p.is_placeholder; },
      [](const std::string&) { return false; });
  check(fh1_split.cockpit_only_parts.empty() && fh1_split.exterior_only_parts.empty(),
        "FM3-R2 FH1/FH2 guard: real LOD0 body interior is preserved untouched");

  // VIP_Viper_13 headlight split + case-insensitive exterior dedup (headlightL + headlightl -> 1 exterior draw).
  const std::vector<FakePart> viper_cp = {{"headlightL", false}, {"headlightR", false}, {"hooda", false}};
  const std::vector<FakePart> viper_ext = {
      {"headlightL", false}, {"headlightl", false}, {"headlightR", false}, {"hooda", false}};
  const std::set<std::string> viper_body = {"body", "glasslhl", "glassrhl"};
  const auto vsplit = carview::partition_cockpit_exterior_parts(
      viper_cp, &viper_ext, viper_body, viper_body, [](const FakePart& p) { return p.is_placeholder; },
      [](const std::string&) { return false; });
  check(vsplit.cockpit_only_parts.size() == 2u && vsplit.exterior_only_parts.size() == 2u,
        "BUG2A-HL-SPLIT: headlightL/R split to exterior .carbin LOD1+lights.xds and duplicate headlightl is deduped");
  check(vsplit.shared_cockpit_parts.size() == 1u && vsplit.shared_cockpit_parts[0] == "hooda",
        "BUG2A-HL-SPLIT-NC: hooda stays in shared_cockpit_parts at full LOD0");
}

std::array<double, 3> cross3(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double dot3(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

std::array<double, 3> norm3(const std::array<double, 3>& a) {
  const double l = std::sqrt(dot3(a, a));
  return {a[0] / l, a[1] / l, a[2] / l};
}

double tri_ndc_signed_area(const double vp[16], const std::array<double, 3>& q0, const std::array<double, 3>& q1,
                           const std::array<double, 3>& q2, double& out_ndc_y0, double& out_ndc_x0) {
  auto proj = [&](const std::array<double, 3>& p) -> std::array<double, 2> {
    const double cx = vp[0] * p[0] + vp[4] * p[1] + vp[8] * p[2] + vp[12];
    const double cy = vp[1] * p[0] + vp[5] * p[1] + vp[9] * p[2] + vp[13];
    const double cw = vp[3] * p[0] + vp[7] * p[1] + vp[11] * p[2] + vp[15];
    return {cx / cw, cy / cw};
  };
  const auto a = proj(q0);
  const auto b = proj(q1);
  const auto c = proj(q2);
  out_ndc_x0 = a[0];
  out_ndc_y0 = a[1];
  return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
}

void test_mirror_handedness_and_road_grid() {
  // Exact FM3 04_cockpit_gauge_mirror main camera VP (CrownJewel/ribbon_04 frame 2283).
  const double vp_main[16] = {-1.1771,     -0.0367087, 1.61509e-06, -0.129205, 0.0274514,   -2.10832,
                              5.26276e-07, -0.0421015, 0.153133,    0.095784,  1.23842e-05, -0.990724,
                              158.668,     21.6993,    0.253639,    -290.852};
  const std::array<double, 3> car_pos = {95.2511, -6.27448, -305.813};
  const std::array<double, 3> rz = norm3({-0.12934, -0.04533, -0.99057});  // car forward
  const std::array<double, 3> ry = norm3({0.01676, 0.99871, -0.04789});    // car up (orthogonal to rz)
  const std::array<double, 3> rx = norm3(cross3(ry, rz));                  // car left/right RH basis
  const std::array<double, 3> ry_orth = cross3(rz, rx);

  // Car model_to_world M_d (det=-1: model +Z = rear = -rz) & inverse M_inv_d.
  double m_d[16]{};
  double m_inv_d[16]{};
  for (int r = 0; r < 3; ++r) {
    m_d[0 * 4 + r] = rx[size_t(r)];
    m_d[1 * 4 + r] = ry_orth[size_t(r)];
    m_d[2 * 4 + r] = -rz[size_t(r)];
    m_d[3 * 4 + r] = car_pos[size_t(r)];
  }
  m_d[15] = 1.0;
  for (int c = 0; c < 3; ++c) {
    for (int r = 0; r < 3; ++r) m_inv_d[c * 4 + r] = m_d[r * 4 + c];
  }
  for (int r = 0; r < 3; ++r) {
    m_inv_d[12 + r] = -(m_inv_d[0 + r] * car_pos[0] + m_inv_d[4 + r] * car_pos[1] + m_inv_d[8 + r] * car_pos[2]);
  }
  m_inv_d[15] = 1.0;

  // Reconstruct cobalt-shift's inverted-handedness mirror VP (mr=+rx, mf=-rz -> det > 0 vs det(vp_main) < 0).
  const std::array<double, 3> me = {car_pos[0] - 0.75 * rz[0], car_pos[1] + 1.0 - 0.75 * rz[1],
                                    car_pos[2] - 0.75 * rz[2]};
  const std::array<double, 3> mf = {-rz[0], -rz[1], -rz[2]};
  const double fy = 1.0 / std::tan(15.0 * 3.141592653589793 / 360.0);
  const double fx = fy / 4.5;
  const double qz = 0.2 / (5000.0 - 0.2);
  double mv[16] = {rx[0], ry_orth[0], mf[0], 0.0, rx[1],         ry_orth[1],         mf[1],         0.0,
                   rx[2], ry_orth[2], mf[2], 0.0, -dot3(rx, me), -dot3(ry_orth, me), -dot3(mf, me), 1.0};
  double mp[16]{};
  mp[0] = fx;
  mp[5] = -fy;
  mp[10] = -qz;
  mp[11] = 1.0;
  mp[14] = 5000.0 * qz;
  float guest_mir_vp[16]{};
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) s += mp[k * 4 + r] * mv[c * 4 + k];
      guest_mir_vp[c * 4 + r] = float(s);
    }
  }

  // Front-facing road triangle (+ry_orth normal) 15m ahead (main) vs 15m behind (mirror).
  const std::array<double, 3> ahead = {car_pos[0] + 15.0 * rz[0], car_pos[1] + 15.0 * rz[1], car_pos[2] + 15.0 * rz[2]};
  const std::array<double, 3> behind = {car_pos[0] - 15.0 * rz[0], car_pos[1] - 15.0 * rz[1],
                                        car_pos[2] - 15.0 * rz[2]};
  auto add3 = [](const std::array<double, 3>& a, const std::array<double, 3>& b) -> std::array<double, 3> {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
  };
  double main_ny = 0.0, main_nx = 0.0;
  const double area_main = tri_ndc_signed_area(vp_main, ahead, add3(ahead, rz), add3(ahead, rx), main_ny, main_nx);

  // Use a unique dummy owner pointer for showroom_mirror_override map.
  const auto* dummy_owner = reinterpret_cast<const carview::Showroom*>(uintptr_t(0x123400));
  const std::array<float, 3> guest_eye_f{float(me[0]), float(me[1]), float(me[2])};

  // Negative control: WITHOUT main_vp_d handedness normalization, road triangle has OPPOSITE winding (backface-culled!).
  carview::update_showroom_mirror_from_world(dummy_owner, true, true, guest_mir_vp, guest_eye_f, m_d, m_inv_d, nullptr);
  float out_eye[4]{}, out_vp_nc[16]{};
  carview::apply_showroom_mirror_camera(dummy_owner, false, {}, true, out_eye, out_vp_nc);
  double world_mir_nc[16]{};
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) s += double(out_vp_nc[k * 4 + r]) * m_inv_d[c * 4 + k];
      world_mir_nc[c * 4 + r] = s;
    }
  }
  double nc_ny = 0.0, nc_nx = 0.0;
  const double area_nc = tri_ndc_signed_area(world_mir_nc, behind, add3(behind, rz), add3(behind, rx), nc_ny, nc_nx);
  check((area_nc * area_main) < 0.0,
        "FM3-R2 NC: unnormalized inverted mirror_vp reverses road winding (proves backface-cull root cause)");

  // Positive test: WITH main_vp_d normalization, road triangle has EXACT SAME winding sign and projects inside mirror!
  carview::update_showroom_mirror_from_world(dummy_owner, true, true, guest_mir_vp, guest_eye_f, m_d, m_inv_d, vp_main);
  float out_vp_ok[16]{};
  carview::apply_showroom_mirror_camera(dummy_owner, false, {}, true, out_eye, out_vp_ok);
  double world_mir_ok[16]{};
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) s += double(out_vp_ok[k * 4 + r]) * m_inv_d[c * 4 + k];
      world_mir_ok[c * 4 + r] = s;
    }
  }
  double ok_ny = 0.0, ok_nx = 0.0;
  const double area_ok = tri_ndc_signed_area(world_mir_ok, behind, add3(behind, rz), add3(behind, rx), ok_ny, ok_nx);
  check((area_ok * area_main) > 0.0,
        "FM3-R2 mirror: normalized mirror_vp matches main camera winding so opaque road is NEVER backface-culled");
  check(ok_ny > 0.0 && ok_ny < 1.0,
        "FM3-R2 mirror: road 15m behind car projects cleanly into lower half of mirror frustum (0 < ndc_y < 1)");

  // Verify already-normalized mirror_vp is NOT double-flipped.
  float already_rh_vp[16]{};
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r)
      already_rh_vp[c * 4 + r] = (r == 0) ? -guest_mir_vp[c * 4 + r] : guest_mir_vp[c * 4 + r];
  }
  carview::update_showroom_mirror_from_world(dummy_owner, true, true, already_rh_vp, guest_eye_f, m_d, m_inv_d,
                                             vp_main);
  float out_vp_rh[16]{};
  carview::apply_showroom_mirror_camera(dummy_owner, false, {}, true, out_eye, out_vp_rh);
  double max_diff = 0.0;
  for (int i = 0; i < 16; ++i) max_diff = std::max(max_diff, std::fabs(double(out_vp_rh[i]) - double(out_vp_ok[i])));
  check(max_diff < 1e-4, "FM3-R2 mirror: already right-handed mirror_vp is preserved without double-flip");
  carview::clear_showroom_mirror_override(dummy_owner);
}

void test_mirror_road_grid() {
  // Verify world_draw_grid::query_env_radius keeps BOTH opaque road AND RDLINE_* alpha road markings + decals,
  // while still rejecting non-road alpha glass draws.
  std::vector<carview::WorldGeometry::Draw> draws(4);
  for (auto& d : draws) {
    d.cull = true;
    d.index_count = 36u;
    d.box_min[0] = -10.0f;
    d.box_min[1] = -1.0f;
    d.box_min[2] = -10.0f;
    d.box_max[0] = 10.0f;
    d.box_max[1] = 1.0f;
    d.box_max[2] = 10.0f;
  }
  draws[0].blend = 0u;
  draws[0].flags_u32 = 1u | 1048576u;  // opaque ROAD_BLND_DIFF_SPEC_3
  draws[1].blend = 2u;
  draws[1].flags_u32 = 1u | 1048576u;  // alpha RDLINE_* starting-grid stripes
  draws[2].blend = 2u;
  draws[2].decal = 1u;
  draws[2].flags_u32 = 1u;  // alpha decal
  draws[3].blend = 2u;
  draws[3].decal = 0u;
  draws[3].flags_u32 = 1u;  // non-road blended glass (excluded from env/mirror)

  std::vector<uint32_t> hits;
  const int grid_key = 0;
  carview::world_draw_grid::query_env_radius(&grid_key, 1ull, draws, {0.0f, 1.0f, 0.0f}, 100.0f, hits);
  auto has_idx = [&](uint32_t idx) { return std::find(hits.begin(), hits.end(), idx) != hits.end(); };
  check(has_idx(0u), "FM3-R2 mirror grid: opaque road batch survives query_env_radius");
  check(has_idx(1u), "FM3-R2 mirror grid: alpha RDLINE_* starting-grid stripe survives query_env_radius");
  check(has_idx(2u), "FM3-R2 mirror grid: alpha road decal survives query_env_radius");
  check(!has_idx(3u), "FM3-R2 mirror grid NC: non-road alpha glass stays excluded from query_env_radius");
  carview::world_draw_grid::erase(&grid_key);
}

int run_fm3_fiesta_corpus_check() {
  const char* env_root = std::getenv("SHIFT_FM3_ROOT");
  std::filesystem::path fm3_root = env_root ? std::filesystem::path(env_root) : std::filesystem::path();
  if (fm3_root.empty() || !std::filesystem::exists(fm3_root)) return 77;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  const char* env_d2 = std::getenv("SHIFT_FM3_DISC2");
  std::filesystem::path d2 = (env_d2 && *env_d2) ? std::filesystem::path(env_d2) : std::filesystem::path();
  if (!shift::forzatech_render::mount_forzatech_content(vfs, fm3_root, nullptr, nullptr, &err,
                                                        d2.empty() ? nullptr : &d2)) {
    std::fprintf(stderr, "FAIL: mount FM3 VFS: %s\n", err.c_str());
    return 1;
  }

  // Mount real FOR_Fiesta_09.zip via VFS and parse all 3 retail carbins (_lod0, exterior, _cockpit).
  shift::vfs::StreamingZipArchive sz;
  check(sz.open(vfs, "media/cars/for_fiesta_09.zip", &err), "FM3-R2 corpus: open media/cars/for_fiesta_09.zip");
  if (!sz.is_open()) return 1;

  auto parse_member = [&](const char* suffix, fh1::Carbin& out) -> bool {
    for (const auto& m : sz.list_members()) {
      const std::string ml = shift::core::lower_ascii(m);
      const size_t sl = ml.find_last_of("/\\");
      const std::string leaf = (sl == std::string::npos) ? ml : ml.substr(sl + 1u);
      if (leaf == suffix) {
        std::vector<uint8_t> raw;
        if (!sz.read_member(m, raw, &err)) return false;
        return fh1::parse_carbin(raw, out, &err);
      }
    }
    return false;
  };
  fh1::Carbin body_cb{}, ext_cb{}, cp_cb{};
  check(parse_member("for_fiesta_09_lod0.carbin", body_cb), "FM3-R2 corpus: parse FOR_Fiesta_09_lod0.carbin");
  check(parse_member("for_fiesta_09.carbin", ext_cb), "FM3-R2 corpus: parse FOR_Fiesta_09.carbin");
  check(parse_member("for_fiesta_09_cockpit.carbin", cp_cb), "FM3-R2 corpus: parse FOR_Fiesta_09_cockpit.carbin");

  auto is_ph = [](const fh1::CarbinPart& p) {
    return p.lod0_pool.vertex_count() <= 8u && p.lod_pool.vertex_count() <= 8u;
  };
  std::set<std::string> body_names, body_real;
  for (const auto& p : body_cb.parts) {
    const std::string nl = shift::core::lower_ascii(p.name);
    body_names.insert(nl);
    if (!is_ph(p)) body_real.insert(nl);
  }
  const auto split = carview::partition_cockpit_exterior_parts(cp_cb.parts, &ext_cb.parts, body_names, body_real, is_ph,
                                                               [](const std::string&) { return false; });

  std::printf("FM3-R2 FOR_Fiesta_09 parts: body=%zu ext=%zu cockpit=%zu | shared_cp=%zu cp_only=%zu ext_only=%zu\n",
              body_cb.parts.size(), ext_cb.parts.size(), cp_cb.parts.size(), split.shared_cockpit_parts.size(),
              split.cockpit_only_parts.size(), split.exterior_only_parts.size());
  for (const auto& s : split.cockpit_only_parts) std::printf("  cockpit_only(4): %s\n", s.c_str());
  for (const auto& s : split.exterior_only_parts) std::printf("  exterior_only(5): %s\n", s.c_str());
  for (const auto& s : split.shared_cockpit_parts) std::printf("  shared_cp(0): %s\n", s.c_str());

  auto has_ci = [](const std::vector<std::string>& v, const char* target) {
    for (const auto& s : v) {
      if (shift::core::lower_ascii(s) == target) return true;
    }
    return false;
  };
  check(has_ci(split.cockpit_only_parts, "interior"),
        "FM3-R2 corpus FOR_Fiesta_09: _cockpit.carbin interior is strictly cockpit-only (lod_group=4)");
  check(has_ci(split.exterior_only_parts, "interior"),
        "FM3-R2 corpus FOR_Fiesta_09: exterior .carbin dark interior is strictly exterior-only (lod_group=5)");
  check(!has_ci(split.shared_cockpit_parts, "interior"),
        "FM3-R2 corpus FOR_Fiesta_09: _cockpit.carbin interior does NOT leak into shared exterior draws");
  check(has_ci(split.shared_cockpit_parts, "hooda") && has_ci(split.shared_cockpit_parts, "glassf") &&
            has_ci(split.shared_cockpit_parts, "mirrorl") && has_ci(split.shared_cockpit_parts, "mirrorr"),
        "FM3-R2 corpus FOR_Fiesta_09: LOD0 hooda/glassF/mirrorL/mirrorR stay full LOD0 in all views");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") corpus = true;
  }
  test_cockpit_exterior_partition_unit();
  test_mirror_handedness_and_road_grid();
  test_mirror_road_grid();
  if (corpus) {
    const int rc = run_fm3_fiesta_corpus_check();
    if (rc != 0) return rc;
  }
  if (g_fail == 0) {
    std::printf("fm3_r2_cockpit_mirror_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm3_r2_cockpit_mirror_tests: %d FAILED\n", g_fail);
  return 1;
}
