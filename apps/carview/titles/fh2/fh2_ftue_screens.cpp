#include "titles/fh2/fh2_ftue_screens.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "audio/vfs_audio_host.h"
#include "hud_screen.h"
#include "scene_screen.h"
#include "settings.h"
#include "shift/catalog/racing_catalog.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"

namespace carview {
namespace {

Fh2BootFlowHost* g_active_boot_flow = nullptr;

void write_boot_video_settings(const TitleMenu& video) {
  const auto file = settings_path();
  if (file.empty() || settings_file_disabled()) return;
  auto tokens = read_settings(file, nullptr);
  tokens.insert(tokens.end(),
                {"--brightness", std::to_string(video.brightness), video.subtitles ? "--subtitles" : "--no-subtitles"});
  std::string error;
  if (!write_settings(file, tokens, &error))
    std::fprintf(stderr, "[FH2] video settings could not be saved: %s\n", error.c_str());
}

MultiGameUiScreen map_flow_screen(shift::games::fh2::Fh2FlowUiScreen s) {
  switch (s) {
    case shift::games::fh2::Fh2FlowUiScreen::kHud:
      return MultiGameUiScreen::kHud;
    case shift::games::fh2::Fh2FlowUiScreen::kPause:
      return MultiGameUiScreen::kPause;
    case shift::games::fh2::Fh2FlowUiScreen::kMap:
      return MultiGameUiScreen::kMapOrSeason;
    case shift::games::fh2::Fh2FlowUiScreen::kPreRace:
      return MultiGameUiScreen::kPreRace;
    case shift::games::fh2::Fh2FlowUiScreen::kPostRace:
      return MultiGameUiScreen::kPostRace;
    case shift::games::fh2::Fh2FlowUiScreen::kTitle:
      return MultiGameUiScreen::kTitle;
    case shift::games::fh2::Fh2FlowUiScreen::kLoading:
      return MultiGameUiScreen::kLoading;
    case shift::games::fh2::Fh2FlowUiScreen::kControls:
      return MultiGameUiScreen::kControls;
  }
  return MultiGameUiScreen::kHud;
}

bool should_bypass_retail_boot(const DriveConfig& cfg) {
  if (!cfg.ftue_script_path.empty()) return false;
  if (cfg.headless) return true;
  if (cfg.showroom || cfg.autovista || cfg.photo_mode || cfg.burst_frames > 0u) return true;
  if (!cfg.fh1test_script_path.empty()) return true;
  if (cfg.cli_spawn_given || cfg.no_title) return true;
  if (!cfg.ui_screen.empty() && !shift::core::iequals_ascii(cfg.ui_screen, "hud")) return true;
  if (!cfg.game_mode.empty() && !shift::core::iequals_ascii(cfg.game_mode, "freeroam") &&
      !shift::core::iequals_ascii(cfg.game_mode, "intro")) {
    return true;
  }
  return false;
}

uint32_t rgb01_to_rgba(const std::array<float, 3>& rgb, uint8_t alpha = 255u) {
  const auto c = [](float v) -> uint8_t { return static_cast<uint8_t>(std::clamp(std::lround(v * 255.0f), 0l, 255l)); };
  return ui::rgba(c(rgb[0]), c(rgb[1]), c(rgb[2]), alpha);
}

void draw_skip_prompt(ui::List& out_ui, float w, float h) {
  const std::array<ui4kit::ButtonPrompt, 1> prompts = {{{"START", "Skip"}}};
  (void)ui4kit::draw_retail_button_bar_scene(out_ui, w, h, prompts, ui4::kHitButton, false);
}

bool draw_starter_car_select_native(Renderer* renderer, Ui4GpuBridge& bridge, const shift::vfs::VirtualFileSystem& vfs,
                                    ui::List& out_ui, float w, float h,
                                    const shift::games::fh2::Fh2FlowController& flow,
                                    const shift::catalog::IRacingCatalog* catalog) {
  const auto& opts = flow.starter_options();
  if (opts.empty()) return false;
  const size_t sel = size_t(std::clamp(flow.selected_starter_index(), 0, int(opts.size()) - 1));
  const auto& opt = opts[sel];
  SceneScreen sc("108_C_BUY_CARSELECT");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(w, h);
  sc.bindings().fit_text = false;
  ui4_director_host().prepare_scene_overlay(out_ui, w, h, "fh2:108_C_BUY_CARSELECT", "108_C_BUY_CARSELECT",
                                            shift::ui::BackdropOverlayKind::kOptions, int(sel), 0.65f);
  sc.show(sc.node("BG_Fade"), 0.42f);
  for (const char* hn : {"Timer", "BlackOut", "OnlineRoadtrip_Background", "PACK_NAME", "PRICE_INFO", "SPINNER",
                         "PlayerBar", "ButtonBar"}) {
    sc.hide(sc.node(hn));
  }
  if (const int tt = sc.node("TitleTape"); tt >= 0) {
    ui4kit::show_subtree_raised(sc, tt, 1.0f);
    const int grp = ui4kit::find_child(sd, tt, "Group");
    const int prev = ui4kit::find_child(sd, grp, "TitleTapeText_Previous");
    const int main = ui4kit::find_child(sd, grp, "TitleTapeText");
    sc.hide(prev);
    sc.show(main, 1.0f);
    const std::string title = "CHOOSE YOUR FIRST CAR";
    sc.text(main, title);
    if (prev >= 0 && main >= 0) sc.at(main).dx = sd.at(prev)[0] - sd.at(main)[0];
    ui4hud::fit_title_tape(sc, tt, title);
  }

  const shift::catalog::CatalogCar* cc = catalog ? catalog->find_car_by_media(opt.media_name) : nullptr;
  ui4kit::CarSelect108CardSpec card{};
  card.make_name = opt.make_name;
  card.model_name = opt.display_name;
  if (card.model_name.size() > 5u && std::isdigit(static_cast<unsigned char>(card.model_name[0])))
    card.model_name = card.model_name.substr(5u);
  if (!opt.make_name.empty() && card.model_name.rfind(opt.make_name, 0) == 0) {
    card.model_name = card.model_name.substr(opt.make_name.size());
    while (!card.model_name.empty() && card.model_name.front() == ' ') card.model_name.erase(card.model_name.begin());
  }
  card.year = (cc && cc->year > 0) ? cc->year : opt.year;
  card.pi = (cc && cc->performance_index > 0) ? cc->performance_index : opt.pi;
  const std::string cls = (card.pi <= 500) ? "D" : (card.pi <= 600 ? "C" : (card.pi <= 700 ? "B" : "A"));
  card.class_badge_tex = "PICLASS/CLASS_" + cls;
  card.drivetrain = "RWD";
  card.bucket_title = "HORIZON FESTIVAL";
  card.bucket_value = "FESTIVAL GIFT - FREE";
  card.stats_0_10 = (cc && cc->has_ratings) ? cc->ratings_0_10 : std::array<float, 5>{5.6f, 5.4f, 6.2f, 5.8f, 5.5f};
  card.hide_car_thumb = true;
  ui4kit::bind_car_select_108_card(sc, sd, card);

  struct StarterSlot {
    int node = -1;
    int idx = 0;
    std::array<float, 4> rect{};
    Ui4AtlasSlot thumb{};
  };
  std::vector<StarterSlot> slots;
  const int clist = sc.node("CAR_LIST");
  float list_dx = 0.0f;
  if (clist >= 0) {
    sc.show(clist, 1.0f);
    sc.show(sd.find("Group", clist), 1.0f);
    if (const int s0 = sd.find("CAR_LIST_ITEM_0", clist); s0 >= 0) {
      const int bg0 = sd.find("Rectangle", s0);
      const float x0 = (bg0 >= 0) ? sd.rect(bg0)[0] : sd.at(s0)[0];
      if (x0 < 220.0f) sc.at(clist).dx = (list_dx = 260.0f - x0);
    }
  }
  for (int i = 0; i < 15; ++i) {
    const int item = (clist >= 0) ? sd.find("CAR_LIST_ITEM_" + std::to_string(i), clist) : -1;
    if (item < 0) continue;
    if (size_t(i) >= opts.size()) {
      sc.hide(item);
      continue;
    }
    ui4kit::show_subtree_raised(sc, item, 1.0f);
    const bool active = (size_t(i) == sel);
    if (const int hl = sd.find("HL_Orange", item); hl >= 0) {
      if (active) {
        sc.show(hl, 1.0f);
        sc.at(hl).tint = ui::rgba(242, 82, 29, 255);
      } else {
        sc.hide(hl);
      }
    }
    if (const int sh = sd.find("Shadow", item); sh >= 0) sc.show(sh, active ? 0.85f : 0.40f);
    sc.hide(sd.find("Icons", item));
    sc.hide(sd.find("CLUB_IMAGE", item));
    const Ui4AtlasSlot thumb =
        bridge.resolve_car_thumbnail(renderer, vfs, opts[size_t(i)].car_id, opts[size_t(i)].media_name, 256u);
    const int img = sd.find("CAR_IMAGE_NEW", item);
    std::array<float, 4> ir{};
    if (img >= 0) {
      ir = sd.rect(img);
      if (thumb.valid) sc.hide(img);
    }
    slots.push_back({item, i, ir, thumb});
  }

  const int drawn = sc.draw(out_ui, f);
  for (const auto& sl : slots) {
    (void)ui4kit::emit_scene_hit(out_ui, sd, f, sl.node, ui::kHitRow, sl.idx, list_dx, 0.0f, 1.0f);
    if (sl.thumb.valid && sl.rect[2] > sl.rect[0] && sl.rect[3] > sl.rect[1]) {
      out_ui.image(f.x(sl.rect[0] + list_dx), f.y(sl.rect[1]), f.x(sl.rect[2] + list_dx), f.y(sl.rect[3]), sl.thumb.uv,
                   ui::rgba(255, 255, 255, 255));
    }
  }
  const std::array<ui4kit::ButtonPrompt, 1> bp = {{{"A", "Select Car"}}};
  (void)ui4kit::draw_retail_button_bar_scene(out_ui, w, h, bp, ui::kHitConfirm, true);
  return drawn > 0;
}

bool draw_starter_paint_select_native(ui::List& out_ui, float w, float h,
                                      const shift::games::fh2::Fh2FlowController& flow) {
  const auto& paints = shift::games::fh2::Fh2FlowController::starter_paint_options();
  if (paints.empty()) return false;
  const int sel = std::clamp(flow.selected_paint_index(), 0, int(paints.size()) - 1);
  SceneScreen sc("114_C_BUY_BUYCAR_COLOR");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(w, h);
  sc.bindings().fit_text = false;
  ui4_director_host().prepare_scene_overlay(out_ui, w, h, "fh2:114_C_BUY_BUYCAR_COLOR", "114_C_BUY_BUYCAR_COLOR",
                                            shift::ui::BackdropOverlayKind::kOptions, sel, 0.55f);
  sc.hide(sc.node("PlayerBar"));
  sc.hide(sc.node("ButtonBar"));
  sc.hide(sc.node("PlayerCredits"));
  if (const int bci = sc.node("BUY_CAR_INFO"); bci >= 0) {
    ui4kit::show_subtree_raised(sc, bci, 1.0f);
    sc.text(sd.find("TEXT_CAR_PRICE", bci), paints[size_t(sel)].name ? paints[size_t(sel)].name : "FACTORY OEM");
    sc.hide(sd.find("tokens", bci));
    sc.hide(sd.find("TEXT_OR", bci));
  }
  if (const int tc = sc.node("TAB_CONTROL"); tc >= 0) {
    sc.show(tc, 1.0f);
    sc.hide(ui4kit::find_child(sd, tc, "GROUP_LB"));
    sc.hide(ui4kit::find_child(sd, tc, "GROUP_RB"));
    const int items = ui4kit::find_child(sd, tc, "GROUP_ITEMS");
    for (int i = 0; i < 5; ++i) {
      const int tn = ui4kit::find_child(sd, items, "Tab_" + std::to_string(i + 1));
      if (tn < 0) continue;
      if (i == 0) {
        sc.show(tn, 1.0f);
        sc.text(ui4kit::find_child(sd, tn, "Text_Tab"), "FACTORY PAINT");
      } else {
        sc.hide(tn);
      }
    }
  }
  std::vector<int> chip_nodes;
  for (int idx = 0; idx < 240; ++idx) {
    const std::string cn = (idx == 0) ? "C_BUY_CAR_PAINT_CHIP" : ("C_BUY_CAR_PAINT_CHIP" + std::to_string(idx + 1));
    const int chip = sc.node(cn);
    if (chip < 0) continue;
    if (size_t(idx) >= paints.size()) {
      sc.hide(chip);
      continue;
    }
    sc.show(chip, 1.0f);
    if (const int pc = ui4kit::find_child(sd, chip, "PRIMARY_COLOR"); pc >= 0) {
      sc.at(pc).tint = rgb01_to_rgba(paints[size_t(idx)].rgb, 255u);
    }
    if (const int fc = ui4kit::find_child(sd, chip, "FOCUS"); fc >= 0) {
      if (idx == sel)
        sc.show(fc, 1.0f);
      else
        sc.hide(fc);
    }
    chip_nodes.push_back(chip);
  }
  const int drawn = sc.draw(out_ui, f);
  for (size_t i = 0; i < chip_nodes.size(); ++i) {
    (void)ui4kit::emit_scene_hit(out_ui, sd, f, chip_nodes[i], ui::kHitRow, int(i));
  }
  const std::array<ui4kit::ButtonPrompt, 2> bp = {{{"A", "Confirm & Drive"}, {"B", "Back"}}};
  (void)ui4kit::draw_retail_button_bar_scene(out_ui, w, h, bp, ui::kHitConfirm, true);
  return drawn > 0;
}

}  // namespace

Fh2BootFlowHost::~Fh2BootFlowHost() {
  fmv_.stop();
  if (audio_host_) audio_host_->set_gameplay_audio_suppressed(false);
}

void Fh2BootFlowHost::init(const DriveConfig& cfg, const shift::vfs::VirtualFileSystem& vfs, bool is_fh2,
                           bool has_existing_save, std::string_view initial_car_media, MultiGameUi4Host& ui4_host,
                           VfsAudioHost* audio_host, bool arrived_at_festival) {
  enabled_ = is_fh2;
  audio_host_ = audio_host;
  stick_nav_dir_ = 0;
  video_settings_.phase = TitleMenu::Phase::kVideo;
  video_settings_.video_row = 0;
  video_settings_.brightness = TitleMenu::snap_brightness(cfg.display_brightness);
  video_settings_.subtitles = cfg.subtitles_enabled;
  fmv_.set_subtitles_enabled(video_settings_.subtitles);
  persist_video_settings_ = !cfg.headless && !cfg.no_save;
  if (!enabled_) return;
  fmv_.attach_audio_host(audio_host);
  fmv_.set_show_skip_hint(false);
  const bool bypass = should_bypass_retail_boot(cfg);
  const bool live_fresh_loading = !bypass && !has_existing_save && cfg.ftue_script_path.empty() && !cfg.headless;
  const double load_secs = live_fresh_loading ? shift::games::fh2::Fh2FlowController::kFreshBootLoadingSeconds
                                              : shift::games::fh2::Fh2FlowController::kMinLoadingSeconds;
  flow_.set_min_loading_seconds(load_secs);
  if (!flow_.load_arrival_settings(vfs)) std::printf("[FH2] missing festival trigger settings\n");
  flow_.set_arrival_intro_enabled(live_fresh_loading);
  flow_.set_two_step_starter_picker(live_fresh_loading || arrived_at_festival);
  const bool skip_intros = cfg.skip_intro_movies && cfg.ftue_script_path.empty();
  const auto act = flow_.start(has_existing_save, bypass, initial_car_media, skip_intros, arrived_at_festival);
  apply_stage_actions(vfs, ui4_host, act);
  std::printf("[FH2] boot-flow: stage=%s bypass=%d fresh_profile=%d arrived=%d skip_intros=%d screen=%s\n",
              shift::games::fh2::to_string(flow_.stage()), bypass ? 1 : 0, has_existing_save ? 0 : 1,
              arrived_at_festival ? 1 : 0, skip_intros ? 1 : 0, multi_game_ui_screen_name(ui4_host.active_screen()));
}

void Fh2BootFlowHost::apply_stage_actions(const shift::vfs::VirtualFileSystem& vfs, MultiGameUi4Host& ui4_host,
                                          const shift::games::fh2::Fh2FlowActions& act) {
  if (!act.stage_changed) return;
  ui4_host.set_screen(map_flow_screen(act.target_screen));
  if (audio_host_) {
    const bool suppress_audio = flow_.is_blocking_driving() && !flow_.is_starter_picker_open();
    audio_host_->set_gameplay_audio_suppressed(suppress_audio);
  }
  if (!act.request_fmv_vpath.empty()) {
    std::string note;
    (void)fmv_.start(vfs, act.request_fmv_vpath, !act.request_fmv_loop, act.request_fmv_loop, 1.5, &note);
    if (!note.empty()) std::printf("[FH2] %s\n", note.c_str());
  } else if ((act.new_stage == shift::games::fh2::Fh2FlowStage::kVideoCalibration ||
              act.new_stage == shift::games::fh2::Fh2FlowStage::kLoading) &&
             fmv_.active()) {
    // Retail FH2 keeps PressStart.wmv + title music running seamlessly across
    // Video Calibration and the first ~1.6 s of Loading ("LOADING... PLEASE WAIT").
  } else {
    fmv_.stop();
  }
  std::printf("[FH2] flow-stage -> %s (screen=%s)\n", shift::games::fh2::to_string(act.new_stage),
              multi_game_ui_screen_name(ui4_host.active_screen()));
}

shift::games::fh2::Fh2FlowActions Fh2BootFlowHost::step(const shift::vfs::VirtualFileSystem& vfs,
                                                        MultiGameUi4Host& ui4_host, double dt_s,
                                                        shift::games::fh2::Fh2FlowInput& pending_input,
                                                        bool world_ready, double stage_driven_m, bool race_finished,
                                                        int race_position, const std::array<double, 3>* player_pos,
                                                        bool road_trip_arrived, Renderer* renderer) {
  if (!enabled_) return {};
  if (is_video_calibration_active()) {
    video_settings_.adjust(int(pending_input.nav_right) - int(pending_input.nav_left));
    fmv_.set_subtitles_enabled(video_settings_.subtitles);
    if (renderer) renderer->set_display_brightness_offset(Renderer::brightness_offset_for(video_settings_.brightness));
    if (persist_video_settings_ && (pending_input.press_a || pending_input.press_start))
      write_boot_video_settings(video_settings_);
  }
  if (flow_.stage() == shift::games::fh2::Fh2FlowStage::kLoading && fmv_.active() &&
      flow_.snapshot().stage_elapsed_s >= (flow_.is_fresh_boot_loading() ? 1.4 : 1.6)) {
    // Match Oracle's silence transition from PressStart "LOADING..." into the loading card.
    fmv_.stop();
  }
  const bool fmv_done = !flow_.is_fmv_stage() || fmv_.finished() || !fmv_.active();
  const auto act = flow_.update(dt_s, std::exchange(pending_input, {}), fmv_done, world_ready, stage_driven_m,
                                race_finished, race_position, player_pos, road_trip_arrived);
  apply_stage_actions(vfs, ui4_host, act);
  return act;
}

bool Fh2BootFlowHost::render_title_backdrop(Renderer* renderer, Ui4GpuBridge& bridge, double dt_s, uint32_t fb_w,
                                            uint32_t fb_h, ui::List& out_ui) {
  if (!enabled_ || !is_press_start_backdrop_active() || !fmv_.active()) return false;
  return fmv_.step_and_render(renderer, bridge, dt_s, fb_w, fb_h, out_ui);
}

bool Fh2BootFlowHost::render_fullscreen_stage(Renderer* renderer, Ui4GpuBridge& bridge,
                                              const shift::vfs::VirtualFileSystem& vfs, double dt_s, uint32_t fb_w,
                                              uint32_t fb_h, ui::List& out_ui,
                                              const shift::catalog::IRacingCatalog* catalog) {
  if (!enabled_) return false;
  const float w = float(std::max<uint32_t>(1u, fb_w));
  const float h = float(std::max<uint32_t>(1u, fb_h));

  if (flow_.is_fmv_stage() && fmv_.active()) {
    out_ui.clear();
    const bool drew = fmv_.step_and_render(renderer, bridge, dt_s, fb_w, fb_h, out_ui);
    if (drew && flow_.tone_skip_prompt_visible()) {
      draw_skip_prompt(out_ui, w, h);
    }
    return drew;
  }
  if (!flow_.is_starter_picker_open()) return false;

  out_ui.clear();
  const int step = flow_.starter_picker_step();
  if (step == 0) {
    return draw_starter_car_select_native(renderer, bridge, vfs, out_ui, w, h, flow_, catalog);
  }
  return draw_starter_paint_select_native(out_ui, w, h, flow_);
}

bool Fh2BootFlowHost::handle_boot_pointer(float mx_px, float my_px, bool clicked, const std::vector<ui::HitZone>& hits,
                                          shift::games::fh2::Fh2FlowInput& in_out) {
  ui::HitZone hz{};
  if (!ui::hit_test_zones(hits, mx_px, my_px, hz)) return false;
  if (is_video_calibration_active()) {
    if (clicked && hz.group == kFh2HitHelpBtn && hz.index == 0) in_out.press_a = true;
    if (clicked && hz.group == kFh2HitHelpBtn && hz.index == 1) video_settings_.reset_video();
    if (clicked && hz.group == ui::kHitRow && hz.index >= 0 && hz.index < 2) {
      video_settings_.video_row = hz.index;
      video_settings_.adjust(mx_px < (hz.x0 + hz.x1) * 0.5f ? -1 : 1);
    }
    return true;
  }
  if (!is_starter_picker_open()) return false;

  if (hz.group == ui::kHitRow && hz.index >= 0) {
    if (flow_.starter_picker_step() == 0) {
      const int prev = flow_.selected_starter_index();
      flow_.set_selected_starter_index(hz.index);
      if (clicked && hz.index == prev) in_out.press_a = true;
    } else {
      const int prev = flow_.selected_paint_index();
      flow_.set_selected_paint_index(hz.index);
      if (clicked && hz.index == prev) in_out.press_a = true;
    }
    return true;
  }
  if (hz.group == ui::kHitConfirm) {
    if (clicked) in_out.press_a = true;
    return true;
  }
  if (hz.group == ui::kHitCancel) {
    if (clicked) in_out.press_b = true;
    return true;
  }
  return false;
}

void Fh2BootFlowHost::render_hud_objective_banner(uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) const {
  if (!enabled_) return;
  const float w = float(std::max<uint32_t>(1u, fb_w));
  const float h = float(std::max<uint32_t>(1u, fb_h));
  const float sc_val = std::min(w / 1280.0f, h / 720.0f);

  std::string msg;
  if (flow_.stage() == shift::games::fh2::Fh2FlowStage::kHuracanArrivalDrive) {
    msg = "Drive to the Festival";
  } else {
    const std::string title = flow_.objective_title();
    if (title.empty()) return;
    const std::string detail = flow_.objective_detail();
    msg = detail.empty() ? title : (title + " - " + detail);
  }
  ui4hud::HudInstructionSpec spec{};
  spec.text = msg;
  spec.show_info_icon = true;
  spec.bottom_subtitle = false;
  spec.max_width = 760.0f;
  spec.anchor = HudAnchor::kTopLeft;
  (void)ui4hud::render_hud_instruction(out_ui, spec, w, h, sc_val);
}

bool Fh2BootFlowHost::consume_sdl_event(const SDL_Event& ev, shift::games::fh2::Fh2FlowInput& in_out, bool& running,
                                        MultiGameUiScreen /*active_screen*/) {
  if (!is_blocking_driving()) {
    stick_nav_dir_ = 0;
    return false;
  }
  if (ev.type == SDL_EVENT_QUIT) {
    running = false;
    return true;
  }
  if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
    if (is_video_calibration_active()) {
      const auto key = ev.key.key;
      if (key == SDLK_UP || key == SDLK_DOWN || key == SDLK_W || key == SDLK_S) video_settings_.move(1);
      if (key == SDLK_Y) video_settings_.reset_video();
    }
    if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER || ev.key.key == SDLK_SPACE) in_out.press_a = true;
    if (ev.key.key == SDLK_BACKSPACE) in_out.press_b = true;
    if (ev.key.key == SDLK_ESCAPE) {
      if (is_starter_picker_open())
        in_out.press_b = true;
      else
        in_out.skip_cutscene = true;
    }
    if (ev.key.key == SDLK_LEFT || ev.key.key == SDLK_A) in_out.nav_left = true;
    if (ev.key.key == SDLK_RIGHT || ev.key.key == SDLK_D) in_out.nav_right = true;
  } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
    if (is_video_calibration_active()) {
      const auto button = ev.gbutton.button;
      if (button == SDL_GAMEPAD_BUTTON_DPAD_UP || button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) video_settings_.move(1);
      if (button == SDL_GAMEPAD_BUTTON_NORTH) video_settings_.reset_video();
    }
    if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) in_out.press_a = true;
    if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) in_out.press_b = true;
    if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) in_out.press_start = true;
    if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT) in_out.nav_left = true;
    if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) in_out.nav_right = true;
  } else if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
    const float v = std::clamp(float(ev.gaxis.value) / 32767.0f, -1.0f, 1.0f);
    if (std::fabs(v) <= 0.25f) {
      stick_nav_dir_ = 0;
    } else if (v <= -0.55f && stick_nav_dir_ != -1) {
      stick_nav_dir_ = -1;
      in_out.nav_left = true;
    } else if (v >= 0.55f && stick_nav_dir_ != 1) {
      stick_nav_dir_ = 1;
      in_out.nav_right = true;
    }
  }
  return ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
         ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION || ev.type == SDL_EVENT_JOYSTICK_HAT_MOTION ||
         ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_MOTION ||
         ev.type == SDL_EVENT_MOUSE_WHEEL;
}

Fh2BootFlowHost* active_fh2_boot_flow_host() {
  return g_active_boot_flow;
}

void set_active_fh2_boot_flow_host(Fh2BootFlowHost* host) {
  g_active_boot_flow = host;
}

}  // namespace carview
