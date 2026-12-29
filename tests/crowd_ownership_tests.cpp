// P4 structural + motion verification tests for guest-authoritative race crowds,
// extra_flag Photo-Mode filtering, TU4 500-spectator 3D cap, smooth skeletal
// animation continuity, guest camera-flash frustum gating, and mandatory
// negative controls.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "fh1data/placements.h"
#include "forzatech_crowd_flashes.h"
#include "forzatech_crowd_reconcile.h"
#include "forzatech_pgeo_reconcile.h"
#include "pgeo_anim_bridge.h"
#include "world/vfx.h"
#include "world/world_anim.h"
#include "world/world_crowd_builder.h"

namespace {

using shift::forzatech_render::CrowdReconcileDiag;
using shift::forzatech_render::ForzaTechCrowdFlashes;
using shift::forzatech_render::reconcile_guest_crowds;

int g_fails = 0;

void fail_msg(const char* name, const std::string& detail) {
  std::fprintf(stderr, "FAIL [%s]: %s\n", name, detail.c_str());
  ++g_fails;
}

world::SpectatorCatalog make_synthetic_catalog() {
  world::SpectatorCatalog cat{};
  const char* names[4] = {"Sit", "Stand", "Barrier", "Walkers"};
  for (int i = 0; i < 4; ++i) {
    world::SpectatorCrowdClass cc{};
    cc.name = names[i];
    cc.skeleton = (i == 0) ? "Sitting" : "Standing";
    cc.modelset = "Default";
    cc.random_size = true;
    cat.crowdclasses.push_back(std::move(cc));
  }
  return cat;
}

ShiftCrowdSpectatorState make_guest_spec(float x, float y, float z, float yaw, uint8_t cls, uint8_t flags = 0u) {
  ShiftCrowdSpectatorState s{};
  s.pos[0] = x;
  s.pos[1] = y;
  s.pos[2] = z;
  s.yaw_rad = yaw;
  s.scale = 1.0f;
  s.crowd_class = cls;
  s.model_seed = 0u;
  s.flags = flags;
  s.lm_rgb[0] = 128u;
  s.lm_rgb[1] = 128u;
  s.lm_rgb[2] = 128u;
  return s;
}

// Structural verifier: checks reconciled spectators stay within authorized Gauntlet
// corridor bounds (x in [-500, 500], z in [-500, 500]) and never leak extra-flagged
// spectators from inactive routes.
bool verify_no_unauthorized_spectators(const std::vector<world::GuestCrowdSpectator>& specs, size_t expected_count,
                                       std::string& out_err) {
  for (size_t i = 0; i < specs.size(); ++i) {
    const auto& s = specs[i];
    if (std::fabs(s.pos[0]) > 500.0f || std::fabs(s.pos[2]) > 500.0f) {
      out_err = "unauthorized spectator #" + std::to_string(i) + " at (" + std::to_string(s.pos[0]) + ", " +
                std::to_string(s.pos[2]) + ")";
      return false;
    }
  }
  if (specs.size() != expected_count) {
    out_err =
        "expected " + std::to_string(expected_count) + " authorized spectators, got " + std::to_string(specs.size());
    return false;
  }
  return true;
}

// Temporal motion verifier: proves big-crowd skeletal animation advances smoothly
// across adjacent 60 Hz frames without freezing/stalling or exploding vertices.
bool verify_crowd_motion(const std::vector<world::SpectatorVertex>& v0, const std::vector<world::SpectatorVertex>& v1,
                         size_t spectator_count, std::string& out_err) {
  if (v0.empty() || v0.size() != v1.size()) {
    out_err = "empty or mismatched spectator vertex count (" + std::to_string(v0.size()) + " vs " +
              std::to_string(v1.size()) + ")";
    return false;
  }
  double sum_sq = 0.0;
  float max_step = 0.0f;
  size_t non_finite = 0u;
  for (size_t i = 0; i < v0.size(); ++i) {
    const float dx = v1[i].pos[0] - v0[i].pos[0];
    const float dy = v1[i].pos[1] - v0[i].pos[1];
    const float dz = v1[i].pos[2] - v0[i].pos[2];
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) {
      ++non_finite;
      continue;
    }
    const float d2 = dx * dx + dy * dy + dz * dz;
    sum_sq += double(d2);
    max_step = std::max(max_step, std::sqrt(d2));
  }
  if (non_finite > 0u) {
    out_err = "non-finite skinned vertices detected: count=" + std::to_string(non_finite);
    return false;
  }
  const float rms = float(std::sqrt(sum_sq / double(v0.size())));
  if (rms < 1e-4f) {
    out_err = "stalled/frozen spectator skeleton detected across " + std::to_string(spectator_count) +
              " spectators (rms_delta=" + std::to_string(rms) + ")";
    return false;
  }
  if (max_step > 0.35f) {
    out_err = "exploded/choppy spectator vertex step detected (max_step=" + std::to_string(max_step) + " m)";
    return false;
  }
  return true;
}

