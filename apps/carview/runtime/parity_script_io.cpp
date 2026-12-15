#include "runtime/parity_script_io.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "drive_helpers_runtime.h"
#include "renderer.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

using shift::core::json_escape;

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;
constexpr uint8_t kUiMaskAlphaThreshold = 16u;

const char* ui_kind_name(uint32_t kind) {
  static constexpr const char* kNames[] = {"round_rect", "line", "arc", "glyph", "image", "image_masked"};
  return kind < 6 ? kNames[kind] : "unknown";
}

bool parse_u64(const std::string& s, int base, uint64_t& out) {
  if (s.empty() || s[0] == '-' || s[0] == '+') return false;
  char* end = nullptr;
  errno = 0;
  const unsigned long long v = std::strtoull(s.c_str(), &end, base);
  if (errno != 0 || !end || *end != '\0') return false;
  out = uint64_t(v);
  return true;
}

bool parse_i64(const std::string& s, int64_t& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  errno = 0;
  const long long v = std::strtoll(s.c_str(), &end, 10);
  if (errno != 0 || !end || *end != '\0') return false;
  out = int64_t(v);
  return true;
}

bool valid_ident(std::string_view s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
  });
}

bool open_output_file(const std::filesystem::path& path, std::ofstream& out, const char* what, std::string& error) {
  if (path.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
  }
  out.open(path, std::ios::binary);
  if (!out) {
    error = std::string("cannot write ") + what + ": " + path.string();
    return false;
  }
  return true;
}

void skip_ws(std::string_view s, size_t& pos) {
  while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
}

bool find_json_key(std::string_view json, std::string_view key, size_t& val_pos) {
  const std::string needle = "\"" + std::string(key) + "\"";
  for (size_t pos = 0; (pos = json.find(needle, pos)) != std::string_view::npos;) {
    pos += needle.size();
    skip_ws(json, pos);
    if (pos < json.size() && json[pos] == ':') {
      ++pos;
      skip_ws(json, pos);
      val_pos = pos;
      return true;
    }
  }
  return false;
}

bool parse_json_number(std::string_view json, size_t& pos, double& out) {
  skip_ws(json, pos);
  if (pos >= json.size()) return false;
  char* end = nullptr;
  const double v = std::strtod(json.data() + pos, &end);
  if (!end || end == json.data() + pos || !std::isfinite(v)) return false;
  pos = size_t(end - json.data());
  out = v;
  return true;
}

bool parse_json_vec3(std::string_view json, std::string_view key, std::array<double, 3>& out) {
  size_t pos = 0;
  if (!find_json_key(json, key, pos) || pos >= json.size() || json[pos] != '[') return false;
  ++pos;
  for (int i = 0; i < 3; ++i) {
    if (!parse_json_number(json, pos, out[size_t(i)])) return false;
    skip_ws(json, pos);
    if (i < 2) {
      if (pos >= json.size() || json[pos] != ',') return false;
      ++pos;
    }
  }
  skip_ws(json, pos);
  return pos < json.size() && json[pos] == ']';
}

bool parse_json_scalar(std::string_view json, std::string_view key, double& out) {
  size_t pos = 0;
  return find_json_key(json, key, pos) && parse_json_number(json, pos, out);
}

uint16_t button_mask_for(drive::PadControl ctrl) {
  static constexpr uint16_t kMasks[size_t(drive::PadControl::kCount)] = {
      0u, kXInputA,    kXInputB,      kXInputX,        kXInputY,        kXInputLB,        kXInputRB,     0u,
      0u, kXInputBack, kXInputDPadUp, kXInputDPadDown, kXInputDPadLeft, kXInputDPadRight, kXInputLThumb, kXInputRThumb};
  const size_t i = size_t(ctrl);
  return i < size_t(drive::PadControl::kCount) ? kMasks[i] : 0u;
}

double pad_control_axis(const Fh1TestGamepad& pad, drive::PadControl ctrl, double dz_in, double dz_out) {
  if (ctrl == drive::PadControl::kLeftTrigger)
    return drive::apply_deadzone_unsigned(double(pad.left_trigger) / 255.0, dz_in, dz_out);
  if (ctrl == drive::PadControl::kRightTrigger)
    return drive::apply_deadzone_unsigned(double(pad.right_trigger) / 255.0, dz_in, dz_out);
  return (pad.buttons & button_mask_for(ctrl)) != 0 ? 1.0 : 0.0;
}

