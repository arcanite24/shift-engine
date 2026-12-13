#include "titles/fh2/fh2_garage_flow.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "garage/tuning.h"
#include "runtime/game_session.h"
#include "runtime/session_post.h"
#include "scene_screen.h"
#include "screens/shell_host.h"
#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_freeroam_activities.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_retail_ui_internal.h"
#include "ui/ui4_scene_toolkit.h"
#include "wave_d_physics_bridge.h"

namespace carview {
namespace fh2ui {
namespace {

constexpr uint32_t kYellow = ui::rgba(246, 237, 38, 255);
constexpr uint32_t kInk = ui::rgba(20, 22, 26, 255);
constexpr uint32_t kWhite = ui::rgba(255, 255, 255, 255);

constexpr double kGarageTransitionFloorSec = Ui4WorkTransition::kDefaultMinDisplaySec;

struct PadButtons {
  bool a = false, b = false, x = false, l = false, r = false, u = false, d = false, lb = false, rb = false,
       start = false;
};

bool decode_pad_event(const SDL_Event& ev, PadButtons& out) {
  const bool kd = (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat);
  const bool pd = (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
  if (!kd && !pd) return false;
  const auto k = kd ? ev.key.key : 0;
  const auto b = pd ? ev.gbutton.button : 0;
  out.a = (pd && b == SDL_GAMEPAD_BUTTON_SOUTH) || (kd && (k == SDLK_RETURN || k == SDLK_KP_ENTER));
  out.b = (pd && b == SDL_GAMEPAD_BUTTON_EAST) || (kd && (k == SDLK_ESCAPE || k == SDLK_BACKSPACE));
  out.x = (pd && b == SDL_GAMEPAD_BUTTON_WEST) || (kd && k == SDLK_X);
  out.l = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) || (kd && (k == SDLK_LEFT || k == SDLK_A));
  out.r = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || (kd && (k == SDLK_RIGHT || k == SDLK_D));
  out.u = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_UP) || (kd && (k == SDLK_UP || k == SDLK_W));
  out.d = (pd && b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) || (kd && (k == SDLK_DOWN || k == SDLK_S));
  out.lb = (pd && b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || (kd && k == SDLK_Q);
  out.rb = (pd && b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) || (kd && k == SDLK_E);
  out.start = (pd && b == SDL_GAMEPAD_BUTTON_START);
  return true;
}

void prefetch_owned_thumbs(GameSession& s, const std::vector<size_t>& owned) {
  const size_t lim = std::min<size_t>(owned.size(), 12u);
  for (size_t i = 0; i < lim; ++i) (void)s.ensure_shell_car_artwork(owned[i]);
}

int default_auto_class_for_pi(int pi) {
  return std::clamp(shift::catalog::class_id_for_shown_pi(pi, shift::catalog::fh2_default_pi_class_bands()), 0, 4);
}

std::array<float, 3> swatch_grid_rgb(int col, int row, const Showroom* showroom) {
  if (showroom && !showroom->colours().empty()) {
    const auto& colours = showroom->colours();
    const auto rgb = colours[size_t(row * 24 + col) % colours.size()].rgb;
    return {float((rgb >> 16) & 255u) / 255.0f, float((rgb >> 8) & 255u) / 255.0f, float(rgb & 255u) / 255.0f};
  }
  if (col <= 0) {
    const float g = std::clamp(0.04f + float(row) * (0.94f / 9.0f), 0.0f, 1.0f);
    return {g, g, g};
  }
  const float hue = float(col - 1) * (360.0f / 23.0f);
  const float sat = (row <= 5) ? 0.94f : std::clamp(0.94f - float(row - 5) * 0.16f, 0.24f, 0.94f);
  const float val = (row <= 5) ? std::clamp(0.20f + float(row) * 0.16f, 0.20f, 1.0f) : 1.0f;
  const float c = val * sat;
  const float hp = std::fmod(std::max(0.0f, hue), 360.0f) / 60.0f;
  const float x = c * (1.0f - std::fabs(std::fmod(hp, 2.0f) - 1.0f));
  const int sec = std::clamp(int(hp), 0, 5);
  const std::array<std::array<float, 3>, 6> kRgb = {{{c, x, 0}, {x, c, 0}, {0, c, x}, {0, x, c}, {x, 0, c}, {c, 0, x}}};
  const float m = val - c;
  return {std::clamp(kRgb[size_t(sec)][0] + m, 0.0f, 1.0f), std::clamp(kRgb[size_t(sec)][1] + m, 0.0f, 1.0f),
          std::clamp(kRgb[size_t(sec)][2] + m, 0.0f, 1.0f)};
}

void draw_with_player_bar(SceneScreen& sc, const Fh2RetailMenuContext& ctx, ui::List& l, const SceneFrame& f) {
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  (void)sc.draw(l, f);
}
void draw_hub_landing(ui::List& l, const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw, float fh) {
  SceneScreen sc("Anth_DestinationHub");
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  ui4kit::GridMenuConfig cfg{};
  cfg.title_main = upper_utf8(gf.hub_name.empty() ? "SISTERON" : gf.hub_name);
  cfg.selected_tile = std::clamp(gf.hub_landing_cursor, 0, 2);
  cfg.bg_fade_alpha = 0.46f;
  cfg.tiles = {
      {"PROGRESS", "", "", 0u, kWhite, 0u, 320.0f, true, 0},
      {"PC SETTINGS", "", "", 0u, kInk, 0u, 320.0f, true, 1},
      {"GARAGE", "", "", 0u, kInk, 0u, 154.0f, true, 2},
  };
  std::vector<int> tile_nodes;
  (void)ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes);
  if (!tile_nodes.empty()) {
    sc.hide(sd.find("White_BG", tile_nodes[0]));
    const std::string hlo = shift::core::lower_ascii(gf.hub_name);
    const char* htok = (hlo.find("nice") != std::string::npos)          ? "Nice"
                       : (hlo.find("montellino") != std::string::npos)  ? "Montellino"
                       : (hlo.find("castelletto") != std::string::npos) ? "Castelletto"
                       : (hlo.find("giovanni") != std::string::npos)    ? "SanGiovanni"
                       : (hlo.find("martin") != std::string::npos)      ? "SaintMartin"
                                                                        : "Sisteron";
    if (const int ph = sd.find("Hub_OnlineRoadtrip_372x183", tile_nodes[0]); ph >= 0) {
      sc.show(ph, 1.0f);
      sc.at(ph).texture = std::string("T:UI4/Anthem/DestinationImages/Images_372x183/Dest_") + htok + "_372x183";
      sc.at(ph).tint = kWhite;
    }
    if (const int st = sd.find("STATS", tile_nodes[0]); st >= 0) {
      sc.show(st, 1.0f);
      const int ev_total = (ctx.hub_events_total > 0) ? ctx.hub_events_total : std::max(1, ctx.championships_total);
      const int ev_done = (ctx.hub_events_total > 0) ? std::clamp(ctx.hub_events_completed, 0, ev_total)
                                                     : std::max(0, ctx.championships_won);
      const std::string done_s = std::to_string(ev_done), max_s = std::to_string(ev_total);
      if (const int tn = sd.find("Stats_Title_Text", st); tn >= 0) {
        sc.show(tn, 1.0f), sc.text(tn, "EVENTS\nCOMPLETE");
        const float bw = sd.text_width(tn) > 16.0f ? sd.text_width(tn) : 57.0f;
        const float mw = std::max(sd.measure(tn, "EVENTS"), sd.measure(tn, "COMPLETE"));
        if (mw > bw && mw > 1.0f) sc.at(tn).scale = std::clamp(bw / mw, 0.65f, 1.0f);
      }
      for (const auto& [nm, val] : std::array<std::pair<const char*, const char*>, 3>{{
               {"Stats_Completed_Number_Text", done_s.c_str()},
               {"Stats_Slash_Text", "/"},
               {"Stats_Max_Number_Text", max_s.c_str()},
           }})
        if (const int tn = sd.find(nm, st); tn >= 0) sc.show(tn, 1.0f), sc.text(tn, val);
    }
  }
  if (tile_nodes.size() >= 2u) {
    sc.hide(sd.find("White_BG", tile_nodes[1]));
    const int pho = sd.find("Pause_Home_Online", tile_nodes[1]);
    if (pho >= 0) sc.at(pho).dz = 20.0f;
    if (const int bt = sd.find("Button_Text", tile_nodes[1]); bt >= 0) {
      sc.at(bt).dz = -2.0f;
      if (pho >= 0) sc.at(bt).dy = (sd.rect(pho)[1] + 20.0f) - sd.at(bt)[1];
    }
    sc.hide(sd.find("FriendsOnline_Group", tile_nodes[1]));
  }
  for (size_t i = 0; i < tile_nodes.size(); ++i) {
    const int hl = sd.find("Orange_HL", tile_nodes[i]);
    if (hl < 0) continue;
    sc.at(hl).dz = -24.0f;
    const int ref = (i == 0u)
                        ? sd.find("Hub_OnlineRoadtrip_372x183", tile_nodes[i])
                        : (i == 1u ? sd.find("Pause_Home_Online", tile_nodes[i]) : sd.find("White_BG", tile_nodes[i]));
    if (ref >= 0) {
      const auto br = sd.rect(ref), hr = sd.rect(hl);
      if (br[2] > br[0] + 8.0f && hr[2] > hr[0] + 1.0f) {
        const float hl_h = std::clamp(hr[3] - hr[1], 4.0f, 10.0f);
        sc.at(hl).stretch_x = (br[2] - br[0]) / (hr[2] - hr[0]);
        sc.at(hl).dx = 0.5f * (br[0] + br[2]) - 0.5f * (hr[0] + hr[2]);
        sc.at(hl).dy = (br[3] - hl_h) - hr[1];
      }
    }
  }
  draw_with_player_bar(sc, ctx, l, f);
  ui4kit::emit_grid_menu_hits(l, sd, f, tile_nodes, cfg.tiles);
  draw_fh2_help_bar(l, fw, fh, {{"A", "Select"}, {"B", "Resume"}});
}

void draw_garage_4tile(ui::List& l, const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw, float fh,
                       bool draw_footer = true) {
  SceneScreen sc("Anth_Garage");
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  ui4kit::GridMenuConfig cfg{};
  cfg.title_prefix = (gf.has_swapped_car || gf.in_workshop_bay)
                         ? "SELECT CAR /"
                         : (upper_utf8(gf.hub_name.empty() ? "SISTERON" : gf.hub_name) + " /");
  cfg.title_main = "GARAGE";
  cfg.selected_tile = std::clamp(gf.garage_menu_cursor, 0, 3);
  cfg.bg_fade_alpha = gf.in_workshop_bay ? 0.28f : 0.48f;
  cfg.tiles = {
      {"PAINT SHOP", "", "T:UI4/Anthem/Pause_PaintJobs_372x372", kWhite, kWhite, 0u, 158.0f, true, 0},
      {"UPGRADES", "", "", 0u, kInk, 0u, 158.0f, true, 1},
      {"MY CARS", "", "", 0u, kInk, 0u, 158.0f, true, 2},
      {"BARN FINDS", "", "", 0u, kInk, 0u, 158.0f, true, 3},
  };
  std::vector<int> tile_nodes;
  (void)ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes);
  if (!tile_nodes.empty()) sc.hide(sd.find("MenuIcon_Garage", tile_nodes[0]));
  static constexpr std::array<std::pair<const char*, const char*>, 3> kGarIcons = {{
      {"MenuIcon_Paint", "T:UI4/Anthem/MenuIcon_Upgrades"},
      {"MenuIcon_ChangeCar", "T:UI4/Anthem/MenuIcon_ChangeCar"},
      {"MenuIcon_BarnFinds", "T:UI4/Anthem/MenuIcon_BarnFinds"},
  }};
  for (size_t i = 0; i < kGarIcons.size() && (i + 1u) < tile_nodes.size(); ++i) {
    if (const int ic = sd.find(kGarIcons[i].first, tile_nodes[i + 1u]); ic >= 0)
      sc.show(ic, 1.0f), sc.at(ic).texture = kGarIcons[i].second, sc.at(ic).tint = kWhite;
  }
  draw_with_player_bar(sc, ctx, l, f);
  ui4kit::emit_grid_menu_hits(l, sd, f, tile_nodes, cfg.tiles);
  if (draw_footer) draw_fh2_help_bar(l, fw, fh, {{"A", "Select"}, {"B", "Back"}});
}

void draw_upgrades_3tile(ui::List& l, const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                         float fh) {
  SceneScreen sc("Anth_Garage");
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  ui4kit::GridMenuConfig cfg{};
  cfg.title_prefix = "GARAGE /";
  cfg.title_main = "UPGRADES";
  cfg.selected_tile = std::clamp(gf.upgrades_menu_cursor, 0, 2);
  cfg.bg_fade_alpha = gf.in_workshop_bay ? 0.25f : 0.46f;
  cfg.tiles = {
      {"AUTO UPGRADE", "", "", 0u, kInk, 0u, 158.0f, true, 0},
      {"CUSTOM UPGRADE", "", "", 0u, kInk, 0u, 158.0f, true, 1},
      {"MY UPGRADE SETUPS", "", "T:UI4/Anthem/Upgrade_Image_Cars1", kWhite, kWhite, 0u, 158.0f, true, 2},
  };
  std::vector<int> tile_nodes;
  (void)ui4kit::bind_retail_grid_menu(sc, cfg, &tile_nodes);
  if (!tile_nodes.empty())
    if (const int ic = sd.find("MenuIcon_Garage", tile_nodes[0]); ic >= 0)
      sc.show(ic, 1.0f), sc.at(ic).texture = "T:UI4/Anthem/MenuIcon_UpgradeAuto", sc.at(ic).tint = kWhite;
  if (tile_nodes.size() >= 2u)
    if (const int ic = sd.find("MenuIcon_Paint", tile_nodes[1]); ic >= 0)
      sc.show(ic, 1.0f), sc.at(ic).texture = "T:UI4/Anthem/MenuIcon_UpgradeCustom", sc.at(ic).tint = kWhite;
  if (tile_nodes.size() >= 3u) sc.hide(sd.find("MenuIcon_ChangeCar", tile_nodes[2]));
  draw_with_player_bar(sc, ctx, l, f);
  ui4kit::emit_grid_menu_hits(l, sd, f, tile_nodes, cfg.tiles);
  draw_fh2_help_bar(l, fw, fh, {{"A", "Select"}, {"B", "Back"}});
}

void draw_auto_upgrade_info(ui::List& l, float fw, float fh) {
  ui4kit::ModalSpec ms{};
  ms.title = "AUTO UPGRADE";
  ms.message =
      "Auto Upgrade will automatically upgrade your car to the PI Class you choose giving you less time in the garage "
      "and more time on the road.";
  ms.prompts = {{"A", "Ok"}, {"B", "Cancel"}, {"X", "Don't Show Message Again"}};
  (void)ui4kit::draw_retail_message_modal(l, ms, fw, fh, 1.0f / 60.0f);
}

void draw_paint_color_select(ui::List& l, const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf,
                             const Showroom* showroom, float fw, float fh) {
  SceneScreen sc("114_C_BUY_BUYCAR_COLOR");
  if (!sc.ok()) sc = SceneScreen("501_C_LIV_COLOR");
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  sc.hide(sc.node("BUY_CAR_INFO"));
  sc.hide(sc.node("PlayerCredits"));
  static constexpr std::array<const char*, 5> kTabs = {"NORMAL COLORS", "METALLIC COLORS", "MATTE COLORS",
                                                       "SPECIAL COLORS", "MANUFACTURER COLORS"};
  const int cur_tab = std::clamp(gf.paint_tab, 0, 4);
  if (const int tc = sc.node("TAB_CONTROL"); tc >= 0) {
    sc.show(tc, 1.0f);
    sc.show(child(sd, tc, "GROUP_LB"), 1.0f);
    sc.show(child(sd, tc, "GROUP_RB"), 1.0f);
    const int items = child(sd, tc, "GROUP_ITEMS");
    for (int i = 0; i < 5; ++i) {
      const int tn = child(sd, items, "Tab_" + std::to_string(i + 1));
      if (tn < 0) continue;
      sc.show(tn, 1.0f);
      sc.hide(child(sd, tn, "Notification"));
      const bool sel = (i == cur_tab);
      if (const int bg = child(sd, tn, "TabBg"); bg >= 0) sc.at(bg).tint = sel ? kYellow : ui::rgba(24, 28, 34, 232);
      if (const int tx = child(sd, tn, "Text_Tab"); tx >= 0) {
        sc.text(tx, kTabs[size_t(i)]);
        sc.at(tx).tint = sel ? kInk : kWhite;
      }
    }
  }
  const int focus_idx = std::clamp(gf.paint_row, 0, 9) * 24 + std::clamp(gf.paint_col, 0, 23);
  for (int idx = 0; idx < 240; ++idx) {
    const std::string cname = (idx == 0) ? "C_BUY_CAR_PAINT_CHIP" : ("C_BUY_CAR_PAINT_CHIP" + std::to_string(idx + 1));
    const int chip = sc.node(cname);
    if (chip < 0) continue;
    sc.show(chip, 1.0f);
    const auto rgb = swatch_grid_rgb(idx % 24, idx / 24, cur_tab == 4 ? showroom : nullptr);
    const uint32_t col = ui::rgba(uint8_t(rgb[0] * 255.0f), uint8_t(rgb[1] * 255.0f), uint8_t(rgb[2] * 255.0f), 255);
    if (const int pc = child(sd, chip, "PRIMARY_COLOR"); pc >= 0) sc.at(pc).tint = col;
    sc.show(child(sd, chip, "FOCUS"), idx == focus_idx ? 1.0f : 0.0f);
  }
  draw_with_player_bar(sc, ctx, l, f);
  draw_fh2_yellow_breadcrumb(l, fw, fh, 52.0f, 76.0f, 412.0f, "PAINT SHOP / ", "COLOR SELECT");
  draw_fh2_help_bar(l, fw, fh, {{"A", "Ok"}, {"B", "Back"}, {"START", "Save"}});
}

void draw_leaving_garage_modal(ui::List& l, const Fh2RetailMenuContext& ctx, const Fh2GarageFlowState& gf, float fw,
                               float fh) {
  draw_garage_4tile(l, ctx, gf, fw, fh, /*draw_footer=*/false);
  const ui4kit::ModalSpec ms{.title = "LEAVING GARAGE",
                             .message = "Are you sure you want to leave the Garage?",
                             .prompts = {{"A", "Ok"}, {"B", "Cancel"}}};
  (void)ui4kit::draw_retail_message_modal(l, ms, fw, fh, 1.0f / 60.0f);
}

int saved_paint_tab(const shift::games::fh2::Fh2OpenWorldSession* session) {
  const auto* car = session ? session->garage().find(session->garage().selected) : nullptr;
  if (!car || !car->slots.contains("ShellPaintFinish")) return 1;
  return int(std::clamp<int64_t>(car->slots.at("ShellPaintFinish"), 0, 4));
}

void show_workshop_paint(GameSession& s, const std::array<float, 3>& rgb, int tab) {
  if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
  s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb, paint_finish_for_slot_tab(tab));
}