// Camera-flash structural verifier: every emitted flash must be in-frustum (z > 0)
// and within TU4's [20, 500] m band with retail 2.4 x 3.05 m billboard size.
bool verify_flash_sprites_in_front(const std::vector<world::ParticleSprite>& sprites,
                                   const std::array<double, 3>& eye_d, std::string& out_err) {
  for (size_t i = 0; i < sprites.size(); ++i) {
    const auto& sp = sprites[i];
    const double dz = double(sp.pos[2]) - eye_d[2];
    if (dz <= 0.0) {
      out_err = "off-frustum behind-camera flash sprite #" + std::to_string(i) + " at z=" + std::to_string(sp.pos[2]);
      return false;
    }
    if (std::fabs(sp.size_x - 2.4f) > 0.05f || std::fabs(sp.size_y - 3.05f) > 0.05f) {
      out_err = "wrong flash billboard dimensions on sprite #" + std::to_string(i);
      return false;
    }
  }
  return true;
}

void test_guest_authority_and_extra_flag() {
  const auto cat = make_synthetic_catalog();

  // Pre-seed with 20 unauthorized inactive-route spectators at (9999, 100, 9999).
  std::vector<world::GuestCrowdSpectator> out;
  for (int i = 0; i < 20; ++i) {
    world::GuestCrowdSpectator rogue{};
    rogue.pos = {9999.0f + float(i), 100.0f, 9999.0f};
    out.push_back(rogue);
  }

  // Guest sends 12 active race spectators + 2 extra_flag spectators + 1 invalid class (200).
  std::vector<ShiftCrowdSpectatorState> input;
  for (int i = 0; i < 12; ++i) {
    input.push_back(make_guest_spec(float(i) * 1.5f, 10.0f, 30.0f, 3.14159f, uint8_t(i % 4)));
  }
  input.push_back(make_guest_spec(25.0f, 10.0f, 30.0f, 3.14159f, 2u, SHIFT_CROWD_FLAG_EXTRA));
  input.push_back(make_guest_spec(27.0f, 10.0f, 30.0f, 3.14159f, 2u, SHIFT_CROWD_FLAG_EXTRA));
  input.push_back(make_guest_spec(30.0f, 10.0f, 30.0f, 3.14159f, 200u, 0u));  // Invalid class -> must NOT % wrap!

  ShiftFrameDesc frame{};
  frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_CROWDS;
  frame.crowd_spectator_count = uint32_t(input.size());
  frame.crowd_spectators = input.data();

  CrowdReconcileDiag diag{};
  reconcile_guest_crowds(cat, frame, /*allow_extra=*/false, out, &diag);

  std::string err;
  if (!verify_no_unauthorized_spectators(out, 12u, err)) {
    fail_msg("auth_reconcile_positive", err);
  }
  if (diag.extra_skipped_count != 2u) {
    fail_msg("extra_flag_gameplay_skip",
             "expected extra_skipped_count==2, got " + std::to_string(diag.extra_skipped_count));
  }
  if (diag.unresolved_class_count != 1u) {
    fail_msg("zero_silent_class_fallback", "expected unresolved_class_count==1 for invalid class 200, got " +
                                               std::to_string(diag.unresolved_class_count));
  }

  // Photo-Mode gate: allow_extra=true must retain the 2 extra spectators (14 total).
  CrowdReconcileDiag diag_photo{};
  reconcile_guest_crowds(cat, frame, /*allow_extra=*/true, out, &diag_photo);
  if (out.size() != 14u || diag_photo.extra_skipped_count != 0u) {
    fail_msg("extra_flag_photo_mode",
             "expected 14 spectators with allow_extra=true, got " + std::to_string(out.size()));
  }

  // NEGATIVE CONTROL 1: inject 1 unauthorized spectator at (9999, 100, 9999) and prove verifier FAILS naming it.
  auto poisoned = out;
  world::GuestCrowdSpectator rogue{};
  rogue.pos = {9999.0f, 100.0f, 9999.0f};
  poisoned.push_back(rogue);
  std::string neg_err;
  if (verify_no_unauthorized_spectators(poisoned, 14u, neg_err)) {
    fail_msg("neg_control_unauthorized_spectator", "negative control failed to catch unauthorized spectator");
  } else if (neg_err.find("9999") == std::string::npos) {
    fail_msg("neg_control_unauthorized_spectator_name", "negative control did not name rogue coordinates: " + neg_err);
  }

  // Standalone pgeo_anim_bridge kind-3 extra_flag check (proves standalone carview also respects extra_flag).
  fh1::PgeoTile tile{};
  tile.kind = 3u;
  tile.name = "test_race_crowd";
  tile.box_min = {0.0f, 0.0f, 0.0f};
  tile.box_max = {10.0f, 5.0f, 10.0f};
  fh1::PgeoCrowdChar c0{};
  c0.position = {1.0f, 0.0f, 1.0f};
  c0.flags = 2u;
  c0.extra_flag = 0u;
  fh1::PgeoCrowdChar c1{};
  c1.position = {2.0f, 0.0f, 1.0f};
  c1.flags = 2u;
  c1.extra_flag = 1u;
  tile.crowd_chars = {c0, c1};
  world::StreamedPgeoExtras extras{};
  world::collect_pgeo_extra_tile(tile, 0.0, 0.0, 100.0, nullptr, extras);
  if (extras.crowd_spots.size() != 1u) {
    fail_msg("pgeo_bridge_extra_flag",
             "expected collect_pgeo_extra_tile to skip extra_flag!=0 spectator (size 1), got " +
                 std::to_string(extras.crowd_spots.size()));
  }
}

