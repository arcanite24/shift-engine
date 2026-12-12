#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "hud_scene.h"
#include "runtime/game_session.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_ftue_screens.h"
#include "titles/fh2/fh2_garage_flow.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
namespace fh2ui {
// --- Retail FH2 Overlay & Menu Scenes -------------------------------------

namespace {

float animated_node_y(SceneScreen& sc, int node) {
  const SceneDraw& sd = sc.scene();
  const fh1::UiScene* raw = sd.scene();
  if (!raw || node < 0 || size_t(node) >= raw->nodes.size()) return 0.0f;
  std::vector<int> chain;
  for (int cur = node; cur >= 0 && size_t(cur) < raw->nodes.size(); cur = raw->nodes[size_t(cur)].parent)
    chain.push_back(cur);
  SceneAnimMap m{};
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    const auto ait = sc.bindings().anim.find(*it);
    if (ait == sc.bindings().anim.end()) continue;
    const NodeAnim& an = ait->second;
    if (an.dx == 0.0f && an.dy == 0.0f && an.sx == 1.0f && an.sy == 1.0f) continue;
    const auto c = sd.at(*it), p = m.apply(c[0], c[1]);
    const float ax = m.ax * an.sx, ay = m.ay * an.sy;
    m = {ax, ay, p[0] + m.ax * an.dx - ax * c[0], p[1] + m.ay * an.dy - ay * c[1]};
  }
  return m.apply(sd.at(node)[0], sd.at(node)[1])[1];
}

}  // namespace