void handle_hub_and_garage_menu_input(Fh2GarageFlowState& gf, GameSession& s, const PadButtons& p) {
  if (gf.phase == Fh2GaragePhase::kHubLanding) {
    if (p.r)
      gf.hub_landing_cursor = 2;
    else if (p.l && gf.hub_landing_cursor == 2)
      gf.hub_landing_cursor = 0;
    else if (p.d && gf.hub_landing_cursor == 0)
      gf.hub_landing_cursor = 1;
    else if (p.u && gf.hub_landing_cursor == 1)
      gf.hub_landing_cursor = 0;
    else if (p.b)
      gf.phase = Fh2GaragePhase::kNone;
    else if (p.a) {
      if (gf.hub_landing_cursor == 2) {
        gf.phase = Fh2GaragePhase::kGarageMenu;
        gf.garage_menu_cursor = 0;
        if (auto* bridge = active_fh2_audio_adapter(); bridge && bridge->engine())
          bridge->engine()->audio_engine().trigger_vo("GarageGreet");
      } else if (gf.hub_landing_cursor == 0) {
        gf.phase = Fh2GaragePhase::kNone;
        s.sys.game_shell.open(ShellScreen::kEventPicker);
      } else {
        gf.phase = Fh2GaragePhase::kNone;
        s.open_engine_settings_menu(false);
      }
    }
    return;
  }
  if (p.l)
    gf.garage_menu_cursor = std::max(0, gf.garage_menu_cursor - 1);
  else if (p.r)
    gf.garage_menu_cursor = std::min(3, gf.garage_menu_cursor + 1);
  else if (p.b) {
    gf.phase = gf.in_workshop_bay ? Fh2GaragePhase::kLeavingGarageModal : Fh2GaragePhase::kHubLanding;
    if (!gf.in_workshop_bay) gf.hub_landing_cursor = 2;
  } else if (p.a) {
    if (gf.garage_menu_cursor == 0) {
      gf.entered_workshop_paint = true;
      gf.workshop_target_phase = Fh2GaragePhase::kPaintColorSelect;
      gf.phase = gf.in_workshop_bay ? Fh2GaragePhase::kPaintColorSelect : Fh2GaragePhase::kWorkshopLoading;
      if (gf.phase == Fh2GaragePhase::kWorkshopLoading) gf.load_tx.begin(kGarageTransitionFloorSec);
    } else if (gf.garage_menu_cursor == 1) {
      gf.phase = Fh2GaragePhase::kUpgradesMenu;
      gf.upgrades_menu_cursor = 0;
    } else if (gf.garage_menu_cursor == 2) {
      prefetch_owned_thumbs(s, collect_fh2_owned_garage_order(s.sys.game_shell));
      gf.phase = Fh2GaragePhase::kMyCarsBrowser;
      gf.my_cars_action_open = false;
      gf.my_cars_cursor = 0u;
    } else {
      if (!gf.in_workshop_bay) gf.phase = Fh2GaragePhase::kNone;
      s.sys.game_shell.open(ShellScreen::kEventPicker);
    }
  }
}

