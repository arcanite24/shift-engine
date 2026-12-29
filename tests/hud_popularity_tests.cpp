// Unit tests + negative controls for 947_HUD PopularityBar, DrivingSkill 5-timeline,
// dt-independent wall-clock timing, radial arc math, and PopularityUnlock banner.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "forzatech_hud_popularity_math.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

bool near(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}
bool neard(double a, double b, double eps = 1e-3) {
  return std::fabs(a - b) <= eps;
}

void test_thousands_and_suffix() {
  using namespace shift::forzatech_render;
  check(format_skill_thousands(0) == "0", "thousands(0)");
  check(format_skill_thousands(999) == "999", "thousands(999)");
  check(format_skill_thousands(1000) == "1,000", "thousands(1000)");
  check(format_skill_thousands(25850) == "25,850", "thousands(25850)");
  check(format_skill_thousands(2042782) == "2,042,782", "thousands(2042782)");
  check(format_skill_thousands(-1250) == "-1,250", "thousands(-1250)");
  // Negative control: unformatted integer string must NOT match thousands(25850).
  check(format_skill_thousands(25850) != "25850", "NegCtrl: thousands must insert comma separator");

  check(std::strcmp(popularity_rank_suffix(1), "ST") == 0, "1ST");
  check(std::strcmp(popularity_rank_suffix(2), "ND") == 0, "2ND");
  check(std::strcmp(popularity_rank_suffix(3), "RD") == 0, "3RD");
  check(std::strcmp(popularity_rank_suffix(4), "TH") == 0, "4TH");
  check(std::strcmp(popularity_rank_suffix(11), "TH") == 0, "11TH");
  check(std::strcmp(popularity_rank_suffix(12), "TH") == 0, "12TH");
  check(std::strcmp(popularity_rank_suffix(13), "TH") == 0, "13TH");
  check(std::strcmp(popularity_rank_suffix(21), "ST") == 0, "21ST");
  check(std::strcmp(popularity_rank_suffix(111), "TH") == 0, "111TH");
  check(std::strcmp(popularity_rank_suffix(249), "TH") == 0, "249TH");
  check(std::strcmp(popularity_rank_suffix(250), "TH") == 0, "250TH");
}

void test_radial_arc_math() {
  using namespace shift::forzatech_render;
  const auto a0 = compute_popularity_arc(0.0f, 1.0f);
  const auto a50 = compute_popularity_arc(0.5f, 1.0f);
  const auto a100 = compute_popularity_arc(1.0f, 2.0f);
  check(near(a0.radius, 31.0f) && near(a0.width, 5.0f), "arc base radius=31, width=5");
  check(near(a0.start_rad, -2.356f) && near(a0.end_rad, -2.356f), "arc 0% empty span");
  check(near(a50.end_rad - a50.start_rad, 2.356f, 0.002f), "arc 50% sweeps 135 deg");
  check(near(a100.radius, 62.0f) && near(a100.width, 10.0f), "arc scales with HUD scale");
  check(near(a100.end_rad - a100.start_rad, 4.712f), "arc 100% sweeps 270 deg");
  // Negative control: clamped bounds reject negative / >1 progress.
  check(near(compute_popularity_arc(-0.5f).end_rad, a0.start_rad), "NegCtrl: arc clamps <0");
  check(near(compute_popularity_arc(2.5f).end_rad, a0.start_rad + 4.712f), "NegCtrl: arc clamps >1");

  // ARGB color channel contract (carview::ui::rgba = 0xAARRGGBB).
  check(kSkillInkYellow == 0xFFDAFF00u, "kSkillInkYellow must be ARGB lime-yellow #DAFF00");
  check(kSkillInkLostRed == 0xFFEC342Cu, "kSkillInkLostRed must be ARGB red #EC342C");
  check(kPopDiscInkDark == 0xFF141416u, "kPopDiscInkDark must be ARGB #141416");
  // Negative control: swapped ABGR cyan must be rejected.
  check(kSkillInkYellow != 0xFF00FFDAu, "NegCtrl: ABGR cyan must never be used for lime-yellow");

  // Inner disc rank text fit scale keeps 3-digit ranks (e.g. 166TH) inside groove.
  check(near(compute_popularity_text_fit_scale(30.0f), 1.0f), "short rank text keeps 1:1 scale");
  check(near(compute_popularity_text_fit_scale(54.0f, 36.0f), 36.0f / 54.0f), "wide 3-digit rank scales to 36px");
  check(compute_popularity_text_fit_scale(54.0f, 36.0f) < 1.0f, "NegCtrl: 54px rank must shrink below 1.0");

  // Rank overlay visibility must track disc opacity and timeline active state (no floating 166TH).
  check(should_draw_popularity_rank_overlay(1.0f, false, 1.0f), "visible disc draws rank overlay");
  check(!should_draw_popularity_rank_overlay(0.0f, false, 1.0f), "NegCtrl: 0 disc alpha hides rank overlay");
  check(!should_draw_popularity_rank_overlay(1.0f, true, 1.0f), "NegCtrl: inactive value_scale hides rank overlay");
  check(!should_draw_popularity_rank_overlay(1.0f, false, 0.0f), "NegCtrl: 0 text alpha hides rank overlay");
}

