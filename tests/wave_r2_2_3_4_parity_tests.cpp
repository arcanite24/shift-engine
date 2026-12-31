// Wave R2-2 / R2-3 / R2-4 Engine Parity Tests + Negative Controls.
// Covers:
// - R2-2: FH2 minimap (+6,+11 @ 720p), radio toast suppression/anchor, "Enter Race" CTA;
//         FM3 minimap darker ribbon (#686c72, 3.8px), AI blips, lowercase timers, tightened 8/8 & 0/3,
//         -16px right-edge alignment, 22 discrete segmented tach blocks, I_321_Go countdown
// - R2-3: Audi R8 cockpit black_glass sun-strip two-sided submat 30, particle expired vs rejected separation,
//         composite XML fallback, unresolved_names JSON manifest, guest backfire pulses under AUTH_PARTICLES
// - R2-4: gpu_world_ multi-slice wait drain, zero-wait_idle set_custom_livery/clear_custom_livery + background
//         livery.zip preload, post.frag +/-0.25 EV auto-exposure rate-limit
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "fh1data/rmb.h"
#include "forzatech_content_mount.h"
#include "forzatech_hud_fm3.h"
#include "forzatech_hud_retail.h"
#include "forzatech_parity_format.h"
#include "forzatech_particle_reconcile.h"
#include "race/owt.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "showroom_car_material.h"
#include "showroom_internal.h"
#include "ui.h"
#include "world/vfx.h"
#include "world/vfx_composites.h"
#include "world/world_backend.h"
#include "world/world_material_constants.h"

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_repo_file(const char* rel_path) {
  const std::filesystem::path full = std::filesystem::path(SHIFT_SOURCE_DIR) / rel_path;
  std::ifstream in(full, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

const char* env_nonempty(const char* name) {
  const char* v = std::getenv(name);
  return (v && *v) ? v : nullptr;
}

bool check_livery_zero_wait_idle(const std::string& src, std::string& reason) {
  if (src.find("wait_idle") != std::string::npos) {
    reason = "set_custom_livery regression: wait_idle stall detected in livery upload path";
    return false;
  }
  if (src.find("retire(") == std::string::npos) {
    reason = "set_custom_livery regression: must retire old descriptor pool & image asynchronously";
    return false;
  }
  return true;
}

void test_r2_2_hud_parity_and_ncs() {
  // 1. Live FM3 minimap ribbon stroke, color, and AI opponent blips via draw_fm3_driving_hud.
  std::vector<race::AiLinePoint> route;
  for (int i = 0; i < 16; ++i) {
    const float a = float(i) * (6.2831853f / 16.0f);
    race::AiLinePoint pt{};
    pt.x = std::cos(a) * 100.0f;
    pt.z = std::sin(a) * 100.0f;
    route.push_back(pt);
  }
  ShiftDrivingHudState hud{};
  hud.enabled = 1u;
  hud.show_minimap = 1u;
  hud.player_x = 100.0f;
  hud.player_z = 0.0f;

  // NC-R2-2-2: 0 blips -> 0 circle items; 3 blips -> 3 circle items.
  carview::ui::List list_no_blips;
  shift::forzatech_render::draw_fm3_driving_hud(list_no_blips, hud, route, 1280.0f, 720.0f, 1.0f);
  size_t circles_0 = 0u;
  size_t ribbon_lines = 0u;
  const uint32_t want_ribbon_col = carview::ui::rgba(104, 108, 114, 225);
  for (const auto& it : list_no_blips.items()) {
    if (it.kind == carview::ui::kRoundRect && it.p[0] > 0.0f) ++circles_0;
    if (it.kind == carview::ui::kLine && it.color == want_ribbon_col && std::fabs(it.q[0] - 1.9f) < 0.05f) {
      ++ribbon_lines;
    }
  }
  expect(circles_0 == 0u, "NC-R2-2-2: FM3 minimap emits 0 opponent dots when hud.blips == nullptr");
  expect(ribbon_lines >= 8u, "FM3 minimap ribbon uses darker grey rgba(104,108,114,225) and 3.8px stroke");

  std::array<ShiftMinimapBlip, 3> blips{};
  blips[0].world_x = 0.0;
  blips[0].world_z = 100.0;
  blips[0].kind = 2u;
  blips[1].world_x = -100.0;
  blips[1].world_z = 0.0;
  blips[1].color_rgba = carview::ui::rgba(215, 218, 224, 235);
  blips[1].kind = 1u;
  blips[2].world_x = 0.0;
  blips[2].world_z = -100.0;
  blips[2].color_rgba = carview::ui::rgba(215, 218, 224, 235);
  blips[2].kind = 1u;
  hud.blips = blips.data();
  hud.blip_count = uint32_t(blips.size());
  carview::ui::List list_blips;
  shift::forzatech_render::draw_fm3_driving_hud(list_blips, hud, route, 1280.0f, 720.0f, 1.0f);
  size_t circles_3 = 0u;
  for (const auto& it : list_blips.items()) {
    if (it.kind == carview::ui::kRoundRect && it.p[0] > 0.0f) ++circles_3;
  }
  expect(circles_3 == 3u, "FM3 minimap emits 3 opponent blip circles for 3 AI cars");

  // 2. Source contract checks for FH2 & FM3 Wave R2-2 HUD updates.
  const std::string hud_src = read_repo_file("libs/forzatech_render/src/forzatech_hud.cpp");
  const std::string ov_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_retail_overlays.cpp");
  const std::string fm3_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_fm3.cpp");
  const std::string ret_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_retail.cpp");
  expect(hud_src.find("split_hud ? 182.5f : 181.0f") != std::string::npos &&
             hud_src.find("split_hud ? 211.0f : 234.0f") != std::string::npos,
         "FH2 minimap shifted (+6,+11 @ 720p) while preserving FH1 (181, h-234)");
  expect(ov_src.find("sc.at(root).dx = 20.0f") == std::string::npos &&
             ov_src.find("split_gear_hud_ && !state_->had_active_radio") != std::string::npos &&
             ov_src.find("std::string(\"Enter Race\")") != std::string::npos &&
             ov_src.find("std::string(\"ENTER NOW\")") != std::string::npos,
         "FH2 radio toast removes +20/-20 offset, suppresses initial RADIO OFF, defaults CTA to Enter Race");
  expect(fm3_src.find("tr.ox -= 16.0f * s") == std::string::npos &&
             fm3_src.find("tighten_fm3_ratio_triplet") != std::string::npos &&
             fm3_src.find("rows[row_n].label = \"race\"") != std::string::npos,
         "FM3 top blocks preserve retail 947_hud.bsg X alignment, ratio tightening, and lowercase race timer label");
  expect(ret_src.find("kFm3Segs = 22") != std::string::npos &&
             ret_src.find("if (is_fm3_dial) f.ox -= 16.0f * f.s") == std::string::npos &&
             ret_src.find("I_HUD_Analog_BKG") != std::string::npos,
         "FM3 analog dial renders 22 discrete segmented tach blocks at retail 947_hud.bsg hub with BKG hidden");
}

void test_r2_3_cockpit_particles_and_backfire() {
  // 1. Audi R8 cockpit windshield black_glass sun-strip maps to submat_id 30 + two-sided in cockpit view.
  cars::CarShaderOverrides ov{};
  uint32_t flags = 0u;
  float submat_id = 0.0f;
  carview::ShowroomPush push{};
  carview::configure_opaque_draw("black_glass", "windshield_frit", ov, flags, submat_id, push, nullptr);
  expect(std::fabs(submat_id - 30.0f) < 1e-4f, "black_glass maps to submat_id == 30.0f");

  // NC-R2-3-1: unrelated opaque technique must NOT map to submat_id 30.
  float other_submat = 0.0f;
  carview::configure_opaque_draw("misc", "body_trim", ov, flags, other_submat, push, nullptr);
  expect(std::fabs(other_submat - 30.0f) > 0.5f, "NC-R2-3-1: non-black_glass opaque material is not submat 30");

  const std::string draw_src = read_repo_file("apps/carview/showroom_draw.cpp");
  expect(draw_src.find("const bool two_sided_trim = opaque != glass && cockpit_camera_active_ && d_sm == 30u;") !=
             std::string::npos,
         "showroom_draw enables two_sided_trim for black_glass (submat 30) in cockpit camera");

  // 2. Particle reconcile: expired vs malformed rejection separation + composite lookup + unresolved names.
  world::ParticleLibrary lib;
  world::ParticleEffectDef smoke{};
  smoke.name = "smoke";
  smoke.texture_name = "smoke.xds";
  smoke.additive = false;
  smoke.rgb_start = {1.0f, 1.0f, 1.0f, 0.8f};
  smoke.rgb_mid = {1.0f, 1.0f, 1.0f, 0.6f};
  smoke.rgb_end = {1.0f, 1.0f, 1.0f, 0.0f};
  lib.add_effect(smoke);

  world::ParticleEffectDef bf{};
  bf.name = "backfire";
  bf.texture_name = "flame.xds";
  bf.additive = true;
  bf.life = 0.20f;
  bf.rgb_start = {1.0f, 0.8f, 0.3f, 1.0f};
  bf.rgb_mid = {1.0f, 0.6f, 0.2f, 0.9f};
  bf.rgb_end = {0.5f, 0.2f, 0.0f, 0.0f};
  lib.add_effect(bf);

  const char* comp_xml = R"(<Composite><Effect><FileName name="Smoke.xml"/></Effect></Composite>)";
  expect(world::register_composite_effect_xml(&lib, "_composite_brake_test", comp_xml),
         "composite XML registered for particle library");

  std::array<ShiftParticleEmitterState, 3> emitters{};
  std::snprintf(emitters[0].effect_name, sizeof(emitters[0].effect_name), "%s", "Smoke");
  emitters[0].first_particle = 0u;
  emitters[0].particle_count = 3u;
  std::snprintf(emitters[1].effect_name, sizeof(emitters[1].effect_name), "%s", "_Composite_Brake_Test");
  emitters[1].first_particle = 3u;
  emitters[1].particle_count = 1u;
  std::snprintf(emitters[2].effect_name, sizeof(emitters[2].effect_name), "%s", "MissingBrakeEffect");
  emitters[2].first_particle = 4u;
  emitters[2].particle_count = 1u;

  std::array<ShiftParticleState, 5> parts{};
  // 0: valid live smoke (age=0.2 < lifetime=1.0)
  parts[0] = {{1.0f, 0.5f, 2.0f}, {0.0f, 1.0f, 0.0f}, 0.5f, 0.5f, 0.2f, 1.0f, 0.0f, 1.0f};
  // 1: normal expired slot (age=1.2 >= lifetime=1.0) -> expired_particle_count, NOT rejected!
  parts[1] = {{1.0f, 0.5f, 2.0f}, {0.0f, 1.0f, 0.0f}, 0.5f, 0.5f, 1.2f, 1.0f, 0.0f, 1.0f};
  // 2: malformed NaN pos -> rejected_particle_count
  parts[2] = {{std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f}, {}, 0.5f, 0.5f, 0.2f, 1.0f, 0.0f, 1.0f};
  // 3: live composite smoke
  parts[3] = {{2.0f, 0.5f, 3.0f}, {0.0f, 1.0f, 0.0f}, 0.4f, 0.4f, 0.3f, 1.0f, 0.0f, 2.0f};
  // 4: particle on unresolved emitter
  parts[4] = {{3.0f, 0.5f, 4.0f}, {0.0f, 1.0f, 0.0f}, 0.4f, 0.4f, 0.3f, 1.0f, 0.0f, 3.0f};

  ShiftFrameDesc frame{};
  frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  frame.particle_emitters = emitters.data();
  frame.particle_emitter_count = uint32_t(emitters.size());
  frame.particles = parts.data();
  frame.particle_count = uint32_t(parts.size());

  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> tex;
  shift::forzatech_render::ParticleReconcileDiag diag{};
  shift::forzatech_render::reconcile_guest_particles(lib, frame, {0.0f, 1.5f, -5.0f}, alpha, add, tex, &diag);
  expect(diag.emitted_alpha_count == 2u, "reconcile emits live direct + composite particles");
  expect(diag.expired_particle_count == 1u, "expired pool slot counted in expired_particle_count");
  expect(diag.rejected_particle_count == 1u, "only malformed NaN slot counted in rejected_particle_count");
  expect(diag.unresolved_effect_count == 1u && diag.unresolved_effects.size() == 1u &&
             diag.unresolved_effects[0] == "missingbrakeeffect",
         "unresolved effect name recorded for manifest");

  // Verify native_manifest.json serializes particle_expired_count & particle_unresolved_names.
  shift::forzatech_render::ParityManifestInput pm{};
  pm.particle_unresolved_effects = diag.unresolved_effect_count;
  pm.particle_rejected_count = diag.rejected_particle_count;
  pm.particle_expired_count = diag.expired_particle_count;
  pm.particle_unresolved_names = diag.unresolved_effects;
  const std::string json = shift::forzatech_render::format_native_manifest_json(pm);
  expect(json.find("\"particle_expired_count\": 1") != std::string::npos &&
             json.find("\"particle_unresolved_names\": [\"missingbrakeeffect\"]") != std::string::npos,
         "native_manifest.json serializes particle_expired_count and particle_unresolved_names");

  // 3. Guest backfire emission under AUTH_PARTICLES + negative control NC-R2-3-2.
  world::ParticleSystem psys;
  psys.set_library(&lib);
  ShiftCarState car{};
  car.orientation_quat[3] = 1.0f;
  car.backfire_pulse = 0u;
  ShiftFrameDesc bf_frame{};
  bf_frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  bf_frame.cars = &car;
  bf_frame.car_count = 1u;
  const std::array<std::array<float, 3>, 2> tips{{{-0.45f, 0.35f, 2.1f}, {0.45f, 0.35f, 2.1f}}};
  shift::forzatech_render::emit_guest_backfire_pulses(bf_frame, tips, psys);
  expect(psys.live_count() == 0u, "NC-R2-3-2: backfire_pulse == 0 emits 0 particles");

  car.backfire_pulse = 1u;
  shift::forzatech_render::emit_guest_backfire_pulses(bf_frame, tips, psys);
  expect(psys.live_count() > 0u, "backfire_pulse != 0 emits Backfire.xml burst under AUTH_PARTICLES");
  psys.step(0.016f, {0.0f, 0.0f, 0.0f}, 1.0f);
  shift::forzatech_render::reconcile_guest_and_aux_particles(lib, bf_frame, {0.0f, 1.5f, -5.0f}, psys, alpha, add, tex,
                                                             &diag);
  expect(!add.empty() && !tex.empty() && add[0].texture_slot >= 1u && add[0].texture_slot <= tex.size(),
         "reconcile_guest_and_aux_particles merges additive backfire sprites with valid texture slot");
  world::clear_composite_effects(&lib);
}

void test_r2_4_perf_and_zero_hitch() {
  const std::string stream_src = read_repo_file("apps/carview/showroom_world_stream.cpp");
  const std::string livery_src = read_repo_file("apps/carview/render/showroom_livery_upload.cpp");
  const std::string bridge_src = read_repo_file("libs/forzatech_render/src/forzatech_livery_bridge.cpp");
  const std::string post_src = read_repo_file("apps/carview/shaders/post.frag");

  expect(stream_src.find("for (bool submitted_next = false;;)") != std::string::npos,
         "Showroom::poll_world loops all gpu_world_ upload slices when wait == true");

  std::string reason;
  expect(check_livery_zero_wait_idle(livery_src, reason), reason.empty() ? "zero wait_idle livery" : reason.c_str());

  // NC-R2-4-1: injecting wait_idle must fail naming set_custom_livery.
  std::string bad_livery = livery_src + "\nr_.wait_idle();\n";
  std::string nc_reason;
  expect(
      !check_livery_zero_wait_idle(bad_livery, nc_reason) && nc_reason.find("set_custom_livery") != std::string::npos,
      "NC-R2-4-1: injected wait_idle fails naming set_custom_livery");

  expect(bridge_src.find("preload_thread_ = std::thread") != std::string::npos &&
             bridge_src.find("join_preload()") != std::string::npos,
         "ForzaTechLiveryBridge pre-opens media/livery.zip on background thread with clean join");
  expect(post_src.find("0.8408964") != std::string::npos && post_src.find("1.1892071") != std::string::npos &&
             post_src.find("alpha < 0.999") != std::string::npos,
         "post.frag clamps per-frame exposure step to +/-0.25 EV when alpha < 0.999");

  // Wave R2-1 FM3 hotfix regressions (per-slot Light_Map atlas UVs, ROAD_BLND_DIFF_SPEC_3 world.xz,
  // SHLDR_4CLR_BLND_MASK_2 Paint_Mask, BARR_*_OVRLY vdecl, Fiesta chase cabin chrome/interior attenuation).
  const std::string wb_src = read_repo_file("libs/world/src/world_backend.cpp");
  const std::string fm3m_src = read_repo_file("libs/world/src/fm3_material_resolve.cpp");
  const std::string wtr_src = read_repo_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string sfg_src = read_repo_file("apps/carview/shaders/showroom_frag.glsl");
  const std::string ccf_src = read_repo_file("apps/carview/shaders/car_families/car_cockpit_family.glsl");
  expect(wb_src.find("slot_atlas_uv[sl] = pt.uv_rect;") != std::string::npos &&
             wb_src.find("apply_uv_atlas_rect(uv2_dec, slot_atlas_uv[lm_sl])") != std::string::npos,
         "FM3 world_backend preserves per-slot PVS atlas uv_rect for Light_Map slot 7");
  expect(wb_src.find("if (sl == 0u) atlas_uv = pt.uv_rect;") == std::string::npos,
         "NC-R2-1F: world_backend no longer discards slot 1..7 Light_Map atlas sub-rects");
  expect(fm3m_src.find("kWmfFm3Shldr4ClrMask") != std::string::npos &&
             fm3m_src.find("eff == \"ROAD_4CLR_BLND_2\"") != std::string::npos &&
             wtr_src.find("kWmfFm3Shldr4ClrMask") != std::string::npos,
         "FM3 SHLDR_4CLR_BLND_MASK_2 and ROAD_4CLR_BLND_2 match decompiled .fxobj formulas");
  const auto ovrly_lay = fh1::rmb_vertex_layout("BARR_SHAD_DIFF_SPEC_OVRLY_NOLM_1", 28u);
  expect(ovrly_lay.texcoord[0] == 20 && ovrly_lay.texcoord[1] == 16 && ovrly_lay.colour == 24,
         "BARR_SHAD_DIFF_SPEC_OVRLY_NOLM_1 28B layout maps TEXCOORD0@20, TEXCOORD1@16, COLOR0@24");
  expect(sfg_src.find("env_gain = in_cockpit_interior ? 0.30 : 0.0;") != std::string::npos &&
             ccf_src.find("is_v11_cp ? 0.18 : 1.0") != std::string::npos,
         "FM3 Fiesta chase view suppresses exterior sky reflection on cabin chrome & attenuates closed cabin");
}

int run_corpus_checks() {
  const char* fh2_disc = env_nonempty("SHIFT_FH2_DISC_ROOT");
  const char* fm3_disc1 = env_nonempty("SHIFT_FM3_DISC1_ROOT");
  if (!fh2_disc && !fm3_disc1) return 77;

  if (fh2_disc) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    const std::filesystem::path root(fh2_disc);
    expect(shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err),
           "FH2 corpus VFS mounted");
    shift::forzatech_render::RetailHudAssetHost retail;
    expect(retail.init(vfs) && retail.has_split_gear_hud(), "FH2 947_HUD initialized with split_gear_hud");

    // Verify parked boot RADIO OFF is suppressed on FH2 until an active station plays, then allowed!
    ShiftDrivingHudState hud{};
    hud.enabled = 1u;
    hud.radio_popup_visible = 1u;
    hud.radio_popup_alpha = 1.0f;
    hud.radio_off = 1u;
    hud.radio_station_id = 3u;
    carview::ui::List l0;
    retail.draw_radio_station(l0, hud, 1280.0f, 720.0f, 1.0f);
    expect(l0.items().empty(), "FH2 corpus: initial parked RADIO OFF toast suppressed");

    hud.radio_off = 0u;
    hud.radio_station_id = 0u;
    std::snprintf(hud.radio_track, sizeof(hud.radio_track), "%s", "Pulse Track");
    std::snprintf(hud.radio_artist, sizeof(hud.radio_artist), "%s", "Pulse Artist");
    carview::ui::List l1;
    retail.draw_radio_station(l1, hud, 1280.0f, 720.0f, 1.0f);
    expect(!l1.items().empty(), "FH2 corpus: active radio station toast renders");

    hud.radio_off = 1u;
    hud.radio_station_id = 3u;
    carview::ui::List l2;
    retail.draw_radio_station(l2, hud, 1280.0f, 720.0f, 1.0f);
    expect(!l2.items().empty(), "FH2 corpus: RADIO OFF renders after transitioning from an active station");
  }

  if (fm3_disc1) {
    shift::vfs::VirtualFileSystem vfs;
    std::string err;
    const std::filesystem::path root(fm3_disc1);
    expect(shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err),
           "FM3 corpus VFS mounted");
    shift::forzatech_render::RetailHudAssetHost retail;
    expect(retail.init(vfs) && !retail.has_split_gear_hud(), "FM3 947_HUD initialized");

    ShiftDrivingHudState hud{};
    hud.enabled = 1u;
    hud.in_race = 1u;
    hud.circuit = 1u;
    hud.show_minimap = 1u;
    hud.place = 8;
    hud.total_cars = 8;
    hud.lap = 0;
    hud.total_laps = 3;
    hud.rpm = 3200.0f;
    hud.redline_rpm = 6500.0f;
    hud.gear = 1;
    hud.countdown_digit = 4u;  // GO!
    ShiftFrameDesc frame{};
    frame.hud = &hud;
    std::vector<race::AiLinePoint> route;
    carview::ui::List list;
    expect(shift::forzatech_render::draw_fm3_retail_hud(retail, list, frame, route, 0.0f, 0.0f, 0.0f, 0.0f, 1280.0f,
                                                        720.0f, 1.0f),
           "FM3 corpus: draw_fm3_retail_hud succeeds with countdown GO! + 22-segment dial");
    size_t tach_arcs = 0u;
    size_t fuel_arcs = 0u;
    for (const auto& it : list.items()) {
      if (it.kind != carview::ui::kArc) continue;
      if (it.q[0] >= 3.0f) {
        ++tach_arcs;
      } else {
        ++fuel_arcs;
      }
    }
    expect(tach_arcs == 22u && fuel_arcs == 2u,
           "FM3 corpus: GAUGE_ANALOG emits exactly 22 discrete tach arcs + 2 curved fuel arcs");

    // Verify FM3 UITrack Light_Map batches keep v.uv2 strictly inside their 16x16 atlas sub-tile.
    const world::WorldManifest ui_mf = world::make_fm3_circuit_manifest("uitrack", "ribbon_00");
    world::CircuitTrackBackend ui_cb;
    expect(ui_cb.open_from_vfs(vfs, ui_mf, 0u, &err) && !ui_cb.visual_batches().empty(),
           "FM3 corpus: UITrack CircuitTrackBackend opened with visual batches");
    size_t lm_sub_tiles_ok = 0u;
    size_t lm_full_atlas_streaks = 0u;
    for (const auto& b : ui_cb.visual_batches()) {
      if (b.light_map_tex_id == 0u && b.light_map_tex_hint.empty()) continue;
      if (b.vertices.empty()) continue;
      float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
      for (const auto& v : b.vertices) {
        min_u = std::min(min_u, v.uv2[0]);
        max_u = std::max(max_u, v.uv2[0]);
        min_v = std::min(min_v, v.uv2[1]);
        max_v = std::max(max_v, v.uv2[1]);
      }
      const float span_u = max_u - min_u;
      const float span_v = max_v - min_v;
      if (span_u <= 0.15f && span_v <= 0.15f) ++lm_sub_tiles_ok;
      if (span_u > 0.50f || span_v > 0.50f) ++lm_full_atlas_streaks;
    }
    expect(lm_sub_tiles_ok >= 10u && lm_full_atlas_streaks == 0u,
           "FM3 corpus: UITrack Light_Map batches sample strictly inside 1/16 atlas sub-tiles (0 streaks)");
  }
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::strcmp(argv[1], "--corpus") == 0) {
    return run_corpus_checks();
  }
  test_r2_2_hud_parity_and_ncs();
  test_r2_3_cockpit_particles_and_backfire();
  test_r2_4_perf_and_zero_hitch();
  if (g_failures > 0) {
    std::fprintf(stderr, "wave_r2_2_3_4_parity_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("wave_r2_2_3_4_parity_tests: PASS\n");
  return 0;
}