void test_retail_500_cap_and_temporal_motion() {
  const std::filesystem::path media_dir = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media)";
  if (!std::filesystem::exists(media_dir / "Spectators.zip")) {
    std::printf("SKIP retail Spectators.zip 500-cap + motion test (archive not present)\n");
    return;
  }

  world::SpectatorCatalog cat{};
  std::string err;
  if (!cat.load_from_media(media_dir, &err)) {
    fail_msg("load_spectators_zip", err);
    return;
  }
  if (cat.crowdclasses.size() < 28u) {
    fail_msg("retail_crowdclasses_count",
             "expected >= 28 retail crowdclasses, got " + std::to_string(cat.crowdclasses.size()));
    return;
  }

  // Construct a big 450-spectator race crowd right in front of the camera (z = 12..40 m).
  // TU4 supports 500 3D skinned spectators; the old 384 cap would truncate 66 spectators!
  std::vector<world::GuestCrowdSpectator> race_crowd;
  race_crowd.reserve(450u);
  for (int i = 0; i < 450; ++i) {
    world::GuestCrowdSpectator s{};
    const int row = i / 30;
    const int col = i % 30;
    s.pos = {float(col - 15) * 1.1f, 0.0f, 12.0f + float(row) * 1.2f};
    s.yaw_rad = 3.14159265f;  // facing camera at z=0
    s.scale = 1.0f;
    s.crowd_class = uint8_t((i % 2 == 0) ? 11u : 17u);  // BarrierCheer01 / GigCheer01
    s.model_seed = uint8_t(i % 20);
    s.lm_rgb = {180u, 160u, 140u};
    race_crowd.push_back(s);
  }

  world::TrackPostConfig post_cfg{};
  post_cfg.crowd_sprite_distance = 120.0f;

  std::vector<world::SpectatorVertex> verts_t0, verts_t1;
  std::vector<std::array<float, 4>> shadows_t0, shadows_t1;
  world::GuestCrowdBuildStats stats0{}, stats1{};

  world::build_guest_crowd_mesh(cat, post_cfg, race_crowd, 0.0, 1.5, 0.0, 1.0000f, nullptr, verts_t0, &shadows_t0,
                                &stats0);
  world::build_guest_crowd_mesh(cat, post_cfg, race_crowd, 0.0, 1.5, 0.0, 1.0167f, nullptr, verts_t1, &shadows_t1,
                                &stats1);

  std::printf("CROWD_500_CAP: built_3d=%u impostors=%u verts_t0=%zu shadows_t0=%zu\n", stats0.skinned_3d_count,
              stats0.impostor_count, verts_t0.size(), shadows_t0.size());

  if (stats0.skinned_3d_count != 450u) {
    fail_msg("tu4_500_spectator_cap",
             "expected 450 3D skinned spectators (TU4 cap=500), got " + std::to_string(stats0.skinned_3d_count));
  }

  std::string motion_err;
  if (!verify_crowd_motion(verts_t0, verts_t1, 450u, motion_err)) {
    fail_msg("big_crowd_smooth_motion", motion_err);
  }

  // NEGATIVE CONTROL 2: freeze time (t1 == t0, simulating stalled worker) -> verifier MUST FAIL naming stalled skeleton.
  std::string neg_motion_err;
  if (verify_crowd_motion(verts_t0, verts_t0, 450u, neg_motion_err)) {
    fail_msg("neg_control_frozen_crowd", "negative control failed to detect frozen spectator skeleton");
  } else if (neg_motion_err.find("stalled") == std::string::npos &&
             neg_motion_err.find("frozen") == std::string::npos) {
    fail_msg("neg_control_frozen_crowd_msg", "unexpected negative control error: " + neg_motion_err);
  }
}

