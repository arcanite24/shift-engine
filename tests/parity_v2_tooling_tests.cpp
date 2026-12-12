// Unit tests for Parity Tooling v2 C++ primitives: shared presets, asset
// overlap/integrity auditor, and real UI4 runtime tree exporter.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "drive_cli.h"
#include "games/fh2/fh2_live_audio_engine.h"
#include "radio_stream_decoder.h"
#include "render/render_depth.h"
#include "render/texture_swizzle.h"
#include "runtime/asset_audit.h"
#include "runtime/live_telemetry_writer.h"
#include "runtime/oracle_pad_source.h"
#include "runtime/preset_config.h"
#include "titles/shared/forzatech_car_filter.h"
#include "ui4_tree_export.h"

namespace {

int g_failures = 0;

void expect(bool cond, const char* expr, int line) {
  if (!cond) {
    std::cerr << "FAIL line " << line << ": " << expr << "\n";
    ++g_failures;
  }
}

#define EXPECT(x) expect((x), #x, __LINE__)

void test_preset_config() {
  EXPECT(carview::parse_multi_game_graphics_preset("retail_360") == carview::MultiGameGraphicsPreset::kRetail360);
  EXPECT(carview::parse_multi_game_graphics_preset("default") == carview::MultiGameGraphicsPreset::kDefault);

  carview::DriveConfig cfg;
  cfg.game_id = "fh2";
  carview::apply_deterministic_runtime_defaults(cfg, false, false);
  EXPECT(cfg.deterministic);
  EXPECT(cfg.mods_off);
  EXPECT(cfg.traffic_seed == 1);
  EXPECT(cfg.race_options.seed == 1);

  carview::apply_multi_game_graphics_preset(cfg, carview::MultiGameGraphicsPreset::kRetail360, false, false);
  EXPECT(cfg.graphics_preset == "retail_360");
  EXPECT(cfg.width == 1280u && cfg.height == 720u);
  EXPECT(cfg.cli_graphics.ssao == carview::modern::SsaoQuality::kOff);
  EXPECT(cfg.cli_graphics.fps_cap == 30);
}

void test_asset_overlap_and_audit_json() {
  // Identical bounding boxes for stock + aftermarket bumper variant -> must flag overlap!
  std::vector<carview::PartBoundsRecord> bad_parts = {
      {"bumperF", {-0.95f, 0.15f, 1.80f}, {0.95f, 0.72f, 2.35f}, false},
      {"bumperFa", {-0.95f, 0.15f, 1.80f}, {0.95f, 0.72f, 2.35f}, false},
      {"interior", {-0.75f, 0.40f, -0.80f}, {0.75f, 1.15f, 0.70f}, false},
      {"interior_tub", {-0.74f, 0.40f, -0.80f}, {0.74f, 1.15f, 0.70f}, true},
  };
  std::vector<std::string> pairs;
  uint32_t cockpit_dups = 0;
  const uint32_t overlaps = carview::audit_car_part_overlaps(bad_parts, 0.60f, &pairs, &cockpit_dups);
  EXPECT(overlaps == 1u);
  EXPECT(cockpit_dups == 1u);
  EXPECT(pairs.size() == 2u);

  // Disjoint stock parts -> zero overlaps!
  std::vector<carview::PartBoundsRecord> clean_parts = {
      {"bumperF", {-0.95f, 0.15f, 1.80f}, {0.95f, 0.72f, 2.35f}, false},
      {"bumperR", {-0.95f, 0.15f, -2.35f}, {0.95f, 0.72f, -1.80f}, false},
      {"hood", {-0.80f, 0.75f, 0.70f}, {0.80f, 0.98f, 1.95f}, false},
  };
  uint32_t clean_cockpit = 0;
  EXPECT(carview::audit_car_part_overlaps(clean_parts, 0.60f, nullptr, &clean_cockpit) == 0u);
  EXPECT(clean_cockpit == 0u);

  carview::reset_multi_game_asset_audit("fh2");
  auto& aud = carview::active_multi_game_asset_audit();
  aud.reverse_z_enabled = true;
  aud.backface_cull_enabled = true;
  carview::CarAssetAuditEntry entry{};
  entry.media_name = "LAM_Huracan_14";
  entry.carbin_member = "lam_huracan_14_lod0.carbin";
  entry.body_atlas_member = "nodamage_lod0.xds";
  aud.record_car(entry);
  EXPECT(aud.tier1_passed());

  const auto tmp_json = std::filesystem::temp_directory_path() / "shift_parity_v2_audit_test.json";
  std::string err;
  EXPECT(carview::write_asset_audit_json(tmp_json, aud, err));
  std::ifstream ifs(tmp_json);
  std::string txt((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  EXPECT(txt.find("\"passed\": true") != std::string::npos);
  EXPECT(txt.find("\"LAM_Huracan_14\"") != std::string::npos);
  std::error_code ec;
  std::filesystem::remove(tmp_json, ec);
}

void test_real_ui4_tree_export() {
  carview::ui::List lst;
  // Fullscreen scrim should be ignored; real widgets in top_bar & bottom_right should be measured.
  lst.rect(0.0f, 0.0f, 1280.0f, 720.0f, carview::ui::rgba(0, 0, 0, 120), 0.0f);
  lst.rect(80.0f, 24.0f, 420.0f, 56.0f, carview::ui::rgba(255, 255, 255, 255), 4.0f);
  lst.rect(1040.0f, 540.0f, 1210.0f, 690.0f, carview::ui::rgba(240, 140, 20, 255), 8.0f);

  std::vector<carview::Fh1UiTextNode> nodes;
  carview::export_real_ui4_nodes(lst.items(), "947_hud", 1280u, 720u, nodes);
  EXPECT(nodes.size() == 2u);
  bool saw_top = false, saw_br = false;
  for (const auto& n : nodes) {
    if (n.path == "947_hud/top_bar") {
      saw_top = true;
      EXPECT(n.screen_bbox[0] == 80.0f && n.screen_bbox[2] == 420.0f);
    }
    if (n.path == "947_hud/bottom_right") {
      saw_br = true;
      EXPECT(n.screen_bbox[0] == 1040.0f && n.screen_bbox[3] == 690.0f);
    }
  }
  EXPECT(saw_top && saw_br);
}

void test_wave_b_car_filter_depth_and_swizzle() {
  // 1. Upgrade kit deduplication: stock bumperF present -> skip bumperFa/b/race; no stock exhaust -> keep exhausta only.
  fh1::Carbin cb{};
  auto add_part = [&](const char* name) {
    fh1::CarbinPart p{};
    p.name = name;
    p.bounds = {0.0f, 0.0f, 0.0f, -0.5f, -0.25f, -0.25f, 0.5f, 0.25f, 0.25f};
    cb.parts.push_back(std::move(p));
  };
  add_part("bumperF");
  add_part("bumperFa");
  add_part("bumperFb");
  add_part("bumperFrace");
  add_part("exhausta");
  add_part("exhaustb");
  add_part("glassFb");
  add_part("rollcagea");
  add_part("mirrorRa");  // non-upgrade lettered part must NEVER be skipped
  add_part("fenderL");
  add_part("fenderR");
  add_part("fenderLa");

  carview::CarUpgradeFilter filt;
  filt.index_carbin(cb);
  EXPECT(!filt.should_skip_upgrade_variant("bumperF"));
  EXPECT(filt.should_skip_upgrade_variant("bumperFa"));
  EXPECT(filt.should_skip_upgrade_variant("bumperFb"));
  EXPECT(filt.should_skip_upgrade_variant("bumperFrace"));
  EXPECT(!filt.should_skip_upgrade_variant("exhausta"));
  EXPECT(filt.should_skip_upgrade_variant("exhaustb"));
  EXPECT(filt.should_skip_upgrade_variant("glassFb"));
  EXPECT(filt.should_skip_upgrade_variant("rollcagea"));
  EXPECT(!filt.should_skip_upgrade_variant("mirrorRa"));
  EXPECT(!filt.should_skip_upgrade_variant("fenderL"));
  EXPECT(!filt.should_skip_upgrade_variant("fenderR"));
  EXPECT(filt.should_skip_upgrade_variant("fenderLa"));

  // 2. Reverse-Z projection maps near -> z_ndc == 1.0, far -> z_ndc == 0.0.
  float vp[16]{};
  carview::build_multi_game_camera_vp({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 10.0f}, {0.0f, 1.0f, 0.0f}, 50.0f, 16.0f / 9.0f,
                                      0.25f, 4500.0f, /*reverse_z=*/true, vp);
  auto ndc_z = [&](float z) {
    const float cz = vp[8] * z + vp[14];
    const float cw = vp[11] * z + vp[15];
    return cz / cw;
  };
  EXPECT(std::fabs(ndc_z(0.25f) - 1.0f) < 1e-3f);
  EXPECT(std::fabs(ndc_z(4500.0f) - 0.0f) < 1e-3f);
  EXPECT(ndc_z(10.0f) > ndc_z(100.0f));

  // 3. Xenos channel swizzle -> hardware VkComponentMapping.
  const auto sw = carview::xenos_swizzle_to_vk_components({1u, 0u, 4u, 5u});
  EXPECT(sw.r == VK_COMPONENT_SWIZZLE_G);
  EXPECT(sw.g == VK_COMPONENT_SWIZZLE_R);
  EXPECT(sw.b == VK_COMPONENT_SWIZZLE_ZERO);
  EXPECT(sw.a == VK_COMPONENT_SWIZZLE_ONE);
  EXPECT(carview::is_non_identity_xenos_swizzle({1u, 0u, 4u, 5u}));
  EXPECT(!carview::is_non_identity_xenos_swizzle({0u, 1u, 2u, 3u}));
}

void test_wave_c_live_audio_contour_and_full_radio_decode() {
  // 1. Fh2LiveAudioEngine snapshot matrix transitions & clean zero-HF-boost ambience speed fade.
  shift::games::fh2::Fh2LiveAudioEngine audio_eng;
  EXPECT(audio_eng.music_gain() == 0.0f);
  audio_eng.set_snapshot_mode(shift::games::fh2::Fh2AudioSnapshotMode::kUiExterior);
  EXPECT(audio_eng.snapshot_mode() == shift::games::fh2::Fh2AudioSnapshotMode::kUiExterior);
  audio_eng.set_snapshot_mode(shift::games::fh2::Fh2AudioSnapshotMode::kRewind);
  EXPECT(audio_eng.snapshot_mode() == shift::games::fh2::Fh2AudioSnapshotMode::kRewind);
  EXPECT(shift::games::fh2::fh2_quad_ambience_speed_atten(35.0f) == 1.0f);
  EXPECT(shift::games::fh2::fh2_quad_ambience_speed_atten(40.0f) == 0.0f);

  // 2. WAV writer emits valid RIFF/WAVE PCM16 stereo header + payload.
  constexpr size_t kFrames = 4800u;
  std::vector<float> chunked(kFrames * 2u, 0.0f);
  for (size_t i = 0; i < kFrames; ++i) {
    const float v = static_cast<float>(int(i % 64u) - 32) / 128.0f;
    chunked[i * 2u] = v;
    chunked[i * 2u + 1u] = v * 0.85f;
  }
  const std::filesystem::path wav_p = std::filesystem::temp_directory_path() / "shift_parity_v2_wave_c_test.wav";
  EXPECT(shift::games::fh2::write_fh2_pcm16_stereo_wav(wav_p, 48000, chunked.data(), kFrames));
  EXPECT(std::filesystem::file_size(wav_p) == 44u + kFrames * 4u);
  std::error_code ec;
  std::filesystem::remove(wav_p, ec);

  // 3. Radio stream decoder removes 60s / 2MiB cap: 90s raw PCM track decodes in full.
  EXPECT(carview::kMaxRadioTrackCompressedBytes >= 32u * 1024u * 1024u);
  audio::FsbSample sample{};
  sample.rate = 8000;
  sample.channels = 1;
  sample.mode = 0x00000010u;  // 16-bit PCM
  const size_t ninety_sec_frames = 8000u * 90u;
  std::vector<uint8_t> raw(ninety_sec_frames * 2u, 0u);
  for (size_t i = 0; i < ninety_sec_frames; ++i) {
    const int16_t v = static_cast<int16_t>((i & 63u) * 200u);
    raw[i * 2u] = static_cast<uint8_t>(v & 0xFF);
    raw[i * 2u + 1u] = static_cast<uint8_t>((v >> 8) & 0xFF);
  }
  std::vector<float> stereo_out;
  int out_rate = 0;
  EXPECT(carview::decode_radio_raw_pcm_to_stereo(sample, raw, 48000, stereo_out, out_rate));
  EXPECT(out_rate == 8000);
  EXPECT(stereo_out.size() == ninety_sec_frames * 2u);
}

void test_oracle_pad_bridge_and_live_telemetry() {
  carview::OraclePadSource pad;
  EXPECT(pad.init("Local\\ShiftUnitTestNonExistentPad"));
  EXPECT(pad.enabled());

  std::vector<SDL_Event> evs;
  carview::OraclePadShmState s1{};
  s1.seq = 1;
  s1.buttons = 0x1010u;  // A (SOUTH) + START
  s1.rt = 255;
  s1.lt = 64;
  s1.lx = 16384;
  pad.feed_state(s1, evs);
  bool saw_a_down = false;
  bool saw_start_down = false;
  bool saw_triggers = false;
  bool saw_right_trigger = false;
  for (const auto& e : evs) {
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) saw_a_down = true;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START) saw_start_down = true;
    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER &&
        e.gaxis.value == 8224)
      saw_triggers = true;
    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER &&
        e.gaxis.value == 32767)
      saw_right_trigger = true;
  }
  EXPECT(saw_a_down && saw_start_down);
  EXPECT(saw_triggers && saw_right_trigger);

  carview::MultiGameControlActions act{};
  pad.apply_continuous(12.0, 1, act);
  EXPECT(act.drive_input.throttle > 0.99);
  EXPECT(act.drive_input.brake > 0.12 && act.drive_input.brake < 0.14);
  EXPECT(act.drive_input.steer > 0.35 && act.drive_input.steer < 0.38);
  EXPECT(act.drive_input.handbrake);

  evs.clear();
  carview::OraclePadShmState s2{};
  s2.seq = 2;
  pad.feed_state(s2, evs);
  bool saw_a_up = false;
  for (const auto& e : evs) {
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) saw_a_up = true;
  }
  EXPECT(saw_a_up);

  carview::OraclePadShmState s_dz{};
  s_dz.seq = 3;
  s_dz.lx = 6000;  // ~0.183 < retail 0.24 steering_inside deadzone
  s_dz.rt = 30;    // ~0.118 < retail 0.15 throttle_inside deadzone
  pad.feed_state(s_dz, evs);
  carview::MultiGameControlActions act_dz{};
  pad.apply_continuous(12.0, 1, act_dz);
  EXPECT(act_dz.drive_input.steer == 0.0);
  EXPECT(act_dz.drive_input.throttle == 0.0);
  pad.shutdown();

  const auto tmp_jsonl = std::filesystem::temp_directory_path() / "shift_live_tel_unit_test.jsonl";
  {
    carview::LiveTelemetryWriter w;
    EXPECT(w.open(tmp_jsonl));
    w.write_sample({1.25,  75u,    "hud",  false, "LAM_Huracan_15", 1.0,  2.0, 3.0,
                    112.5, 6400.0, 3,      true,  "Horizon Pulse",  0.25, 0.5, 0.0,
                    -0.25, 1.0,    6400.0, 280.0});
    w.write_sample({});
  }
  std::ifstream ifs(tmp_jsonl);
  std::string line;
  EXPECT(static_cast<bool>(std::getline(ifs, line)));
  EXPECT(line.find("\"car\":\"LAM_Huracan_15\"") != std::string::npos);
  EXPECT(line.starts_with("{\"qpc_ns\":"));
  EXPECT(line.find("\"sample_seq\":0,") != std::string::npos);
  const auto timestamp = std::stoll(line.substr(10));
  EXPECT(timestamp > 0);
  EXPECT(line.find("\"xma_engine\":true") != std::string::npos);
  EXPECT(line.find("\"yaw_rad\":0.25,\"gas\":0.5,\"brake\":0,\"steer\":-0.25") != std::string::npos);
  EXPECT(line.find("\"clutch\":1,\"clutch_output_rpm\":6400,\"engine_torque_nm\":280") != std::string::npos);
  EXPECT(static_cast<bool>(std::getline(ifs, line)));
  EXPECT(line.find("\"sample_seq\":1,") != std::string::npos);
  EXPECT(std::stoll(line.substr(10)) >= timestamp);
  ifs.close();
  std::error_code ec;
  std::filesystem::remove(tmp_jsonl, ec);
}

}  // namespace

int main() {
  test_preset_config();
  test_asset_overlap_and_audit_json();
  test_real_ui4_tree_export();
  test_wave_b_car_filter_depth_and_swizzle();
  test_wave_c_live_audio_contour_and_full_radio_decode();
  test_oracle_pad_bridge_and_live_telemetry();
  if (g_failures > 0) {
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
  }
  std::cout << "parity_v2_tooling_tests: all assertions passed.\n";
  return 0;
}