bool draw_fh2_video_calibration_scene(const Fh2RetailMenuContext& ctx, const TitleMenu& video, float fw, float fh,
                                      ui::List& out_ui) {
  SceneScreen sc("830_GAMMA_ADJUST");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  (void)ui4_timeline_cache().drive_slide(sc, "fh2:830_GAMMA_ADJUST", "DEFAULT", 1.0f / 60.0f, 0u, false);
  const int gs = sc.node("GAMMA_SLIDER");
  const int ss = sc.node("SUBTITLE_SPINNER");
  const bool gamma_selected = video.video_row == int(TitleMenu::VideoRow::kBrightness);

  sc.show(sc.node("BG_Fade"), 0.25f);
  sc.show(sc.node("Group_BLADE/Group_MENU/Old"), 1.0f);
  for (const char* p : {"Black", "PlayerBar", "Group_FOOTER/ButtonBar", "Group_BLADE/BG_Noise", "Group_BLADE/BG_Noise2",
                        "Group_BLADE/Group_MENU/Group_NINE_GRID_GAMMA", "Group_BLADE/Group_MENU/Group_NINE_GRID_GAMMA2",
                        "Group_BLADE/Group_MENU/BigPane01", "Group_BLADE/Group_MENU/BigPane1",
                        "Group_BLADE/Group_MENU/SELECTION_BAR2", "Group_BLADE/Group_MENU/SELECTION_BAR3"}) {
    sc.hide(sc.node(p));
  }
  auto place_rect = [&](int n, float x0, float y0) {
    if (n < 0) return;
    const auto r = sd.rect(n);
    sc.at(n).dx = x0 - r[0], sc.at(n).dy = y0 - r[1];
  };

  const std::string video_lbl = loc_upper(ctx.loc, "Options", "IDS_Video", "VIDEO");
  if (const int tt = sc.node("TitleTape"); tt >= 0) {
    ui4kit::show_subtree_raised(sc, tt, 1.0f);
    const int grp = child(sd, tt, "Group"), ttxt = child(sd, grp, "TitleTapeText"),
              prev = child(sd, grp, "TitleTapeText_Previous");
    sc.hide(prev);
    if (ttxt >= 0 && prev >= 0) sc.at(ttxt).dx = sd.at(prev)[0] - sd.at(ttxt)[0];
    if (ttxt >= 0) sc.at(ttxt).dz = -4.0f;
    sc.text(ttxt, video_lbl);
    ui4hud::fit_title_tape(sc, tt, video_lbl);
  }
  static constexpr uint8_t kTileLuma[5] = {8, 16, 24, 32, 42};
  for (int i = 1; i <= 5; ++i) {
    const int gn = sc.node("Group_NINE_GRID_" + std::to_string(i));
    if (gn < 0) continue;
    ui4kit::show_subtree_raised(sc, gn, 1.0f);
    const uint8_t luma = kTileLuma[i - 1];
    if (const int bx = child(sd, gn, "box_" + std::to_string(i)); bx >= 0)
      sc.at(bx).tint = ui::rgba(luma, luma, luma, 255);
    if (const int tx = child(sd, gn, "Text_" + std::to_string(i)); tx >= 0)
      sc.text(tx, std::to_string(i)), sc.at(tx).tint = ui::rgba(0, 0, 0, 255);
  }
  if (const int gb = sc.node("Gamma_Backer"); gb >= 0)
    sc.show(gb, 1.0f), sc.at(gb).tint = ui::rgba(4, 4, 6, 255), place_rect(gb, 384.2f, 266.0f);
  if (const int slb = sc.node("SCROLLING_LIST/Backer"); slb >= 0) sc.show(slb, 1.0f), place_rect(slb, 384.2f, 378.0f);
  if (gs >= 0) {
    ui4kit::show_subtree_raised(sc, gs, 1.0f);
    const int g = child(sd, gs, "Group"), glbl = child(sd, g, "Text_Label"), gset = child(sd, g, "Text_Setting");
    sc.text(glbl, loc_table(ctx.loc, "MyProfile", "IDS_Brightness", "Brightness"));
    sc.text(gset, std::to_string(video.brightness));
    for (int n : {glbl, gset})
      if (n >= 0) sc.at(n).dz = -4.0f;
    if (const int r = child_path(sd, g, "SELECTION_BAR/Rectangle"); r >= 0)
      sc.at(r).tint = gamma_selected ? ui::rgba(242, 82, 29, 255) : ui::rgba(20, 22, 26, 255),
      place_rect(r, 384.2f, 378.0f);
    if (const int ts = child(sd, g, "TUNING_SLIDER"); ts >= 0) {
      sc.at(ts).dz = -4.0f;
      sc.hide(child(sd, ts, "Slider_History"));
      sc.hide(child_path(sd, ts, "Slider_Fill/ARROWS"));
      int empty = sd.find("StatsBar_Empty", ts), fill = sd.find("StatsBar_Fill", ts);
      if (empty < 0) empty = sd.find("StatBarEmpty", ts);
      if (fill < 0) fill = sd.find("StatBarFill", ts);
      if (empty >= 0 && fill >= 0 && video.brightness > 0) {
        const auto bounds = sd.rect(empty);
        sc.at(fill).visible_width = std::max(0.0f, bounds[2] - bounds[0]) * float(video.brightness) / 100.0f;
      } else
        sc.hide(fill);
    }
  }
  if (ss >= 0) {
    sc.show(ss, 1.0f);
    sc.hide(child(sd, ss, "EMPTY_BAR"));
    if (const int g = child(sd, ss, "Group"); g >= 0) {
      sc.show(g, 1.0f);
      const int lbl = child(sd, g, "Text_Label"), cur = child(sd, g, "Text_Current");
      const auto label = loc_table(ctx.loc, "MyProfile", "IDS_Subtitles", "Subtitles");
      const auto value = video.subtitles ? loc_table(ctx.loc, "MyProfile", "IDS_Enable", "Enable")
                                         : loc_table(ctx.loc, "MyProfile", "IDS_Disable", "Disable");
      sc.text(lbl, label);
      sc.text(cur, value);
      for (const int n : {lbl, cur}) {
        if (n < 0) continue;
        sc.show(n, 1.0f);
        sc.at(n).dz = -4.0f, sc.at(n).tint = ui::rgba(20, 22, 26, 255);
      }
      for (const char* h : {"Text_Prev", "Text_Next", "Text_Percent", "ARROWS", "Divider"}) sc.hide(child(sd, g, h));
      if (const int sb = child(sd, g, "SelectBar"); sb >= 0)
        sc.show(sb, 1.0f), sc.at(sb).tint = gamma_selected ? ui::rgba(246, 246, 248, 255) : ui::rgba(242, 82, 29, 255),
                           place_rect(sb, 384.2f, 418.0f);
    }
  }
  if (const int gd = sc.node("Group_DESCRIPTION"); gd >= 0) {
    ui4kit::show_subtree_raised(sc, gd, 1.0f);
    sc.hide(child(sd, gd, "TEXT_TITLE"));
    if (const int ib = child(sd, gd, "InfoBacker"); ib >= 0)
      sc.show(ib, 0.85f), sc.at(ib).tint = ui::rgba(14, 16, 20, 255), place_rect(ib, 384.2f, 458.0f);
    int dn = child(sd, gd, "TEXT_DESCRIPTION");
    if (dn < 0) dn = child_path(sd, gd, "SCROLLING_TEXT/TEXT_DESCRIPTION");
    const std::string desc = gamma_selected ? loc_table(ctx.loc, "MyProfile", "IDS_VideoOption_Brightness_Desc",
                                                        "Adjust brightness until the first mark is barely visible.")
                                            : loc_table(ctx.loc, "MyProfile", "IDS_VideoOption_Subtitles_Desc",
                                                        "Enable or disable subtitles.");
    if (dn >= 0) sc.text(dn, sc.wrap(dn, desc, 490.0f));
  }
  const int drawn = sc.draw(out_ui, f);
  emit_node_hit(out_ui, sd, f, gs, ui::kHitRow, int(TitleMenu::VideoRow::kBrightness));
  emit_node_hit(out_ui, sd, f, ss, ui::kHitRow, int(TitleMenu::VideoRow::kSubtitles));
  draw_fh2_help_bar(out_ui, fw, fh,
                    {{"A", loc_table(ctx.loc, "HelpButtons", "IDS_Save", "Save")},
                     {"Y", loc_table(ctx.loc, "HelpButtons", "IDS_ResetDefault", "Reset to Default")}});
  return drawn > 0;
}