void test_fps_independent_timing() {
  using namespace shift::forzatech_render;
  auto run_bank_sim = [](int fps, double target_elapsed_s) {
    SkillHudEventState st;
    ShiftDrivingHudState hud{};
    hud.popularity_rank = 250;
    hud.popularity_progress_01 = 0.4f;
    double t = 10.0;
    const float dt = float(1.0 / double(fps));
    advance_skill_hud_state(st, hud, t, dt);
    // Start active chain.
    hud.skill_active = 1u;
    hud.skill_points = 500;
    hud.skill_mult = 2.0f;
    std::snprintf(hud.skill_label, sizeof(hud.skill_label), "DRIFT");
    std::snprintf(hud.skill_label_2, sizeof(hud.skill_label_2), "500");
    t += double(dt);
    advance_skill_hud_state(st, hud, t, dt);
    // Bank chain.
    hud.skill_active = 0u;
    hud.skill_points = 0;
    hud.skill_banked = 1u;
    hud.skill_banked_total = 1000;
    hud.pop_bank_seq = 1u;
    t += double(dt);
    advance_skill_hud_state(st, hud, t, dt);
    hud.skill_banked = 0u;
    const int steps = int(std::llround(target_elapsed_s * double(fps)));
    for (int i = 0; i < steps; ++i) {
      t += double(dt);
      advance_skill_hud_state(st, hud, t, dt);
    }
    return std::pair{plan_driving_skill_frame(st, hud), plan_popularity_bar_frame(st, hud)};
  };

  const auto [sk60, pop60] = run_bank_sim(60, 1.0);
  const auto [sk327, pop327] = run_bank_sim(327, 1.0);
  check(sk60.banked && sk327.banked, "banked stays active at t=1.0s for both 60 and 327 FPS");
  check(std::strcmp(sk60.total_slide, "BANK") == 0 && std::strcmp(sk327.total_slide, "BANK") == 0,
        "Total timeline uses BANK slide at t=1.0s");
  check(neard(sk60.total_ms, sk327.total_ms, 20.0), "Total BANK slide time matches across 60 vs 327 FPS");
  check(sk60.shown_points == 1000 && sk327.shown_points == 1000, "exact banked total 1000 preserved");
  check(std::strcmp(pop60.slide, "SHOW") == 0 && std::strcmp(pop327.slide, "SHOW") == 0,
        "PopularityBar SHOW at t=1.0s for both 60 and 327 FPS");

  const auto [sk60_end, pop60_hide] = run_bank_sim(60, 2.8);
  const auto [sk327_end, pop327_hide] = run_bank_sim(327, 2.8);
  check(!sk60_end.banked && !sk327_end.banked, "banked finishes by 2.8s at both 60 and 327 FPS");
  check(pop60_hide.visible && pop327_hide.visible, "PopularityBar still visible during HIDE at 2.8s");
  check(std::strcmp(pop60_hide.slide, "HIDE") == 0 && std::strcmp(pop327_hide.slide, "HIDE") == 0,
        "PopularityBar transitions SHOW->HIDE after 1.401s identically across FPS");

  // Negative control: buggy 16.67ms/frame stepping at 327 FPS would advance 5.45s in 1.0s real time and expire.
  const double buggy_327_ms = 327.0 * 16.67;
  check(buggy_327_ms > kPopDiscSeconds * 1000.0,
        "NegCtrl: legacy 16.67ms/frame step would prematurely expire PopularityBar at 327 FPS");
}

