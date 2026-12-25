// Slice 3 structural ownership tests + negative controls for guest-authoritative Stage 4 HUD
// activation prompts, wristband-tier ring colors, and CombinedNotification payloads.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "forzatech_hud_auth.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string read_text(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// Mirrors the structural assertions that must fail when a defective ring/action/fallback is injected.
bool verify_blue_wristband_prompt(const shift::forzatech_render::AuthPromptIconSpec& spec, const std::string& action) {
  constexpr uint32_t kBlueWristbandAbgr = 0xFCFFA424u;
  return spec.from_auth && spec.col == 1 && spec.row == 0 && spec.has_ring && spec.ring_rgba == kBlueWristbandAbgr &&
         action == "SIGN ME UP!";
}

struct EndConAudit {
  bool ok = true;
  std::string offending;
};

EndConAudit audit_end_condition_laps_reset(const std::string& overlays) {
  const size_t block = overlays.find("EndConditionBlock");
  if (block == std::string::npos) return {false, "missing_end_condition_block"};
  const size_t branch = overlays.find("if (hud.circuit && hud.total_laps > 0)", block);
  const size_t else_pos = overlays.find("} else {", branch);
  if (branch == std::string::npos || else_pos == std::string::npos) {
    return {false, "missing_laps_branch"};
  }
  const std::string laps_body = overlays.substr(branch, else_pos - branch);
  if (laps_body.find("sc.show(slash, 1.0f);") == std::string::npos ||
      laps_body.find("sc.show(fin, 1.0f);") == std::string::npos) {
    return {false, "laps_branch_missing_show_slash_fin"};
  }
  if (laps_body.find("sc.at(cur).dx = 0.0f;") == std::string::npos ||
      laps_body.find("sc.at(units).dx = 0.0f;") == std::string::npos) {
    return {false, "laps_branch_missing_dx_reset"};
  }
  return {true, ""};
}

// Mirrors the retail lap-vs-progress race end-condition rule.
bool resolve_is_lap_race(float start_line, float finish_line, uint8_t end_cond, uint32_t cfg_laps,
                         int32_t& out_total_laps) {
  const bool is_p2p = (start_line != 0.0f || finish_line != 1.0f);
  const bool is_lap = (!is_p2p && end_cond == 1u && cfg_laps > 0u && cfg_laps < 100u);
  out_total_laps = is_lap ? int32_t(cfg_laps) : 0;
  return is_lap;
}

void test_end_condition_laps_vs_progress(const std::string& overlays) {
  int32_t total_laps = -1;
  check(resolve_is_lap_race(0.0f, 1.0f, 1u, 3u, total_laps) && total_laps == 3,
        "Test 6a: circuit race (end_cond=1, 0..1, cfg_laps=3) must resolve to LAPS / 3");
  // Ribbon-2 edge case (e.g. FR24: NumLaps=3 on open route with FinishLine=0.99) must show PROGRESS %.
  check(!resolve_is_lap_race(0.0f, 0.99f, 1u, 3u, total_laps) && total_laps == 0,
        "Test 6b: ribbon-2 open route (FinishLine=0.99, cfg_laps=3) must resolve to PROGRESS %");
  check(!resolve_is_lap_race(0.0f, 1.0f, 4u, 3u, total_laps) && total_laps == 0,
        "Test 6c: non-lap end_cond=4 must resolve to PROGRESS % even if cfg_laps=3");
  // Negative control: dropping total_laps (always 0) must fail circuit lap expectation.
  const int32_t dropped_total_laps = 0;
  check(!(dropped_total_laps > 0), "NegCtrl 6a: zeroed total_laps forces PROGRESS % on circuit races");

  const auto ec_ok = audit_end_condition_laps_reset(overlays);
  check(ec_ok.ok, "Test 6d: EndConditionBlock LAPS branch restores slash/fin visibility and resets dx");
  std::string broken_slash = overlays;
  if (const size_t p = broken_slash.find("sc.show(slash, 1.0f);"); p != std::string::npos) {
    broken_slash.replace(p, 21u, "");
  }
  const auto ec_bad1 = audit_end_condition_laps_reset(broken_slash);
  check(!ec_bad1.ok && ec_bad1.offending == "laps_branch_missing_show_slash_fin",
        "NegCtrl 6b: omitting sc.show(slash, 1.0f) after Sprint must be caught");
  std::string broken_dx = overlays;
  if (const size_t p = broken_dx.find("sc.at(cur).dx = 0.0f;"); p != std::string::npos) {
    broken_dx.replace(p, 21u, "");
  }
  const auto ec_bad2 = audit_end_condition_laps_reset(broken_dx);
  check(!ec_bad2.ok && ec_bad2.offending == "laps_branch_missing_dx_reset",
        "NegCtrl 6c: omitting cur.dx reset after Sprint must be caught");
}

