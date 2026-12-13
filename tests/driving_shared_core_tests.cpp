#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "drive/cameras.h"
#include "drive/from_physics.h"
#include "render/driving_line_overlay.h"
#include "runtime/drive_camera_controller.h"
#include "runtime/driving_assists.h"
#include "runtime/driving_hud_state.h"
#include "runtime/oracle_pad_source.h"
#include "shift/vfs/vfs.h"
#include "wave_d_physics_bridge.h"

namespace {
int failures = 0;
void check(bool condition, const char* expression, int line) {
  if (condition) return;
  std::fprintf(stderr, "FAIL line %d: %s\n", line, expression);
  ++failures;
}
#define CHECK(expression) check(static_cast<bool>(expression), #expression, __LINE__)

bool near(double a, double b) {
  return std::abs(a - b) < 1e-8;
}

// A stored ZIP exercises the nested-member path without host files or retail assets.
std::vector<uint8_t> stored_zip(std::string_view name, std::string_view payload) {
  std::vector<uint8_t> bytes;
  const auto put = [&bytes](uint32_t value, int count) {
    for (int i = 0; i < count; ++i) bytes.push_back(static_cast<uint8_t>(value >> (8 * i)));
  };
  uint32_t crc = 0xffffffffu;
  for (const unsigned char ch : payload) {
    crc ^= ch;
    for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  crc = ~crc;
  put(0x04034b50u, 4);
  put(20, 2);
  put(0, 4);  // flags, stored compression
  put(0, 4);  // time, date
  put(crc, 4);
  put(static_cast<uint32_t>(payload.size()), 4);
  put(static_cast<uint32_t>(payload.size()), 4);
  put(static_cast<uint32_t>(name.size()), 2);
  put(0, 2);
  bytes.insert(bytes.end(), name.begin(), name.end());
  bytes.insert(bytes.end(), payload.begin(), payload.end());
  const auto directory = static_cast<uint32_t>(bytes.size());
  put(0x02014b50u, 4);
  put(20, 2);
  put(20, 2);
  put(0, 4);
  put(0, 4);
  put(crc, 4);
  put(static_cast<uint32_t>(payload.size()), 4);
  put(static_cast<uint32_t>(payload.size()), 4);
  put(static_cast<uint32_t>(name.size()), 2);
  put(0, 4);  // extra, comment lengths
  put(0, 4);  // disk, internal attributes
  put(0, 4);  // external attributes
  put(0, 4);  // local header offset
  bytes.insert(bytes.end(), name.begin(), name.end());
  const auto directory_size = static_cast<uint32_t>(bytes.size()) - directory;
  put(0x06054b50u, 4);
  put(0, 4);
  put(1, 2);
  put(1, 2);
  put(directory_size, 4);
  put(directory, 4);
  put(0, 2);
  return bytes;
}

constexpr std::string_view kSurfaces = R"(<SurfaceTypes>
<Surface name="Asphault2" id="5" grip_mult="1.0" aero_drag_mult="1.0"/>
<Surface name="Mud" id="19" grip_mult="0.48" aero_drag_mult="4.0"/>
</SurfaceTypes>)";

void check_surface_damage(const drive::SurfacePhysicsTable& table) {
  drive::Vehicle vehicle(drive::build_car_params_from_rows({}));
  auto pose = vehicle.pose();
  for (auto& wheel : pose.wheels) {
    wheel.contact = true;
    wheel.surface = 5;
  }
  vehicle.set_pose(pose);
  drive::HandlingPolicyConfig policy{};
  policy.enable_thermal_wear = false;
  policy.enable_brake_fade = false;
  float offroad = -1;
  uint8_t audio = 255;
  carview::apply_offroad_surface_mods_to_vehicle(vehicle, table, {}, policy, {}, false, true, nullptr, 0.5, 0.5, 0.5,
                                                 &offroad, &audio);
  for (const double grip : vehicle.damage_mods().tyre_grip) CHECK(near(grip, 1.0));
  CHECK(near(vehicle.damage_mods().aero_drag, 1.0));
  CHECK(offroad == 0.0f);
  CHECK(audio == 0);
}

void test_surface_vfs() {
  shift::vfs::VirtualFileSystem vfs;
  auto mount = std::make_shared<shift::vfs::MemoryMount>();
  mount->add_text("media/physics/surfaceTypes.xml", kSurfaces);
  vfs.mount(mount, shift::vfs::MountLayer::kBaseDisc);
  drive::SurfacePhysicsTable table;
  CHECK(carview::load_surface_table_from_vfs(vfs, table));
  CHECK(table.lookup(5).name == "Asphault2");
  check_surface_damage(table);
  for (const auto member : {"surfacetypes.xml", "surfaceTypes.xml", "Physics/surfaceTypes.xml"}) {
    vfs.clear();
    auto nested = std::make_shared<shift::vfs::MemoryMount>();
    nested->add_file("media/physics.zip", stored_zip(member, kSurfaces));
    vfs.mount(nested, shift::vfs::MountLayer::kBaseDisc);
    CHECK(carview::load_surface_table_from_vfs(vfs, table));
    CHECK(table.lookup(5).name == "Asphault2");
    check_surface_damage(table);
  }
  vfs.clear();
  CHECK(!carview::load_surface_table_from_vfs(vfs, table));
  CHECK(!table.empty());
  auto invalid = std::make_shared<shift::vfs::MemoryMount>();
  invalid->add_text("media/physics/surfacetypes.xml", "invalid XML");
  vfs.mount(invalid, shift::vfs::MountLayer::kBaseDisc);
  CHECK(!carview::load_surface_table_from_vfs(vfs, table));
  CHECK(table.empty());
}

void test_catalog_scaling() {
  drive::PhysicsRowInput rows{};
  rows.num_gears = 7;
  rows.gear_ratios[6] = 0.68;
  rows.tyre_grip_scale = 1.146;
  std::map<std::string, double> values = {{"List_TireCompound.TorqueFreeLatFrictionScale", 1.07},
                                          {"List_UpgradeDrivetrainTransmission.GearShiftTime", 0.23}};
  auto params = drive::build_car_params_from_catalog_tables(rows, values, {});
  CHECK(near(params.tire_mod_friction_scale, 1.0));
  CHECK(near(params.gear_shift_time, 0.23));
  values.erase("List_TireCompound.TorqueFreeLatFrictionScale");
  params = drive::build_car_params_from_catalog_tables(rows, values, {});
  CHECK(near(params.tire_mod_friction_scale, 1.146));
  values["LatMultiCurve.MaxSlip"] = 18.0;
  params = drive::build_car_params_from_catalog_tables(rows, values, {{"lat0", {0, 1.1, 0.9}}});
  CHECK(near(params.tire_mod_friction_scale, 1.0));
  CHECK(near(params.gear_shift_time, 0.23));
}

void test_oracle_analog() {
  carview::OraclePadSource pad;
  CHECK(pad.init("Local\\ShiftDrivingSharedCoreTestPad"));
  carview::OraclePadShmState state{};
  state.seq = 1;
  state.lx = 20000;
  state.rt = 255;
  state.rx = 24000;
  std::vector<SDL_Event> events;
  pad.feed_state(state, events);
  carview::MultiGameControlActions actions{};
  actions.drive_input.input_is_keyboard = true;
  pad.apply_continuous(20.0, 1, actions);
  CHECK(!actions.drive_input.input_is_keyboard);
  CHECK(actions.drive_input.throttle > 0.99);
  CHECK(actions.drive_input.steer > 0.0);
  CHECK(actions.look_x > 0.0f);
  state.seq = 2;
  state.lx = 0;
  state.rt = 0;
  state.rx = 0;
  pad.feed_state(state, events);
  actions = {};
  actions.drive_input.input_is_keyboard = true;
  pad.apply_continuous(20.0, 1, actions);
  CHECK(!actions.drive_input.input_is_keyboard);
  CHECK(actions.drive_input.throttle == 0);
  CHECK(actions.look_x == 0);
}

void test_native_manual_clutch() {
  drive::Vehicle vehicle(drive::build_car_params_from_rows({}));
  carview::DrivingAssistsConfig config;
  config.set_shifting_mode(carview::ShiftingMode::kManualWithClutch);
  drive::Input input{};
  input.shift = 1;
  input.clutch = 0;
  const auto telemetry = carview::apply_driving_assists(config, vehicle, nullptr, input);
  CHECK(input.shift == 1);
  CHECK(!telemetry.clutch_gated);
}

std::string camera_settings() {
  std::string ini;
  for (const auto prefix : {"FollowLowCam\\", "FollowHighCam\\"}) {
    for (const auto& [key, value] :
         std::map<std::string, double>{{"HeightOffsetGlobal", 0},
                                       {"RadiusOffsetGlobal", 0},
                                       {"TargetYOffsetGlobal", 0},
                                       {"HeightMinAboveGround", 1},
                                       {"HeightMaxAboveGround", 4},
                                       {"FOV", std::string_view(prefix) == "FollowLowCam\\" ? 48.5 : 58},
                                       {"CamNearClip", 0.3},
                                       {"Spring\\YRotSpringK", 40},
                                       {"Spring\\YRotSpringD", 12},
                                       {"Spring\\YRotCarDampScale", 1},
                                       {"Spring\\YRotMaxSpeed", 2},
                                       {"Spring\\HeightSpringK", 40},
                                       {"Spring\\HeightSpringD", 12}})
      ini += std::string(prefix) + key + " " + std::to_string(value) + "\n";
  }
  ini +=
      "Driver\\FOV 62\nDriver\\CamNearClip 0.1\nDriver\\DefaultOffsetFromSteeringWheelX 0\n"
      "Driver\\DefaultOffsetFromSteeringWheelY 0.21\nDriver\\DefaultOffsetFromSteeringWheelZ -0.51\n"
      "HoodCam\\FOV 66\nHoodCam\\CamNearClip 0.1\nHoodCam\\CamYOffset 0\nHoodCam\\CamZOffset 0\n"
      "HoodCam\\CamPitchOffset 0\nBumperHighCam\\FOV 53\nBumperHighCam\\CamNearClip 0.3\n"
      "BumperHighCam\\CamZOffset 0\nBumperHighCam\\RestHeightAboveGround 1.15\n";
  return ini;
}

std::string camera_physics() {
  std::string xml = "<CameraPhysics>";
  for (int mode = 0; mode < drive::kCameraModes; ++mode) {
    const std::string name = drive::camera_mode_name(static_cast<drive::CameraMode>(mode));
    xml += "<" + name + " Enabled=\"1\">";
    if (mode < 2)
      xml +=
          "<Layer Enabled=\"1\" InputType=\"Speed\" OutputType=\"FOV\" InputToParamMapping=\"Linear\" "
          "Param.x=\"18\"/>";
    xml += "</" + name + ">";
  }
  return xml + "</CameraPhysics>";
}

void check_frame(const carview::CameraFrame& frame) {
  CHECK(std::isfinite(frame.fov_deg));
  CHECK(frame.fov_deg > 10 && frame.fov_deg < 120);
  for (int i = 0; i < 3; ++i) {
    CHECK(std::isfinite(frame.eye[i]));
    CHECK(std::isfinite(frame.target[i]));
    CHECK(std::isfinite(frame.up[i]));
  }
}

void test_camera_vfs() {
  const auto ini = camera_settings();
  const auto xml = camera_physics();
  shift::vfs::VirtualFileSystem vfs;
  auto mount = std::make_shared<shift::vfs::MemoryMount>();
  mount->add_text("media/camera/CameraSettings.ini", ini);
  mount->add_file("media/camera.zip", stored_zip("CameraPhysics.xml", xml));
  vfs.mount(mount, shift::vfs::MountLayer::kBaseDisc);
  carview::DriveCameraController controller;
  std::string note;
  CHECK(drive::load_drive_camera_from_vfs(vfs, controller.rig(), &note));
  drive::Vehicle vehicle(drive::build_car_params_from_rows({}));
  drive::FlatGround ground;
  vehicle.settle_on_ground(ground);
  auto frame = controller.update(vehicle, &ground, 1.0 / 60);
  CHECK(near(frame.fov_deg, 48.5));
  controller.set_mode(carview::DriveCameraMode::kFarChase);
  frame = controller.update(vehicle, &ground, 1.0 / 60);
  CHECK(near(frame.fov_deg, 58));
  vfs.clear();
  auto reversed = std::make_shared<shift::vfs::MemoryMount>();
  reversed->add_file("media/camera.zip", stored_zip("CameraSettings.ini", ini));
  reversed->add_text("media/camera/CameraPhysics.xml", xml);
  vfs.mount(reversed, shift::vfs::MountLayer::kBaseDisc);
  CHECK(drive::load_drive_camera_from_vfs(vfs, controller.rig(), &note));
}

void test_camera_motion() {
  drive::CameraTuning tuning;
  std::string error;
  CHECK(drive::parse_camera_settings(camera_settings(), tuning, &error));
  CHECK(drive::parse_camera_physics(camera_physics(), tuning, &error));
  carview::DriveCameraController controller;
  controller.set_tuning(tuning);
  drive::Vehicle vehicle(drive::build_car_params_from_rows({}));
  drive::FlatGround ground;
  vehicle.settle_on_ground(ground);
  const auto parked = controller.update(vehicle, &ground, 1.0 / 60);
  auto frame = parked;
  for (int i = 1; i <= 120; ++i) {
    vehicle.set_velocity({0, 0, i / 3.0}, {});
    const auto next = controller.update(vehicle, &ground, 1.0 / 60);
    check_frame(next);
    CHECK(std::abs(next.fov_deg - frame.fov_deg) < 1.0);
    frame = next;
  }
  CHECK(frame.fov_deg > parked.fov_deg + 5.0);
  CHECK(std::abs(frame.eye[2] - vehicle.position().z) < std::abs(parked.eye[2] - vehicle.position().z));
  controller.set_look(1.0f, 0.0f);
  const auto start = frame;
  for (int i = 0; i < 120; ++i) {
    frame = controller.update(vehicle, &ground, 1.0 / 60);
    check_frame(frame);
  }
  CHECK(std::abs(frame.eye[0] - start.eye[0]) > 0.1);
  controller.step_substep(vehicle, &ground, 1.0 / 120);
  auto render_pose = vehicle.pose();
  const auto before = controller.evaluate(vehicle, render_pose);
  render_pose.pos.x += 0.125;
  const auto after = controller.evaluate(vehicle, render_pose);
  CHECK(std::abs(after.eye[0] - before.eye[0]) > 0.01);
  check_frame(after);
}

void test_chase_body_coordinates() {
  auto params = drive::build_car_params_from_rows({});
  params.centre_of_mass = {0.12, 0.48, -0.34};
  params.body_box_z = 0.2;
  const drive::Vec3 body_origin{10.0, 1.5, 20.0};
  drive::Vehicle vehicle(params);
  vehicle.reset(body_origin, 0.0);

  carview::DriveCameraController controller;
  drive::CameraTuning tuning;
  tuning.chase[0].height = 0.9;
  tuning.chase[0].height_max = 10.0;
  tuning.chase[0].radius = -0.15;
  controller.set_tuning(tuning);
  const auto frame = controller.update(vehicle, nullptr, 1.0 / 60);
  CHECK(near(frame.eye[0], body_origin.x + params.centre_of_mass.x));
  CHECK(near(frame.eye[1], body_origin.y + params.sill_height + params.size.y + 0.9 + 0.35));
  CHECK(near(frame.eye[2], body_origin.z + params.body_box_z - params.size.z * 0.5 - 2.95 + 0.15));

  tuning.chase[0].height_min = tuning.chase[0].height_max = 1.8;
  controller.set_tuning(tuning);
  controller.reset();
  const auto clamped = controller.update(vehicle, nullptr, 1.0 / 60);
  const double rear_ground_y = body_origin.y + params.wheel_centres[2].y - params.tyre_radius[2];
  CHECK(near(clamped.eye[1], rear_ground_y + tuning.chase[0].height_max));
}

class SlopedGround final : public drive::Ground {
 public:
  bool raycast(const drive::Vec3& origin, const drive::Vec3& direction, double reach, drive::Hit& hit) const override {
    const double denominator = direction.y - 0.15 * direction.z;
    if (std::abs(denominator) < 1e-8) return false;
    const double distance = (0.15 * origin.z - origin.y) / denominator;
    if (distance < 0 || distance > reach) return false;
    hit.distance = distance;
    const double length = std::sqrt(1.0 + 0.15 * 0.15);
    hit.normal = {0, 1 / length, -0.15 / length};
    return true;
  }
};

void test_camera_slope_and_views() {
  drive::Vehicle vehicle(drive::build_car_params_from_rows({}));
  carview::DriveCameraController controller;
  drive::FlatGround flat;
  vehicle.settle_on_ground(flat);
  const auto level = controller.update(vehicle, &flat, 1.0 / 60);
  SlopedGround slope;
  vehicle.settle_on_ground(slope);
  controller.reset();
  auto inclined = controller.update(vehicle, &slope, 1.0 / 60);
  for (int i = 0; i < 180; ++i) inclined = controller.update(vehicle, &slope, 1.0 / 60);
  check_frame(inclined);
  CHECK(std::abs((inclined.target[1] - inclined.eye[1]) - (level.target[1] - level.eye[1])) > 0.01);
  for (const auto mode :
       {carview::DriveCameraMode::kFarChase, carview::DriveCameraMode::kCockpit, carview::DriveCameraMode::kHood,
        carview::DriveCameraMode::kBumper, carview::DriveCameraMode::kOrbit}) {
    controller.set_mode(mode);
    check_frame(controller.update(vehicle, &slope, 1.0 / 60));
  }
}

void test_catalog_collision_coordinates() {
  const std::map<std::string, double> values = {
      {"MAXData.BoundingBox.MinX", -1},           {"MAXData.BoundingBox.MaxX", 1},  {"MAXData.BoundingBox.MinY", 0.2},
      {"MAXData.BoundingBox.MaxY", 1.5},          {"MAXData.BoundingBox.MinZ", -2}, {"MAXData.BoundingBox.MaxZ", 3},
      {"MAXData.BottomCenterWheelbasePos.z", 0.4}};
  const auto params =
      drive::build_car_params_from_catalog_tables({}, values, {{"MAXData.CollSpheres", {0.1, 0.8, 1.2, 0.4, 1}}});
  CHECK(near(params.size.x, 2.0));
  CHECK(near(params.size.z, 5.0));
  CHECK(near(params.body_box_z, 0.1));
  CHECK(params.body_collision.spheres.size() == 1);
  if (params.body_collision.spheres.empty()) return;
  const auto& sphere = params.body_collision.spheres.front();
  CHECK(near(sphere.centre.y, 0.6));
  CHECK(near(sphere.centre.z, 0.8));
}
void test_initial_radio_and_track_delay() {
  constexpr std::string_view pulse = "Horizon Pulse - Bombay Bicycle Club - Luna";
  carview::DrivingRadioHudState radio;
  radio.update(pulse, false, false, 30.0f);
  CHECK(radio.alpha() == 0.0f);
  radio.update(pulse, true, false, 0.0f);
  CHECK(radio.alpha() == 1.0f && !radio.show_track());
  CHECK(radio.track.station == "Horizon Pulse");
  CHECK(radio.track.track == "Luna" && radio.track.artist == "Bombay Bicycle Club");
  radio.update(pulse, true, false, 1.9f);
  radio.update(pulse, false, false, 10.0f);
  CHECK(radio.alpha() == 0.0f);
  radio.update(pulse, true, false, 0.1f);
  CHECK(radio.show_track() && radio.alpha() == 1.0f);
  radio.update(pulse, true, false, 6.0f);
  radio.update(pulse, true, false, 0.0f);
  CHECK(radio.alpha() == 0.0f);

  carview::DrivingRadioHudState race_radio;
  race_radio.update("Radio Off", true, true, 0.0f);
  CHECK(race_radio.track.off && !race_radio.show_track() && race_radio.alpha() == 1.0f);
  race_radio.update(pulse, true, true, 0.0f);
  race_radio.update(pulse, true, true, 3.0f);
  CHECK(!race_radio.show_track());
  race_radio.update(pulse, true, true, 1.0f);
  CHECK(race_radio.show_track());
  race_radio.update("Horizon Pulse - Another song", true, true, 0.0f);
  CHECK(race_radio.alpha() == 0.0f && race_radio.track.artist.empty());
}
void test_overlay_route_and_grounding() {
  using carview::DrivingLineSource;
  CHECK(carview::driving_line_source(true, true) == DrivingLineSource::kRace);
  CHECK(carview::driving_line_source(false, true) == DrivingLineSource::kGps);
  CHECK(carview::driving_line_source(false, false) == DrivingLineSource::kNone);

  const std::array<float, 5> x = {-50.0f, 50.0f, 50.0f, -50.0f, -50.0f};
  const std::array<float, 5> z = {0.0f, 0.0f, 0.0f, 0.0f, 40.0f};
  const auto crossing = drive::RacingLine::from_points(x, z);
  const double first = carview::local_driving_line_progress(crossing, {0, 0, 0}, 50.0, 20.0);
  const double second = carview::local_driving_line_progress(crossing, {0, 0, 0}, 150.0, 20.0);
  CHECK(near(first, 50.0));
  CHECK(near(second, 150.0));

  class BankedDeck final : public drive::Ground {
   public:
    bool raycast(const drive::Vec3& origin, const drive::Vec3&, double max_distance, drive::Hit& hit) const override {
      const double deck = (origin.y >= 10.0 ? 10.0 : 4.0) + origin.x * 0.2;
      hit.distance = origin.y - deck;
      return hit.distance >= 0.0 && hit.distance <= max_distance;
    }
  };
  const BankedDeck ground;
  drive::DrivingLineSample sample;
  sample.y = 4.0f;
  carview::ground_driving_line_edges(ground, sample, 0.75, 2.5);
  auto next = sample;
  next.z = 2.0f;
  std::vector<drive::DrivingLineVertex> mesh;
  drive::build_driving_line_mesh({sample, next}, 0.75, 0.065, mesh);
  CHECK(mesh.size() == 6);
  if (mesh.size() >= 2) {
    CHECK(std::abs(mesh[0].y - 3.915) < 1e-4);
    CHECK(std::abs(mesh[1].y - 4.215) < 1e-4);
  }
}

void test_high_fps_camera_interpolation() {
  drive::CameraTuning tuning;
  std::string error;
  CHECK(drive::parse_camera_settings(camera_settings(), tuning, &error));
  CHECK(drive::parse_camera_physics(camera_physics(), tuning, &error));
  drive::FlatGround ground;
  for (const auto mode : {carview::DriveCameraMode::kChase, carview::DriveCameraMode::kCockpit}) {
    drive::Vehicle vehicle(drive::build_car_params_from_rows({}));
    vehicle.settle_on_ground(ground);
    carview::DriveCameraController controller;
    controller.set_tuning(tuning);
    controller.set_mode(mode);
    drive::Input in{};
    in.throttle = 0.85;
    in.steer = 0.45;
    // Warm up into a brisk accelerating corner so chase yaw lag and FOV spring are active.
    for (int i = 0; i < 180; ++i) {
      vehicle.step(in, ground);
      controller.step_substep(vehicle, &ground, drive::Vehicle::kStep);
    }
    drive::Vehicle::Pose prev_pose = vehicle.pose();
    const auto end_of_prev = controller.evaluate(vehicle, prev_pose, 1.0);
    vehicle.step(in, ground);
    controller.step_substep(vehicle, &ground, drive::Vehicle::kStep);
    const auto start_of_next = controller.evaluate(vehicle, prev_pose, 0.0);
    // Exact C0 continuity across a physics step boundary (alpha 1.0 at step N == alpha 0.0 at step N+1).
    for (size_t k = 0; k < 3; ++k) {
      CHECK(std::abs(end_of_prev.eye[k] - start_of_next.eye[k]) < 1e-9);
      CHECK(std::abs(end_of_prev.target[k] - start_of_next.target[k]) < 1e-9);
    }
    CHECK(std::abs(end_of_prev.fov_deg - start_of_next.fov_deg) < 1e-9);

    // Simulate 72 frames at 144 Hz (alternating 1-step and 0-step frames against 120 Hz physics).
    double accum = 0.0;
    double min_step = 1e9, max_adj_ratio = 1.0, prev_ds = 0.0;
    std::array<double, 3> prev_eye{};
    bool have_prev = false;
    int zero_step_frames = 0;
    constexpr double kDt144 = 1.0 / 144.0;
    for (int f = 0; f < 72; ++f) {
      accum += kDt144;
      int steps = 0;
      while (accum >= drive::Vehicle::kStep) {
        prev_pose = vehicle.pose();
        vehicle.step(in, ground);
        controller.step_substep(vehicle, &ground, drive::Vehicle::kStep);
        accum -= drive::Vehicle::kStep;
        ++steps;
      }
      if (steps == 0) ++zero_step_frames;
      const double alpha = std::clamp(accum / drive::Vehicle::kStep, 0.0, 1.0);
      const auto render_pose = drive::Vehicle::blend(prev_pose, vehicle.pose(), alpha);
      const auto frame = controller.evaluate(vehicle, render_pose, alpha);
      check_frame(frame);
      if (have_prev) {
        const double ds =
            std::hypot(frame.eye[0] - prev_eye[0], frame.eye[1] - prev_eye[1], frame.eye[2] - prev_eye[2]);
        min_step = std::min(min_step, ds);
        if (prev_ds > 1e-6 && ds > 1e-6) max_adj_ratio = std::max(max_adj_ratio, std::max(ds / prev_ds, prev_ds / ds));
        prev_ds = ds;
      }
      prev_eye = frame.eye;
      have_prev = true;
    }
    CHECK(zero_step_frames >= 8);
    CHECK(min_step > 0.02);
    CHECK(max_adj_ratio < 1.15);

    // Large teleport must snap cleanly without interpolating from the old location.
    vehicle.reset({500.0, 0.5, 500.0}, 0.0);
    controller.step_substep(vehicle, &ground, drive::Vehicle::kStep);
    const auto snapped = controller.evaluate(vehicle, vehicle.pose(), 0.25);
    CHECK(std::hypot(snapped.eye[0] - 500.0, snapped.eye[2] - 500.0) < 20.0);
  }
}

void test_rewind_sidecar_race_clocks() {
  carview::WaveDRewindSidecarRing ring;
  for (int i = 0; i <= 20; ++i) {
    carview::WaveDRewindSidecarEntry se{};
    se.sim_time_s = double(i);
    se.ui_race_clock_s = double(i);
    se.ui_crossed_start_line = (i >= 5);
    se.ui_lap_clock_s = se.ui_crossed_start_line ? double(i - 5) : 0.0;
    ring.record(se.sim_time_s, se);
  }
  carview::WaveDRewindSidecarEntry pre{};
  pre.sim_time_s = 20.5;
  pre.ui_race_clock_s = 20.5;
  pre.ui_crossed_start_line = true;
  pre.ui_lap_clock_s = 15.5;
  ring.capture_pre_rewind(pre);

  // Rewind before start-line crossing restores crossed_start_line=false and zero lap clock.
  const auto* early = ring.find_nearest(3.0);
  CHECK(early != nullptr);
  CHECK(near(early->ui_race_clock_s, 3.0));
  CHECK(!early->ui_crossed_start_line);
  CHECK(near(early->ui_lap_clock_s, 0.0));

  // Cancel rewind restores exact pre-rewind live clocks.
  const auto* live = ring.pre_rewind();
  CHECK(live != nullptr);
  CHECK(near(live->ui_race_clock_s, 20.5));
  CHECK(live->ui_crossed_start_line);
  CHECK(near(live->ui_lap_clock_s, 15.5));

  // Confirm rewind truncates future entries cleanly.
  ring.truncate_after(10.0);
  const auto* after_trunc = ring.find_nearest(18.0);
  CHECK(after_trunc != nullptr);
  CHECK(near(after_trunc->sim_time_s, 10.0));
  CHECK(near(after_trunc->ui_lap_clock_s, 5.0));
}

}  // namespace

int main() {
  test_surface_vfs();
  test_catalog_scaling();
  test_oracle_analog();
  test_native_manual_clutch();
  test_camera_vfs();
  test_camera_motion();
  test_chase_body_coordinates();
  test_camera_slope_and_views();
  test_catalog_collision_coordinates();
  test_initial_radio_and_track_delay();
  test_overlay_route_and_grounding();
  test_high_fps_camera_interpolation();
  test_rewind_sidecar_race_clocks();
  return failures == 0 ? 0 : 1;
}