bool parse_input_cmd(std::istringstream& row, Fh1TestScript& out, std::string& err) {
  std::string sf, sb, slt, srt, slx, sly, srx, sry, extra;
  if (!(row >> sf >> sb >> slt >> srt >> slx >> sly >> srx >> sry) || (row >> extra)) {
    err = "input expects 8 arguments";
    return false;
  }
  uint64_t frame = 0, btn = 0, lt = 0, rt = 0;
  int64_t lx = 0, ly = 0, rx = 0, ry = 0;
  if (!parse_u64(sf, 10, frame) || !parse_u64(sb, 16, btn) || !parse_u64(slt, 10, lt) || !parse_u64(srt, 10, rt) ||
      !parse_i64(slx, lx) || !parse_i64(sly, ly) || !parse_i64(srx, rx) || !parse_i64(sry, ry)) {
    err = "invalid input value";
    return false;
  }
  if ((!out.inputs.empty() && frame <= out.inputs.back().frame) || btn > 0xFFFFu || lt > 255u || rt > 255u ||
      lx < -32768 || lx > 32767 || ly < -32768 || ly > 32767 || rx < -32768 || rx > 32767 || ry < -32768 ||
      ry > 32767) {
    err = "input out of range or order";
    return false;
  }
  out.inputs.push_back(
      {frame, {uint16_t(btn), uint8_t(lt), uint8_t(rt), int16_t(lx), int16_t(ly), int16_t(rx), int16_t(ry)}});
  return true;
}

bool parse_wait_cmd(std::istringstream& row, Fh1TestScript& out, std::string& err) {
  std::string sf, smax, cond, arg, extra;
  Fh1TestWaitStep w;
  if (!(row >> sf >> smax >> cond) || !parse_u64(sf, 10, w.frame) || !parse_u64(smax, 10, w.max_frames) ||
      w.frame == 0 || w.max_frames == 0) {
    err = "invalid wait header";
    return false;
  }
  if (cond == "vehicle") {
    w.condition = Fh1TestWaitStep::Condition::kVehicle;
  } else if (cond == "freeroam") {
    w.condition = Fh1TestWaitStep::Condition::kFreeRoam;
  } else if (cond == "rally-stage-saved") {
    w.condition = Fh1TestWaitStep::Condition::kRallyStageSaved;
  } else if (cond == "vehicle-moved" && (row >> arg)) {
    uint64_t dist = 0;
    if (!parse_u64(arg, 10, dist) || dist == 0) {
      err = "invalid vehicle-moved distance";
      return false;
    }
    w.condition = Fh1TestWaitStep::Condition::kVehicleMoved;
    w.distance_m = double(dist);
    w.argument = arg;
  } else if (cond == "movie" && (row >> arg)) {
    w.condition = Fh1TestWaitStep::Condition::kMovie;
    w.argument = arg;
  } else if (cond == "file" && (row >> arg)) {
    w.condition = Fh1TestWaitStep::Condition::kFile;
    w.argument = arg;
  } else {
    err = "unknown wait condition '" + cond + "'";
    return false;
  }
  if ((row >> extra) || (!out.waits.empty() && w.frame <= out.waits.back().frame)) {
    err = "wait trailing token or non-increasing frame";
    return false;
  }
  out.waits.push_back(std::move(w));
  return true;
}

bool write_solid_mask_png(const std::filesystem::path& path, uint32_t width, uint32_t height, uint8_t value,
                          std::string& error) {
  if (path.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
  }
  const size_t pixels = size_t(width) * size_t(height);
  std::vector<uint8_t> mask(pixels * 4u, 255u);
  if (value != 255u) {
    for (size_t i = 0; i < pixels; ++i) {
      mask[i * 4u + 0u] = mask[i * 4u + 1u] = mask[i * 4u + 2u] = value;
    }
  }
  if (!write_png(path.string(), width, height, 4, mask.data())) {
    error = "cannot write UI alpha mask PNG: " + path.string();
    return false;
  }
  return true;
}

}  // namespace