bool draw_fh2_title_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  if (const auto* bf = active_fh2_boot_flow_host(); bf && bf->is_video_calibration_active())
    return draw_fh2_video_calibration_scene(ctx, bf->video_settings(), fw, fh, out_ui);
  const SceneFrame f = SceneScreen::frame(fw, fh);
  out_ui.fullscreen_band(0.0f, fh - 110.0f * f.s, fw, fh, ui::rgba(8, 12, 20, 0), ui::rgba(8, 12, 20, 195));
  bool drew_scene_logo = false;
  SceneScreen sc("120_P_PRE_SPLASH");
  if (sc.ok()) {
    (void)ui4_timeline_cache().drive_slide(sc, "fh2:120_P_PRE_SPLASH", "Start", 2.0f, 0u, false);
    sc.bindings().ignore_zero_alpha = true;
    sc.bindings().fit_text = false;
    for (const char* n : {"Video", "Fader", "Start", "Install", "ButtonBar", "BREADCRUMB", "menu_shadow", "Menu"})
      sc.hide(sc.node(n));
    if (const int content = sc.node("Content"); content >= 0) {
      show_subtree_raised(sc, content, 1.0f);
      sc.at(content).dx = -405.0f;
      sc.at(content).dy = 248.0f;
      if (const int tape = sc.node("TitleTape"); tape >= 0) sc.at(tape).scale = 1.0f;
      sc.text(sc.node("TitleTapeText"), loc_upper(ctx.loc, "Main", "IDS_PressStart", "PRESS START"));
      drew_scene_logo = (sc.draw(out_ui, f) > 0);
    }
  }
  if (!drew_scene_logo) {
    std::array<float, 4> logo_uv{};
    if (ui4::texture("T:UI4/Common/Forza_Logo5_2", logo_uv) || ui4::texture("OpeningTitles/HorizonLogo", logo_uv))
      out_ui.image(f.x(928.0f), f.y(414.0f), f.x(1168.0f), f.y(592.0f), logo_uv, ui::rgba(255, 255, 255, 255));
    const ui::TextStyle pts = ui4::style(ui::Font::kB, 21.0f * f.s, ui::rgba(255, 255, 255, 245), ui::Align::kCenter);
    out_ui.text(f.x(1048.0f), f.y(605.0f), loc_upper(ctx.loc, "Main", "IDS_PressStart", "PRESS START"), pts);
  }
  out_ui.add_hit(0.0f, 0.0f, fw, fh, ui::kHitConfirm, 0);
  return true;
}

namespace {

struct CtrlCalloutSpec {
  const char *grp, *txt, *id, *fb;
  float tx, ty;
};

void bind_controller_callouts(SceneScreen& sc, const SceneDraw& sd, const Fh2RetailMenuContext& ctx,
                              std::span<const CtrlCalloutSpec> specs, bool reposition) {
  const int gt = sc.node("Group_TEXT");
  if (gt < 0) return;
  sc.show(gt, 1.0f);
  for (const auto& sp : specs) {
    const int g = child_ci(sd, gt, sp.grp);
    if (g < 0) continue;
    reposition ? show_subtree_raised(sc, g, 1.0f) : (void)sc.show(g, 1.0f);
    int t = child_ci(sd, g, sp.txt);
    if (t < 0) t = first_text_child(sd, g);
    if (t >= 0) {
      sc.show(t, 1.0f);
      sc.text(t, loc_upper(ctx.loc, "Controls", sp.id, sp.fb));
      if (reposition) {
        sc.at(g).dx = sp.tx - sd.at(t)[0];
        sc.at(g).dy = sp.ty - sd.at(t)[1];
      }
    }
  }
}

}  // namespace

bool draw_fh2_controller_loading_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("H_CONTROLLER_LOADING_SCREEN");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  for (const char* h :
       {"Group-360_WHEEL", "Group_BRISTOL", "Group_PEDALS", "OptionsBacker", "CONTROL_IMAGE", "Line", "Text_Anim"})
    sc.hide(sc.node(h));
  sc.show(sc.node("BG"), 1.0f);
  sc.show(sc.node("Dimmer"), 0.56f);
  sc.show(sc.node("Group_CONTROL"), 1.0f);
  static constexpr std::array<CtrlCalloutSpec, 7> kBootCtrls = {{
      {"Group_LT", "TEXT_LT", "IDS_Brake", "BRAKE", 482.0f, 236.0f},
      {"Group_LTS", "TEXT_LTS", "IDS_Steering", "STEERING", 472.0f, 366.0f},
      {"Group_RT", "TEXT_RT", "IDS_Gas", "GAS", 796.0f, 236.0f},
      {"Group_RB", "TEXT_RB", "IDS_ChangeView", "CHANGE VIEW", 796.0f, 280.0f},
      {"Group_Y", "TEXT_Y", "IDS_Rewind", "REWIND", 796.0f, 320.0f},
      {"Group_B", "TEXT_B", "IDS_EBrake", "E-BRAKE", 796.0f, 418.0f},
      {"Group_RTS", "TEXT_RTS", "IDS_FreeLook", "FREE LOOK", 796.0f, 452.0f},
  }};
  bind_controller_callouts(sc, sd, ctx, kBootCtrls, /*reposition=*/true);
  if (const int gt = sc.node("Group_TEXT"); gt >= 0) {
    for (const char* hide_grp : {"Group_A", "Group_X", "Group_LB", "Group_DPadUp", "Group_BACK"})
      sc.hide(child_ci(sd, gt, hide_grp));
  }
  if (const int info = sc.node("Info"); info >= 0) {
    show_subtree_raised(sc, info, 1.0f);
    sc.hide(child(sd, info, "TEXT_LOADING"));
    if (const int spin = child_path(sd, info, "Spinner/LoadSpinner"); spin >= 0) {
      sc.at(info).dx = 1185.0f - sd.at(spin)[0];
      sc.at(info).dy = 656.0f - sd.at(spin)[1];
      sc.at(spin).extra_angle = -float(ctx.anim_time * 3.8);
    }
  }
  return sc.draw(out_ui, f) > 0;
}

