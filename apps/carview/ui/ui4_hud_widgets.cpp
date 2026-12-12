#include "ui/ui4_hud_widgets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>

#include "hud_scene.h"
#include "scene_timeline.h"
#include "shift/catalog/string_table_resolver.h"
#include "shift/core/string_utils.h"
#include "ui/driving_hud_widgets.h"
#include "ui4_chrome.h"

namespace carview::ui4hud {
namespace {

constexpr const char* kHudSceneName = "947_HUD";
constexpr const char* kEncounterIntroScene = "H_RACE_ENCOUNTER";
constexpr const char* kEncounterPostScene = "H_POST_RACE_ENCOUNTER";
constexpr const char* kInstallUpgradesSceneI = "554_I_INSTALL_UPGRADES";
constexpr const char* kInstallUpgradesScene = "554_D_INSTALL_UPGRADES";

constexpr float kSpeedCamPhase1DurationS = 1.5f, kSpeedCamUnitGap = 10.0f, kCreditIconGap = 8.0f;
constexpr float kNotifyCentreX = 640.0f, kNotifyPadL = 16.0f, kNotifyPadR = 22.0f;
constexpr float kNotifyIconW = 42.0f, kNotifyGap = 12.0f, kPromptTapePad = 24.0f;

std::string loc_upper(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id,
                      std::string_view fallback) {
  if (loc)
    if (auto res = loc->resolve_in_table(table, id); res && !res->empty()) return shift::core::upper_ascii(*res);
  return shift::core::upper_ascii(fallback);
}

std::string format_credits_comma(int64_t cr) {
  const bool neg = cr < 0;
  const std::string digits = std::to_string(neg ? -cr : cr);
  std::string out = neg ? "-" : "";
  for (size_t i = 0; i < digits.size(); ++i) {
    if (i > 0u && ((digits.size() - i) % 3u) == 0u) out.push_back(',');
    out.push_back(digits[i]);
  }
  return out + " CR";
}

double parse_stat_num(std::string_view s) {
  std::string b;
  for (char c : s) {
    if ((c >= '0' && c <= '9') || c == '.' || (c == '-' && b.empty()))
      b.push_back(c);
    else if (c != ',' && !b.empty())
      break;
  }
  return b.empty() ? 0.0 : std::strtod(b.c_str(), nullptr);
}

float left_align_dx(const SceneDraw& sd, int node, std::string_view text, float target_left) {
  if (node < 0) return 0.0f;
  const float w = sd.measure(node, text);
  const float ax = sd.at(node)[0];
  const auto align = sd.style(node, {}, 0).align;
  if (align == ui::Align::kCenter) return (target_left + 0.5f * w) - ax;
  if (align == ui::Align::kRight) return (target_left + w) - ax;
  return target_left - ax;
}

std::string_view pick_component_slide(SceneScreen& sc, std::string_view slot_key, int comp_node,
                                      std::initializer_list<std::string_view> candidates) {
  const fh1::UiScene* raw = sc.scene().scene();
  if (!raw || !raw->has_bgf || !raw->bgf.has_timeline || comp_node < 0) return {};
  SceneTimeline& tl = ui4_timeline_cache().acquire(slot_key, raw, /*init_all_components=*/false);
  if (!tl.ok()) return {};
  const int item = tl.item_of_node(comp_node);
  if (item < 0) return {};
  for (std::string_view cand : candidates) {
    if (!cand.empty() && raw->bgf.find_slide(uint32_t(item), cand) >= 0) return cand;
  }
  return {};
}

void show_and_set_text(SceneScreen& sc, int node, std::string_view text, uint32_t tint = 0u) {
  if (node < 0) return;
  sc.show(node, 1.0f);
  if (tint != 0u) sc.at(node).tint = tint;
  sc.text(node, std::string(text));
}

void center_text_at_y(SceneScreen& sc, const SceneDraw& sd, int node, std::string_view text, float cx, float y) {
  if (node < 0) return;
  sc.text(node, std::string(text));
  sc.at(node).dx = left_align_dx(sd, node, text, cx - 0.5f * sd.measure(node, text));
  sc.at(node).dy = y - sd.at(node)[1];
}

void settle_node_slide(SceneScreen& sc, std::string_view slot_key, int comp_node, std::string_view slide,
                       float advance_s, int apply_root) {
  const fh1::UiScene* raw = sc.scene().scene();
  if (!raw || !raw->has_bgf || !raw->bgf.has_timeline || comp_node < 0) return;
  SceneTimeline& tl = ui4_timeline_cache().acquire(slot_key, raw, /*init_all_components=*/false);
  if (!tl.ok()) return;
  const int item = tl.item_of_node(comp_node);
  if (item < 0) return;
  const uint32_t comp = uint32_t(item);
  if (!slide.empty() && raw->bgf.find_slide(comp, slide) >= 0 && tl.slide(comp) != slide) (void)tl.go_to(comp, slide);
  if (advance_s > 0.0f) tl.advance(advance_s);
  tl.apply_subtree(sc.bindings(), sc.scene(), apply_root >= 0 ? apply_root : comp_node);
}

void fit_prompt_tape(SceneScreen& sc, const SceneDraw& sd, int tape, int txt_node, std::string_view label) {
  if (tape < 0 || txt_node < 0) return;
  sc.show(tape, 1.0f);
  const float right = sd.at(txt_node)[0] + sd.measure(txt_node, label) + kPromptTapePad;
  for (int c : sd.children_of(tape)) {
    const auto r = sd.rect(c);
    if (sd.object_name(c) != "Dirt_Tile") {
      sc.show(c, 1.0f);
      sc.at(c).visible_width = std::max(0.0f, right - r[0]);
      continue;
    }
    const float want = std::max(0.0f, right - r[0]), orig = std::max(1.0f, r[2] - r[0]);
    if (want <= 1.0f) {
      sc.hide(c);
    } else {
      sc.show(c, 1.0f);
      if (want < orig) sc.at(c).stretch_x = want / orig, sc.at(c).dx = 0.5f * (r[0] + right) - 0.5f * (r[0] + r[2]);
    }
  }
}

void bind_speed_camera_phase2(SceneScreen& sc, const SceneDraw& sd, int group, float center_x, float speed_y,
                              const HudActivityWidgetsState& st) {
  const int title = ui4kit::find_child(sd, group, "Title");
  const int title_txt = ui4kit::find_child(sd, title, "Text");
  const float raw_title_y = (title_txt >= 0) ? sd.at(title_txt)[1] : (speed_y - 34.0f);
  const float top_line_y = (std::fabs(raw_title_y - speed_y) < 18.0f) ? (speed_y - 34.0f) : raw_title_y;
  const int pb_group = ui4kit::find_child(sd, group, "SpeedPB");
  const int pb_icon = ui4kit::find_child(sd, group, "PBIcon");
  const int offline_cr = ui4kit::find_child(sd, group, "OfflineCredits");

  if (!st.speed_camera_new_pb && st.speed_camera_best_kmh > 0.5) {
    sc.hide(title), sc.hide(pb_icon);
    if (pb_group >= 0) {
      char pb_buf[48];
      std::snprintf(pb_buf, sizeof(pb_buf), "PB: %.2f",
                    st.metric_units ? st.speed_camera_best_kmh : (st.speed_camera_best_kmh * 0.62137119));
      ui4kit::show_subtree_raised(sc, pb_group, 1.0f);
      sc.hide(ui4kit::find_child(sd, pb_group, "Bar"));
      center_text_at_y(sc, sd, ui4kit::find_child(sd, pb_group, "Text"), pb_buf, center_x, top_line_y);
    }
  } else if (st.speed_camera_new_pb) {
    sc.hide(title), sc.hide(pb_group);
    if (pb_icon >= 0) {
      ui4kit::show_subtree_raised(sc, pb_icon, 1.0f);
      sc.hide(ui4kit::find_child(sd, pb_icon, "Rectangle")), sc.hide(ui4kit::find_child(sd, pb_icon, "Tape"));
      center_text_at_y(sc, sd, ui4kit::find_child(sd, pb_icon, "NEW_PB"),
                       loc_upper(st.loc, "Activities", "IDS_NewPB", "NEW PB!"), center_x, top_line_y);
    }
  } else {
    sc.hide(pb_group), sc.hide(pb_icon);
  }

  if (offline_cr < 0) return;
  if (st.speed_camera_reward_cr <= 0) {
    sc.hide(offline_cr);
    return;
  }
  ui4kit::show_subtree_raised(sc, offline_cr, 1.0f);
  const int cr_grp = ui4kit::find_child(sd, offline_cr, "Credits"), cr_parent = (cr_grp >= 0) ? cr_grp : offline_cr;
  const int cr_txt = ui4kit::find_child(sd, cr_parent, "CreditsText");
  const int cr_icon = ui4kit::find_child(sd, cr_parent, "CreditIcon_38px");
  const std::string reward_s = "+ " + std::to_string(st.speed_camera_reward_cr);
  if (cr_txt >= 0) sc.text(cr_txt, reward_s);
  if (cr_txt >= 0 && cr_icon >= 0) {
    const float tw = sd.measure(cr_txt, reward_s);
    const auto ir = sd.rect(cr_icon);
    const float iw = std::clamp(ir[2] - ir[0], 14.0f, 38.0f);
    const float left = center_x - 0.5f * (tw + kCreditIconGap + iw);
    const float raw_cy = sd.at(cr_txt)[1];
    const float cr_dy = (std::fabs(raw_cy - speed_y) < 20.0f) ? ((speed_y + 44.0f) - raw_cy) : 0.0f;
    sc.at(cr_txt).dx = left_align_dx(sd, cr_txt, reward_s, left), sc.at(cr_txt).dy = cr_dy;
    sc.at(cr_icon).dx = (left + tw + kCreditIconGap) - ir[0], sc.at(cr_icon).dy = cr_dy;
  }
}

bool draw_speed_camera_widget(const HudActivityWidgetsState& st, float fw, float fh, float sc_val, ui::List& out_ui) {
  if (!st.speed_camera_active || st.speed_camera_alpha <= 0.01f) return false;
  SceneScreen sc(kHudSceneName);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const int group = sc.node("SpeedGroup");
  const fh1::UiScene* raw_sc = sd.scene();
  const int root = (group >= 0 && raw_sc && size_t(group) < raw_sc->nodes.size()) ? raw_sc->nodes[size_t(group)].parent
                                                                                  : sc.node("SpeedCamera");
  if (root < 0 || group < 0) return false;

  sc.bindings().fit_text = false;
  sc.bindings().opacity = std::clamp(st.speed_camera_alpha, 0.0f, 1.0f);
  const bool in_phase2 = !st.speed_camera_live_zone && (st.speed_camera_elapsed_s >= kSpeedCamPhase1DurationS);

  sc.show(root, 1.0f);
  sc.show(group, 1.0f);
  const float raw_gx = sd.at(group)[0];
  const float center_x = (raw_gx > 120.0f && raw_gx < 1160.0f) ? raw_gx : 640.0f;

  const double disp_speed = st.metric_units ? st.speed_camera_kmh : (st.speed_camera_kmh * 0.62137119);
  char spd_buf[32];
  std::snprintf(spd_buf, sizeof(spd_buf), "%.2f", disp_speed);
  const std::string unit_s = st.metric_units ? loc_upper(st.loc, "Activities", "IDS_KmPerHour", "KM/H")
                                             : loc_upper(st.loc, "Activities", "IDS_Mph", "MPH");
  const std::string kind_title = st.speed_camera_is_zone
                                     ? loc_upper(st.loc, "Activities", "IDS_SpeedZone", "SPEED ZONE")
                                     : loc_upper(st.loc, "Activities", "IDS_Description_SpeedCamera", "SPEED TRAP");

  float speed_y = 602.0f;
  if (const int speed = ui4kit::find_child(sd, group, "Speed"); speed >= 0) {
    ui4kit::show_subtree_raised(sc, speed, 1.0f);
    sc.hide(ui4kit::find_child(sd, speed, "Tape"));
    const int num = ui4kit::find_child(sd, speed, "speed");
    const int unit = ui4kit::find_child(sd, speed, "mph");
    sc.text(num, spd_buf);
    sc.text(unit, unit_s);
    if (num >= 0) speed_y = sd.at(num)[1];
    if (num >= 0 && unit >= 0) {
      const float nw = sd.measure(num, spd_buf);
      const float uw = sd.measure(unit, unit_s);
      const float left = center_x - 0.5f * (nw + kSpeedCamUnitGap + uw);
      sc.at(num).dx = left_align_dx(sd, num, spd_buf, left);
      sc.at(unit).dx = left_align_dx(sd, unit, unit_s, left + nw + kSpeedCamUnitGap);
    }
  }

  if (const int title = ui4kit::find_child(sd, group, "Title"); !in_phase2 && title >= 0) {
    ui4kit::show_subtree_raised(sc, title, 1.0f);
    sc.hide(ui4kit::find_child(sd, title, "Bar"));
    if (const int tt = ui4kit::find_child(sd, title, "Text"); tt >= 0) {
      const float ty = (std::fabs(sd.at(tt)[1] - speed_y) < 18.0f) ? (speed_y - 34.0f) : sd.at(tt)[1];
      center_text_at_y(sc, sd, tt, kind_title, center_x, ty);
    }
  }
  if (!in_phase2)
    for (const char* h : {"SpeedPB", "PBIcon", "OfflineCredits"}) sc.hide(ui4kit::find_child(sd, group, h));
  else
    bind_speed_camera_phase2(sc, sd, group, center_x, speed_y, st);
  sc.hide(ui4kit::find_child(sd, group, "Flash"));
  for (const char* h : {"CompLines", "Summary", "LeaderboardText"}) sc.hide(ui4kit::find_child(sd, root, h));
  return sc.draw(out_ui, hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root) > 0;
}

bool draw_combined_notification_widget(const HudActivityWidgetsState& st, float fw, float fh, float sc_val,
                                       ui::List& out_ui) {
  if (!st.notify_active || st.notify_title.empty() || st.notify_alpha <= 0.01f) return false;
  SceneScreen sc(kHudSceneName);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const int root = sc.node("CombinedNotification");
  const int state_node = ui4kit::find_child(sd, root, "State");
  const int dt = ui4kit::find_child(sd, state_node, "DoubleTape");
  if (root < 0 || dt < 0) return false;

  sc.bindings().fit_text = false;
  sc.bindings().opacity = std::clamp(st.notify_alpha, 0.0f, 1.0f);

  const int anim_target = (state_node >= 0) ? state_node : root;
  const std::string_view slide =
      st.notify_is_barn
          ? pick_component_slide(sc, "hud:947:CombinedNotification", anim_target, {"BARNFIND", "SHOW", "DEFAULT"})
          : pick_component_slide(sc, "hud:947:CombinedNotification", anim_target,
                                 {"CRASHBOARD", "SMASHBOARD", "SHOW", "DEFAULT"});
  if (!slide.empty())
    (void)ui4_timeline_cache().drive_node_slide(sc, "hud:947:CombinedNotification", anim_target, slide, st.dt_sec,
                                                root);
  (void)ui4_timeline_cache().fire_event(sc, "hud:947:CombinedNotification",
                                        st.notify_is_barn ? "SET_MODE_BARN_FIND" : "SET_MODE_SMASHBOARDS", 0.0f, root,
                                        false, root);
  sc.show(root, 1.0f);
  if (state_node >= 0) sc.show(state_node, 1.0f);
  sc.show(dt, 1.0f);
  for (const char* h : {"RankIcon", "Credits", "TEXT3"}) sc.hide(ui4kit::find_child(sd, dt, h));

  const int t2 = ui4kit::find_child(sd, dt, "TEXT2"), t1 = ui4kit::find_child(sd, dt, "TEXT1");
  const bool one_line = st.notify_detail.empty();
  const float tw = std::max(t2 >= 0 ? sd.measure(t2, st.notify_title) : 0.0f,
                            (one_line || t1 < 0) ? 0.0f : sd.measure(t1, st.notify_detail));
  const float total = std::clamp(kNotifyPadL + kNotifyIconW + kNotifyGap + tw + kNotifyPadR, 280.0f, 680.0f);
  const float left = kNotifyCentreX - 0.5f * total, text_x = left + kNotifyPadL + kNotifyIconW + kNotifyGap;
  if (t2 >= 0) {
    show_and_set_text(sc, t2, st.notify_title);
    sc.at(t2).dx = left_align_dx(sd, t2, st.notify_title, text_x);
    if (one_line && t1 >= 0) sc.at(t2).dy = 0.5f * (sd.at(t1)[1] - sd.at(t2)[1]);
  }
  if (t1 >= 0) {
    if (one_line)
      sc.hide(t1);
    else
      show_and_set_text(sc, t1, st.notify_detail), sc.at(t1).dx = left_align_dx(sd, t1, st.notify_detail, text_x);
  }
  for (const char* bg_name : {"Panel", "Panel2", "Speed_cam_bg"}) {
    if (const int bg = ui4kit::find_child(sd, dt, bg_name); bg >= 0) {
      sc.show(bg, bg_name[0] == 'S' ? 0.88f : 1.0f);
      sc.at(bg).dx = left - sd.rect(bg)[0];
      sc.at(bg).visible_width = total;
    }
  }
  if (const int icons = ui4kit::find_child(sd, dt, "Icons"); icons >= 0) {
    const std::string_view want_icon = st.notify_is_barn ? "Icon_Barnfind" : "Icon_CrashBoard";
    const float icon_cx = left + kNotifyPadL + 0.5f * kNotifyIconW;
    int picked = ui4kit::find_child(sd, icons, want_icon);
    if (picked < 0) picked = ui4kit::find_child(sd, icons, "MiscIcon");
    for (int c : sd.children_of(icons)) {
      if (c == picked)
        ui4kit::show_subtree_raised(sc, c, 1.0f), sc.at(c).dx = icon_cx - sd.at(c)[0];
      else
        sc.hide(c);
    }
  }
  return sc.draw(out_ui, hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root) > 0;
}

bool draw_encounter_intro(const HudActivityWidgetsState& st, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc(kEncounterIntroScene);
  if (!sc.ok()) return false;
  sc.bindings().fit_text = false;
  (void)ui4_timeline_cache().drive_slide(sc, "hud:H_RACE_ENCOUNTER", "ANIM_IN", st.dt_sec);

  if (const int g = sc.node("Name"); g >= 0) {
    ui4kit::show_subtree_raised(sc, g, 1.0f);
    sc.text(sc.node("TEXT_NAME"), st.encounter_rival_name);
  }
  if (const int g = sc.node("Manufacturer"); g >= 0 && !st.encounter_rival_make.empty()) {
    ui4kit::show_subtree_raised(sc, g, 1.0f);
    sc.text(sc.node("TEXT_CARMAKE"), shift::core::upper_ascii(st.encounter_rival_make));
  }
  if (!st.encounter_rival_car.empty()) show_and_set_text(sc, sc.node("TEXT_CAR_NAME"), st.encounter_rival_car);
  show_and_set_text(sc, sc.node("TEXT_PI"), std::to_string(st.encounter_rival_pi));
  if (const int cr = sc.node("TEXT_CREDITS"); cr >= 0) {
    if (const int cg = sc.node("Credits"); cg >= 0) ui4kit::show_subtree_raised(sc, cg, 1.0f);
    sc.text(cr, format_credits_comma(st.encounter_stake_cr));
  }
  return sc.draw(out_ui, SceneScreen::frame(fw, fh)) > 0;
}

bool draw_encounter_widget(const HudActivityWidgetsState& st, float fw, float fh, float sc_val, ui::List& out_ui) {
  if (st.encounter_finished) {
    SceneScreen sc(kEncounterPostScene);
    if (!sc.ok()) return false;
    sc.bindings().fit_text = false;
    const std::string_view slide =
        st.encounter_player_won ? "SHOW_POSITION_TAPE_FIRST" : "SHOW_POSITION_TAPE_NON_FIRST";
    (void)ui4_timeline_cache().drive_slide(sc, "hud:H_POST_RACE_ENCOUNTER", slide, st.dt_sec);
    sc.text(sc.node("TEXT_TITLE"), "HEAD-TO-HEAD");
    sc.text(sc.node("TEXT_POSITION"), st.encounter_player_won ? "1ST" : "2ND");
    sc.text(sc.node("TEXT_STATUS"), st.encounter_player_won ? ("+" + format_credits_comma(st.encounter_stake_cr))
                                                            : ("VS " + st.encounter_rival_name));
    char tbuf[32];
    std::snprintf(tbuf, sizeof(tbuf), "%.2fS", std::max(0.0, st.encounter_elapsed_s));
    sc.text(sc.node("TEXT_TIME"), tbuf);
    sc.hide(sc.node("ButtonBar"));
    return sc.draw(out_ui, SceneScreen::frame(fw, fh)) > 0;
  }

  if (!st.encounter_active) return false;
  bool drew = (st.encounter_elapsed_s < 3.6) && draw_encounter_intro(st, fw, fh, out_ui);
  SceneScreen sc(kHudSceneName);
  if (!sc.ok()) return drew;
  const int root = sc.node("RaceEncounter");
  if (root < 0) return drew;
  sc.bindings().fit_text = false;
  const std::string_view slide =
      pick_component_slide(sc, "hud:947:RaceEncounter", root,
                           {"SHOW_ENCOUNTER_INITIATED", "SHOW_ENCOUNTER_INITIATED_COMPLETE", "SHOW", "DEFAULT"});
  if (!slide.empty())
    (void)ui4_timeline_cache().drive_node_slide(sc, "hud:947:RaceEncounter", root, slide, st.dt_sec, root);
  else
    ui4kit::show_subtree_raised(sc, root, 1.0f);
  const SceneDraw& sd = sc.scene();
  char dist_buf[64];
  const double dval = std::max(0.0, st.encounter_dist_remaining_m) * (st.metric_units ? 1.0 : 1.09361);
  std::snprintf(dist_buf, sizeof(dist_buf), "%.0f %s  |  %s", dval, st.metric_units ? "M" : "YD",
                st.encounter_leading ? "1ST" : "2ND");
  if (const int tn = ui4kit::find_first_text(sd, root); tn >= 0)
    sc.text(tn, "H2H VS " + shift::core::upper_ascii(st.encounter_rival_name) + "  " + dist_buf);
  return (sc.draw(out_ui, hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root) > 0) || drew;
}

void bind_class_badge(SceneScreen& sc, const SceneDraw& sd, int class_sm_node, int pi, std::string_view class_tex) {
  if (class_sm_node < 0) return;
  sc.show(class_sm_node, 1.0f);
  if (const int grp = ui4kit::find_child(sd, class_sm_node, "Group"); grp >= 0) sc.show(grp, 1.0f);
  if (const int pi_n = sd.find("TEXT_PI", class_sm_node); pi_n >= 0) {
    sc.show(pi_n, 1.0f);
    sc.text(pi_n, std::to_string(pi));
  }
  int cl_n = sd.find("CLASS_A", class_sm_node);
  if (cl_n < 0) cl_n = sd.find("CLASS", class_sm_node);
  if (cl_n >= 0) {
    sc.show(cl_n, 1.0f);
    if (!class_tex.empty()) sc.at(cl_n).texture = std::string(class_tex);
  }
}

}  // namespace

void fit_title_tape(SceneScreen& sc, int title_tape_node, std::string_view text, float extra_pad) {
  if (!sc.ok() || title_tape_node < 0 || text.empty()) return;
  const SceneDraw& sd = sc.scene();
  const int grp =
      (sd.object_name(title_tape_node) == "Group") ? title_tape_node : ui4kit::find_child(sd, title_tape_node, "Group");
  const int container = (grp >= 0) ? grp : title_tape_node;
  int text_node = ui4kit::find_child(sd, container, "TitleTapeText");
  if (text_node < 0) text_node = sd.find("TitleTapeText", container);
  if (text_node < 0) return;

  const float eff_x = sd.at(text_node)[0] + sc.at(text_node).dx;
  const float want_right = eff_x + sd.measure(text_node, text) + extra_pad;
  for (const char* strip_name : {"Crisp_Tape", "Smudge_Tape", "ScreenTitleBg"}) {
    int strip = ui4kit::find_child(sd, container, strip_name);
    if (strip < 0) strip = sd.find(strip_name, container);
    if (strip < 0) continue;
    const auto rr = sd.rect(strip);
    if (const float full_w = rr[2] - rr[0]; full_w > 1.0f)
      sc.at(strip).visible_width = std::clamp(want_right - rr[0], 120.0f, full_w);
  }
  sc.hide(ui4kit::find_child(sd, container, "Clipon"));
}

bool render_hud_activation_prompt(ui::List& out_ui, const HudActivationPromptSpec& spec, float fw, float fh,
                                  float sc_val) {
  SceneScreen sc(kHudSceneName);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const int prompt = sc.node("ActivationPrompt");
  const int all = ui4kit::find_child(sd, prompt, "All");
  const int name_group = ui4kit::find_child(sd, all, "Event_Name");
  const int cta = ui4kit::find_child(sd, all, "Call_to_Action");
  const int title = ui4kit::find_child(sd, all, "Title");
  if (prompt < 0 || all < 0 || name_group < 0 || cta < 0) return false;

  sc.bindings().fit_text = false;
  sc.show(prompt, 1.0f);
  sc.show(all, 1.0f);

  // Selective Title traversal (never blanket show_subtree_raised on ActivationPrompt).
  if (title >= 0) {
    if (!spec.sponsor.empty()) {
      const std::string sp = shift::core::upper_ascii(spec.sponsor);
      sc.show(title, 1.0f);
      const int title_text = ui4kit::find_child(sd, title, "Text");
      show_and_set_text(sc, title_text, sp, ui::rgba(250, 236, 46, 255));
      fit_prompt_tape(sc, sd, ui4kit::find_child(sd, title, "Tape"), title_text, sp);
    } else {
      sc.hide(title);
    }
  }

  // Selective Event_Name traversal.
  sc.show(name_group, 1.0f);
  const std::string ev_name = shift::core::upper_ascii(spec.event_name);
  const int name_text = ui4kit::find_child(sd, name_group, "Text");
  show_and_set_text(sc, name_text, ev_name, ui::rgba(252, 253, 255, 255));
  if (const int icon_group = ui4kit::find_child(sd, all, "Icon"); icon_group >= 0) {
    sc.show(icon_group, 1.0f);
    const int icon = ui4kit::find_child(sd, icon_group, spec.icon_name);
    for (int c : sd.children_of(icon_group)) {
      if (c != icon) sc.hide(c);
    }
    if (icon >= 0 && name_text >= 0) {
      const auto rect = sd.rect(icon);
      const auto text = sd.at(name_text);
      const float width = 0.5f * (rect[2] - rect[0]);
      const float height = 0.5f * (rect[3] - rect[1]);
      sc.show(icon, 1.0f);
      sc.at(icon).stretch_x = sc.at(icon).stretch_y = 0.5f;
      sc.at(icon).dx = text[0] + 0.5f * (width - rect[0] - rect[2]);
      sc.at(icon).dy = text[1] + 0.5f * (height - rect[1] - rect[3]);
      sc.at(name_text).dx = width + 8.0f;
    }
  }
  fit_prompt_tape(sc, sd, ui4kit::find_child(sd, name_group, "Tape"), name_text, ev_name);

  // Selective Call_to_Action traversal (Default vs Locked; left-aligned under Event_Name).
  sc.show(cta, 1.0f);
  const int locked = ui4kit::find_child(sd, cta, "Locked"), def = ui4kit::find_child(sd, cta, "Default");
  const int active_cta = spec.eligible ? def : locked;
  sc.hide(spec.eligible ? locked : def);
  if (active_cta >= 0) {
    sc.show(active_cta, 1.0f);
    const std::string prompt_up = shift::core::upper_ascii(spec.action_text);
    const int cta_text = ui4kit::find_child(sd, active_cta, "Text");
    show_and_set_text(sc, cta_text, prompt_up, ui::rgba(248, 250, 252, 255));
    const float align_left = (name_text >= 0) ? sd.at(name_text)[0] : 52.0f;
    const float text_left = align_left + (spec.eligible ? 24.0f : 0.0f);
    if (cta_text >= 0) {
      sc.at(cta_text).dx = left_align_dx(sd, cta_text, prompt_up, text_left);
      if (name_text >= 0) {
        const size_t lines = 1u + size_t(std::count(ev_name.begin(), ev_name.end(), '\n'));
        const float min_cta_y = sd.at(name_text)[1] + 64.0f + 42.0f * float(lines - 1u);
        if (sd.at(cta_text)[1] < min_cta_y) sc.at(cta).dy = min_cta_y - sd.at(cta_text)[1];
      }
    }
    sc.hide(ui4kit::find_child(sd, active_cta, "Bar"));
    if (spec.eligible) {
      if (const int ic = ui4kit::find_child(sd, def, "Icon"); ic >= 0) {
        sc.show(ic, 1.0f);
        sc.hide(ui4kit::find_child(sd, ic, "Rectangle"));
        sc.at(ic).dx = align_left - sd.rect(ic)[0];
        if (const int states = ui4kit::find_child(sd, ic, "States"); states >= 0) {
          sc.show(states, 1.0f);
          if (const int glyph = ui4kit::find_child(sd, states, "Icon"); glyph >= 0) {
            sc.show(glyph, 1.0f);
            sc.at(glyph).texture =
                (ui4::glyph_set() == ui4::GlyphSet::kXbox) ? "CONTROLLER/X_BUTTON" : "CONTROLLER/ACTIVATE";
          }
        }
      }
    }
  }
  return sc.draw(out_ui, hud_frame(spec.anchor, fw, fh, sc_val), prompt) > 0;
}

bool render_hud_instruction(ui::List& out_ui, const HudInstructionSpec& spec, float fw, float fh, float sc_val) {
  if (spec.text.empty()) return false;
  SceneScreen sc(kHudSceneName);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const int hi = sc.node("HUDInstruction");
  if (hi < 0) return false;

  sc.bindings().fit_text = false;
  const int instr_node = ui4kit::find_child(sd, hi, "InstructionText");
  const int line1 = ui4kit::find_child(sd, instr_node, "Line1");
  const int obj_icon = ui4kit::find_child(sd, hi, "ObjectiveIcon");
  const int obj_bot = ui4kit::find_child(sd, hi, "ObjectiveBottom");
  sc.hide(sd.find("ObjectiveMiddle", hi));

  if (line1 >= 0 && !spec.bottom_subtitle) {
    settle_node_slide(sc, "hud:947:HUDInstruction", instr_node, "SHOW", 1.2f, hi);
    sc.show(hi, 1.0f);
    sc.hide(obj_icon);
    sc.hide(obj_bot);
    sc.show(instr_node, 1.0f);
    const int l1_txt = ui4kit::find_child_path(sd, line1, "Bar/Text");
    const std::string wrapped = (l1_txt >= 0) ? sc.wrap(l1_txt, spec.text, spec.max_width) : spec.text;
    const size_t nl = wrapped.find('\n');
    const std::string s1 = (nl == std::string::npos) ? wrapped : wrapped.substr(0, nl);
    const std::string s2 = (nl == std::string::npos) ? std::string{} : wrapped.substr(nl + 1u);
    bind_objective_line(sc, line1, s1, spec.show_info_icon);
    bind_objective_line(sc, ui4kit::find_child(sd, instr_node, "Line2"), s2, false);
    return draw_safe_objective(sc, out_ui, hud_frame(spec.anchor, fw, fh, sc_val), hi, fw, fh);
  }

  (void)ui4_timeline_cache().drive_node_slide(sc, "hud:947:HUDInstruction", hi, "SHOW", spec.dt_sec, hi);
  sc.show(hi, 1.0f);
  if (spec.bottom_subtitle) {
    sc.hide(obj_icon);
    if (obj_bot >= 0) sc.show(obj_bot, 1.0f);
    if (const int states = ui4kit::find_child(sd, obj_bot, "States"); states >= 0) {
      sc.hide(instr_node);
      bind_objective_line(sc, states, spec.text, false);
      return draw_safe_objective(sc, out_ui, hud_frame(spec.anchor, fw, fh, sc_val), hi, fw, fh);
    }
    int tn = (obj_bot >= 0) ? sd.find("InstructionText", obj_bot) : -1;
    if (tn < 0) tn = instr_node;
    if (tn >= 0 && sd.find("Line1", tn) >= 0) tn = ui4kit::find_first_text(sd, tn);
    if (tn < 0) tn = ui4kit::find_first_text(sd, hi);
    if (tn >= 0) show_and_set_text(sc, tn, sc.wrap(tn, spec.text, spec.max_width));
    return sc.draw(out_ui, hud_frame(spec.anchor, fw, fh, sc_val), hi) > 0;
  }

  sc.hide(obj_bot);
  if (obj_icon >= 0) {
    if (spec.show_info_icon) {
      sc.show(obj_icon, 1.0f);
      const int info_icon = ui4kit::find_child(sd, obj_icon, "Icon");
      for (int c : sd.children_of(obj_icon)) c == info_icon ? (void)sc.show(c, 1.0f) : (void)sc.hide(c);
    } else
      sc.hide(obj_icon);
  }

  int tn = (instr_node >= 0) ? ui4kit::find_child(sd, instr_node, "Text") : -1;
  if (tn < 0) tn = instr_node;
  if (tn < 0) tn = ui4kit::find_first_text(sd, hi);
  if (const fh1::UiScene* raw = sd.scene(); raw && instr_node >= 0) {
    for (int p = instr_node; p >= 0 && p != hi && size_t(p) < raw->nodes.size(); p = raw->nodes[size_t(p)].parent)
      sc.show(p, 1.0f);
  }
  if (tn >= 0) {
    show_and_set_text(sc, tn, sc.wrap(tn, spec.text, spec.max_width));
    if (instr_node >= 0) {
      const float right = sd.at(tn)[0] + sd.measure(tn, spec.text) + kPromptTapePad;
      for (const char* tname : {"Crisp_Tape", "Smudge_Tape", "Bar"}) {
        if (const int t = ui4kit::find_child(sd, instr_node, tname); t >= 0) {
          sc.show(t, 1.0f);
          sc.at(t).visible_width = std::max(60.0f, right - sd.rect(t)[0]);
        }
      }
    }
  }
  return sc.draw(out_ui, hud_frame(spec.anchor, fw, fh, sc_val), hi) > 0;
}

bool render_hud_autosave_icon(double anim_time_s, float alpha, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                              ui::List& out_ui, const shift::catalog::StringTableResolver* loc) {
  const float a = std::clamp(alpha, 0.0f, 1.0f);
  if (a <= 0.01f) return false;
  SceneScreen sc(kHudSceneName);
  if (!sc.ok()) return false;
  const int root = sc.node("AutosaveIcon");
  if (root < 0) return false;

  const float fw = float(std::max<uint32_t>(1u, fb_w)), fh = float(std::max<uint32_t>(1u, fb_h));
  const float sc_val = std::min(fw / 1280.0f, fh / 720.0f);
  sc.bindings().fit_text = false;
  sc.bindings().opacity = a;
  if (const auto sl =
          pick_component_slide(sc, "hud:947:AutosaveIcon", root, {"SHOW", "SAVING", "ACTIVE", "ON", "DEFAULT"});
      !sl.empty())
    (void)ui4_timeline_cache().drive_node_slide(sc, "hud:947:AutosaveIcon", root, sl, dt_sec, root);
  ui4kit::show_subtree_raised(sc, root, 1.0f);
  const SceneDraw& sd = sc.scene();
  std::string save_lbl = "Saving";
  if (loc)
    if (auto res = loc->resolve_in_table("Main", "IDS_Saving_Short"); res && !res->empty()) save_lbl = *res;
  if (const int txt = ui4kit::find_child(sd, root, "Text"); txt >= 0) sc.text(txt, save_lbl);
  const float spin = float(std::fmod(anim_time_s * 4.5, 6.2831853));
  if (const int anim = ui4kit::find_child(sd, root, "IconAnimation"); anim >= 0) {
    sc.at(anim).extra_angle = spin;
    if (const int icon = ui4kit::find_child(sd, anim, "Icon"); icon >= 0) sc.at(icon).extra_angle = spin;
  } else
    for (int c : sd.children_of(root)) {
      const std::string nm = shift::core::lower_ascii(sd.object_name(c));
      if (nm.find("spin") != std::string::npos || nm.find("icon") != std::string::npos) sc.at(c).extra_angle = spin;
    }
  return sc.draw(out_ui, hud_frame(HudAnchor::kBottomRight, fw, fh, sc_val), root) > 0;
}

bool render_hud_activity_widgets(const HudActivityWidgetsState& st, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) {
  const float fw = float(std::max<uint32_t>(1u, fb_w)), fh = float(std::max<uint32_t>(1u, fb_h));
  const float sc_val = std::min(fw / 1280.0f, fh / 720.0f);
  bool drew = st.speed_camera_active ? draw_speed_camera_widget(st, fw, fh, sc_val, out_ui)
              : st.notify_active     ? draw_combined_notification_widget(st, fw, fh, sc_val, out_ui)
              : (st.encounter_active || st.encounter_finished) ? draw_encounter_widget(st, fw, fh, sc_val, out_ui)
                                                               : false;
  if (st.saving_active)
    drew =
        render_hud_autosave_icon(st.saving_anim_time_s, st.saving_alpha, st.dt_sec, fb_w, fb_h, out_ui, st.loc) || drew;
  return drew;
}

bool draw_install_upgrades_modal(ui::List& out_ui, const InstallUpgradesModalSpec& spec, float fw, float fh,
                                 float dt_sec) {
  SceneScreen sc(kInstallUpgradesSceneI);
  if (!sc.ok()) sc = SceneScreen(kInstallUpgradesScene);
  if (!sc.ok()) {
    return ui4kit::draw_retail_message_modal(
        out_ui,
        {.title = spec.title,
         .message = spec.message,
         .options = {spec.buy_button_text.empty() ? ("BUY " + spec.price_text) : spec.buy_button_text, "CANCEL"},
         .prompts = spec.prompts,
         .draw_footer = spec.draw_footer},
        fw, fh, dt_sec);
  }
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  const int popup = sc.node("Popup");
  ui4kit::show_subtree_raised(sc, popup >= 0 ? popup : sc.node("Group_DIALOG"), 1.0f);
  sc.show(sc.node("BackgroundFade"), 0.6f);
  for (const char* h : {"PlayerBar", "HELP_BUTTON_BAR", "ButtonBar", "Group_DETAIL_TEXT", "Text_CREDITS_LABEL",
                        "TEXT_CREDITS", "Text_DISCOUNT"})
    sc.hide(sc.node(h));

  const int title_n = (sc.node("TitleTapeText") >= 0) ? sc.node("TitleTapeText") : sc.node("Text_SCREEN_NAME");
  show_and_set_text(sc, title_n, spec.title);
  if (const int tt = sc.node("TitleTape"); tt >= 0)
    sc.hide(sd.find("TitleTapeText_Previous", tt)), fit_title_tape(sc, tt, spec.title);
  if (const int msg = sc.node("TEXT_MESSAGE"); msg >= 0)
    show_and_set_text(sc, msg, sc.wrap(msg, spec.message, std::clamp(sd.text_width(msg), 260.0f, 395.0f)));
  auto hide_cr = [&](int root) {
    for (const char* h : {"Text_CREDITS_LABEL", "TEXT_CREDITS", "Text_DISCOUNT"}) sc.hide(sd.find(h, root));
  };
  if (const int lbls = sc.node("Group_TEXT_LABELS"); lbls >= 0) {
    ui4kit::show_subtree_raised(sc, lbls, 1.0f);
    for (const auto& [nm, ids, fb] : std::array<std::array<const char*, 3>, 4>{{
             {"Text_WEIGHT_LABEL", "IDS_UPGRADE_WEIGHT", "WEIGHT"},
             {"Text_PEAK_POWER_LABEL", "IDS_Peak_Power", "PEAK POWER"},
             {"Text_LATERAL_G_LABEL", "IDS_Lateral_G", "LATERAL G'S"},
             {"Text_CLASS_LABEL", "IDS_Class", "CLASS"},
         }})
      show_and_set_text(sc, sd.find(nm, lbls), loc_upper(spec.loc, "upgrades_flow", ids, fb));
    hide_cr(lbls);
  }
  auto find_or = [&](int p, std::string_view path, std::string_view fb) {
    int n = (p >= 0) ? ui4kit::find_child_path(sd, p, path) : -1;
    return (n >= 0) ? n : ((p >= 0 && sd.find(fb, p) >= 0) ? sd.find(fb, p) : sc.node(fb));
  };
  const int pg = sc.node("GroupPrice");
  const int bar = find_or(pg, "Bar/Rectangle", "Rectangle");
  if (pg >= 0) {
    ui4kit::show_subtree_raised(sc, pg, 1.0f);
    show_and_set_text(sc, find_or(pg, "Text_PRICE_LABEL", "Text_PRICE_LABEL"), "BUY");
    show_and_set_text(sc, find_or(pg, "TEXT_PRICE", "TEXT_PRICE"), spec.price_text);
    hide_cr(pg);
  }
  if (const int panel = sc.node("MainPanel02"); panel >= 0 && bar >= 0) {
    const auto rect = sd.rect(panel);
    const float top = sd.rect(sc.node("MainPanel"))[3] + 4.0f;
    const float bottom = top + 88.0f;
    sc.at(panel).stretch_y = (bottom - top) / std::max(1.0f, rect[3] - rect[1]);
    sc.at(panel).dy = 0.5f * (top + bottom - rect[1] - rect[3]);
    sc.at(pg).dy = bottom + 4.0f - sd.rect(bar)[1];
  }
  if (const int prev_g = sc.node("Group_PREVIOUS"); prev_g >= 0) {
    ui4kit::show_subtree_raised(sc, prev_g, 1.0f);
    show_and_set_text(sc, sd.find("Text_PREVIOUS_LABEL", prev_g),
                      loc_upper(spec.loc, "upgrades_flow", "IDS_Previous", "PREVIOUS"));
    show_and_set_text(sc, sd.find("TEXT_WEIGHT_PREVIOUS", prev_g), spec.prev_weight);
    show_and_set_text(sc, sd.find("TEXT_POWER_PREVIOUS", prev_g), spec.prev_power);
    show_and_set_text(sc, sd.find("TEXT_LATERALG_PREVIOUS", prev_g), spec.prev_lat_g);
    bind_class_badge(sc, sd, sd.find("CLASS_SM", prev_g), spec.prev_pi, spec.prev_class_tex);
  }
  if (const int new_g = sc.node("Group_NEW"); new_g >= 0) {
    ui4kit::show_subtree_raised(sc, new_g, 1.0f);
    show_and_set_text(sc, sd.find("Text_NEW_LABEL", new_g), loc_upper(spec.loc, "upgrades_flow", "IDS_New", "NEW"));
    auto bnew = [&](int n, const std::string& val, bool better) {
      show_and_set_text(sc, n, val, better ? ui::rgba(170, 224, 62, 255) : 0u);
    };
    const double pw = parse_stat_num(spec.prev_weight), nw = parse_stat_num(spec.new_weight);
    bnew(find_or(new_g, "WEIGHT_NEW/Group/TEXT_WEIGHT_NEW", "TEXT_WEIGHT_NEW"), spec.new_weight,
         nw > 0.0 && pw > 0.0 && nw < pw - 1e-4);
    bnew(find_or(new_g, "POWER_NEW/Group2/TEXT_POWER_NEW", "TEXT_POWER_NEW"), spec.new_power,
         parse_stat_num(spec.new_power) > parse_stat_num(spec.prev_power) + 1e-4);
    bnew(find_or(new_g, "LATERALG_NEW/Group/TEXT_LATERALG_NEW", "TEXT_LATERALG_NEW"), spec.new_lat_g,
         parse_stat_num(spec.new_lat_g) > parse_stat_num(spec.prev_lat_g) + 1e-4);
    bind_class_badge(sc, sd, find_or(new_g, "CARCLASS_NEW/CLASS_SM", "CLASS_SM"), spec.new_pi, spec.new_class_tex);
  }

  const int drawn = sc.draw(out_ui, f);
  if (bar >= 0) (void)ui4kit::emit_scene_hit(out_ui, sd, f, bar, ui::kHitConfirm, 0, 0.0f, sc.at(pg).dy);
  if (spec.draw_footer && !spec.prompts.empty())
    (void)ui4kit::draw_retail_button_bar_scene(out_ui, fw, fh, spec.prompts, ui4::kHitButton, /*show_grad=*/false);
  return drawn > 0;
}

}  // namespace carview::ui4hud