const char* fh1test_wait_condition_name(Fh1TestWaitStep::Condition c) {
  static constexpr const char* kNames[] = {"vehicle", "freeroam", "vehicle-moved",
                                           "movie",   "file",     "rally-stage-saved"};
  const size_t idx = size_t(c);
  return idx < 6 ? kNames[idx] : "vehicle";
}

Fh1TestGamepad Fh1TestScript::sample_input(uint64_t frame) const {
  Fh1TestGamepad out{};
  for (const auto& step : inputs) {
    if (step.frame > frame) break;
    out = step.pad;
  }
  return out;
}

bool parse_fh1test_script(std::string_view text, Fh1TestScript& out, std::string& error) {
  out = Fh1TestScript{};
  std::istringstream in{std::string(text)};
  std::string line;
  size_t line_no = 0;
  bool seen_clock = false, seen_stop = false;
  auto fail = [&](const std::string& msg) {
    error = "line " + std::to_string(line_no) + ": " + msg;
    return false;
  };
  while (std::getline(in, line)) {
    ++line_no;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("# clock-hz ", 0) == 0) {
      uint64_t hz = 0;
      if (seen_clock || !parse_u64(line.substr(11), 10, hz) || hz == 0 || hz > 240) return fail("invalid # clock-hz");
      out.clock_hz = uint32_t(hz);
      seen_clock = true;
      continue;
    }
    if (line.empty() || line[0] == '#') continue;
    std::istringstream row(line);
    std::string cmd, sub_err;
    if (!(row >> cmd)) continue;
    if (cmd == "input") {
      if (!parse_input_cmd(row, out, sub_err)) return fail(sub_err);
    } else if (cmd == "wait") {
      if (!parse_wait_cmd(row, out, sub_err)) return fail(sub_err);
    } else if (cmd == "capture") {
      std::string sf, name, extra;
      uint64_t frame = 0;
      if (!(row >> sf >> name) || (row >> extra) || !parse_u64(sf, 10, frame) || frame == 0 || !valid_ident(name) ||
          (!out.captures.empty() && frame <= out.captures.back().frame)) {
        return fail("invalid capture command");
      }
      out.captures.push_back({frame, std::move(name)});
    } else if (cmd == "audiocapture") {
      std::string sf, extra;
      uint64_t frame = 0;
      if (!(row >> sf) || (row >> extra) || !parse_u64(sf, 10, frame)) return fail("invalid audiocapture command");
      out.has_audio_capture = true;
      out.audio_capture_frame = frame;
    } else if (cmd == "stop") {
      std::string sf, extra;
      uint64_t frame = 0;
      if (seen_stop || !(row >> sf) || (row >> extra) || !parse_u64(sf, 10, frame) || frame == 0) {
        return fail("invalid stop command");
      }
      out.stop_frame = frame;
      seen_stop = true;
    } else if (cmd == "cvar" || cmd == "hostkey" || cmd == "hostclick" || cmd == "xamdialog" || cmd == "mark" ||
               cmd == "scanpoke" || cmd == "snapshot" || cmd == "poke") {
      continue;
    } else {
      return fail("unknown command '" + cmd + "'");
    }
  }
  if (out.inputs.empty() || out.inputs.front().frame != 0) {
    error = ".fh1test must start with input frame 0";
    return false;
  }
  if (!seen_stop || (!out.captures.empty() && out.stop_frame <= out.captures.back().frame)) {
    error = ".fh1test stop frame must follow every capture";
    return false;
  }
  return true;
}

bool load_fh1test_script(const std::filesystem::path& path, Fh1TestScript& out, std::string& error) {
  std::string text;
  if (!shift::core::read_text_file(path, text)) {
    error = "cannot open file: " + path.string();
    return false;
  }
  return parse_fh1test_script(text, out, error);
}

drive::CameraView Fh1CameraLock::to_camera_view() const {
  auto norm = [](std::array<double, 3> v, std::array<double, 3> fb) {
    const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return n > 1e-9 ? std::array<double, 3>{v[0] / n, v[1] / n, v[2] / n} : fb;
  };
  drive::CameraView cv{};
  cv.eye = eye;
  cv.forward = norm(forward, {0.0, 0.0, 1.0});
  cv.up = norm(up, {0.0, 1.0, 0.0});
  cv.fov_degrees = std::clamp(vfov_deg, 10.0, 140.0);
  cv.near_clip = std::max(0.01, near_z);
  return cv;
}