bool try_sell_my_cars_selection(Fh2GarageFlowState& gf, const GameSession& s,
                                shift::games::fh2::Fh2OpenWorldSession* sess, const std::vector<size_t>& owned) {
  if (!sess || owned.size() <= 1u || gf.my_cars_cursor >= owned.size()) return false;
  const ShellCarEntry* c = s.sys.game_shell.catalog_car(owned[gf.my_cars_cursor]);
  if (!c) return false;
  auto& g = sess->garage();
  const auto it = std::ranges::find(g.cars, int64_t(c->ordinal), &garage::Car::car_id);
  if (it == g.cars.end() || it->id == g.selected) return false;
  int64_t cr = sess->progression().credits();
  const auto sr = garage::sell_car(g, it->id, int64_t(c->price_cr), cr);
  if (!sr.ok) return false;
  if (sr.payout > 0) sess->progression().add_credits(sr.payout, false);
  if (gf.my_cars_cursor > 0u && gf.my_cars_cursor + 1u >= owned.size()) --gf.my_cars_cursor;
  return true;
}

bool handle_my_cars_input(Fh2GarageFlowState& gf, GameSession& s, shift::games::fh2::Fh2OpenWorldSession* sess,
                          const PadButtons& p) {
  const auto owned = collect_fh2_owned_garage_order(s.sys.game_shell);
  if (gf.my_cars_action_open) {
    if (p.u)
      gf.my_cars_action_cursor = std::max(0, gf.my_cars_action_cursor - 1);
    else if (p.d)
      gf.my_cars_action_cursor = std::min(3, gf.my_cars_action_cursor + 1);
    else if (p.b)
      gf.my_cars_action_open = false;
    else if (p.a) {
      const int act = gf.my_cars_action_cursor;
      gf.my_cars_action_open = false;
      if (act == 0 && gf.my_cars_cursor < owned.size()) {
        if (const ShellCarEntry* c = s.sys.game_shell.catalog_car(owned[gf.my_cars_cursor])) {
          gf.pending_swap_media = c->media_name, gf.phase = Fh2GaragePhase::kSwapLoading;
          gf.load_tx.begin(kGarageTransitionFloorSec);
        }
      } else if (act == 2) {
        return try_sell_my_cars_selection(gf, s, sess, owned);
      }
    }
    return false;
  }
  if (p.l && gf.my_cars_cursor > 0u)
    --gf.my_cars_cursor;
  else if (p.r && gf.my_cars_cursor + 1u < owned.size())
    ++gf.my_cars_cursor;
  else if (p.b) {
    if (gf.opened_from_pause) {
      gf.phase = Fh2GaragePhase::kNone;
      s.sys.ui4_host.set_screen(MultiGameUiScreen::kPause);
    } else {
      gf.phase = Fh2GaragePhase::kGarageMenu;
      gf.garage_menu_cursor = 2;
    }
  } else if (p.a && gf.my_cars_cursor < owned.size()) {
    const ShellCarEntry* c = s.sys.game_shell.catalog_car(owned[gf.my_cars_cursor]);
    const std::string act_lo = shift::core::lower_ascii(s.sys.game_shell.active_car_media());
    if (c && shift::core::lower_ascii(c->media_name) != act_lo) {
      gf.my_cars_action_open = true;
      gf.my_cars_action_cursor = 0;
    } else {
      gf.phase = gf.opened_from_pause ? Fh2GaragePhase::kNone : Fh2GaragePhase::kGarageMenu;
    }
  }
  return false;
}