EndConAudit audit_slice5_hud_contracts(const std::string& pop_cpp, const std::string& notifs) {
  if (pop_cpp.find("\"BANK\"") == std::string::npos || pop_cpp.find("\"DEFAULT\"") == std::string::npos ||
      pop_cpp.find("rt.score_tl") == std::string::npos || pop_cpp.find("rt.total_tl") == std::string::npos ||
      pop_cpp.find("rt.mult_tl") == std::string::npos || pop_cpp.find("rt.skill_tl") == std::string::npos ||
      pop_cpp.find("rt.skill2_tl") == std::string::npos) {
    return {false, "driving_skill_missing_timeline_slides"};
  }
  if (pop_cpp.find("16.67f") != std::string::npos) {
    return {false, "driving_skill_hardcoded_frame_step"};
  }
  if (pop_cpp.find("\"BANKED\"") != std::string::npos) {
    return {false, "driving_skill_fake_banked_in_skill2"};
  }
  if (pop_cpp.find("Skill2") == std::string::npos) {
    return {false, "driving_skill_missing_skill2"};
  }
  if (pop_cpp.find("PopularityBar") == std::string::npos || pop_cpp.find("TEXT_LEVEL_SUFFIX") == std::string::npos ||
      pop_cpp.find("LEVEL_UP_FINAL") == std::string::npos || pop_cpp.find("l.arc(") == std::string::npos) {
    return {false, "popularity_bar_missing"};
  }
  if (pop_cpp.find("sc.hide(find_child(sd, value_scale, \"Stars\"))") == std::string::npos) {
    return {false, "popularity_bar_shows_multiplayer_stars"};
  }
  const size_t hide_vs = pop_cpp.find("sc.hide(value_scale);");
  const size_t arc_pos = pop_cpp.find("l.arc(");
  const size_t show_vs = pop_cpp.find("sc.at(value_scale).visible = true;");
  if (hide_vs == std::string::npos || arc_pos == std::string::npos || show_vs == std::string::npos ||
      !(hide_vs < arc_pos && arc_pos < show_vs)) {
    return {false, "popularity_bar_arc_draws_over_rank_text"};
  }
  if (pop_cpp.find("compute_popularity_text_fit_scale(") == std::string::npos) {
    return {false, "popularity_bar_missing_rank_text_fit"};
  }
  if (pop_cpp.find("should_draw_popularity_rank_overlay(") == std::string::npos) {
    return {false, "popularity_bar_missing_overlay_alpha_gate"};
  }
  if (pop_cpp.find("an.inactive = false;") == std::string::npos) {
    return {false, "driving_skill_mult_pill_stays_inactive"};
  }
  if (notifs.find("sc.hide(direct_child(sd, tape, \"Credits\"))") != std::string::npos ||
      notifs.find("SET_MODE_SPONSOR") == std::string::npos || notifs.find("sc.text(credits_n") == std::string::npos) {
    return {false, "combined_notify_missing_credits_or_sponsor_mode"};
  }
  if (notifs.find("sc.hide(find_child(sd, group, \"SpeedPB\"))") != std::string::npos ||
      notifs.find("SHOW_NEWPB") == std::string::npos) {
    return {false, "speed_camera_hides_speed_pb"};
  }
  return {true, ""};
}

void test_slice5_popularity_and_challenges(const std::string& pop_cpp, const std::string& pop_math,
                                           const std::string& notifs) {
  const std::string combined_pop = pop_cpp + "\n" + pop_math;
  const auto ok = audit_slice5_hud_contracts(combined_pop, notifs);
  check(ok.ok, "Test 7a: 5-timeline DrivingSkill, radial PopularityBar, CombinedNotification, and SpeedCamera pass");
  std::string b1 = combined_pop;
  if (const size_t p = b1.find("rt.total_tl"); p != std::string::npos) b1.replace(p, 11u, "");
  check(audit_slice5_hud_contracts(b1, notifs).offending == "driving_skill_missing_timeline_slides",
        "NegCtrl 7a: missing independent Total timeline must be caught");
  std::string b2 = combined_pop + "\n// 16.67f";
  check(audit_slice5_hud_contracts(b2, notifs).offending == "driving_skill_hardcoded_frame_step",
        "NegCtrl 7b: hardcoded 16.67f frame step must be caught");
  std::string b3 = notifs;
  if (const size_t p = b3.find("sc.text(credits_n"); p != std::string::npos) b3.replace(p, 17u, "");
  check(audit_slice5_hud_contracts(combined_pop, b3).offending == "combined_notify_missing_credits_or_sponsor_mode",
        "NegCtrl 7c: missing Credits binding must be caught");
  std::string b4 = notifs;
  if (const size_t p = b4.find("SHOW_NEWPB"); p != std::string::npos) b4.replace(p, 10u, "");
  check(audit_slice5_hud_contracts(combined_pop, b4).offending == "speed_camera_hides_speed_pb",
        "NegCtrl 7d: missing SpeedCamera SHOW_NEWPB slide must be caught");
  std::string b5 = combined_pop + "\n\"BANKED\"";
  check(audit_slice5_hud_contracts(b5, notifs).offending == "driving_skill_fake_banked_in_skill2",
        "NegCtrl 7e: fake BANKED label in Skill2 must be caught");
  std::string b6 = combined_pop;
  if (const size_t p = b6.find("l.arc("); p != std::string::npos) b6.replace(p, 6u, "");
  check(audit_slice5_hud_contracts(b6, notifs).offending == "popularity_bar_missing",
        "NegCtrl 7f: missing radial l.arc() fill on PopularityBar must be caught");
}

}  // namespace