bool parse_camera_lock_json(std::string_view json, Fh1CameraLock& out, std::string& error) {
  out = Fh1CameraLock{};
  if (!parse_json_vec3(json, "eye", out.eye)) {
    error = "camera-lock JSON missing 'eye'";
    return false;
  }
  if (!parse_json_vec3(json, "forward", out.forward)) {
    error = "camera-lock JSON missing 'forward'";
    return false;
  }
  (void)parse_json_vec3(json, "up", out.up);
  (void)parse_json_scalar(json, "vfov_deg", out.vfov_deg);
  (void)parse_json_scalar(json, "near_z", out.near_z);
  (void)parse_json_scalar(json, "far_z", out.far_z);
  out.has_tod = parse_json_scalar(json, "tod_s", out.tod_s);
  return true;
}

bool load_camera_lock_json(const std::filesystem::path& path, Fh1CameraLock& out, std::string& error) {
  std::string text;
  if (!shift::core::read_text_file(path, text)) {
    error = "cannot open file: " + path.string();
    return false;
  }
  return parse_camera_lock_json(text, out, error);
}

void xinput_to_drive_input(const Fh1TestGamepad& pad, uint16_t prev_buttons, const drive::ControlSettings& controls,
                           drive::Input& out_input, double& out_look_yaw, bool& out_switch_camera_edge) {
  out_input = drive::Input{};
  const auto layout = drive::apply_handbrake_clutch_swap(drive::default_controller_layout(controls.layout_id),
                                                         controls.switch_handbrake_clutch);
  const auto& dz = controls.deadzones;
  out_input.steer = drive::apply_deadzone_signed(std::clamp(double(pad.thumb_lx) / 32767.0, -1.0, 1.0),
                                                 dz.steering_inside, dz.steering_outside);
  out_input.throttle = pad_control_axis(pad, layout.control_for("Gas"), dz.throttle_inside, dz.throttle_outside);
  out_input.brake = pad_control_axis(pad, layout.control_for("Brake"), dz.brake_inside, dz.brake_outside);
  out_input.handbrake =
      pad_control_axis(pad, layout.control_for("Handbrake"), dz.handbrake_inside, dz.handbrake_outside) > 0.5;
  out_input.clutch = pad_control_axis(pad, layout.control_for("Clutch"), dz.clutch_inside, dz.clutch_outside);
  const uint16_t rising = uint16_t(pad.buttons & ~prev_buttons);
  const bool up_edge = (rising & button_mask_for(layout.control_for("ShiftUp"))) != 0;
  const bool dn_edge = (rising & button_mask_for(layout.control_for("ShiftDown"))) != 0;
  out_input.shift = up_edge ? +1 : (dn_edge ? -1 : 0);
  out_switch_camera_edge = (rising & button_mask_for(layout.control_for("SwitchCamera"))) != 0;
  const double rx = std::clamp(double(pad.thumb_rx) / 32767.0, -1.0, 1.0);
  const double ry = std::clamp(double(pad.thumb_ry) / 32767.0, -1.0, 1.0);
  out_look_yaw = drive::right_stick_look_target(rx, -ry);
}