bool draw_fh2_loading_scene(const Fh2RetailMenuContext& ctx, const MultiGameUi4Host* ui4_host, float fw, float fh,
                            ui::List& out_ui) {
  if (const auto* bf = active_fh2_boot_flow_host(); bf && bf->is_fresh_boot_loading()) {
    if (draw_fh2_controller_loading_scene(ctx, fw, fh, out_ui)) return true;
  }
  SceneScreen sc("2_C_INI_LOADING");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  if (const auto bridge = active_bridge(); bridge && !bridge->loading_backgrounds.empty()) {
    const auto& backgrounds = bridge->loading_backgrounds;
    const int bg = sc.node("BG");
    if (bg >= 0) {
      sc.show(bg, 1.0f);
      sc.at(bg).texture = backgrounds[ctx.loading_bg_index % backgrounds.size()];
    }
  } else {
    sc.hide(sc.node("BG"));
  }
  sc.hide(sc.node("Fade"));
  const int tip_image = sc.node("TipImage");
  sc.hide(tip_image);

  std::string title_s = ctx.loading_title;
  std::string tip_s = ctx.loading_tip;
  int layout_idx = std::clamp(ctx.loading_layout, 1, 3);
  if (ui4_host) {
    if (const auto* entry = ui4_host->select_loading_tip(ctx.loading_group, ctx.anim_time)) {
      layout_idx = std::clamp(entry->layout, 1, 3);
      if (tip_image >= 0 && !entry->texture_path.empty()) {
        sc.show(tip_image, 1.0f);
        sc.at(tip_image).texture = entry->texture_path;
      }
      if (title_s.empty() && !entry->title_id.empty())
        title_s = loc_table(ctx.loc, entry->title_table, entry->title_id, "");
      if (tip_s.empty() && !entry->message_id.empty())
        tip_s = loc_table(ctx.loc, entry->message_table, entry->message_id, "");
    } else if (ui4_host->loading_tip_count() > 0u) {
      const auto [tk, mk] = ui4_host->loading_tip_keys(size_t(std::max(0, ctx.loading_tip_index)));
      const auto [ttbl, tid] = shift::ui::split_loading_string_key(tk, "Tips");
      const auto [mtbl, mid] = shift::ui::split_loading_string_key(mk, "Tips");
      if (title_s.empty() && !tid.empty()) title_s = loc_table(ctx.loc, ttbl, tid, "");
      if (tip_s.empty() && !mid.empty()) tip_s = loc_table(ctx.loc, mtbl, mid, "");
    }
  }
  if (title_s.empty()) title_s = ctx.hub_name;
  if (tip_s.empty()) tip_s = loc_table(ctx.loc, "Loading", "IDS_LoadingTip_Default", "");

  const int layout = sc.node("TipLayout");
  if (layout >= 0) {
    const std::string slide_name = "Layout" + std::to_string(layout_idx);
    (void)ui4_timeline_cache().drive_node_slide(sc, "fh2:2_C_INI_LOADING:TipLayout", layout, slide_name, 2.0f, layout);
    sc.show(layout, 1.0f);
    float title_y = 540.0f;
    if (const int tt_grp = child(sd, layout, "Title_Text"); tt_grp >= 0) {
      sc.show(tt_grp, 1.0f);
      if (const int tt = child(sd, tt_grp, "TitleText"); tt >= 0) {
        sc.show(tt, 1.0f);
        sc.at(tt).scale = 0.62f;
        sc.text(tt, upper_utf8(title_s));
        title_y = animated_node_y(sc, tt);
      }
    }
    sc.hide(child(sd, layout, "Stat_Text"));
    if (const int body = child(sd, layout, "Body_Text"); body >= 0) {
      sc.show(body, 1.0f);
      const int l1_txt = child_path(sd, body, "Line_1/TipText");
      if (l1_txt >= 0) {
        const float body_y = animated_node_y(sc, l1_txt);
        if (body_y < title_y + 38.0f) sc.at(body).dy = (title_y + 38.0f) - body_y;
      }
      const std::string wrapped = (l1_txt >= 0) ? sc.wrap(l1_txt, tip_s, 720.0f) : tip_s;
      size_t p = 0;
      for (int i = 1; i <= 8; ++i) {
        const int ln = child(sd, body, "Line_" + std::to_string(i));
        if (ln < 0) continue;
        if (p < wrapped.size()) {
          const size_t nl = wrapped.find('\n', p);
          const std::string seg = (nl == std::string::npos) ? wrapped.substr(p) : wrapped.substr(p, nl - p);
          p = (nl == std::string::npos) ? wrapped.size() : (nl + 1);
          sc.show(ln, 1.0f);
          const int t = child(sd, ln, "TipText");
          sc.show(t, 1.0f);
          sc.text(t, seg);
        } else
          sc.hide(ln);
      }
    }
    sc.hide(child(sd, layout, "Event_Info"));
  }

  if (const int info = sc.node("Info"); info >= 0) {
    ui4kit::show_subtree_raised(sc, info, 1.0f);
    sc.at(info).dz = -21.0f;
    sc.hide(child(sd, info, "TEXT_LOADING"));
    const int spin = sd.find("LoadSpinner", info);
    if (spin >= 0) {
      sc.at(info).dx = 1200.0f - sd.at(spin)[0];
      sc.at(info).dy = 656.0f - sd.at(spin)[1];
      sc.at(spin).extra_angle = -float(std::fmod(ctx.anim_time * 3.8, 6.2831853));
    }
  }
  return sc.draw(out_ui, f) > 0;
}

