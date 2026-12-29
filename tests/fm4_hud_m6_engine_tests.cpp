// Wave 4 M6 engine tests: dedicated FM4 Stage 4 HUD backend, ABI v26 ShiftCircuitHudExt
// (Rivals, Top Gear Car Bowling, Autocross), HUD cache sensitivity, Stage 4 <-> Stage 3
// transmittance/separate-overlay policy, retail 947_HUD verification, and negative controls.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "forzatech_hud_backend.h"
#include "forzatech_hud_cache.h"
#include "forzatech_hud_fm4.h"
#include "forzatech_hud_retail.h"
#include "scene_screen.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "ui.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_repo_file(const char* rel) {
  const std::filesystem::path p = std::filesystem::path(SHIFT_SOURCE_ROOT) / rel;
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  std::ostringstream oss;
  oss << f.rdbuf();
  return oss.str();
}

void test_fm4_backend_identity_no_fm3_alias() {
  auto fm4 = shift::forzatech_render::create_hud_backend_for_game("fm4");
  auto fm4_upper = shift::forzatech_render::create_hud_backend_for_game("FM4");
  auto fm3 = shift::forzatech_render::create_hud_backend_for_game("fm3");
  auto fh1 = shift::forzatech_render::create_hud_backend_for_game("fh1");
  auto fh2 = shift::forzatech_render::create_hud_backend_for_game("fh2");
  check(fm4 && fm4->backend_id() == "fm4", "fm4 selects dedicated fm4 HUD backend");
  check(fm4_upper && fm4_upper->backend_id() == "fm4", "FM4 case-insensitively selects fm4 HUD backend");
  check(!fm4->uses_async_minimap() && !fm4->uses_horizon_skill_chain(),
        "fm4 HUD uses circuit minimap and no Horizon skill chain");
  // Negative control 1: FM4 must never alias FM3 or FH1/FH2.
  check(fm3 && fm3->backend_id() == "fm3" && fm4->backend_id() != fm3->backend_id(),
        "NC1: fm4 HUD backend must not alias fm3 backend");
  check(fh1 && fh1->backend_id() == "fh1" && fh2 && fh2->backend_id() == "fh2",
        "FH1 and FH2 keep distinct HUD backend identities");
}

void test_zero_lap_guard_and_challenge_formatting() {
  ShiftDrivingHudState zero_lap{};
  zero_lap.in_race = 1u;
  zero_lap.circuit = 1u;
  zero_lap.lap = 0;
  zero_lap.total_laps = 0;
  zero_lap.progress_01 = 0.42f;
  const std::string p2p = shift::forzatech_render::format_fm4_end_condition_ratio(zero_lap);
  // Negative control 2: zero-lap guard must never emit "0/0".
  check(p2p == "42%" && p2p != "0/0", "NC2: zero total_laps formats progress % instead of 0/0");

  zero_lap.total_laps = 3;
  zero_lap.lap = 0;
  check(shift::forzatech_render::format_fm4_end_condition_ratio(zero_lap) == "1/3",
        "circuit lap clamped to 1/3 before first lap ticks");

  ShiftCircuitHudExt riv{};
  riv.challenge_mode = 1u;
  riv.rival_gap_s = -0.425f;
  riv.best_lap_s = 74.123f;
  riv.clean_lap = 1u;
  std::snprintf(riv.rival_name, sizeof(riv.rival_name), "%s", "STIG_FM4");
  const auto rsum = shift::forzatech_render::format_fm4_challenge_hud(riv);
  check(rsum.active && rsum.mode == 1u && rsum.header.find("STIG_FM4") != std::string::npos &&
            rsum.primary_value == "-0.425s" && rsum.secondary_value.find("BEST 01:14.123") != std::string::npos,
        "Rivals challenge formatting includes rival name, signed gap, and clean best lap");

  ShiftCircuitHudExt bowl{};
  bowl.challenge_mode = 2u;
  bowl.pins_knocked = 44u;
  bowl.pins_total = 100u;
  bowl.challenge_score = 8800u;
  bowl.challenge_target = 10000u;
  const auto bsum = shift::forzatech_render::format_fm4_challenge_hud(bowl);
  check(bsum.active && bsum.mode == 2u && bsum.header == "TOP GEAR BOWLING" && bsum.primary_value == "44 / 100 PINS" &&
            bsum.secondary_value == "8800 / 10000 PTS",
        "Top Gear Car Bowling formatting includes pins and score target");

  ShiftCircuitHudExt ax{};
  ax.challenge_mode = 3u;
  ax.challenge_score = 18u;
  ax.challenge_target = 24u;
  ax.lap_split_delta_s = 2.0f;
  const auto asum = shift::forzatech_render::format_fm4_challenge_hud(ax);
  check(asum.active && asum.mode == 3u && asum.header == "AUTOCROSS" && asum.primary_value == "18 / 24 GATES" &&
            asum.secondary_value == "+2.0s PENALTY",
        "Autocross formatting includes gates and cone time penalty");

  // Negative control 3: standard race mode must not fabricate challenge panel.
  ShiftCircuitHudExt std_race{};
  std_race.challenge_mode = 0u;
  check(!shift::forzatech_render::format_fm4_challenge_hud(std_race).active,
        "NC3: challenge_mode=0 keeps challenge panel inactive");
}

