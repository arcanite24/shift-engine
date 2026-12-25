// Retail FH1 Anark UI4 (947_HUD) PopularityBar, DrivingSkill 5-timeline, and PopularityUnlock drawer.
#include "forzatech_hud_popularity.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "forzatech_hud_retail_internal.h"

namespace shift::forzatech_render {
namespace {

using namespace hud_retail_detail;

constexpr float kNotifyTagPad = 8.0f;

void raise_all(carview::SceneScreen& sc, int n) {
  if (n < 0) return;
  const fh1::UiScene* scene = sc.scene().scene();
  for (int c : sc.scene().children_of(n)) {
    auto& a = sc.bindings().anim[c];
    if (!a.opacity && (!scene || scene->nodes[size_t(c)].opacity <= 1e-4f)) a.opacity = 1.0f;
    raise_all(sc, c);
  }
}

bool play_slide(carview::SceneScreen& sc, carview::SceneTimeline& tl, int root, std::string_view slide, double ms) {
  const carview::SceneDraw& sd = sc.scene();
  tl.bind(sd.scene(), /*init_all_components=*/false);
  if (!tl.ok() || !carview::scene_timelines_enabled() || root < 0 || slide.empty()) return false;
  const int comp = tl.item_of_node(root);
  if (comp < 0 || sd.scene()->bgf.find_slide(uint32_t(comp), slide) < 0) return false;
  if (tl.slide(uint32_t(comp)) != slide) tl.go_to(uint32_t(comp), slide);
  tl.set_time(uint32_t(comp), float(ms));
  tl.apply_subtree(sc.bindings(), sd, root);
  return true;
}

void pack_row(carview::SceneScreen& sc, const std::vector<std::pair<int, std::string>>& items, float cx,
              const std::vector<float>& gaps) {
  const carview::SceneDraw& sd = sc.scene();
  float total = 0.0f;
  for (size_t i = 0u; i < items.size(); ++i) total += sd.measure(items[i].first, items[i].second);
  for (size_t i = 0u; i + 1u < items.size(); ++i) total += (i < gaps.size()) ? gaps[i] : 0.0f;
  float x = cx - 0.5f * total;
  for (size_t i = 0u; i < items.size(); ++i) {
    const int n = items[i].first;
    if (n < 0) continue;
    sc.text(n, items[i].second);
    sc.at(n).dx = left_at(sd, n, items[i].second, x);
    x += sd.measure(n, items[i].second) + (i < gaps.size() ? gaps[i] : 0.0f);
  }
}

void apply_driving_score_group(carview::SceneScreen& sc, const carview::SceneDraw& sd, int skill_root,
                               const ShiftDrivingHudState& hud, const DrivingSkillTimelinePlan& plan,
                               SkillPopularityRuntimeState& rt) {
  const int score_grp = find_child_path(sd, skill_root, "CompleteComponent/ScoreGroup");
  const int score = find_child(sd, score_grp, "anim_helper");
  if (score_grp < 0 || score < 0) return;
  if (!plan.show_score_group) {
    sc.hide(score);
    return;
  }
  const int mult = find_child(sd, score, "Multiplier");
  const int mult_h = find_child(sd, mult, "anim_helper");
  const int total_c = find_child(sd, score, "Total");
  const int total_n = find_child_path(sd, total_c, "anim_helper/TEXT_TOTAL");
  const int x_n = find_child(sd, mult_h, "TEXT_X");
  const int m_n = find_child_path(sd, mult_h, "anim_helper/TEXT_MULTIPLIER");

  const bool played = play_slide(sc, rt.score_tl, score_grp, plan.score_slide, plan.score_ms);
  bool bank_played = false;
  if (played) {
    bank_played =
        play_slide(sc, rt.total_tl, total_c, plan.total_slide, plan.total_ms) && (plan.banked && !plan.chain_live);
    play_slide(sc, rt.mult_tl, mult, plan.mult_slide, plan.mult_ms);
    if (bank_played) {
      const int total_h = find_child(sd, total_c, "anim_helper");
      if (auto it = sc.bindings().anim.find(total_h); it != sc.bindings().anim.end()) {
        it->second.dx = (kSkillCenterX - sd.at(total_h)[0]) * (1.0f - it->second.sx);
      }
    }
    raise_all(sc, score);
  } else {
    show_all(sc, score);
  }
  sc.hide(find_child(sd, mult, "Flash"));
  sc.hide(find_child(sd, total_c, "Flash"));

  const std::string total_txt = format_skill_thousands(plan.shown_points);
  if (plan.chain_live) {
    char mult_buf[16];
    std::snprintf(mult_buf, sizeof(mult_buf), "%.1f", std::max(1.0f, hud.skill_mult));
    const std::string mult_txt(mult_buf);
    pack_row(sc, {{total_n, total_txt}, {x_n, "X"}, {m_n, mult_txt}}, kSkillCenterX, {kSkillScoreGap, 0.0f});
    const float total_w = sd.measure(total_n, total_txt);
    const float x_w = sd.measure(x_n, "X");
    const float m_w = sd.measure(m_n, mult_txt);
    const float row_w = total_w + kSkillScoreGap + x_w + m_w;
    const float mult_left = kSkillCenterX - 0.5f * row_w + total_w + kSkillScoreGap - 8.0f;
    const float mult_w = std::max(28.0f, x_w + m_w + 18.0f);
    const int mult_bg = find_child(sd, mult_h, "Background");
    const int mult_smudge = find_child(sd, mult_h, "Smudge_Tape");
    const int mult_fh2_bg = find_child(sd, mult_h, "Skill_Mutliply_BG");
    for (auto [n, op] : {std::pair{mult_bg, 0.30f}, std::pair{mult_smudge, 0.50f}, std::pair{mult_fh2_bg, 0.55f}}) {
      if (n < 0) continue;
      sc.at(n).visible = true;
      sc.at(n).dx = mult_left - sd.rect(n)[0];
      sc.at(n).visible_width = mult_w;
      if (played) {
        auto& an = sc.bindings().anim[n];
        an.inactive = false;
        an.opacity = op;
      } else {
        sc.at(n).alpha = op;
      }
    }
  } else {
    sc.hide(mult);
    pack_row(sc, {{total_n, total_txt}}, kSkillCenterX, {});
  }
  if (total_n >= 0 && !bank_played) {
    sc.at(total_n).tint = (plan.lost && !plan.chain_live) ? kSkillInkLostRed : kSkillInkYellow;
  }
  if (!played && plan.draw_fallback_fade) {
    for (int n : {total_n, x_n, m_n}) {
      if (n >= 0) sc.at(n).alpha = plan.fallback_fade;
    }
  }
}

void apply_skill_rows(carview::SceneScreen& sc, const carview::SceneDraw& sd, int skill_root,
                      const ShiftDrivingHudState& hud, const DrivingSkillTimelinePlan& plan,
                      SkillPopularityRuntimeState& rt) {
  const int skill_group = find_child_path(sd, skill_root, "CompleteComponent/SkillGroup");
  if (skill_group < 0) return;
  if (!plan.show_skill1) {
    sc.hide(skill_group);
    return;
  }
  const int skill1_root = find_child(sd, skill_group, "Skill1");
  const int skill1 = find_child_path(sd, skill1_root, "anim_helper/Skill");
  const int skill2_root = find_child(sd, skill_group, "Skill2");
  if (skill1 >= 0) {
    const bool sk_played = play_slide(sc, rt.skill_tl, skill1_root, plan.skill1_slide, plan.skill1_ms);
    if (sk_played) {
      raise_all(sc, skill1);
    } else {
      show_all(sc, skill1);
    }
    sc.hide(find_child(sd, skill1_root, "Flash"));
    const int name_n = find_child(sd, skill1, "TEXT_POP_SKILLNAME");
    const int val_n = find_child(sd, skill1, "SkillValue");
    const int sk_bg = find_child(sd, skill1, "Background");
    const int sk_smudge = find_child(sd, skill1, "Smudge_Tape");
    const int sk_fh2_bg = find_child(sd, skill1, "Skill_Combo_BG");
    const int sk_icon = find_child(sd, skill1, "ComboIcon");
    const std::string sk_name(hud.skill_label);
    const std::string sk_pts = (hud.skill_label_2[0] != '\0') ? std::string(hud.skill_label_2) : std::string{};
    if (hud.skill_is_combo != 0u) {
      const float name_w = sd.measure(name_n, sk_name);
      const float val_w = sk_pts.empty() ? 0.0f : sd.measure(val_n, sk_pts);
      const float text_w = name_w + (sk_pts.empty() ? 0.0f : (kSkillLineGap + val_w));
      const float text_cx = kSkillCenterX + 0.5f * kSkillQueueIconGap;
      pack_row(sc, {{name_n, sk_name}, {val_n, sk_pts}}, text_cx, {sk_pts.empty() ? 0.0f : kSkillLineGap});
      const float text_left = text_cx - 0.5f * text_w;
      const float tape_left = text_left - 16.0f;
      const float tape_w = std::max(80.0f, text_w + 32.0f);
      for (auto [n, op] : {std::pair{sk_bg, 0.70f}, std::pair{sk_smudge, 0.50f}, std::pair{sk_fh2_bg, 0.65f}}) {
        if (n < 0) continue;
        sc.at(n).visible = true;
        sc.at(n).dx = tape_left - sd.rect(n)[0];
        sc.at(n).visible_width = tape_w;
        if (sk_played) {
          auto& an = sc.bindings().anim[n];
          an.inactive = false;
          an.opacity = op;
        } else {
          sc.at(n).alpha = op;
        }
      }
      if (sk_icon >= 0) {
        sc.at(sk_icon).visible = true;
        sc.at(sk_icon).dx = (text_left - 24.0f) - sd.at(sk_icon)[0];
        if (sk_played) {
          auto& an = sc.bindings().anim[sk_icon];
          an.inactive = false;
          an.opacity = 1.0f;
        } else {
          sc.show(sk_icon);
        }
      }
    } else {
      for (int c : {sk_bg, sk_smudge, sk_fh2_bg, sk_icon}) sc.hide(c);
      pack_row(sc, {{name_n, sk_name}, {val_n, sk_pts}}, kSkillCenterX, {sk_pts.empty() ? 0.0f : kSkillLineGap});
    }
    if (val_n >= 0) sc.at(val_n).tint = kSkillInkYellow;
  }

  const int skill2 = find_child_path(sd, skill2_root, "anim_helper/Skill");
  if (skill2 >= 0 && plan.show_skill2) {
    const bool s2_played = play_slide(sc, rt.skill2_tl, skill2_root, "SHOWNSKILL", 0.0);
    if (s2_played) {
      raise_all(sc, skill2);
    } else {
      show_all(sc, skill2, plan.skill2_alpha);
    }
    sc.hide(find_child(sd, skill2_root, "Flash"));
    for (const char* hc : {"Background", "Smudge_Tape", "ComboIcon"}) sc.hide(find_child(sd, skill2, hc));
    const int n2 = find_child(sd, skill2, "TEXT_POP_SKILLNAME");
    const int v2 = find_child(sd, skill2, "SkillValue");
    const std::string p2 = (rt.events.prev_skill_pts > 0) ? std::to_string(rt.events.prev_skill_pts) : std::string{};
    pack_row(sc, {{n2, rt.events.prev_skill_name}, {v2, p2}}, kSkillCenterX, {p2.empty() ? 0.0f : kSkillLineGap});
    if (n2 >= 0) sc.at(n2).alpha = plan.skill2_alpha;
    if (v2 >= 0) {
      sc.at(v2).tint = kSkillInkYellow;
      sc.at(v2).alpha = plan.skill2_alpha;
    }
  } else if (skill2_root >= 0) {
    sc.hide(skill2_root);
  }
}

void draw_popularity_disc(carview::SceneScreen& sc, const carview::SceneDraw& sd, carview::ui::List& l,
                          const PopularityBarPlan& plan, SkillPopularityRuntimeState& rt, float fw, float fh,
                          float sc_val) {
  if (!plan.visible) return;
  const int pop = sc.node("PopularityBar");
  if (pop < 0) return;

  const int value_scale = find_child(sd, pop, "ValueScale");
  const int value_type = find_child(sd, value_scale, "ValueType");
  const int level = find_child(sd, value_type, "TEXT_LEVEL");
  const int suffix = find_child(sd, value_type, "TEXT_LEVEL_SUFFIX");
  const int rank = plan.display_rank;
  const std::string rank_str = std::to_string(rank);
  const std::string suf_str(popularity_rank_suffix(rank));
  sc.text(level, rank_str);
  sc.text(suffix, suf_str);
  const float num_w = (level >= 0) ? sd.measure(level, rank_str) : 0.0f;
  const float suf_w = (suffix >= 0) ? sd.measure(suffix, suf_str) : 0.0f;
  const float total_w = num_w + ((num_w > 0.0f && suf_w > 0.0f) ? kPopDiscSuffixGap : 0.0f) + suf_w;
  const float fit_s = compute_popularity_text_fit_scale(total_w, kPopDiscTextMaxWidth);
  const float center_x = (value_type >= 0) ? sd.at(value_type)[0] : sd.at(pop)[0];
  const float start_x = center_x - 0.5f * total_w;
  if (level >= 0) {
    sc.at(level).tint = kPopDiscInkDark;
    sc.at(level).dx = left_at(sd, level, rank_str, start_x);
    sc.at(level).dy = plan.badge.text_offset_y;
    sc.at(level).alpha = plan.badge.text_alpha;
  }
  if (suffix >= 0) {
    sc.at(suffix).tint = kPopDiscInkDark;
    sc.at(suffix).dx = left_at(sd, suffix, suf_str, start_x + num_w + kPopDiscSuffixGap);
    sc.at(suffix).dy = plan.badge.text_offset_y;
    sc.at(suffix).alpha = plan.badge.text_alpha;
  }
  if (value_type >= 0) sc.at(value_type).scale = fit_s;
  if (value_scale >= 0) sc.at(value_scale).scale = plan.badge.disc_scale;
  // Hide multiplayer Stars offline.
  sc.hide(find_child(sd, value_scale, "Stars"));

  // Keep Bar/BarShader groove visible; hide quarter-fill sprites (replaced by radial l.arc below).
  const int pop_bar = find_child(sd, pop, "Bar");
  for (const char* part : {"BarBL", "BarTL", "BarTR", "Highlight", "Shadow"}) {
    sc.hide(find_child(sd, pop_bar, part));
  }
  const int bg_group = find_child(sd, pop, "Backgrounds");
  const int bg_1st = find_child(sd, bg_group, "Background1stPlace");
  const int bg_def = find_child(sd, bg_group, "BackgroundDefault");
  sc.hide((rank == 1) ? bg_def : bg_1st);

  float arc_alpha = plan.fade_alpha;
  const bool pop_played = play_slide(sc, rt.pop_tl, pop, plan.slide, plan.slide_ms);
  if (pop_played) {
    if (auto it = sc.bindings().anim.find(bg_group); it != sc.bindings().anim.end() && it->second.opacity) {
      arc_alpha = *it->second.opacity;
    }
    raise_all(sc, pop);
    if (rank == 1 && bg_1st >= 0) sc.bindings().anim[bg_1st].opacity = 1.0f;
    if (!plan.leveling) {
      for (int c : {find_child(sd, pop, "CircleFlash"), find_child(sd, pop, "Flash_SmokeRing")}) {
        if (c >= 0) sc.at(c).alpha = plan.badge.ring_flash_alpha;
      }
      sc.hide(find_child(sd, pop, "Flash_SmokeRing2"));
    }
  } else {
    sc.bindings().opacity = plan.fade_alpha;
    if (pop_bar >= 0) sc.bindings().anim[pop_bar].opacity = 1.0f;
    if (rank == 1 && bg_1st >= 0) sc.bindings().anim[bg_1st].opacity = 1.0f;
    for (int c : {find_child(sd, pop, "CircleFlash"), find_child(sd, pop, "Flash_SmokeRing")}) {
      if (c >= 0) sc.at(c).alpha = plan.badge.ring_flash_alpha;
    }
    sc.hide(find_child(sd, pop, "Flash_SmokeRing2"));
  }
  if (value_type >= 0) sc.bindings().anim[value_type].sy = plan.badge.text_scale_y;
  bool vs_inactive = false;
  if (value_scale >= 0) {
    if (auto it = sc.bindings().anim.find(value_scale); it != sc.bindings().anim.end()) {
      vs_inactive = it->second.inactive;
    }
  }
  const float eff_text_alpha = std::clamp(plan.badge.text_alpha * arc_alpha, 0.0f, 1.0f);
  const carview::SceneFrame frame = make_hud_frame(HudAnchor::kTop, fw, fh, sc_val);
  // Draw order: (1) disc background + BarShader groove + flashes, (2) radial arc fill,
  // (3) ValueScale rank number + suffix on top so the arc never clips across the text.
  const int circle_flash = find_child(sd, pop, "CircleFlash");
  const int smoke_ring = find_child(sd, pop, "Flash_SmokeRing");
  const int smoke_ring2 = find_child(sd, pop, "Flash_SmokeRing2");
  sc.hide(value_scale);
  sc.draw(l, frame, pop);

  if (arc_alpha > 1e-3f) {
    const auto c = sd.at(pop);
    const PopularityArcSpan arc = compute_popularity_arc(plan.badge.radial_progress, frame.s);
    l.arc(frame.x(c[0]), frame.y(c[1]), arc.radius, arc.width, arc.start_rad, arc.end_rad,
          carview::ui::fade(kSkillInkYellow, arc_alpha), true);
  }

  if (value_scale >= 0 && should_draw_popularity_rank_overlay(arc_alpha, vs_inactive, eff_text_alpha)) {
    if (level >= 0) sc.at(level).alpha = eff_text_alpha;
    if (suffix >= 0) sc.at(suffix).alpha = eff_text_alpha;
    sc.at(value_scale).visible = true;
    sc.at(value_scale).alpha.reset();
    sc.hide(bg_group);
    sc.hide(pop_bar);
    sc.hide(circle_flash);
    sc.hide(smoke_ring);
    sc.hide(smoke_ring2);
    sc.draw(l, frame, pop);
  }
  sc.bindings().opacity = 1.0f;
}

void draw_popularity_unlock_banner(carview::SceneScreen& sc, const carview::SceneDraw& sd, carview::ui::List& l,
                                   const ShiftDrivingHudState& hud, const PopularityUnlockPlan& plan,
                                   SkillPopularityRuntimeState& rt, float fw, float fh, float sc_val) {
  if (!plan.visible) return;
  const int root = sc.node("PopularityUnlock");
  const int main = find_child(sd, root, "MainMessage");
  const int show = find_child(sd, root, "ShowMe");
  if (root < 0 || main < 0) return;
  sc.bindings().fit_text = false;
  const bool hiding = (plan.life_s - plan.age_s) <= 0.5;
  const char* want = hiding ? "HIDE" : "SHOW";
  const double ms = hiding ? std::max(0.0, (0.5 - (plan.life_s - plan.age_s)) * 1000.0) : (plan.age_s * 1000.0);
  if (!play_slide(sc, rt.pop_unlock_tl, root, want, ms)) {
    sc.bindings().opacity = plan.alpha;
  }
  const int title = find_child(sd, main, "TEXT_TITLE");
  const std::string title_txt(hud.popularity_unlock_title);
  sc.text(title, title_txt);
  if (const int tape = find_child(sd, main, "Crisp_Tape"); tape >= 0 && title >= 0) {
    const float tw = sd.measure(title, title_txt) + 4.0f * kNotifyTagPad;
    sc.at(tape).dx = sd.at(title)[0] - 0.5f * tw - sd.rect(tape)[0];
    sc.at(tape).visible_width = tw;
  }
  if (show >= 0 && hud.popularity_unlock_show != 0u && hud.popularity_unlock_action[0] != '\0') {
    show_all(sc, show);
    const int t = find_child(sd, show, "TEXT_SHOW");
    const std::string act(hud.popularity_unlock_action);
    sc.text(t, act);
    if (const int bar = find_child(sd, show, "Bar"); bar >= 0 && t >= 0) {
      const float left = sd.rect(find_child_path(sd, show, "Icon/States/Icon"))[0] - kNotifyTagPad;
      sc.at(bar).dx = left - sd.rect(bar)[0];
      sc.at(bar).visible_width = sd.at(t)[0] + sd.measure(t, act) + kNotifyTagPad - left;
    }
    sc.hide(find_child_path(sd, show, "Icon/Rectangle"));
  } else {
    sc.hide(show);
  }
  sc.draw(l, make_hud_frame(HudAnchor::kTop, fw, fh, sc_val), root);
  sc.bindings().opacity = 1.0f;
}

}  // namespace

bool tick_skill_popularity_state(SkillPopularityRuntimeState& rt, const ShiftDrivingHudState& hud, double real_time_s,
                                 float dt_sec) {
  rt.last_animating = advance_skill_hud_state(rt.events, hud, real_time_s, dt_sec);
  return rt.last_animating;
}

void draw_popularity_and_skills(carview::SceneScreen& sc, carview::ui::List& l, const ShiftDrivingHudState& hud,
                                SkillPopularityRuntimeState& rt, float fw, float fh, float sc_val) {
  if (hud.skill_hud_disabled != 0u) return;
  const carview::SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;

  const DrivingSkillTimelinePlan sk_plan = plan_driving_skill_frame(rt.events, hud);
  if (sk_plan.show_score_group || sk_plan.show_skill1 || sk_plan.show_skill2) {
    if (const int root = sc.node("DrivingSkill"); root >= 0) {
      sc.show(root, 1.0f);
      apply_driving_score_group(sc, sd, root, hud, sk_plan, rt);
      apply_skill_rows(sc, sd, root, hud, sk_plan, rt);
      sc.draw(l, make_hud_frame(HudAnchor::kTop, fw, fh, sc_val), root);
    }
  }

  const PopularityBarPlan pop_plan = plan_popularity_bar_frame(rt.events, hud);
  draw_popularity_disc(sc, sd, l, pop_plan, rt, fw, fh, sc_val);

  const PopularityUnlockPlan ulk_plan = plan_popularity_unlock_frame(rt.events, hud);
  draw_popularity_unlock_banner(sc, sd, l, hud, ulk_plan, rt, fw, fh, sc_val);
}

}  // namespace shift::forzatech_render