void test_card_flip_and_final_rank() {
  using namespace shift::forzatech_render;
  SkillHudEventState st;
  ShiftDrivingHudState hud{};
  hud.popularity_rank = 250;
  hud.popularity_progress_01 = 0.9f;
  advance_skill_hud_state(st, hud, 5.0, 1.0f / 60.0f);

  // Rank up 250TH -> 249TH.
  hud.popularity_rank = 249;
  hud.pop_prev_rank = 250;
  hud.pop_rank_up_seq = 1u;
  hud.popularity_progress_01 = 0.1f;
  advance_skill_hud_state(st, hud, 5.016, 1.0f / 60.0f);

  const auto early = evaluate_popularity_badge_state(st, hud, 5.05);
  check(early.display_rank == 250, "early rank-up holds old rank 250 before flip");
  const auto mid_old = evaluate_popularity_badge_state(st, hud, 5.016 + 0.25 * 1.35);
  check(mid_old.display_rank == 250 && mid_old.text_scale_y < 0.9f, "first half of flip shrinks old rank 250");
  const auto mid_new = evaluate_popularity_badge_state(st, hud, 5.016 + 0.50 * 1.35);
  check(mid_new.display_rank == 249 && mid_new.text_scale_y < 0.9f, "second half of flip expands new rank 249");
  check(mid_new.ring_flash_alpha > 0.1f, "ring flash glows during rank-up");
  const auto settled = evaluate_popularity_badge_state(st, hud, 5.016 + 1.4);
  check(settled.display_rank == 249 && near(settled.text_scale_y, 1.0f), "settled rank-up displays 249 at 1:1 scale");

  const auto plan249 = plan_popularity_bar_frame(st, hud);
  check(std::strcmp(plan249.slide, "LEVEL_UP") == 0, "rank 249 uses LEVEL_UP slide");

  // Rank 1 uses LEVEL_UP_FINAL.
  hud.popularity_rank = 1;
  hud.pop_prev_rank = 2;
  hud.pop_rank_up_seq = 2u;
  advance_skill_hud_state(st, hud, 10.0, 1.0f / 60.0f);
  const auto after_final = evaluate_popularity_badge_state(st, hud, 10.9);
  check(after_final.display_rank == 1, "rank 1 settled display");
  st.clock_s = 10.9;
  const auto plan1 = plan_popularity_bar_frame(st, hud);
  check(std::strcmp(plan1.slide, "LEVEL_UP_FINAL") == 0, "rank 1 uses LEVEL_UP_FINAL slide");
}