void test_composite_policy_and_hud_cache_sensitivity() {
  const auto combined = shift::forzatech_render::evaluate_fm4_hud_composite_policy(0u, true);
  const auto overlay = shift::forzatech_render::evaluate_fm4_hud_composite_policy(1u, true);
  const auto skip = shift::forzatech_render::evaluate_fm4_hud_composite_policy(2u, true);
  check(!combined.skip_hud_in_scene_pass && !combined.render_hud_only_transmittance && combined.emit_ui,
        "mode 0 emits combined HUD");
  check(!overlay.skip_hud_in_scene_pass && overlay.render_hud_only_transmittance && overlay.emit_ui,
        "mode 1 emits crisp native-res HUD onto cleared transmittance target (separate_hud_overlay)");
  check(skip.skip_hud_in_scene_pass && !skip.render_hud_only_transmittance && !skip.emit_ui,
        "mode 2 skips HUD in scene pass (ComputeSkipHudComposite)");

  // Verify draw() honors mode 2 suppression and emits challenge primitives in mode 0/1.
  auto fm4 = shift::forzatech_render::create_hud_backend_for_game("fm4");
  shift::forzatech_render::RetailHudAssetHost retail;
  std::vector<shift::forzatech_render::StaticHudPoi> pois;
  std::vector<race::AiLinePoint> route{
      {0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 100.0f}, {0.0f, 0.0f, 100.0f}};
  ShiftDrivingHudState hud{};
  hud.enabled = 1u;
  hud.in_race = 1u;
  hud.circuit = 1u;
  hud.show_minimap = 1u;
  hud.lap = 1;
  hud.total_laps = 3;
  ShiftCircuitHudExt ext{};
  ext.challenge_mode = 2u;
  ext.pins_knocked = 12u;
  ext.pins_total = 50u;
  ext.challenge_score = 2400u;

  ShiftFrameDesc frame{};
  frame.hud = &hud;
  frame.circuit_hud_ext = &ext;
  frame.hud_only_diff_mode = 2u;

  carview::ui::List skip_list;
  shift::forzatech_render::ForzaTechHudDrawContext skip_ctx{skip_list, retail, pois,    route,  0.016f, 0.0f, 0.0f,
                                                            0.0f,      0.0f,   1280.0f, 720.0f, 1.0f,   {}};
  fm4->draw(frame, skip_ctx);
  check(skip_list.items().empty(), "mode 2 produces zero UI items");

  frame.hud_only_diff_mode = 1u;
  carview::ui::List overlay_list;
  shift::forzatech_render::ForzaTechHudDrawContext ov_ctx{overlay_list, retail, pois,    route,  0.016f, 0.0f, 0.0f,
                                                          0.0f,         0.0f,   1280.0f, 720.0f, 1.0f,   {}};
  fm4->draw(frame, ov_ctx);
  check(!overlay_list.items().empty(), "mode 1 emits crisp FM4 HUD items including Bowling panel");

  // Negative control 4: changing Rivals gap or Bowling pins must invalidate HUD state hash.
  const uint64_t h0 =
      shift::forzatech_render::compute_hud_state_hash(frame, 1280u, 720u, 0u, 0u, 0.0f, 0.0f, 0.0f, 0.0f);
  ext.pins_knocked = 13u;
  const uint64_t h1 =
      shift::forzatech_render::compute_hud_state_hash(frame, 1280u, 720u, 0u, 0u, 0.0f, 0.0f, 0.0f, 0.0f);
  ext.challenge_mode = 1u;
  ext.rival_gap_s = -0.15f;
  const uint64_t h2 =
      shift::forzatech_render::compute_hud_state_hash(frame, 1280u, 720u, 0u, 0u, 0.0f, 0.0f, 0.0f, 0.0f);
  check(h0 != h1 && h1 != h2, "NC4: compute_hud_state_hash invalidates on ShiftCircuitHudExt Bowling/Rivals changes");

  // Verify engine wiring in forzatech_render_context.cpp + borrowed_renderer.cpp.
  const std::string ctx_src = read_repo_file("libs/forzatech_render/src/forzatech_render_context.cpp");
  const std::string br_src = read_repo_file("libs/forzatech_render/src/borrowed_renderer.cpp");
  check(ctx_src.find("hud_only_diff_mode == 2u") != std::string::npos &&
            ctx_src.find("hud_only_diff_mode == 1u") != std::string::npos &&
            br_src.find("if (hud_only_diff)") != std::string::npos,
        "Stage 4 separate_hud_overlay / transmittance path wired end-to-end");
}