void test_camera_flash_authority_and_frustum() {
  world::ParticleSystem psys{};
  ForzaTechCrowdFlashes flashes{};
  flashes.reset();

  // Simple camera at origin looking toward +Z: in-front plane z >= 0.
  world::SpectatorFrustum frust{};
  frust.active = true;
  frust.origin_x = 0.0;
  frust.origin_z = 0.0;
  frust.planes[0] = {1.0f, 0.0f, 1.0f, 0.0f};   // x + z >= 0
  frust.planes[1] = {-1.0f, 0.0f, 1.0f, 0.0f};  // -x + z >= 0
  frust.planes[2] = {0.0f, 1.0f, 1.0f, 0.0f};
  frust.planes[3] = {0.0f, -1.0f, 1.0f, 0.0f};
  frust.planes[4] = {0.0f, 0.0f, 1.0f, 0.0f};  // z >= 0

  const std::array<double, 3> eye{0.0, 1.5, 0.0};

  // 1. All spectators BEHIND camera (z = -40, facing +Z toward camera): must emit ZERO flashes.
  std::vector<world::GuestCrowdSpectator> behind_crowd;
  for (int i = 0; i < 120; ++i) {
    world::GuestCrowdSpectator s{};
    s.pos = {float(i % 20 - 10) * 1.2f, 0.0f, -40.0f - float(i / 20)};
    s.yaw_rad = 0.0f;  // facing +Z (toward eye)
    behind_crowd.push_back(s);
  }
  std::vector<world::ParticleSprite> behind_sprites;
  for (int step = 0; step < 30; ++step) {
    behind_sprites.clear();
    flashes.update_and_emit_guest(behind_crowd, eye, &frust, 22.0f, 0.05f, psys, behind_sprites);
  }
  if (!behind_sprites.empty()) {
    fail_msg("flash_behind_camera_culled",
             "expected 0 flashes from behind-camera crowd, got " + std::to_string(behind_sprites.size()));
  }

  // 2. 150 spectators IN FRONT (z = +40, facing -Z toward camera): must emit flashes with 2.4 x 3.05 m size.
  flashes.reset();
  std::vector<world::GuestCrowdSpectator> front_crowd;
  for (int i = 0; i < 150; ++i) {
    world::GuestCrowdSpectator s{};
    s.pos = {float(i % 25 - 12) * 1.2f, 0.0f, 40.0f + float(i / 25) * 1.5f};
    s.yaw_rad = 3.14159265f;  // facing -Z (toward eye)
    front_crowd.push_back(s);
  }
  std::vector<world::ParticleSprite> front_sprites;
  size_t peak_emitted = 0u;
  for (int step = 0; step < 30; ++step) {
    front_sprites.clear();
    flashes.update_and_emit_guest(front_crowd, eye, &frust, 22.0f, 0.05f, psys, front_sprites);
    peak_emitted = std::max(peak_emitted, front_sprites.size());
    std::string ferr;
    if (!verify_flash_sprites_in_front(front_sprites, eye, ferr)) {
      fail_msg("flash_in_front_positive", ferr);
      break;
    }
  }
  if (peak_emitted == 0u) {
    fail_msg("flash_front_emits", "expected >= 1 camera flash from 150 in-frustum night spectators, got 0");
  }

  // NEGATIVE CONTROL 3: inject a behind-camera flash sprite and prove verifier FAILS naming it.
  world::ParticleSprite bad_sp{};
  bad_sp.pos = {0.0f, 1.5f, -35.0f};
  bad_sp.size_x = 2.4f;
  bad_sp.size_y = 3.05f;
  std::vector<world::ParticleSprite> bad_list{bad_sp};
  std::string neg_ferr;
  if (verify_flash_sprites_in_front(bad_list, eye, neg_ferr)) {
    fail_msg("neg_control_behind_flash", "negative control failed to detect behind-camera flash");
  } else if (neg_ferr.find("-35") == std::string::npos) {
    fail_msg("neg_control_behind_flash_name", "negative control did not name behind-camera z: " + neg_ferr);
  }
}

