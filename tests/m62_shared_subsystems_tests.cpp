// Focused M6.2 unit tests covering shared SessionDamageHost, SafeReset,
// parameterized VFS CutsceneRuntime, PhotoGpuOpticalPost, and .rep Replay persistence.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "cutscene/vfs_cutscene_loader.h"
#include "drive/vehicle.h"
#include "frame_inspector.h"
#include "runtime/replay_persistence.h"
#include "runtime/session_damage.h"
#include "screens/photo_mode_session.h"
#include "shift/vfs/vfs.h"
#include "traffic/nav.h"
#include "traffic/roads.h"
#include "world/world_backend.h"

namespace {

int g_failed = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failed;                                                          \
    }                                                                      \
  } while (0)

class MemMount final : public shift::vfs::IMountSource {
 public:
  void add(std::string_view rel, std::string_view text) {
    files_[shift::vfs::normalize_vpath(rel)] = std::vector<uint8_t>(text.begin(), text.end());
  }
  std::string describe() const override { return "mem"; }
  bool exists(std::string_view rel) const override { return files_.count(shift::vfs::normalize_vpath(rel)) != 0; }
  bool read_file(std::string_view rel, std::vector<uint8_t>& out, std::string* error) const override {
    const auto it = files_.find(shift::vfs::normalize_vpath(rel));
    if (it == files_.end()) {
      if (error) *error = "not found";
      return false;
    }
    out = it->second;
    return true;
  }
  std::vector<std::string> list_files(std::string_view) const override {
    std::vector<std::string> out;
    for (const auto& [k, _] : files_) out.push_back(k);
    return out;
  }

 private:
  std::unordered_map<std::string, std::vector<uint8_t>> files_;
};

class FlatCollisionWorld final : public world::ICollisionWorld {
 public:
  explicit FlatCollisionWorld(double y) : y_(y), ground_(y) {}
  bool sample_height(double, double, double& out_y, int* out_surface = nullptr) const override {
    out_y = y_;
    if (out_surface) *out_surface = 0;
    return true;
  }
  const drive::Ground* ground() const override { return &ground_; }
  size_t triangle_count() const override { return 2u; }

 private:
  double y_;
  drive::FlatGround ground_;
};

void test_session_damage_host() {
  carview::SessionDamageHost host;
  host.resize(2u, carview::DamageMode::kSimulation);
  CHECK(host.count() == 2u);

  std::vector<std::unique_ptr<drive::Vehicle>> vehs;
  drive::CarParams params{};
  vehs.push_back(std::make_unique<drive::Vehicle>(params));
  vehs.push_back(std::make_unique<drive::Vehicle>(params));
  vehs[0]->reset({0.0, 0.0, 0.0}, 0.0);
  vehs[1]->reset({0.0, 0.0, 5.0}, 0.0);

  std::vector<drive::CarContactEvent> contacts;
  drive::CarContactEvent ev{};
  ev.vehicle_a = 0;
  ev.vehicle_b = 1;
  ev.world_normal = {0.0, 0.0, 1.0};
  ev.world_point = {0.0, 0.6, 2.2};
  ev.impulse_ns = 28000.0;
  ev.relative_speed_ms = 18.0;
  contacts.push_back(ev);

  std::vector<drive::Vehicle::DamageMods> mods(2u);
  host.apply_car_contacts(contacts, vehs, carview::DamageMode::kSimulation, 1.0, mods);
  CHECK(host.visual_damage_factor(0u) > 0.0f);
  CHECK(mods[0].engine_torque < 1.0 || mods[0].aero_drag > 1.0 || mods[0].brake_power < 1.0);

  host.repair_all();
  CHECK(host.visual_damage_factor(0u) == 0.0f);

  std::vector<drive::Vehicle::DamageMods> cosmetic_mods(2u);
  host.apply_car_contacts(contacts, vehs, carview::DamageMode::kCosmetic, 2.0, cosmetic_mods);
  CHECK(host.visual_damage_factor(0u) > 0.0f);
  CHECK(std::fabs(cosmetic_mods[0].engine_torque - 1.0) < 1e-6);

  host.repair_all();
  std::vector<drive::Vehicle::DamageMods> off_mods(2u);
  host.apply_car_contacts(contacts, vehs, carview::DamageMode::kNone, 3.0, off_mods);
  CHECK(host.visual_damage_factor(0u) == 0.0f);
}

void test_safe_road_reset() {
  FlatCollisionWorld col(10.0);
  traffic::NavMap nav{};
  nav.keys = {"road_type"};
  nav.values = {"highway"};
  nav.tags = {{0u, 0u}};
  nav.nodes = {
      {1u, 0.0f, 10.0f, 0.0f, 0u, 0u, 0u, 0u},
      {2u, 0.0f, 10.0f, 40.0f, 0u, 0u, 0u, 0u},
      {3u, 0.0f, 10.0f, 80.0f, 0u, 0u, 0u, 0u},
  };
  nav.way_nodes = {0u, 1u, 2u};
  nav.ways = {{3u, 0u, 1u, 0u}};
  traffic::Roads roads;
  roads.build(nav);

  drive::CarParams params{};
  drive::Vehicle veh(params);
  veh.reset({18.0, 10.5, 40.0}, 1.2);
  double dist = -1.0;
  const bool found = carview::place_vehicle_on_safe_road(&col, &roads, veh, {5.0, 10.5, 40.0}, 0.0, &dist);
  CHECK(found);
  CHECK(dist >= 0.0 && dist < 25.0);
  CHECK(std::fabs(veh.position().x) < 1.5);
  CHECK(std::fabs(veh.position().y - 10.0) < 1.5);

  // Fallback path when no roads are provided.
  drive::Vehicle veh2(params);
  veh2.reset({50.0, 10.5, 50.0}, 0.0);
  const bool placed_fb = carview::place_vehicle_on_safe_road(&col, nullptr, veh2, {12.0, 11.0, 22.0}, 0.5, nullptr);
  CHECK(placed_fb);
  CHECK(std::fabs(veh2.position().x - 12.0) < 1e-3);
}