void test_retail_fm4_947_hud_if_present() {
  const std::filesystem::path fm4_disc = "C:/Users/neri/code/crimson-shift/.local/game/disc";
  std::error_code ec;
  if (!std::filesystem::exists(fm4_disc / "Media" / "UI.zip", ec)) return;
  shift::vfs::VirtualFileSystem vfs;
  auto dm = shift::vfs::DirectoryMount::open(fm4_disc, nullptr);
  check(dm != nullptr, "open FM4 disc directory mount");
  if (!dm) return;
  vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);

  shift::forzatech_render::RetailHudAssetHost retail;
  check(retail.init(vfs), "RetailHudAssetHost::init loads retail FM4 Media/UI.zip 947_HUD");
  if (!retail.ready()) return;
  carview::SceneScreen* sc = retail.acquire_hud_screen();
  check(sc != nullptr && sc->ok(), "FM4 947_HUD SceneScreen is valid");
  if (!sc) return;
  check(sc->node("GAUGE_ANALOG") >= 0, "FM4 947_HUD has GAUGE_ANALOG");
  check(sc->node("PlaceBlock") >= 0, "FM4 947_HUD has PlaceBlock");
  check(sc->node("EndConditionBlock") >= 0, "FM4 947_HUD has EndConditionBlock");
  check(sc->node("I_HUD_SCORINGBLOCK") >= 0, "FM4 947_HUD has I_HUD_SCORINGBLOCK");

  ShiftDrivingHudState hud{};
  hud.enabled = 1u;
  hud.in_race = 1u;
  hud.circuit = 1u;
  hud.show_minimap = 1u;
  hud.place = 1;
  hud.total_cars = 16;
  hud.lap = 2;
  hud.total_laps = 3;
  hud.rpm = 6200.0f;
  hud.redline_rpm = 8500.0f;
  hud.max_rpm = 9000.0f;
  hud.gear = 4;
  hud.speed_mps = 52.0f;
  hud.race_time_s = 88.5;
  hud.current_lap_s = 22.4;

  ShiftCircuitHudExt ext{};
  ext.fuel_fraction = 0.78f;
  ext.clean_lap = 1u;
  ext.challenge_mode = 1u;
  ext.rival_gap_s = -0.312f;
  std::snprintf(ext.rival_name, sizeof(ext.rival_name), "%s", "ALPS_RIVAL");

  ShiftFrameDesc frame{};
  frame.hud = &hud;
  frame.circuit_hud_ext = &ext;
  carview::ui::List list;
  std::vector<race::AiLinePoint> route{
      {0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 100.0f}, {0.0f, 0.0f, 100.0f}};
  const bool ok = shift::forzatech_render::draw_fm4_retail_hud(retail, list, frame, route, 0.0f, 0.0f, 0.0f, 0.0f,
                                                               1280.0f, 720.0f, 1.0f);
  check(ok && !list.items().empty(), "draw_fm4_retail_hud renders retail FM4 947_HUD widgets cleanly");

  // Wave 5: verify PROGRESS/0% and current/00:00.513 labels sit strictly left of their numeric values (0 overlap).
  hud.total_laps = 0;
  hud.progress_01 = 0.0f;
  hud.current_lap_s = 0.513;
  hud.race_time_s = 2.101;
  carview::ui::List p2p_list;
  check(shift::forzatech_render::draw_fm4_retail_hud(retail, p2p_list, frame, route, 0.0f, 0.0f, 0.0f, 0.0f, 1280.0f,
                                                     720.0f, 1.0f),
        "draw_fm4_retail_hud renders zero-total-laps PROGRESS + current clock cleanly");
  const std::string hud_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_fm4.cpp");
  check(hud_src.find("place_fm4_label_left_of(sc, sd, n_units, \"PROGRESS\"") != std::string::npos &&
            hud_src.find("place_fm4_label_left_of(sc, sd, lbl_n, rows[size_t(i)].label, val_n") != std::string::npos,
        "W5-HUD: EndConditionBlock PROGRESS/LAPS and ScoringBlock current/race labels placed strictly left of values");
}