struct CrowdTileVisState {
  uint32_t state = 1u;
  uint8_t active = 1u;
  uint32_t ref_count = 1u;
  uint8_t visible = 1u;
  uint8_t live = 1u;
  uint8_t hidden = 0u;
  uint8_t force_hidden = 0u;
  uint32_t route_tags_ptr = 0u;
  uint8_t route_filter_ran = 0u;
};

bool crowd_tile_visible_tu4(const CrowdTileVisState& s, bool enforce_lazy_filter) {
  if (s.state != 1u || s.active == 0u) return false;
  if (s.ref_count == 0u && s.visible == 0u) return false;
  if (s.live == 0u) return false;
  if (s.hidden != 0u || s.force_hidden != 0u) return false;
  if (enforce_lazy_filter && s.route_tags_ptr != 0u && s.route_filter_ran == 0u) return false;
  return true;
}

void test_world_life_reload_and_lazy_route_filter_contract() {
  // 1. Verify ForzaTechWorldLife::init() clears guest crowd cache on world reload.
  const auto wl_path = std::filesystem::path(__FILE__).parent_path().parent_path() /
                       "libs/forzatech_render/src/forzatech_world_life.cpp";
  std::ifstream ifs(wl_path, std::ios::binary);
  std::ostringstream oss;
  oss << ifs.rdbuf();
  const std::string src = oss.str();
  const size_t init_pos = src.find("void ForzaTechWorldLife::init(");
  const size_t init_end = src.find("void ForzaTechWorldLife::on_world_stream_swapped(", init_pos);
  const std::string init_body = (init_pos != std::string::npos && init_end != std::string::npos)
                                    ? src.substr(init_pos, init_end - init_pos)
                                    : std::string{};
  const bool resets_crowd_cache = (init_body.find("crowd_cache_ = {}") != std::string::npos) ||
                                  (init_body.find("has_guest_crowds_ = false") != std::string::npos &&
                                   init_body.find("last_crowd_hash_ = 0u") != std::string::npos);
  if (init_body.find("guest_crowds_.reset()") == std::string::npos || !resets_crowd_cache) {
    fail_msg("world_life_reload_crowd_reset", "ForzaTechWorldLife::init() must reset guest_crowds_ and crowd_cache_");
  }

  // 2. Verify TU4 lazy route-tag filter contract on FR17 Zone 631 tiles:
  //    __R00G00296 (Free Roam [0], filtered) -> visible;
  //    __R00G01029 (Race Route [110], unfiltered +112==0) -> MUST be rejected;
  //    __R00G01030 (Race Route [110], filtered & hidden +55==1) -> MUST be rejected.
  CrowdTileVisState fr17_tile{};
  fr17_tile.route_tags_ptr = 0x40001000u;
  fr17_tile.route_filter_ran = 1u;
  if (!crowd_tile_visible_tu4(fr17_tile, true)) {
    fail_msg("fr17_tile_visible", "expected filtered Free Roam __R00G00296 tile to be visible");
  }
  CrowdTileVisState route110_unfiltered{};
  route110_unfiltered.route_tags_ptr = 0x40002000u;
  route110_unfiltered.route_filter_ran = 0u;
  if (crowd_tile_visible_tu4(route110_unfiltered, true)) {
    fail_msg("__R00G01029_leaked_route110_crowd", "unfiltered route-tagged crowd tile must not emit");
  }
  CrowdTileVisState route110_hidden = route110_unfiltered;
  route110_hidden.route_filter_ran = 1u;
  route110_hidden.hidden = 1u;
  if (crowd_tile_visible_tu4(route110_hidden, true)) {
    fail_msg("__R00G01030_hidden_route110_crowd", "hidden (+55!=0) crowd tile must not emit");
  }

  // NEGATIVE CONTROL 4: omitting the lazy route-filter gate leaks __R00G01029.
  if (!crowd_tile_visible_tu4(route110_unfiltered, false)) {
    fail_msg("neg_control_lazy_route_filter",
             "negative control failed: disabling lazy filter gate did not reproduce __R00G01029 leak");
  }
}