void test_skill_queue_combo_and_hiding() {
  using namespace shift::forzatech_render;
  SkillHudEventState st;
  ShiftDrivingHudState hud{};
  hud.skill_active = 1u;
  hud.skill_points = 100;
  hud.skill_mult = 1.0f;
  hud.skill_timer_01 = 0.9f;
  std::snprintf(hud.skill_label, sizeof(hud.skill_label), "DRIFT");
  std::snprintf(hud.skill_label_2, sizeof(hud.skill_label_2), "100");
  advance_skill_hud_state(st, hud, 1.0, 1.0f / 60.0f);

  const auto p1 = plan_driving_skill_frame(st, hud);
  check(p1.show_skill1 && std::strcmp(p1.skill1_slide, "SHOWSKILL") == 0, "fresh normal skill plays SHOWSKILL");
  check(!p1.show_skill2, "no Skill2 before second skill arrives");

  // Advance to a combo skill -> Skill2 queues DRIFT 100, Skill1 plays SHOWCOMBO.
  hud.skill_points = 1100;
  hud.skill_is_combo = 1u;
  std::snprintf(hud.skill_label, sizeof(hud.skill_label), "SIDE SWIPE");
  std::snprintf(hud.skill_label_2, sizeof(hud.skill_label_2), "1000");
  advance_skill_hud_state(st, hud, 1.5, 1.0f / 60.0f);

  const auto p2 = plan_driving_skill_frame(st, hud);
  check(p2.show_skill1 && std::strcmp(p2.skill1_slide, "SHOWCOMBO") == 0, "combo skill plays SHOWCOMBO");
  check(p2.show_skill2 && st.prev_skill_name == "DRIFT" && st.prev_skill_pts == 100,
        "Skill2 queues previous skill DRIFT 100 instead of fake BANKED");

  // Warning window (rem_s < 1.2s, timer_01 = 0.15 -> 0.675s remaining).
  hud.skill_timer_01 = 0.15f;
  advance_skill_hud_state(st, hud, 2.5, 1.0f / 60.0f);
  const auto p_warn = plan_driving_skill_frame(st, hud);
  check(std::strcmp(p_warn.skill1_slide, "WARNINGCOMBO") == 0, "low bank timer triggers WARNINGCOMBO");

  // Empty skill hides cleanly.
  ShiftDrivingHudState empty{};
  SkillHudEventState empty_st;
  const bool anim = advance_skill_hud_state(empty_st, empty, 2.0, 1.0f / 60.0f);
  const auto pe = plan_driving_skill_frame(empty_st, empty);
  const auto pp = plan_popularity_bar_frame(empty_st, empty);
  check(!anim && !pe.show_score_group && !pe.show_skill1 && !pe.show_skill2 && !pp.visible,
        "idle empty HUD hides all skill and popularity widgets");

  // Options/PopularitySkills disabled hides even active chains.
  hud.skill_hud_disabled = 1u;
  const bool dis_anim = advance_skill_hud_state(st, hud, 2.6, 1.0f / 60.0f);
  const bool dis_vis = plan_driving_skill_frame(st, hud).show_score_group || plan_popularity_bar_frame(st, hud).visible;
  check(!dis_anim && !dis_vis, "skill_hud_disabled suppresses all skill/popularity HUD");
}

void test_popularity_unlock_banner() {
  using namespace shift::forzatech_render;
  SkillHudEventState st;
  ShiftDrivingHudState hud{};
  hud.popularity_unlock_active = 1u;
  hud.popularity_unlock_show = 1u;
  std::snprintf(hud.popularity_unlock_title, sizeof(hud.popularity_unlock_title), "SHOWCASE EVENT UNLOCKED");
  std::snprintf(hud.popularity_unlock_action, sizeof(hud.popularity_unlock_action), "SHOW ME");
  advance_skill_hud_state(st, hud, 20.0, 1.0f / 60.0f);
  advance_skill_hud_state(st, hud, 20.5, 1.0f / 60.0f);
  const auto u_mid = plan_popularity_unlock_frame(st, hud);
  check(u_mid.visible && near(u_mid.alpha, 1.0f), "PopularityUnlock visible at full alpha at t=0.5s");
  advance_skill_hud_state(st, hud, 25.0, 1.0f / 60.0f);
  check(!plan_popularity_unlock_frame(st, hud).visible, "PopularityUnlock expires after 4.5s");
}

void test_car_nametags_and_lod() {
  using namespace shift::forzatech_render;
  check(format_nametag_surname_upper("Jeroen Cool") == "COOL", "surname upper for full name");
  check(format_nametag_surname_upper("BARAN") == "BARAN", "single-token leader name preserved");
  check(format_nametag_surname_upper("Peter Houston ") == "HOUSTON", "trailing space trimmed");
  check(format_nametag_surname_upper("Don Funk") != "Don Funk", "NegCtrl: nametag must be uppercase surname");
  check(format_nametag_surname_upper("McLaren MP4-12C '12") == "MCLAREN MP4-12C '12",
        "NegCtrl: model-year suffix '12 must never be chopped to standalone '12");
  check(format_nametag_surname_upper("Ferrari California '09") == "FERRARI CALIFORNIA '09",
        "NegCtrl: model-year suffix '09 must never be chopped to standalone '09");
  check(format_nametag_surname_upper("Mazda MX-5 2012") == "MAZDA MX-5 2012",
        "NegCtrl: 4-digit model year must never be chopped to standalone 2012");

  check(!compute_car_nametag_lod(3.0, false).visible, "too-close car tag hidden");
  const auto mid = compute_car_nametag_lod(30.0, false);
  check(mid.visible && near(mid.alpha, 1.0f) && mid.scale > 0.55f, "mid-range tag full alpha");
  check(!compute_car_nametag_lod(150.0, false).visible, "NegCtrl: far non-leader tag hidden");
  const auto far_lead = compute_car_nametag_lod(150.0, true);
  check(far_lead.visible && far_lead.alpha >= 0.55f, "leader star tag stays visible past 140m");
}