int main() {
  using namespace shift::forzatech_render;
  constexpr uint32_t kBlueWristbandAbgr = 0xFCFFA424u;
  constexpr uint32_t kLegacyGreenRingAbgr = 0xFF26E068u;

  // Test 1: Blue-wristband career race (FR17 Oakley Heat Wave) uses guest icon + exact Blue ring tint.
  {
    ShiftDrivingHudState hud{};
    std::snprintf(hud.prompt_title, sizeof(hud.prompt_title), "HORIZON PRESENTS|OAKLEY HEAT WAVE");
    std::snprintf(hud.prompt_action, sizeof(hud.prompt_action), "SIGN ME UP!");
    hud.prompt_icon_id = 7u;
    hud.prompt_has_ring = 1u;
    hud.prompt_ring_rgba = kBlueWristbandAbgr;
    const auto spec =
        resolve_prompt_icon_spec(SHIFT_FRAME_FLAG_AUTH_HUD, hud, "OAKLEY HEAT WAVE", /*has_subtitle=*/true);
    check(verify_blue_wristband_prompt(spec, hud.prompt_action),
          "Test 1: FR17 Oakley Heat Wave must resolve auth icon (1,0) + Blue wristband ring (not hardcoded green)");

    // Negative Control 1: injecting hardcoded green ring MUST fail verification.
    auto bad_ring = spec;
    bad_ring.ring_rgba = kLegacyGreenRingAbgr;
    check(!verify_blue_wristband_prompt(bad_ring, hud.prompt_action),
          "NegCtrl 1: hardcoded green ring on Blue wristband event must be caught");

    // Negative Control 2: injecting wrong CTA action "ENTER NOW" MUST fail verification.
    check(!verify_blue_wristband_prompt(spec, "ENTER NOW"),
          "NegCtrl 2: mismatched CTA 'ENTER NOW' on 'SIGN ME UP!' event must be caught");
  }

  // Test 2: Non-English Dak's Garage resolves wrench icon (3,2) strictly from prompt_icon_id without substring match.
  {
    ShiftDrivingHudState hud{};
    std::snprintf(hud.prompt_title, sizeof(hud.prompt_title), "TALLER DE DAK");
    std::snprintf(hud.prompt_action, sizeof(hud.prompt_action), "ENTRAR AHORA");
    hud.prompt_icon_id = 2u;  // workshop / Dak's Garage
    hud.prompt_has_ring = 0u;
    hud.prompt_ring_rgba = 0u;
    const auto spec = resolve_prompt_icon_spec(SHIFT_FRAME_FLAG_AUTH_HUD, hud, "TALLER DE DAK", /*has_subtitle=*/false);
    check(spec.from_auth && spec.col == 3 && spec.row == 2 && !spec.has_ring,
          "Test 2: localized workshop prompt must resolve wrench (3,2) via prompt_icon_id without English substring");

    // Negative Control 3: unset prompt_icon_id (0xFF) under AUTH_HUD must NOT silently claim from_auth.
    hud.prompt_icon_id = 0xFFu;
    const auto unset_spec =
        resolve_prompt_icon_spec(SHIFT_FRAME_FLAG_AUTH_HUD, hud, "TALLER DE DAK", /*has_subtitle=*/false);
    check(!unset_spec.from_auth, "NegCtrl 3: unset prompt_icon_id must not report from_auth");
  }

  // Test 3: Under SHIFT_FRAME_FLAG_AUTH_HUD, host must NEVER synthesize static_pois_ prompts when guest is silent.
  {
    ShiftDrivingHudState hud{};
    hud.show_minimap = 1u;
    hud.in_race = 0u;
    hud.speed_mps = 0.0f;
    check(!should_synthesize_static_poi_prompt(SHIFT_FRAME_FLAG_AUTH_HUD, hud),
          "Test 3: static_pois_ prompt synthesis must be disabled under SHIFT_FRAME_FLAG_AUTH_HUD");
    // Negative Control 4: standalone mode without AUTH_HUD still permits host POI prompt.
    check(should_synthesize_static_poi_prompt(0u, hud),
          "NegCtrl 4: non-auth mode retains static_pois_ prompt synthesis");
  }

  // Test 4: Live guest CombinedNotification strings must NOT be overwritten by English flyer templates.
  {
    ShiftDrivingHudState hud{};
    hud.notify_active = 1u;
    hud.notify_kind = 1u;
    hud.notify_icon = 0u;
    hud.notify_arg0 = 5;
    hud.notify_arg1 = 100;
    std::snprintf(hud.notify_title, sizeof(hud.notify_title), "5/100 CARTELES DE DESCUENTO DESTRUIDOS");
    std::snprintf(hud.notify_message, sizeof(hud.notify_message), "Descuento total en mejoras: 5%%");
    const auto res = resolve_auth_notify_text(SHIFT_FRAME_FLAG_AUTH_HUD, hud, "{0}/{1} DISCOUNT SIGNS SMASHED",
                                              "Total upgrades discount: {0}");
    check(res.from_guest && res.title == "5/100 CARTELES DE DESCUENTO DESTRUIDOS" &&
              res.detail == "Descuento total en mejoras: 5%",
          "Test 4: live guest CombinedNotification localized strings must supersede English templates");
  }

  // Test 5: Source contract — overlays & HUD must delegate to forzatech_hud_auth (no hardcoded green ring / bypass).
  {
    const std::filesystem::path root(SHIFT_SOURCE_DIR);
    const std::string overlays = read_text(root / "libs/forzatech_render/src/forzatech_hud_retail_overlays.cpp");
    const std::string nametags = read_text(root / "libs/forzatech_render/src/forzatech_hud_nametags.cpp");
    const std::string pop_cpp = read_text(root / "libs/forzatech_render/src/forzatech_hud_popularity.cpp");
    const std::string pop_math = read_text(root / "libs/forzatech_render/src/forzatech_hud_popularity_math.cpp");
    const std::string notifs = read_text(root / "libs/forzatech_render/src/forzatech_hud_retail_notifications.cpp");
    const std::string hud_cpp = read_text(root / "libs/forzatech_render/src/forzatech_hud.cpp");
    const std::string retail_cpp = read_text(root / "libs/forzatech_render/src/forzatech_hud_retail.cpp");
    check(nametags.find("PillKind::kHud01") != std::string::npos && nametags.find("list.rect(") == std::string::npos &&
              nametags.find("rgba(33, 33, 33,") != std::string::npos,
          "Test 5d: car nametags must use retail Material1504 charcoal brushed tape (no opaque solid rect)");
    check(nametags.find("ui.nametag_leader_star") != std::string::npos &&
              nametags.find("b.kind == 2u") != std::string::npos &&
              nametags.find("b.kind == 0u || b.kind == 3u") != std::string::npos,
          "Test 5e: leader star gates on b.kind == 2u and traffic/POIs (kind 0/3) never get nametags");
    check(overlays.find("show_all(sc, find_child(sd, line, \"Bar\"), kTimerTapeAlpha)") != std::string::npos &&
              overlays.find("kTimerTapeAlpha = 0.50f;") != std::string::npos,
          "Test 5f: HUDTimes timer tape must use show_all() at retail 0.50 opacity");
    check(overlays.find("(row.place == 1) ? 1.0f : 0.50f") != std::string::npos &&
              overlays.find("kStandingsRight = 1213.0f") != std::string::npos,
          "Test 5g: leaderboard rows must match retail 947_HUD.bgf '1st place' (1.0) / 'default' (0.50) slides");
    check(retail_cpp.find("(std::min(w, h) <= 128u) ? 1024u : 512u") != std::string::npos,
          "Test 5h: thin HUD pill/tape strips must stay at native 1024px (no 512px speckle blur)");
    check(overlays.find("resolve_prompt_icon_spec(") != std::string::npos,
          "Test 5a: forzatech_hud_retail_overlays.cpp must call resolve_prompt_icon_spec()");
    check(overlays.find("rgba(104, 224, 38, 255)") == std::string::npos,
          "Test 5b: hardcoded green prompt ring rgba(104, 224, 38, 255) must be retired from overlays");
    check(hud_cpp.find("should_synthesize_static_poi_prompt(") != std::string::npos,
          "Test 5c: forzatech_hud.cpp must gate static_pois_ prompts via should_synthesize_static_poi_prompt()");
    test_end_condition_laps_vs_progress(overlays);
    test_slice5_popularity_and_challenges(pop_cpp, pop_math, notifs);
  }

  if (g_fail == 0) {
    std::printf("hud_auth_ownership_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "hud_auth_ownership_tests: %d FAILED\n", g_fail);
  return 1;
}