std::string format_physics_jsonl_line(const drive::Vehicle& vehicle, const drive::Input& input, uint64_t frame,
                                      double t_s) {
  const drive::Vec3 pos = vehicle.position(), vel = vehicle.velocity();
  const drive::Vec3 fwd = drive::rotate(vehicle.orientation(), {0.0, 0.0, 1.0});
  const drive::Vec3 up = drive::rotate(vehicle.orientation(), {0.0, 1.0, 0.0});
  const double speed_mps = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
  const double forward_speed_mps = vel.x * fwd.x + vel.y * fwd.y + vel.z * fwd.z;
  const auto& w = vehicle.wheels();
  char buf[1280];
  std::snprintf(buf, sizeof(buf),
                "{\"t_s\":%.6f,\"frame\":%llu,\"x\":%.5f,\"y\":%.5f,\"z\":%.5f,"
                "\"vx\":%.5f,\"vy\":%.5f,\"vz\":%.5f,\"speed_mps\":%.5f,\"forward_speed_mps\":%.5f,\"yaw_deg\":%.4f,"
                "\"forward\":[%.5f,%.5f,%.5f],\"up\":[%.5f,%.5f,%.5f],"
                "\"rpm\":%.2f,\"gear\":%d,\"gas\":%.4f,\"brake\":%.4f,\"steer\":%.4f,"
                "\"clutch\":%.4f,\"handbrake\":%.4f,"
                "\"wheel_susp\":[%.5f,%.5f,%.5f,%.5f],\"wheel_slip_ratio\":[%.5f,%.5f,%.5f,%.5f],"
                "\"wheel_slip_angle\":[%.5f,%.5f,%.5f,%.5f],\"wheel_load\":[%.2f,%.2f,%.2f,%.2f],"
                "\"surfaces\":[%d,%d,%d,%d],\"contact\":[%d,%d,%d,%d]}",
                t_s, static_cast<unsigned long long>(frame), pos.x, pos.y, pos.z, vel.x, vel.y, vel.z, speed_mps,
                forward_speed_mps, std::atan2(fwd.x, fwd.z) * kRadToDeg, fwd.x, fwd.y, fwd.z, up.x, up.y, up.z,
                vehicle.rpm(), vehicle.gear(), input.throttle, input.brake, input.steer, input.clutch,
                input.handbrake ? 1.0 : 0.0, w[0].compression, w[1].compression, w[2].compression, w[3].compression,
                w[0].slip_ratio, w[1].slip_ratio, w[2].slip_ratio, w[3].slip_ratio, w[0].slip_angle, w[1].slip_angle,
                w[2].slip_angle, w[3].slip_angle, w[0].load, w[1].load, w[2].load, w[3].load, w[0].surface,
                w[1].surface, w[2].surface, w[3].surface, w[0].contact ? 1 : 0, w[1].contact ? 1 : 0,
                w[2].contact ? 1 : 0, w[3].contact ? 1 : 0);
  return std::string(buf);
}

bool write_fh1test_result_json(const std::filesystem::path& path, const Fh1TestResultSummary& s, std::string& error) {
  std::ofstream out;
  if (!open_output_file(path, out, "result JSON", error)) return false;
#ifdef NDEBUG
  constexpr const char* kBuildConfig = "Release";
#else
  constexpr const char* kBuildConfig = "Debug";
#endif
  out << "{\n  \"schema\": \"shift-engine.fh1test-result.v1\",\n  \"build_config\": \"" << kBuildConfig
      << "\",\n  \"script\": \"" << json_escape(s.script_path) << "\",\n  \"game_id\": \"" << json_escape(s.game_id)
      << "\",\n  \"car\": \"" << json_escape(s.car)
      << "\",\n  \"parity_retail\": " << (s.parity_retail ? "true" : "false")
      << ",\n  \"camera_locked\": " << (s.camera_locked ? "true" : "false") << ",\n  \"clock_hz\": " << s.clock_hz
      << ",\n  \"width\": " << s.width << ",\n  \"height\": " << s.height << ",\n  \"fps_cap\": " << s.fps_cap
      << ",\n  \"stop_frame\": " << s.stop_frame << ",\n  \"total_ticks\": " << s.total_ticks
      << ",\n  \"physics_jsonl\": \"" << json_escape(s.physics_jsonl_path) << "\",\n  \"audio_wav\": \""
      << json_escape(s.audio_wav_path) << "\",\n  \"waits\": [\n";
  for (size_t i = 0; i < s.waits.size(); ++i) {
    const auto& w = s.waits[i];
    out << "    {\"frame\": " << w.frame << ", \"condition\": \"" << json_escape(w.condition)
        << "\", \"elapsed_frames\": " << w.elapsed_frames << ", \"timed_out\": " << (w.timed_out ? "true" : "false")
        << "}" << (i + 1 < s.waits.size() ? "," : "") << "\n";
  }
  out << "  ],\n  \"captures\": [\n";
  for (size_t i = 0; i < s.captures.size(); ++i) {
    const auto& c = s.captures[i];
    char pose_buf[256];
    std::snprintf(pose_buf, sizeof(pose_buf), "{\"x\":%.5f,\"y\":%.5f,\"z\":%.5f,\"yaw_deg\":%.4f,\"speed_mps\":%.5f}",
                  c.pos[0], c.pos[1], c.pos[2], c.yaw_deg, c.speed_mps);
    out << "    {\"frame\": " << c.frame << ", \"name\": \"" << json_escape(c.name) << "\", \"t_s\": " << c.t_s
        << ", \"png\": \"" << json_escape(c.png_path) << "\", \"ui_json\": \"" << json_escape(c.ui_json_path)
        << "\", \"mask_png\": \"" << json_escape(c.mask_png_path) << "\", \"vehicle_pose\": " << pose_buf << "}"
        << (i + 1 < s.captures.size() ? "," : "") << "\n";
  }
  out << "  ]\n}\n";
  return bool(out);
}