bool draw_fh2_controls_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  SceneScreen sc("H_CONTROLLER_LOADING_SCREEN");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  for (const char* h : {"Group-360_WHEEL", "Group_BRISTOL", "OptionsBacker", "Info", "CONTROL_IMAGE", "Line"})
    sc.hide(sc.node(h));
  sc.show(sc.node("BG"), 1.0f);
  sc.show(sc.node("Dimmer"), 0.28f);
  sc.show(sc.node("Group_CONTROL"), 1.0f);
  sc.show(sc.node("Group_PEDALS"), 1.0f);

  static constexpr std::array<CtrlCalloutSpec, 11> kFullCtrls = {{
      {"Group_RT", "TEXT_RT", "IDS_Accelerate", "ACCELERATE", 0, 0},
      {"Group_LT", "TEXT_LT", "IDS_BrakeReverse", "BRAKE / REVERSE", 0, 0},
      {"Group_Y", "TEXT_Y", "IDS_Rewind", "REWIND", 0, 0},
      {"Group_B", "TEXT_B", "IDS_EBrake", "E-BRAKE", 0, 0},
      {"Group_A", "TEXT_A", "IDS_Handbrake", "HANDBRAKE / SELECT", 0, 0},
      {"Group_X", "TEXT_X", "IDS_HeadToHead", "HEAD-TO-HEAD", 0, 0},
      {"Group_RTS", "TEXT_RTS", "IDS_LookAround", "LOOK AROUND", 0, 0},
      {"Group_LTS", "TEXT_LTS", "IDS_Steering", "STEERING", 0, 0},
      {"Group_RB", "TEXT_RB", "IDS_ChangeCamera", "CHANGE CAMERA", 0, 0},
      {"Group_LB", "TEXT_LB", "IDS_Clutch", "CLUTCH", 0, 0},
      {"Group_DPadUp", "TEXT_DPadUp", "IDS_Camera", "CAMERA", 0, 0},
  }};
  bind_controller_callouts(sc, sd, ctx, kFullCtrls, /*reposition=*/false);
  if (const int gt = sc.node("Group_TEXT"); gt >= 0) sc.hide(child(sd, gt, "Group_BACK"));
  if (const int ta = sc.node("Text_Anim"); ta >= 0) {
    sc.show(ta, 1.0f);
    sc.text(child(sd, ta, "InfoText"), loc_upper(ctx.loc, "Controls", "IDS_BackToGame", "PRESS B OR ESC TO RETURN"));
    sc.hide(child(sd, ta, "InfoText2"));
    sc.hide(child(sd, ta, "InfoText3"));
  }
  const int drawn = sc.draw(out_ui, f);
  draw_fh2_help_bar(out_ui, fw, fh, {{"B", loc_upper(ctx.loc, "HelpButtons", "IDS_Back", "BACK")}});
  return drawn > 0;
}

bool draw_fh2_pause_scene(const Fh2RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                          ui::List& out_ui) {
  return draw_fh2_retail_pause_4tab(ctx, shell, fw, fh, out_ui);
}

void handle_fh2_pause_4tab_nav(GameSession& s, int nav_input) {
  const auto nav = static_cast<ShellNavInput>(nav_input);
  auto& sh = s.sys.game_shell;
  const int tab = std::clamp(sh.fh2_pause_tab(), 0, 3);
  int cur = int(sh.main_cursor());
  if (nav == ShellNavInput::kTabNext || nav == ShellNavInput::kTabPrev) {
    sh.set_fh2_pause_tab(nav == ShellNavInput::kTabNext ? std::min(3, tab + 1) : std::max(0, tab - 1));
    sh.set_main_cursor(0);
    return;
  }
  if (nav == ShellNavInput::kLeft || nav == ShellNavInput::kRight || nav == ShellNavInput::kUp ||
      nav == ShellNavInput::kDown) {
    const int d =
        (nav == ShellNavInput::kLeft) ? 0 : (nav == ShellNavInput::kRight ? 1 : (nav == ShellNavInput::kUp ? 2 : 3));
    static constexpr int kHome[7][4] = {{0, 1, 0, 3}, {0, 2, 1, 4}, {1, 2, 2, 5}, {3, 4, 0, 3},
                                        {3, 5, 1, 4}, {4, 6, 2, 5}, {5, 6, 2, 6}};
    static constexpr int k5Col[5][4] = {{0, 2, 0, 1}, {1, 2, 0, 1}, {0, 3, 2, 2}, {2, 3, 3, 4}, {2, 4, 3, 4}};
    static constexpr int kCars[5][4] = {{0, 1, 0, 0}, {0, 3, 1, 2}, {0, 4, 1, 2}, {1, 3, 3, 4}, {2, 4, 3, 4}};
    const int next = (tab == 0) ? kHome[std::clamp(cur, 0, 6)][d]
                                : (tab == 2 ? kCars[std::clamp(cur, 0, 4)][d] : k5Col[std::clamp(cur, 0, 4)][d]);
    sh.set_main_cursor(size_t(next));
    return;
  }
  if (nav != ShellNavInput::kConfirm) return;
  s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  if ((tab == 0 && cur == 0)) {
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kMapOrSeason);
    s.title->on_toggle_map_opened(s);
  } else if ((tab == 0 && cur == 2) || (tab == 2 && (cur == 0 || cur == 1))) {
    sh.set_garage_buy_mode(!(tab == 2 && cur == 1));
    sh.set_garage_cursor(0);
    sh.open(ShellScreen::kGarage);
  } else if ((tab == 3 && cur == 2) || (tab == 2 && cur == 3)) {
    sh.set_perk_cursor(12);  // Center (2,2) CHAMELEON matching retail FH2
    sh.open(ShellScreen::kPerks);
  } else if (tab == 0 && cur == 5) {
    ShellStepResult r{};
    r.open_photo_mode = true;
    s.handle_shell_result(r);
  } else if (tab == 0 && (cur == 3 || cur == 6)) {
    s.open_engine_settings_menu(/*return_to_pause=*/false);
  } else if (tab == 3 && (cur == 0 || cur == 1)) {
    sh.open(ShellScreen::kEventPicker);
  } else {
    s.sys.ui4_host.set_screen(MultiGameUiScreen::kPause);
  }
}