bool swap_owned_car(GameSession& s, std::string_view media, shift::games::fh2::Fh2OpenWorldSession& session,
                    shift::games::fh2::Fh2RetailProfileMirror& mirror) {
  const auto* target = s.catalog ? s.catalog->find_car_by_media(media) : nullptr;
  if (!target) return false;
  const auto previous = session.garage().selected;
  const auto previous_paint = session.active_paint_rgb();
  if (!session.select_owned_car(target->id)) return false;
  const auto previous_tune = s.sys.tuning;
  s.sys.tuning = {};
  if (!s.hot_swap_player_car(media, /*apply_shell_upgrades=*/true)) {
    s.sys.tuning = previous_tune;
    session.garage().selected = previous;
    session.set_active_paint_rgb(previous_paint);
    return false;
  }
  if (auto it = session.car_tunes().find(session.garage().selected); it != session.car_tunes().end())
    garage::sanitize_motorsport_tuning(it->second, s.sys.player_stock_params);
  apply_fh2_saved_car_upgrades_and_tune(s, session.export_save_state(), mirror);
  if (session.active_paint_rgb()[0] >= 0.0f)
    show_workshop_paint(s, session.active_paint_rgb(), saved_paint_tab(&session));
  if (!session.car_tunes().contains(session.garage().selected))
    sync_tuning_defaults_from_car_params(s.sys.base_params, s.sys.tuning);
  s.sys.game_shell.set_tuning(s.sys.tuning);
  s.rebuild_player_vehicle_preserving_pose();
  return true;
}

}  // namespace