bool write_ui_tree_json(const std::filesystem::path& path, std::string_view capture_name, uint64_t frame,
                        uint32_t width, uint32_t height, std::span<const ui::Instance> items, std::string& error,
                        std::span<const Fh1UiTextNode> text_nodes) {
  std::ofstream out;
  if (!open_output_file(path, out, "UI tree JSON", error)) return false;
  const size_t total_nodes = text_nodes.size() + items.size();
  out << "{\n  \"schema\": \"shift-engine.ui-tree.v1\",\n  \"capture\": \"" << json_escape(capture_name)
      << "\",\n  \"frame\": " << frame << ",\n  \"width\": " << width << ",\n  \"height\": " << height
      << ",\n  \"node_count\": " << total_nodes << ",\n  \"nodes\": [\n";
  size_t emitted = 0;
  for (const auto& tn : text_nodes) {
    char bbox[128];
    std::snprintf(bbox, sizeof(bbox), "[%.2f,%.2f,%.2f,%.2f]", tn.screen_bbox[0], tn.screen_bbox[1], tn.screen_bbox[2],
                  tn.screen_bbox[3]);
    out << "    {\"path\":\"" << json_escape(tn.path)
        << "\",\"kind\":\"text\",\"visible\":" << (tn.visible ? "true" : "false") << ",\"screen_bbox\":" << bbox
        << ",\"text\":\"" << json_escape(tn.text) << "\"";
    if (!tn.active_bgf_slide.empty()) out << ",\"active_bgf_slide\":\"" << json_escape(tn.active_bgf_slide) << "\"";
    out << "}" << (++emitted < total_nodes ? "," : "") << "\n";
  }
  for (size_t i = 0; i < items.size(); ++i) {
    const auto& it = items[i];
    const char* kind = ui_kind_name(it.kind);
    const bool visible = ((it.color >> 24) & 0xFFu) != 0u;
    char tex_id[96] = "", row[640];
    if (it.kind == ui::kImage || it.kind == ui::kImageMasked)
      std::snprintf(tex_id, sizeof(tex_id), "atlas:%.4f,%.4f,%.4f,%.4f", it.q[0], it.q[1], it.q[2], it.q[3]);
    const float bx0 = std::min(it.rect[0], it.rect[2]), by0 = std::min(it.rect[1], it.rect[3]);
    const float bx1 = std::max(it.rect[0], it.rect[2]), by1 = std::max(it.rect[1], it.rect[3]);
    std::snprintf(row, sizeof(row),
                  "    {\"index\":%zu,\"path\":\"draw/%s/%zu\",\"kind\":\"%s\",\"visible\":%s,"
                  "\"x0\":%.2f,\"y0\":%.2f,\"x1\":%.2f,\"y1\":%.2f,\"screen_bbox\":[%.2f,%.2f,%.2f,%.2f],"
                  "\"color\":\"0x%08X\",\"opacity\":%.4f,\"texture_id\":\"%s\"}%s\n",
                  i, kind, i, kind, visible ? "true" : "false", bx0, by0, bx1, by1, bx0, by0, bx1, by1, it.color,
                  double((it.color >> 24) & 0xFFu) / 255.0, tex_id, (++emitted < total_nodes) ? "," : "");
    out << row;
  }
  out << "  ]\n}\n";
  return bool(out);
}