namespace {

void bind_car_select_showcase(SceneScreen& sc, const SceneDraw& sd, const ShellCarEntry& car,
                              const Fh2RetailMenuContext& ctx, bool buy_mode, std::array<float, 4>& out_car_rect) {
  constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);
  const int cs = sc.node("CAR_STATS");
  if (cs < 0) return;
  sc.show(cs, 1.0f);
  for (const char* h : {"CAR_RENTAL", "BUY_CAR", "BARNFIND_TEXT", "Infobar", "Pill02", "CatagoryBar1", "CatagoryBar2"})
    sc.hide(sd.find(h, cs));
  std::string model_s = car.display_name;
  if (model_s.size() > 5 && std::isdigit(static_cast<unsigned char>(model_s[0]))) model_s = model_s.substr(5);
  if (!car.make_name.empty() && model_s.rfind(car.make_name, 0) == 0) {
    model_s = model_s.substr(car.make_name.size());
    while (!model_s.empty() && model_s.front() == ' ') model_s.erase(model_s.begin());
  }
  if (const int cn = sd.find("TEXT_CAR_NAME", cs); cn >= 0) {
    sc.show(sd.find("TitleBar", cs), 1.0f);
    sc.show(cn, 1.0f);
    sc.text(cn, model_s);
    sc.at(cn).tint = kWhite;
  }
  if (const int info = sd.find("INFO", cs); info >= 0) {
    ui4kit::show_subtree_raised(sc, info, 1.0f);
    for (const char* th :
         {"FLAG", "CAR_LEVEL", "Tokens_Stacker", "Token_Icon_white", "TEXT_PRICE_TOKENS", "TEXT_PRICE_DISCOUNT"}) {
      sc.hide(sd.find(th, info));
    }
    sc.text(sd.find("TEXT_MANUFACTURER", info), car.make_name);
    sc.text(sd.find("TEXT_YEAR", info), std::to_string(car.year > 1900 ? car.year : 1968));
    const std::string cls =
        car.class_letter.empty() ? MultiGameShell::class_letter_for_pi("fh2", car.current_pi) : car.class_letter;
    if (const int csm = sd.find("CLASS_SM", info); csm >= 0) {
      sc.hide(sd.find("CLASS_Gradient", csm));
      sc.text(sd.find("TEXT_PI", csm), std::to_string(car.current_pi));
      if (const int cln = sd.find("CLASS", csm); cln >= 0) sc.at(cln).texture = class_lg_texture(cls);
    }
    const std::string disp_lo = shift::core::lower_ascii(car.display_name);
    const bool is_awd = (disp_lo.find("quattro") != std::string::npos || disp_lo.find("bowler") != std::string::npos ||
                         disp_lo.find("awd") != std::string::npos || disp_lo.find("r8") != std::string::npos ||
                         disp_lo.find("huracan") != std::string::npos);
    const bool is_fwd =
        !is_awd && (disp_lo.find("civic") != std::string::npos || disp_lo.find("gti") != std::string::npos ||
                    disp_lo.find("focus") != std::string::npos || disp_lo.find("megane") != std::string::npos);
    sc.text(sd.find("TEXT_DRIVETRAIN", info), is_awd ? "AWD" : (is_fwd ? "FWD" : "RWD"));
    if (const int dt = sd.find("DRIVETRAIN", info); dt >= 0) {
      sc.show(dt, 1.0f);
      sc.at(dt).texture = is_awd ? "T:UI4/Common/Drivetrain_AWD_Front"
                                 : (is_fwd ? "T:UI4/Common/Drivetrain_FWD_Front" : "T:UI4/Common/Drivetrain_RWD_Front");
      sc.at(dt).tint = kWhite;
    }
    if (const int lg = sd.find("LOGO", info); lg >= 0) {
      std::string make_tok = car.make_name;
      std::replace(make_tok.begin(), make_tok.end(), ' ', '_');
      std::replace(make_tok.begin(), make_tok.end(), '-', '_');
      sc.at(lg).texture = "T:UI4/Logos/Manufacturer_Logos_LG/L_MAN_" + make_tok + "_Logo";
    }
    if (const auto* division = shift::games::fh2::Fh2Catalog::active_or_canonical().find_car_division(car.ordinal)) {
      sc.text(sd.find("TEXT_BUCKET_TITLE", info), "RACE DIVISION");
      sc.text(sd.find("TEXT_BUCKET", info), ctx.loc ? ctx.loc->resolve(division->name).value_or("") : division->name);
    } else {
      sc.hide(sd.find("BUCKET", info));
    }
    if (const int pr = sd.find("PRICE", info); pr >= 0) {
      if (buy_mode) {
        ui4kit::show_subtree_raised(sc, pr, 1.0f);
        sc.text(sd.find("TEXT_PRICE_TITLE", pr), "PRICE");
        sc.text(sd.find("TEXT_PRICE_CREDITS", pr), format_credits(int64_t(car.price_cr)));
        for (const char* th : {"Tokens_Stacker", "Token_Icon_white", "TEXT_PRICE_TOKENS", "TEXT_PRICE_DISCOUNT"})
          sc.hide(sd.find(th, pr));
      } else {
        sc.hide(pr);
      }
    }
  }
  static constexpr std::array<const char*, 5> kStatNames = {"SPEED", "HANDLING", "ACCELERATION", "LAUNCH", "BRAKING"};
  if (const int st = sd.find("STATS", cs); st >= 0) {
    ui4kit::show_subtree_raised(sc, st, 1.0f);
    for (int i = 0; i < 5; ++i) {
      const std::string bname =
          (i == 0) ? "CAR_STATS_PERFORMANCE_BARS" : ("CAR_STATS_PERFORMANCE_BARS" + std::to_string(i + 1));
      const int row = sd.find(bname, st);
      if (row < 0) continue;
      const float val = std::clamp(car.stats_0_10[size_t(i)], 0.0f, 10.0f);
      char vbuf[16];
      std::snprintf(vbuf, sizeof(vbuf), "%.1f", val);
      sc.text(sd.find("TEXT_NAME", row), kStatNames[size_t(i)]);
      sc.text(sd.find("TEXT_VALUE", row), vbuf);
      if (const int bar = sd.find("Bar", row); bar >= 0) ui4kit::show_subtree_raised(sc, bar, 1.0f);
      sc.hide(sd.find("Rectangle_Back", row));
      if (const int emp = sd.find("StatBarEmpty", row); emp >= 0) {
        const auto er = sd.rect(emp);
        sc.show(emp, 0.45f);
        sc.at(emp).tint = ui::rgba(140, 148, 162, 255);
        sc.at(emp).visible_width = (er[2] - er[0] > 20.0f) ? (er[2] - er[0]) : 170.0f;
      }
      if (const int fill = sd.find("StatBarFill", row); fill >= 0) {
        const auto fr = sd.rect(fill);
        const float full_w = (fr[2] - fr[0] > 20.0f) ? (fr[2] - fr[0]) : 170.0f;
        sc.show(fill, 1.0f);
        sc.at(fill).tint = kWhite;
        sc.at(fill).visible_width = std::max(2.0f, full_w * (val * 0.1f));
      }
    }
  }
  if (const int ct = sd.find("Car_Thumb_", cs); ct >= 0) {
    out_car_rect = sd.rect(ct);
    if (car.has_thumb) sc.hide(ct);
  }
}