void test_save_load_rank_jump_ignored() {
  using namespace shift::forzatech_render;
  // Negative control: initial save-load sync jumping 250 -> 166 must NOT fire a fake rank-up disc.
  SkillHudEventState st;
  ShiftDrivingHudState hud{};
  hud.popularity_rank = 250;
  hud.popularity_progress_01 = 0.0f;
  advance_skill_hud_state(st, hud, 10.0, 1.0f / 60.0f);
  hud.popularity_rank = 166;
  hud.popularity_progress_01 = 0.5f;
  advance_skill_hud_state(st, hud, 10.016, 1.0f / 60.0f);
  const auto jump_plan = plan_popularity_bar_frame(st, hud);
  check(!jump_plan.rank_up && !jump_plan.visible,
        "NegCtrl: save-load rank jump 250->166 must NOT trigger spurious popularity disc");

  // Positive control: genuine earned single-rank improvement 166 -> 165 DOES trigger rank-up.
  hud.popularity_rank = 165;
  advance_skill_hud_state(st, hud, 10.032, 1.0f / 60.0f);
  const auto real_plan = plan_popularity_bar_frame(st, hud);
  check(real_plan.rank_up && real_plan.visible, "genuine rank-up 166->165 triggers popularity disc");
}

void test_active_feat_commit_does_not_show_popularity_disc() {
  using namespace shift::forzatech_render;
  SkillHudEventState st;
  ShiftDrivingHudState hud{};
  hud.popularity_rank = 166;
  hud.popularity_progress_01 = 0.5f;
  advance_skill_hud_state(st, hud, 10.0, 1.0f / 60.0f);

  // Positive case: active feat (BURNOUT 100) committing into running chain sets skill_banked=1
  // (CHudStatusDrivingFeat + 48) while skill_active=1; PopularityBar must stay hidden.
  hud.skill_active = 1u;
  hud.skill_points = 100;
  hud.skill_mult = 1.0f;
  hud.skill_banked = 1u;
  hud.pop_bank_seq = 0u;
  std::snprintf(hud.skill_label, sizeof(hud.skill_label), "BURNOUT");
  std::snprintf(hud.skill_label_2, sizeof(hud.skill_label_2), "100");
  advance_skill_hud_state(st, hud, 10.016, 1.0f / 60.0f);
  const auto active_plan = plan_popularity_bar_frame(st, hud);
  check(!active_plan.visible && !active_plan.disc_banked,
        "active feat commit (skill_active=1, skill_banked=1) must NOT show PopularityBar disc");

  // Negative control: chain ends and pop_bank_seq increments -> PopularityBar disc MUST appear.
  hud.skill_active = 0u;
  hud.skill_points = 0;
  hud.skill_banked_total = 100;
  hud.pop_bank_seq = 1u;
  advance_skill_hud_state(st, hud, 10.032, 1.0f / 60.0f);
  const auto banked_plan = plan_popularity_bar_frame(st, hud);
  check(banked_plan.visible && banked_plan.disc_banked,
        "NegCtrl: chain bank (skill_active=0, pop_bank_seq bumped) must show PopularityBar disc");
}

}  // namespace

int main() {
  test_thousands_and_suffix();
  test_radial_arc_math();
  test_fps_independent_timing();
  test_card_flip_and_final_rank();
  test_skill_queue_combo_and_hiding();
  test_popularity_unlock_banner();
  test_car_nametags_and_lod();
  test_save_load_rank_jump_ignored();
  test_active_feat_commit_does_not_show_popularity_disc();
  if (g_fail == 0) {
    std::printf("hud_popularity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "hud_popularity_tests: %d FAILED\n", g_fail);
  return 1;
}