std::vector<size_t> collect_fh2_owned_garage_order(const MultiGameShell& shell) {
  std::vector<size_t> out;
  const size_t n = shell.catalog_car_count();
  for (size_t i = 0; i < n; ++i) {
    if (const ShellCarEntry* c = shell.catalog_car(i); c && c->owned) out.push_back(i);
  }
  const std::string act_lo = shift::core::lower_ascii(shell.active_car_media());
  std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) {
    const auto* ca = shell.catalog_car(a);
    const auto* cb = shell.catalog_car(b);
    const bool aa = ca && shift::core::lower_ascii(ca->media_name) == act_lo;
    const bool ab = cb && shift::core::lower_ascii(cb->media_name) == act_lo;
    if (aa != ab) return aa;
    const int pa = ca ? ca->current_pi : 999, pb = cb ? cb->current_pi : 999;
    if (pa != pb) return pa < pb;
    return (ca ? ca->make_name : "") < (cb ? cb->make_name : "");
  });
  return out;
}

void open_fh2_hub_landing_menu(Fh2GarageFlowState& gf, std::string_view hub_name) {
  gf.phase = Fh2GaragePhase::kHubLanding;
  gf.phase_elapsed_s = 0.0;
  gf.hub_name = hub_name.empty() ? "SISTERON" : std::string(hub_name);
  gf.hub_landing_cursor = 0;
  gf.opened_from_pause = false;
  gf.my_cars_action_open = false;
}