bool write_ui_alpha_mask_png(const std::filesystem::path& path, uint32_t width, uint32_t height,
                             std::span<const ui::Instance> items, std::string& error) {
  if (width == 0 || height == 0) {
    error = "invalid mask dimensions";
    return false;
  }
  if (path.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
  }
  const size_t pixels = size_t(width) * size_t(height);
  std::vector<uint8_t> raster(pixels * 4u, 0u), mask(pixels * 4u, 0u);
  const bool no_cpu_atlas = ui::gpu_atlas_mode() || ui::atlas_cpu_bytes() == 0;
  if (!items.empty() && !no_cpu_atlas) ui::rasterize(items, raster, width, height);
  if (!items.empty() && no_cpu_atlas) {
    std::vector<ui::Instance> shapes;
    for (const ui::Instance& it : items) {
      if (it.kind != ui::kImage && it.kind != ui::kImageMasked) {
        shapes.push_back(it);
        continue;
      }
      if ((it.color >> 24) == 0u) continue;
      const int x0 = std::max(0, int(std::floor(it.rect[0]))), y0 = std::max(0, int(std::floor(it.rect[1])));
      const int x1 = std::min(int(width), int(std::ceil(it.rect[2]))),
                y1 = std::min(int(height), int(std::ceil(it.rect[3])));
      for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) raster[(size_t(y) * width + size_t(x)) * 4u + 3u] = 255u;
    }
    if (!shapes.empty()) ui::rasterize(shapes, raster, width, height);
  }
  for (size_t i = 0; i < pixels; ++i) {
    const uint8_t* s = &raster[i * 4u];
    const uint8_t v = (s[3] >= kUiMaskAlphaThreshold || s[0] >= kUiMaskAlphaThreshold ||
                       s[1] >= kUiMaskAlphaThreshold || s[2] >= kUiMaskAlphaThreshold)
                          ? 255u
                          : 0u;
    mask[i * 4u + 0u] = mask[i * 4u + 1u] = mask[i * 4u + 2u] = v;
    mask[i * 4u + 3u] = 255u;
  }
  if (!write_png(path.string(), width, height, 4, mask.data())) {
    error = "cannot write UI alpha mask PNG: " + path.string();
    return false;
  }
  return true;
}

bool write_ui_alpha_mask_gpu(Renderer& renderer, const std::filesystem::path& path, uint32_t width, uint32_t height,
                             std::span<const ui::Instance> items, bool map_open, std::string& error) {
  if (width == 0 || height == 0) {
    error = "invalid mask dimensions";
    return false;
  }
  if (!map_open && renderer.last_ui_shape_count() == 0u) return write_solid_mask_png(path, width, height, 0u, error);
  if (renderer.hdr_active() != modern::HdrMode::kOff) return write_ui_alpha_mask_png(path, width, height, items, error);
  const bool prev_skip = renderer.skip_scene();
  renderer.set_skip_scene(true);
  renderer.set_overlay_scaled(std::vector<uint8_t>{0u, 0u, 0u, 0u}, 1u, 1u, 0, 0, width, height, 0);
  std::vector<uint8_t> ui_rgba;
  std::string gpu_err;
  const bool gpu_ok = renderer.render_offscreen(FrameConstants{}, width, height, ui_rgba, gpu_err);
  renderer.set_overlay({}, 0, 0, 0, 0, 0);
  renderer.set_skip_scene(prev_skip);
  const size_t pixels = size_t(width) * size_t(height);
  if (!gpu_ok || ui_rgba.size() < pixels * 4u) return write_ui_alpha_mask_png(path, width, height, items, error);
  if (path.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
  }
  std::vector<uint8_t> mask(pixels * 4u, 255u);
  for (size_t i = 0; i < pixels; ++i) {
    const uint8_t* s = &ui_rgba[i * 4u];
    const uint8_t v = (s[3] >= kUiMaskAlphaThreshold || s[0] >= kUiMaskAlphaThreshold ||
                       s[1] >= kUiMaskAlphaThreshold || s[2] >= kUiMaskAlphaThreshold)
                          ? 255u
                          : 0u;
    mask[i * 4u + 0u] = mask[i * 4u + 1u] = mask[i * 4u + 2u] = v;
    mask[i * 4u + 3u] = 255u;
  }
  if (!write_png(path.string(), width, height, 4, mask.data())) {
    error = "cannot write UI alpha mask PNG: " + path.string();
    return false;
  }
  return true;
}

}  // namespace carview