void test_vfs_cutscene_loader() {
  shift::vfs::VirtualFileSystem vfs;
  auto mem = std::make_shared<MemMount>();
  const std::string xml =
      "<CutsceneManager>\n"
      "  <Cutscene name=\"Intro_Test\" PlaybackMode=\"Normal\" Duration=\"2.0\">\n"
      "    <Cams CutQueueType=\"Cutscene\" NumCams=\"1\">\n"
      "      <Cam Version=\"3\" Group=\"0\" Type=\"Animateable\" StartCut=\"0.0\" TargetName=\"\" duration=\"2.0\">\n"
      "        <Anim PosAnimType=\"CarSpace\" RotAnimType=\"CarSpace\" TimeAnimType=\"AffectsPath\" NumKeys=\"2\">\n"
      "          <Key Time=\"0.0\" PosX=\"0\" PosY=\"1.5\" PosZ=\"-5\" Yaw=\"0\" Pitch=\"0\" Roll=\"0\" FOV=\"45\" "
      "TimeC0=\"0\"/>\n"
      "          <Key Time=\"2.0\" PosX=\"2\" PosY=\"1.8\" PosZ=\"-4\" Yaw=\"10\" Pitch=\"0\" Roll=\"0\" FOV=\"50\" "
      "TimeC0=\"0\"/>\n"
      "        </Anim>\n"
      "      </Cam>\n"
      "    </Cams>\n"
      "  </Cutscene>\n"
      "</CutsceneManager>\n";
  mem->add("media/gamemodes/anthem/cutscenes/cutscenes_default_freeroam.xml", xml);
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  cutscene::Library lib;
  std::string err;
  CHECK(cutscene::load_freeroam_cutscenes_from_vfs(vfs, "anthem", lib, &err));
  CHECK(lib.find("Intro_Test") != nullptr);
}

void test_photo_optical_post() {
  carview::MultiGamePhotoMode pm;
  pm.enter({10.0f, 1.0f, 20.0f}, 0.0f, 0.5f, 6.0f, 1.5f);
  CHECK(pm.active());
  pm.adjust_aperture(-2.0f);  // f/2.0 -> stronger DoF
  pm.adjust_shutter(40.0f);
  pm.autofocus_to_anchor();
  const auto opt = pm.evaluate_gpu_post();
  CHECK(opt.dof);
  CHECK(opt.dof_max_blur > 0.3f);
  CHECK(opt.dof_focal_distance > 3.0f && opt.dof_focal_distance < 10.0f);
  CHECK(opt.motion_blur);
  CHECK(opt.motion_blur_strength > 0.1f);
  pm.toggle_hide_car();
  CHECK(pm.settings().hide_car);
}

void test_replay_persistence_roundtrip() {
  carview::MultiGameReplayDirector dir;
  std::vector<drive::Vehicle> vehs;
  drive::CarParams params{};
  vehs.emplace_back(params);
  for (int i = 0; i < 6; ++i) {
    vehs[0].reset({double(i) * 2.5, 0.2, double(i) * 6.0}, 0.1 * double(i));
    dir.record_frame(double(i) * 0.1, vehs);
  }
  CHECK(dir.frame_count() == 6u);

  const std::filesystem::path tmp = std::filesystem::temp_directory_path() / "shift_m62_test_replay.rep";
  std::error_code ec;
  std::filesystem::remove(tmp, ec);

  std::string err;
  CHECK(carview::export_session_replay_rep(dir, tmp, "Doro_Cliff", "LAM_Huracan_14", &err));
  CHECK(std::filesystem::exists(tmp));

  carview::MultiGameReplayDirector loaded;
  std::string ev_name;
  CHECK(carview::import_session_replay_rep(tmp, loaded, &ev_name, &err));
  CHECK(ev_name == "Doro_Cliff");
  CHECK(loaded.frame_count() == 6u);
  CHECK(std::fabs(loaded.end_time_s() - 0.5) < 0.05);
  std::filesystem::remove(tmp, ec);
}

void test_frame_inspector_snapshot() {
  carview::FrameInspectorSnapshot snap{};
  snap.open = true;
  snap.render_w = 1920;
  snap.render_h = 1080;
  snap.output_w = 1920;
  snap.output_h = 1080;
  snap.cpu_ms = 4.2;
  snap.gpu_ms = 6.8;
  snap.world_draws = 420;
  snap.world_culled = 180;
  const auto lines = carview::frame_inspector_lines(snap);
  CHECK(!lines.empty());
  const auto rect = carview::frame_inspector_rect(snap, 1920.0f, 1080.0f, 0.0f);
  CHECK(rect[2] > rect[0] && rect[3] > rect[1]);
}

}  // namespace

int main() {
  test_session_damage_host();
  test_safe_road_reset();
  test_vfs_cutscene_loader();
  test_photo_optical_post();
  test_replay_persistence_roundtrip();
  test_frame_inspector_snapshot();
  if (g_failed == 0) {
    std::printf("m62_shared_subsystems_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "m62_shared_subsystems_tests: %d FAILED\n", g_failed);
  return 1;
}
