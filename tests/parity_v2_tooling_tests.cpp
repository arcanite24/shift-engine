// Unit tests for Parity Tooling v2 C++ primitives: shared presets, asset
// overlap/integrity auditor, and real UI4 runtime tree exporter.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "audio/fmod_session_engine.h"
#include "drive_cli.h"
#include "radio_stream_decoder.h"
#include "render/render_depth.h"
#include "render/texture_swizzle.h"
#include "render/world_chunk_cache.h"
#include "runtime/asset_audit.h"
#include "runtime/live_telemetry_writer.h"
#include "runtime/oracle_pad_source.h"
#include "runtime/preset_config.h"
#include "titles/shared/forzatech_car_filter.h"
#include "ui/ui4_screen_stack.h"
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
  // 1. FmodSessionEngine snapshot matrix transitions & clean zero-HF-boost ambience speed fade.
  audio::FmodSessionEngine audio_eng;
  EXPECT(audio_eng.music_gain() == 0.0f);
  audio_eng.set_snapshot_mode(audio::AudioSnapshotMode::kUiExterior);
  EXPECT(audio_eng.snapshot_mode() == audio::AudioSnapshotMode::kUiExterior);
  audio_eng.set_snapshot_mode(audio::AudioSnapshotMode::kRewind);
  EXPECT(audio_eng.snapshot_mode() == audio::AudioSnapshotMode::kRewind);
  EXPECT(audio::quad_ambience_speed_atten(35.0f) == 1.0f);
  EXPECT(audio::quad_ambience_speed_atten(40.0f) == 0.0f);

  // 2. WAV writer emits valid RIFF/WAVE PCM16 stereo header + payload.
  constexpr size_t kFrames = 4800u;
  std::vector<float> chunked(kFrames * 2u, 0.0f);
  for (size_t i = 0; i < kFrames; ++i) {
    const float v = static_cast<float>(int(i % 64u) - 32) / 128.0f;
    chunked[i * 2u] = v;
    chunked[i * 2u + 1u] = v * 0.85f;
  }
  const std::filesystem::path wav_p = std::filesystem::temp_directory_path() / "shift_parity_v2_wave_c_test.wav";
  EXPECT(audio::write_pcm16_stereo_wav(wav_p, 48000, chunked.data(), kFrames));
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