void open_fh2_my_cars_from_pause(Fh2GarageFlowState& gf, GameSession& s) {
  prefetch_owned_thumbs(s, collect_fh2_owned_garage_order(s.sys.game_shell));
  gf.phase = Fh2GaragePhase::kMyCarsBrowser;
  gf.phase_elapsed_s = 0.0;
  gf.opened_from_pause = true;
  gf.my_cars_action_open = false;
  gf.my_cars_cursor = 0u;
}

}  // namespace fh2ui

bool Fh2SessionDirector::handle_garage_flow_sdl_event(GameSession& s, const SDL_Event& ev) {
  auto& gf = garage_flow_;
  if (!gf.is_active()) return false;
  if (gf.is_loading() || gf.phase == Fh2GaragePhase::kAutoUpgradeSaving) return true;
  fh2ui::PadButtons p{};
  if (!fh2ui::decode_pad_event(ev, p)) return false;
  if (gf.phase == Fh2GaragePhase::kHubLanding || gf.phase == Fh2GaragePhase::kGarageMenu) {
    fh2ui::handle_hub_and_garage_menu_input(gf, s, p);
    if (p.a && gf.workshop_target_phase == Fh2GaragePhase::kPaintColorSelect &&
        (gf.phase == Fh2GaragePhase::kPaintColorSelect || gf.phase == Fh2GaragePhase::kWorkshopLoading)) {
      gf.saved_paint_rgb = s.sys.car_paints.empty() ? s.livery_base_paint : s.sys.car_paints[0];
      gf.paint_tab = gf.saved_paint_tab = fh2ui::saved_paint_tab(fh2_session_.get());
      fh2ui::show_workshop_paint(s, gf.saved_paint_rgb, gf.saved_paint_tab);
    }
  } else if (gf.phase == Fh2GaragePhase::kMyCarsBrowser) {
    if (fh2ui::handle_my_cars_input(gf, s, fh2_session_.get(), p)) {
      sync_garage_ownership_to_shell(s), sync_shell_and_map_state(s);
      if (!s.cfg->no_save) queue_async_save(s);
    }
  } else if (gf.phase == Fh2GaragePhase::kUpgradesMenu) {
    if (p.l)
      gf.upgrades_menu_cursor = std::max(0, gf.upgrades_menu_cursor - 1);
    else if (p.r)
      gf.upgrades_menu_cursor = std::min(2, gf.upgrades_menu_cursor + 1);
    else if (p.b) {
      gf.phase = Fh2GaragePhase::kGarageMenu;
      gf.garage_menu_cursor = 1;
    } else if (p.a) {
      gf.entered_workshop_paint = false;
      gf.workshop_target_phase = (gf.upgrades_menu_cursor == 0)
                                     ? (gf.auto_upgrade_info_dismissed ? Fh2GaragePhase::kAutoUpgradeClasses
                                                                       : Fh2GaragePhase::kAutoUpgradeInfo)
                                     : Fh2GaragePhase::kCustomUpgradeCats;
      gf.auto_class_cursor = fh2ui::default_auto_class_for_pi(s.sys.game_shell.active_car_pi());
      gf.phase = gf.in_workshop_bay ? gf.workshop_target_phase : Fh2GaragePhase::kWorkshopLoading;
      if (gf.phase == Fh2GaragePhase::kWorkshopLoading) gf.load_tx.begin(fh2ui::kGarageTransitionFloorSec);
    }
  } else if (gf.phase == Fh2GaragePhase::kAutoUpgradeInfo) {
    if (p.b)
      gf.phase = Fh2GaragePhase::kUpgradesMenu;
    else if (p.a || p.x) {
      if (p.x) gf.auto_upgrade_info_dismissed = true;
      gf.auto_class_cursor = fh2ui::default_auto_class_for_pi(s.sys.game_shell.active_car_pi());
      gf.phase = Fh2GaragePhase::kAutoUpgradeClasses;
    }
  } else if (gf.phase == Fh2GaragePhase::kAutoUpgradeClasses) {
    if (p.l)
      gf.auto_class_cursor = std::max(0, gf.auto_class_cursor - 1);
    else if (p.r)
      gf.auto_class_cursor = std::min(4, gf.auto_class_cursor + 1);
    else if (p.b)
      gf.phase = Fh2GaragePhase::kUpgradesMenu;
    else if (p.a && preview_auto_upgrade_class(s, gf.auto_class_cursor, gf.auto_preview) && gf.auto_preview.valid) {
      gf.phase = Fh2GaragePhase::kAutoUpgradeBuyModal;
    }
  } else if (gf.phase == Fh2GaragePhase::kAutoUpgradeBuyModal) {
    if (p.b)
      gf.phase = Fh2GaragePhase::kAutoUpgradeClasses;
    else if (p.a && apply_auto_upgrade_class(s, gf.auto_class_cursor)) {
      gf.phase = Fh2GaragePhase::kAutoUpgradeSaving;
      gf.load_tx.begin(fh2ui::kGarageTransitionFloorSec);
      gf.load_tx.mark_work_done();
    }
  } else if (gf.phase == Fh2GaragePhase::kCustomUpgradeCats) {
    if (p.l || p.r)
      gf.custom_cat_cursor = std::clamp(gf.custom_cat_cursor + (p.l ? -1 : 1), 0, 5);
    else if (p.b)
      gf.phase = Fh2GaragePhase::kUpgradesMenu;
    else if (p.a) {
      using Cat = UpgradeCategory;
      constexpr std::array categories{Cat::kAero,   Cat::kTyres,        Cat::kEngine,
                                      Cat::kBrakes, Cat::kTransmission, Cat::kEngineSwap};
      s.sys.game_shell.set_upgrade_cursor(size_t(categories[size_t(gf.custom_cat_cursor)]));
      garage::sanitize_motorsport_tuning(s.sys.tuning, s.sys.player_stock_params);
      s.sys.game_shell.set_tuning(s.sys.tuning);
      s.sys.game_shell.set_upgrade_tab(0);
      s.sys.game_shell.open(ShellScreen::kUpgradeTuning);
    }
  } else if (gf.phase == Fh2GaragePhase::kPaintColorSelect) {
    if (p.lb || p.rb) gf.paint_tab = (gf.paint_tab + (p.lb ? 4 : 1)) % 5;
    if (p.l || p.r) gf.paint_col = std::clamp(gf.paint_col + (p.l ? -1 : 1), 0, 23);
    if (p.u || p.d) gf.paint_row = std::clamp(gf.paint_row + (p.u ? -1 : 1), 0, 9);
    auto* showroom = gf.paint_tab == 4 ? s.sys.gpu_host.showroom() : nullptr;
    const auto rgb = fh2ui::swatch_grid_rgb(gf.paint_col, gf.paint_row, showroom);
    const bool save = !p.b && (p.a || p.start);
    if (save) apply_garage_paint_color(s, rgb, gf.paint_tab, true);
    if (p.b)
      fh2ui::show_workshop_paint(s, gf.saved_paint_rgb, gf.saved_paint_tab);
    else if (save || p.l || p.r || p.u || p.d || p.lb || p.rb)
      fh2ui::show_workshop_paint(s, rgb, gf.paint_tab);
    if (save || p.b) gf.phase = Fh2GaragePhase::kGarageMenu;
  } else if (gf.phase == Fh2GaragePhase::kLeavingGarageModal) {
    if (p.b)
      gf.phase = Fh2GaragePhase::kGarageMenu;
    else if (p.a) {
      gf.phase = Fh2GaragePhase::kLeavingLoading;
      gf.load_tx.begin(fh2ui::kGarageTransitionFloorSec);
    }
  }
  return true;
}