bool draw_car_select_scene_common(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx,
                                  const std::vector<size_t>& list, size_t cursor, bool buy_mode,
                                  const std::string& title,
                                  const std::vector<std::pair<std::string, std::string>>& prompts, float fw, float fh,
                                  ui::List& out_ui) {
  constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);
  constexpr uint32_t kOrange = ui::rgba(242, 82, 29, 255);
  if (list.empty()) return false;
  const ShellCarEntry* cur = shell.catalog_car(list[std::min(cursor, list.size() - 1u)]);
  if (!cur) return false;
  SceneScreen sc("108_C_BUY_CARSELECT");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;

  sc.show(sc.node("BG_Fade"), 0.58f);
  for (const char* h : {"Timer", "BlackOut", "OnlineRoadtrip_Background", "PACK_NAME", "PRICE_INFO", "SPINNER"})
    sc.hide(sc.node(h));
  if (const int tt = sc.node("TitleTape"); tt >= 0) {
    sc.show(tt, 1.0f);
    const int grp = child(sd, tt, "Group"), prev = child(sd, grp, "TitleTapeText_Previous"),
              main = child(sd, grp, "TitleTapeText");
    if (grp >= 0) sc.show(grp, 1.0f);
    sc.hide(prev);
    sc.show(main, 1.0f);
    sc.text(main, title);
    if (prev >= 0 && main >= 0) sc.at(main).dx = sd.at(prev)[0] - sd.at(main)[0];
    ui4hud::fit_title_tape(sc, tt, title);
  }

  std::array<float, 4> hero_rect{404.0f, 228.0f, 878.0f, 500.0f};
  bind_car_select_showcase(sc, sd, *cur, ctx, buy_mode, hero_rect);

  struct SlotThumb {
    int node = -1, list_idx = -1;
    std::array<float, 4> rect{};
    const ShellCarEntry* car = nullptr;
  };
  std::vector<SlotThumb> slot_thumbs;
  const int clist = sc.node("CAR_LIST");
  float list_dx = 0.0f;
  if (clist >= 0) {
    sc.show(clist, 1.0f);
    sc.show(sd.find("Group", clist), 1.0f);
    if (const int s1 = sd.find("CAR_LIST_ITEM_1", clist); s1 >= 0) {
      const int bg1 = sd.find("Rectangle", s1);
      const float x1 = (bg1 >= 0) ? sd.rect(bg1)[0] : sd.at(s1)[0];
      if (x1 < 120.0f) sc.at(clist).dx = (list_dx = 240.0f - x1);
    }
  }
  const std::string active_media_lo = lower_ascii(shell.active_car_media());
  for (int slot = 0; slot < 15; ++slot) {
    const int item = (clist >= 0) ? sd.find("CAR_LIST_ITEM_" + std::to_string(slot), clist) : -1;
    if (item < 0) continue;
    if (slot >= 6) {
      sc.hide(item);
      continue;
    }
    const int list_i = int(cursor) - 1 + slot;
    ui4kit::show_subtree_raised(sc, item, 1.0f);
    sc.hide(sd.find("CLUB_IMAGE", item));
    if (list_i < 0 || size_t(list_i) >= list.size()) {
      for (const char* h : {"Icons", "HL_Orange", "CAR_IMAGE_NEW"}) sc.hide(sd.find(h, item));
      if (const int bg = sd.find("Rectangle", item); bg >= 0) sc.at(bg).tint = ui::rgba(110, 114, 118, 200);
      continue;
    }
    const bool is_sel = (slot == 1);
    const ShellCarEntry* c = shell.catalog_car(list[size_t(list_i)]);
    const bool is_eq = (c != nullptr && lower_ascii(c->media_name) == active_media_lo);
    if (const int icons = sd.find("Icons", item); icons >= 0) {
      if (const int eq = is_eq ? sd.find("Icon_1", icons) : -1; eq >= 0) {
        sc.show(icons, 1.0f);
        ui4kit::hide_siblings_except(sc, icons, std::array<int, 1>{eq});
        sc.show(eq, 1.0f);
      } else
        sc.hide(icons);
    }
    if (const int hl = sd.find("HL_Orange", item); hl >= 0) {
      if (is_sel)
        sc.show(hl, 1.0f), sc.at(hl).tint = kOrange;
      else
        sc.hide(hl);
    }
    if (const int sh = sd.find("Shadow", item); sh >= 0) sc.show(sh, is_sel ? 0.85f : 0.40f);
    const int img = sd.find("CAR_IMAGE_NEW", item);
    std::array<float, 4> ir = (img >= 0) ? sd.rect(img) : std::array<float, 4>{};
    if (img >= 0 && c && c->has_thumb) sc.hide(img);
    slot_thumbs.push_back({item, list_i, ir, c});
  }

  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  const int drawn = sc.draw(out_ui, f);
  if (cur->has_thumb && hero_rect[2] > hero_rect[0] && hero_rect[3] > hero_rect[1])
    out_ui.image(f.x(hero_rect[0]), f.y(hero_rect[1]), f.x(hero_rect[2]), f.y(hero_rect[3]), cur->thumb_uv, kWhite);
  for (const auto& st : slot_thumbs) {
    (void)ui4kit::emit_scene_hit(out_ui, sd, f, st.node, ui::kHitRow, st.list_idx, list_dx, 0.0f, 1.0f);
    if (st.car && st.car->has_thumb && st.rect[2] > st.rect[0] && st.rect[3] > st.rect[1]) {
      out_ui.image(f.x(st.rect[0] + list_dx), f.y(st.rect[1]), f.x(st.rect[2] + list_dx), f.y(st.rect[3]),
                   st.car->thumb_uv, kWhite);
    }
  }
  draw_fh2_help_bar(out_ui, fw, fh, prompts);
  return drawn > 0;
}

}  // namespace