void test_world_chunk_cache_non_arena_vertex_offsets() {
  auto make_unit = [](uint64_t unit_key, uint64_t draw_key, double ox, double oz, float y) {
    auto u = std::make_shared<carview::CachedRenderUnit>();
    u->unit_key = unit_key;
    u->origin_x = ox;
    u->origin_z = oz;
    u->triangles = 2;
    u->material_count = 1;

    carview::WorldVertex sky_v{};
    sky_v.position[1] = 1.0f;
    u->vertices.push_back(sky_v);
    u->vertices.push_back(sky_v);
    u->vertices.push_back(sky_v);
    u->indices.insert(u->indices.end(), {0u, 1u, 2u});
    carview::WorldGeometry::Draw sky_d{};
    sky_d.first_index = 0u;
    sky_d.index_count = 3u;
    sky_d.vertex_begin = 0u;
    sky_d.vertex_count = 3u;
    sky_d.flags_u32 = 2u;
    sky_d.cull = false;
    sky_d.key = 100u + unit_key;
    u->draws.push_back(sky_d);

    for (int i = 0; i < 3; ++i) {
      carview::WorldVertex tv{};
      tv.position[0] = float(i) * 2.0f;
      tv.position[1] = y;
      tv.position[2] = float(i) * 3.0f;
      u->vertices.push_back(tv);
    }
    u->indices.insert(u->indices.end(), {0u, 1u, 2u});  // relocalized 0-based indices
    carview::WorldGeometry::Draw terr_d{};
    terr_d.first_index = 3u;
    terr_d.index_count = 3u;
    terr_d.vertex_begin = 3u;
    terr_d.vertex_count = 3u;
    terr_d.flags_u32 = 1u;
    terr_d.cull = true;
    terr_d.key = draw_key;
    u->draws.push_back(terr_d);
    return u;
  };

  std::vector<std::shared_ptr<const carview::CachedRenderUnit>> units = {
      make_unit(1u, 1001u, 100.0, 200.0, 11.0f),
      make_unit(2u, 1002u, 164.0, 264.0, 22.0f),
  };

  carview::WorldGeometry geom{};
  std::vector<carview::Showroom::StagedWorld::TreeRaw> trees;
  std::vector<std::pair<uint64_t, std::vector<carview::gpuworld::PropSpan>>> spans;
  std::vector<uint32_t> pins, req;
  size_t chunks = 0u;
  std::unordered_set<uint64_t> live;
  carview::world_chunk_cache::assemble_delta_geometry(units, live, /*omit_live_verts=*/false, 100.0, 200.0, geom, trees,
                                                      spans, pins, req, chunks);
  EXPECT(geom.draws.size() == 3u);  // 1 deduplicated sky + 2 terrain draws
  EXPECT(geom.textured_vertices.size() == 9u);
  for (const auto& d : geom.draws) {
    EXPECT(d.vertex_offset == int32_t(d.vertex_begin));
  }
  const auto& d2 = geom.draws[2];
  const uint32_t vi2 = uint32_t(d2.vertex_offset) + geom.indices[d2.first_index + 1u];
  EXPECT(vi2 == 7u);
  EXPECT(std::fabs(geom.textured_vertices[vi2].position[0] - 66.0f) < 1e-4f);
  EXPECT(std::fabs(geom.textured_vertices[vi2].position[1] - 22.0f) < 1e-4f);
  EXPECT(std::fabs(geom.textured_vertices[vi2].position[2] - 67.0f) < 1e-4f);

  live.insert(1001u);
  carview::WorldGeometry delta_geom{};
  carview::world_chunk_cache::assemble_delta_geometry(units, live, /*omit_live_verts=*/true, 100.0, 200.0, delta_geom,
                                                      trees, spans, pins, req, chunks);
  EXPECT(delta_geom.draws.size() == 3u);
  EXPECT(delta_geom.draws[1].vertex_offset == 0);
  EXPECT(delta_geom.draws[2].vertex_offset == int32_t(delta_geom.draws[2].vertex_begin));

  // Cross-unit static draw merging (non-arena direct indexed path: Android / MoltenVK / WebGPU):
  // two neighboring terrain draws with identical material state collapse into one draw while
  // preserving sky non-merging, AABB union, prop_reach, and exact re-indexed vertex positions.
  carview::WorldGeometry merged_geom{};
  std::unordered_set<uint64_t> empty_live;
  carview::world_chunk_cache::assemble_delta_geometry(units, empty_live, /*omit_live_verts=*/false, 100.0, 200.0,
                                                      merged_geom, trees, spans, pins, req, chunks,
                                                      /*merge_static_draws=*/true);
  EXPECT(merged_geom.draws.size() == 2u);  // 1 deduplicated sky + 1 merged terrain draw
  const auto& md = merged_geom.draws[1];
  EXPECT(md.vertex_count == 6u);
  EXPECT(md.index_count == 6u);
  EXPECT(md.vertex_offset == int32_t(md.vertex_begin));
  const uint32_t mvi0 = uint32_t(md.vertex_offset) + merged_geom.indices[md.first_index + 1u];
  const uint32_t mvi1 = uint32_t(md.vertex_offset) + merged_geom.indices[md.first_index + 4u];
  EXPECT(std::fabs(merged_geom.textured_vertices[mvi0].position[1] - 11.0f) < 1e-4f);
  EXPECT(std::fabs(merged_geom.textured_vertices[mvi1].position[0] - 66.0f) < 1e-4f);
  EXPECT(std::fabs(merged_geom.textured_vertices[mvi1].position[1] - 22.0f) < 1e-4f);
  EXPECT(std::fabs(merged_geom.textured_vertices[mvi1].position[2] - 67.0f) < 1e-4f);
  EXPECT(md.box_min[0] <= 0.01f && md.box_max[0] >= 63.99f);
}

void test_work_transition_event_loading_no_deadlock() {
  carview::Ui4WorkTransition tx{};
  tx.begin(1.0);
  bool grid_prepared = false;
  bool async_streaming = true;
  bool transitioned = false;
  for (int frame = 0; frame < 40 && !transitioned; ++frame) {
    if (!grid_prepared && tx.ready_for_work()) {
      grid_prepared = true;
      tx.mark_work_done();
    }
    if (frame == 25) async_streaming = false;  // finishes after 1.0s min_display_s
    const bool done = tx.step(0.05);
    if (grid_prepared && !async_streaming && (done || !tx.active)) {
      transitioned = true;
    }
  }
  EXPECT(grid_prepared);
  EXPECT(transitioned);
}

}  // namespace

int main() {
  test_preset_config();
  test_asset_overlap_and_audit_json();
  test_real_ui4_tree_export();
  test_wave_b_car_filter_depth_and_swizzle();
  test_wave_c_live_audio_contour_and_full_radio_decode();
  test_oracle_pad_bridge_and_live_telemetry();
  test_world_chunk_cache_non_arena_vertex_offsets();
  test_work_transition_event_loading_no_deadlock();
  if (g_failures > 0) {
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
  }
  std::cout << "parity_v2_tooling_tests: all assertions passed.\n";
  return 0;
}