bool Fh2SessionDirector::step_and_render_garage_flow(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                                                     ui::List& out_ui) {
  auto& gf = garage_flow_;
  if (!gf.is_active()) return false;
  const double dt = std::max(0.0, double(dt_sec));
  gf.phase_elapsed_s += dt;
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  auto draw_loading = [&](const std::string& event, const char* group) {
    out_ui.clear();
    Fh2RetailMenuContext ctx = build_retail_menu_ctx(s, s.vfx_time);
    ctx.loading_event = event;
    ctx.loading_group = group;
    (void)fh2ui::draw_fh2_loading_scene(ctx, &s.sys.ui4_host, fw, fh, out_ui);
  };
  if (gf.phase == Fh2GaragePhase::kSwapLoading) {
    if (gf.load_tx.ready_for_work()) {
      if (fh2_session_ && fh2ui::swap_owned_car(s, gf.pending_swap_media, *fh2_session_, retail_mirror_)) {
        sync_shell_and_map_state(s);
        gf.has_swapped_car = true;
      }
      gf.load_tx.mark_work_done();
    }
    draw_loading("SELECT CAR", "workshop");
    if (gf.load_tx.step(dt)) {
      gf.phase = gf.opened_from_pause ? Fh2GaragePhase::kNone : Fh2GaragePhase::kGarageMenu, gf.garage_menu_cursor = 2;
      if (gf.opened_from_pause) s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    }
    return true;
  }
  if (gf.phase == Fh2GaragePhase::kWorkshopLoading) {
    if (gf.load_tx.ready_for_work()) {
      if (!enter_garage_workshop_bay(s, gf.entered_workshop_paint))
        gf.workshop_target_phase = Fh2GaragePhase::kGarageMenu;
      gf.load_tx.mark_work_done();
    }
    draw_loading(gf.entered_workshop_paint ? "PAINT SHOP" : "UPGRADES",
                 gf.entered_workshop_paint ? "paintshop" : "workshop");
    if (gf.load_tx.step(dt)) gf.phase = gf.workshop_target_phase, gf.phase_elapsed_s = 0.0;
    return true;
  }
  if (gf.phase == Fh2GaragePhase::kAutoUpgradeSaving) {
    out_ui.clear();
    const Fh2RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
    fh2ui::draw_fh2_garage_top_bar(mctx, fw, fh, out_ui);
    fh2ui::draw_fh2_saving_spinner_toast(s.vfx_time, 1.0f, fw, fh, out_ui);
    if (gf.load_tx.step(dt)) gf.phase = Fh2GaragePhase::kUpgradesMenu, gf.upgrades_menu_cursor = 0;
    return true;
  }
  if (gf.phase == Fh2GaragePhase::kLeavingLoading) {
    if (gf.load_tx.ready_for_work()) {
      exit_garage_workshop_bay(s);
      if (!gf.in_workshop_bay) queue_async_save(s);
      gf.load_tx.mark_work_done();
    }
    draw_loading(gf.hub_name, "freeroam");
    if (gf.load_tx.step(dt)) {
      gf.phase = gf.in_workshop_bay ? Fh2GaragePhase::kGarageMenu : Fh2GaragePhase::kHubLanding;
      gf.hub_landing_cursor = 0;
    }
    return true;
  }
  auto& shell = s.sys.game_shell;
  if (gf.phase == Fh2GaragePhase::kCustomUpgradeCats && gf.upgrades_menu_cursor == 2 && !shell.is_open()) {
    garage::sanitize_motorsport_tuning(s.sys.tuning, s.sys.player_stock_params);
    shell.set_tuning(s.sys.tuning);
    shell.set_upgrade_tab(1);
    shell.open(ShellScreen::kUpgradeTuning);
  }
  if (shell.is_open()) {
    if (gf.phase != Fh2GaragePhase::kCustomUpgradeCats || shell.active_screen() != ShellScreen::kMainMenu) return false;
    shell.close();
    if (gf.upgrades_menu_cursor == 2) gf.phase = Fh2GaragePhase::kUpgradesMenu;
  }
  out_ui.clear();
  const Fh2RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
  switch (gf.phase) {
    case Fh2GaragePhase::kHubLanding:
      fh2ui::draw_hub_landing(out_ui, mctx, gf, fw, fh);
      break;
    case Fh2GaragePhase::kGarageMenu:
      fh2ui::draw_garage_4tile(out_ui, mctx, gf, fw, fh);
      break;
    case Fh2GaragePhase::kMyCarsBrowser:
      fh2ui::draw_fh2_retail_my_cars_scene(s.sys.game_shell, mctx, gf, fw, fh, out_ui);
      break;
    case Fh2GaragePhase::kUpgradesMenu:
      fh2ui::draw_upgrades_3tile(out_ui, mctx, gf, fw, fh);
      break;
    case Fh2GaragePhase::kAutoUpgradeInfo:
      fh2ui::draw_auto_upgrade_info(out_ui, fw, fh);
      break;
    case Fh2GaragePhase::kAutoUpgradeClasses:
      fh2ui::draw_fh2_auto_upgrade_classes_scene(mctx, gf, fw, fh, out_ui);
      break;
    case Fh2GaragePhase::kAutoUpgradeBuyModal:
      fh2ui::draw_fh2_auto_upgrade_buy_modal_scene(mctx, gf, fw, fh, out_ui);
      break;
    case Fh2GaragePhase::kCustomUpgradeCats:
      fh2ui::draw_fh2_custom_upgrade_cats_scene(mctx, gf, fw, fh, out_ui);
      break;
    case Fh2GaragePhase::kPaintColorSelect:
      fh2ui::draw_paint_color_select(out_ui, mctx, gf, s.sys.gpu_host.showroom(), fw, fh);
      break;
    case Fh2GaragePhase::kLeavingGarageModal:
      fh2ui::draw_leaving_garage_modal(out_ui, mctx, gf, fw, fh);
      break;
    default:
      return false;
  }
  return true;
}