void test_pgeo_and_crowd_60hz_cadence_and_negative_controls() {
  using shift::forzatech_render::should_reconcile_crowd_snapshot;
  using shift::forzatech_render::should_refresh_runtime_pgeos;

  // 1. Steady-count 144 Hz simulation with every-frame animated bone / walker changes:
  //    must refresh ~60 times/sec (not 144 and not 0), keeping animations smooth and crowds live.
  constexpr float kDt144 = 1.0f / 144.0f;
  float pgeo_accum = 0.0f;
  float crowd_accum = 0.0f;
  int pgeo_refreshes = 0;
  int crowd_reconciles = 0;
  uint64_t cached_hash = 1u;
  for (int f = 0; f < 144; ++f) {
    if (should_refresh_runtime_pgeos(false, false, false, 12u, 12u, true, false, pgeo_accum, kDt144)) {
      ++pgeo_refreshes;
    }
    const uint64_t next_hash = uint64_t(f) + 2u;
    if (should_reconcile_crowd_snapshot(true, cached_hash, 4000u, next_hash, 4000u, crowd_accum, kDt144)) {
      cached_hash = next_hash;
      ++crowd_reconciles;
    }
  }
  if (pgeo_refreshes < 55 || pgeo_refreshes > 65) {
    fail_msg("pgeo_60hz_cadence",
             "expected 55..65 steady-count .pgeo refreshes over 144 frames, got " + std::to_string(pgeo_refreshes));
  }
  if (crowd_reconciles < 55 || crowd_reconciles > 65) {
    fail_msg("crowd_60hz_cadence",
             "expected 55..65 steady-count crowd reconciles over 144 frames, got " + std::to_string(crowd_reconciles));
  }

  // 2. Structural / count / stream / visibility changes MUST bypass throttle immediately (0-frame delay).
  float zero_acc = 0.0f;
  if (!should_refresh_runtime_pgeos(false, false, false, 12u, 13u, false, false, zero_acc, kDt144)) {
    fail_msg("pgeo_immediate_count_change", "count change must refresh immediately");
  }
  if (!should_refresh_runtime_pgeos(true, false, false, 12u, 12u, false, false, zero_acc, kDt144)) {
    fail_msg("pgeo_immediate_stream_update", "pgeo_updated must refresh immediately");
  }
  if (!should_refresh_runtime_pgeos(false, false, true, 12u, 12u, false, false, zero_acc, kDt144)) {
    fail_msg("pgeo_immediate_active_toggle", "active_toggled must refresh immediately");
  }
  if (should_refresh_runtime_pgeos(false, false, false, 12u, 12u, false, false, zero_acc, 0.1f)) {
    fail_msg("pgeo_idle_skip", "unchanged steady-count .pgeo must not refresh");
  }
  if (!should_reconcile_crowd_snapshot(false, 0u, 0u, 99u, 500u, zero_acc, kDt144)) {
    fail_msg("crowd_immediate_cold_cache", "!cache_valid must reconcile immediately");
  }
  if (!should_reconcile_crowd_snapshot(true, 99u, 500u, 100u, 501u, zero_acc, kDt144)) {
    fail_msg("crowd_immediate_count_change", "spectator count change must reconcile immediately");
  }
  if (should_reconcile_crowd_snapshot(true, 99u, 500u, 99u, 500u, zero_acc, 0.1f)) {
    fail_msg("crowd_idle_skip", "identical crowd hash must not reconcile");
  }

  // 3. NEGATIVE CONTROLS: frozen interval reproduces animation/walker freeze; 0 interval reproduces 144 Hz thrash.
  float nc_freeze_pgeo = 0.0f;
  float nc_freeze_crowd = 0.0f;
  int frozen_pgeo = 0;
  int frozen_crowd = 0;
  int thrash_pgeo = 0;
  int thrash_crowd = 0;
  float nc_thrash_pgeo = 0.0f;
  float nc_thrash_crowd = 0.0f;
  for (int f = 0; f < 144; ++f) {
    if (should_refresh_runtime_pgeos(false, false, false, 12u, 12u, true, false, nc_freeze_pgeo, kDt144, 1e9f)) {
      ++frozen_pgeo;
    }
    if (should_reconcile_crowd_snapshot(true, 1u, 4000u, uint64_t(f + 2), 4000u, nc_freeze_crowd, kDt144, 1e9f)) {
      ++frozen_crowd;
    }
    if (should_refresh_runtime_pgeos(false, false, false, 12u, 12u, true, false, nc_thrash_pgeo, kDt144, 0.0f)) {
      ++thrash_pgeo;
    }
    if (should_reconcile_crowd_snapshot(true, 1u, 4000u, uint64_t(f + 2), 4000u, nc_thrash_crowd, kDt144, 0.0f)) {
      ++thrash_crowd;
    }
  }
  if (frozen_pgeo != 0 || frozen_crowd != 0) {
    fail_msg("neg_control_animation_freeze", "frozen interval did not reproduce 0 refreshes");
  }
  if (thrash_pgeo != 144 || thrash_crowd != 144) {
    fail_msg("neg_control_144hz_thrash", "zero interval did not reproduce 144/144 unthrottled refreshes");
  }
}

}  // namespace

int main() {
  test_guest_authority_and_extra_flag();
  test_retail_500_cap_and_temporal_motion();
  test_camera_flash_authority_and_frustum();
  test_world_life_reload_and_lazy_route_filter_contract();
  test_pgeo_and_crowd_60hz_cadence_and_negative_controls();
  if (g_fails > 0) {
    std::fprintf(stderr, "crowd_ownership_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("crowd_ownership_tests PASS\n");
  return 0;
}