bool draw_fh2_retail_buy_car_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                   ui::List& out_ui) {
  const bool buy_mode = shell.garage_buy_mode();
  std::vector<size_t> vis = shell.visible_garage_indices();
  if (vis.empty()) return false;
  if (buy_mode) {
    std::stable_sort(vis.begin(), vis.end(), [&](size_t a, size_t b) {
      const auto* ca = shell.catalog_car(a);
      const auto* cb = shell.catalog_car(b);
      const int pa = ca ? ca->current_pi : 999, pb = cb ? cb->current_pi : 999;
      if (pa != pb) return pa < pb;
      return (ca ? ca->make_name : "") < (cb ? cb->make_name : "");
    });
  }
  const size_t cursor = std::min(shell.garage_cursor(), vis.size() - 1u);
  const std::string title = buy_mode ? "BUY CAR" : "MY CARS";
  const std::vector<std::pair<std::string, std::string>> prompts = {
      {"A", "Select"},
      {"B", "Back"},
      {"DPAD", "Toggle"},
      {"X", "Sort"},
      {"Y", buy_mode ? "Show Affordable Cars" : "Filter Make"},
      {"RT", "Filter"},
  };
  return draw_car_select_scene_common(shell, ctx, vis, cursor, buy_mode, title, prompts, fw, fh, out_ui);
}

void draw_fh2_retail_my_cars_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx,
                                   const Fh2GarageFlowState& gf, float fw, float fh, ui::List& out_ui) {
  const std::vector<size_t> owned = collect_fh2_owned_garage_order(shell);
  if (owned.empty()) return;
  const size_t cursor = std::min(gf.my_cars_cursor, owned.size() - 1u);
  const std::vector<std::pair<std::string, std::string>> prompts =
      gf.my_cars_action_open ? std::vector<std::pair<std::string, std::string>>{}
                             : std::vector<std::pair<std::string, std::string>>{
                                   {"A", "Select"}, {"B", "Back"}, {"DPAD", "Toggle"}, {"X", "Sort"}, {"RT", "Filter"}};
  (void)draw_car_select_scene_common(shell, ctx, owned, cursor, false, "MY CARS", prompts, fw, fh, out_ui);
  if (gf.my_cars_action_open) {
    ui4kit::ModalSpec ms{.title = "SELECT AN ACTION",
                         .options = {"GET IN CAR", "VIEW CAR", "SELL CAR", "VIEW HISTORY"},
                         .selected_option = std::clamp(gf.my_cars_action_cursor, 0, 3),
                         .prompts = {{"A", "Select"}, {"B", "Cancel"}}};
    (void)ui4kit::draw_retail_popup_menu(out_ui, ms, fw, fh, 1.0f / 60.0f);
  }
}

}  // namespace fh2ui
}  // namespace carview