bool Fh2SessionDirector::eval_garage_camera(const GameSession& s, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                                            std::array<float, 3>& out_eye, float& out_near_z, float& out_far_z,
                                            std::string& out_cam_name) const {
  if (!garage_flow_.is_in_workshop_bay() || s.sys.vehicles.empty()) return false;
  const drive::Vec3 pos = s.sys.vehicles[0]->position();
  const drive::Vec3 fwd = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
  const float hdg = std::atan2(float(fwd.x), float(fwd.z));
  const float aspect = fb_h > 0u ? float(fb_w) / float(fb_h) : (16.0f / 9.0f);
  out_near_z = 0.15f;
  out_far_z = 500.0f;
  const bool paint_cam = (garage_flow_.phase == Fh2GaragePhase::kPaintColorSelect);
  const float sway = std::sin(float(garage_flow_.phase_elapsed_s) * 0.16f) * 0.03f;
  const float ang = paint_cam ? (hdg - 0.54f + sway) : (hdg + 0.56f + sway);
  const float rad = paint_cam ? 3.85f : 4.25f;
  const float eye_h = paint_cam ? 1.58f : 0.94f;
  const float tgt_h = paint_cam ? 0.58f : 0.62f;
  const float fov = paint_cam ? 38.0f : 40.0f;
  const std::array<float, 3> target{float(pos.x), float(pos.y) + tgt_h, float(pos.z)};
  out_eye = {target[0] + std::sin(ang) * rad, float(pos.y) + eye_h, target[2] + std::cos(ang) * rad};
  build_vulkan_camera_vp(out_eye, target, fov, aspect, out_near_z, out_far_z, out_vp);
  out_cam_name = paint_cam ? "HORIZON PAINT SHOP" : "HORIZON WORKSHOP";
  return true;
}

}  // namespace carview