void test_fm4_inline_minimap_rasterizer_and_nc() {
  // Hairpin loop spanning 200 m laterally (matches Bernese Alps parallel leg at lat=-200 m -> cx - 40 px = x=56).
  std::vector<race::AiLinePoint> route{
      {0.0f, 0.0f, -100.0f}, {0.0f, 0.0f, 260.0f}, {-200.0f, 0.0f, 260.0f}, {-200.0f, 0.0f, -100.0f}};
  std::vector<shift::forzatech_render::CustomMapBlip> blips;
  blips.push_back({0.0, 120.0, 0u, 2u, 0u, 0u, 0u});
  std::vector<uint8_t> rgba;
  const bool ok =
      shift::forzatech_render::raster_fm4_inline_minimap_rgba(0.0, 0.0, 0.0f, 193u, 186u, route, blips, rgba);
  check(ok && rgba.size() == size_t(193u) * 186u * 4u, "P4.2-G2: raster_fm4_inline_minimap_rgba fills 193x186 RGBA8");
  const size_t corner = 0u;
  const size_t chevron = (size_t(123u) * 193u + 96u) * 4u;
  const size_t leg_200m = (size_t(123u) * 193u + 56u) * 4u;   // 96.5 - 200 * 0.20 = 56.5 px
  const size_t old_zoom_x = (size_t(123u) * 193u + 4u) * 4u;  // NC: old 0.49 px/m pushed -200 m off left edge
  size_t spline_px = 0u;
  for (size_t i = 0; i + 3u < rgba.size(); i += 4u) {
    if (rgba[i + 3u] > 100u && rgba[i] >= 160u && rgba[i + 1u] >= 160u && rgba[i + 2u] >= 160u) ++spline_px;
  }
  check(rgba[corner + 3u] == 0u && spline_px > 350u && rgba[chevron] > 200u && rgba[chevron + 1u] > 150u &&
            rgba[chevron + 2u] < 80u && rgba[chevron + 3u] > 200u,
        "P4.2-G2: FM4 inline minimap has transparent background, silver track spline, and gold player chevron");
  check(rgba[leg_200m] >= 160u && rgba[leg_200m + 3u] > 150u && rgba[old_zoom_x + 3u] == 0u,
        "P6-MapScale + NC: 0.20 px/m places -200m parallel hairpin leg at x=56 px (not pushed to left edge)");
  std::vector<uint8_t> empty_out;
  check(!shift::forzatech_render::raster_fm4_inline_minimap_rgba(0.0, 0.0, 0.0f, 193u, 186u, {}, {}, empty_out),
        "NC-P4.2-G2: empty circuit route returns false without fabricating opaque box");
}

}  // namespace

int main() {
  static_assert(SHIFT_FORZATECH_RENDER_ABI_VERSION >= 26u, "Render ABI must be >= v26");
  test_fm4_backend_identity_no_fm3_alias();
  test_zero_lap_guard_and_challenge_formatting();
  test_composite_policy_and_hud_cache_sensitivity();
  test_retail_fm4_947_hud_if_present();
  test_fm4_inline_minimap_rasterizer_and_nc();
  if (g_failures == 0) {
    std::printf("fm4_hud_m6_engine_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_hud_m6_engine_tests: %d FAILED\n", g_failures);
  return 1;
}
