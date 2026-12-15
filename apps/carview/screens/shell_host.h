// Shared Interactive Multi-Game Shell Host (Career, Garage, Upgrades, Tuning, Livery, Race Flow).
// Zero Vulkan/SDL dependencies; zero guest symbols; 100% headless-testable.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "cars/livery_compositor.h"
#include "drive/motorsport_sim.h"
#include "screens/shell_types.h"
#include "titles/shared/shell_title_profiles.h"
#include "ui.h"

namespace carview {

class MultiGameShell {
 public:
  static constexpr size_t kUpgradeCategoryCount = 16;
  static constexpr size_t kCoreUpgradeCategoryCount = 8;
  static constexpr size_t kConversionCategoryStart = 13;
  static constexpr int kMaxUpgradeTier = 3;
  static constexpr size_t kTuningSliderCount = 16;
  static constexpr size_t kPaintFinishCount = 5;
  static constexpr size_t kPaintSwatchCount = 10;
  static constexpr size_t kLiveryPresetCount = 4;
  static constexpr size_t kVinylShapeCount = 8;
  static constexpr size_t kVinylInkCount = 8;
  static constexpr size_t kFh2PerkCount = 25;

  MultiGameShell();

  void init(std::string game_id, std::string badge, uint64_t start_credits, uint32_t start_level, uint64_t start_xp);

  void set_catalog_cars(std::vector<ShellCarEntry> cars);
  void set_car_artwork(size_t car_idx, std::array<float, 4> thumb_uv, bool has_thumb, std::array<float, 4> make_logo_uv,
                       bool has_make_logo);
  void set_car_side_thumb(size_t car_idx, std::array<float, 4> side_uv, bool has_side);
  void set_title_logo(std::array<float, 4> logo_uv, float aspect_w_over_h);
  size_t catalog_car_count() const { return cars_.size(); }
  const ShellCarEntry* catalog_car(size_t idx) const { return idx < cars_.size() ? &cars_[idx] : nullptr; }
  void set_events(std::vector<ShellEventEntry> events);
  void set_fh2_career_events(std::vector<Fh2CareerEventRow> rows);
  const std::vector<Fh2CareerEventRow>& fh2_career_events() const { return fh2_career_events_; }
  void set_fh2_starter_options(std::vector<Fh2StarterOption> opts);
  const std::vector<Fh2StarterOption>& fh2_starter_options() const { return fh2_starter_options_; }
  void set_fh2_barn_finds(std::vector<Fh2BarnFindRow> barns);
  const std::vector<Fh2BarnFindRow>& fh2_barn_finds() const { return fh2_barn_finds_; }
  void set_fh2_perks(std::vector<ShellFh2PerkEntry> perks);
  const std::vector<ShellFh2PerkEntry>& fh2_perks() const { return fh2_perks_; }
  void set_tuning(const drive::MotorsportTuning& tuning);
  void apply_tuning(const drive::MotorsportTuning& tuning);
  void set_assists(const DrivingAssistsConfig& assists);
  void set_available_upgrades(std::vector<ShellUpgradeOption> options);
  void set_available_upgrades_for_car(const std::string& car_media, std::vector<ShellUpgradeOption> options);
  const std::vector<ShellUpgradeOption>& available_upgrades() const;
  std::vector<ShellUpgradeOption> available_upgrades_for_category(UpgradeCategory cat) const;
  static const char* upgrade_category_name(UpgradeCategory cat);
  static bool is_conversion_category(UpgradeCategory cat);
  void set_post_race(const PostRaceSummary& summary);
  void set_committed_post_race(const PostRaceSummary& summary) {
    set_post_race(summary);
    post_race_claimed_ = true;
  }
  const PostRaceSummary& post_race() const { return post_race_; }
  void set_context(const ShellContext& ctx);
  const ShellContext& context() const { return context_; }
  bool is_fm4() const;
  const shell_titles::ShellTitleProfile& profile() const { return profile_; }
  uint32_t theme_accent_color() const { return accent_color(); }
  uint32_t theme_secondary_color() const { return secondary_color(); }
  std::string format_fm4_status_line() const;

  void open(ShellScreen screen);
  void open_starter_car_picker();
  void open_from_arg(std::string_view arg);
  void close();
  bool is_open() const { return screen_ != ShellScreen::kHidden; }
  ShellScreen active_screen() const { return screen_; }

  static ShellScreen parse_screen_arg(std::string_view s);
  static const char* screen_name(ShellScreen s);
  static std::string class_letter_for_pi(std::string_view game_id, int pi);

  ShellStepResult handle_input(ShellNavInput nav);
  ShellStepResult handle_pointer(float px, float py, uint32_t fb_w, uint32_t fb_h, bool clicked);

  size_t main_cursor() const { return main_cursor_; }
  size_t event_cursor() const { return event_cursor_; }
  size_t garage_cursor() const { return garage_cursor_; }
  size_t upgrade_cursor() const { return upgrade_cursor_; }
  size_t tuning_cursor() const { return tuning_cursor_; }
  size_t prerace_cursor() const { return prerace_cursor_; }
  size_t perk_cursor() const { return perk_cursor_; }
  size_t starter_cursor() const { return starter_cursor_; }
  void set_main_cursor(size_t idx);
  void set_event_cursor(size_t idx);
  void set_garage_cursor(size_t idx);
  void set_upgrade_cursor(size_t idx);
  void set_tuning_cursor(size_t idx);
  void set_prerace_cursor(size_t idx);
  void set_perk_cursor(size_t idx);
  void set_starter_cursor(size_t idx);
  int fh2_pause_tab() const { return fh2_pause_tab_; }
  void set_fh2_pause_tab(int tab);
  int garage_tab() const { return garage_tab_; }
  std::vector<size_t> visible_garage_indices() const;
  std::string garage_make_filter() const;
  void cycle_garage_make_filter(int delta = 1);

  uint64_t credits() const { return credits_; }
  uint32_t driver_level() const { return driver_level_; }
  uint64_t driver_xp() const { return driver_xp_; }
  void sync_progression(uint64_t credits, uint32_t level, uint64_t xp) {
    credits_ = credits;
    driver_level_ = std::max<uint32_t>(1u, level);
    driver_xp_ = xp;
  }
  bool set_car_owned_by_media(std::string_view media_name, bool owned);
  const drive::MotorsportTuning& tuning() const { return tuning_; }
  const DrivingAssistsConfig& assists() const { return assists_; }
  int active_car_pi() const;
  std::string active_car_media() const;
  int upgrade_tier(size_t cat) const;
  int upgrade_tier(UpgradeCategory cat) const { return upgrade_tier(static_cast<size_t>(cat)); }
  bool buy_or_install_upgrade(size_t cat);
  bool buy_or_install_upgrade(UpgradeCategory cat) { return buy_or_install_upgrade(static_cast<size_t>(cat)); }
  bool install_conversion_swap(UpgradeCategory swap_cat, int option_level);
  CarFittedUpgrades fitted_upgrades() const;
  CarFittedUpgrades fitted_upgrades_for_car(size_t car_idx) const;
  bool set_active_car_by_media(std::string_view media_name);
  void apply_car_saved_state(std::string_view media_name, const CarFittedUpgrades& fitted, int saved_pi, bool owned);

  bool dirty_physics_rebuild() const { return dirty_physics_rebuild_; }
  void clear_dirty_physics_rebuild() { dirty_physics_rebuild_ = false; }
  bool consume_dirty_physics_rebuild();
  void mark_dirty_physics_rebuild() { dirty_physics_rebuild_ = true; }

  int upgrade_tab() const { return upgrade_tab_; }
  void set_upgrade_tab(int tab);
  int prerace_tab() const { return prerace_tab_; }
  void set_prerace_tab(int tab);
  bool garage_buy_mode() const { return garage_tab_ == 0; }
  void set_garage_buy_mode(bool buy_mode);
  void set_garage_sort_by_pi(bool sort_by_pi) { garage_sort_by_pi_ = sort_by_pi; }
  int assist_cr_bonus_pct() const;
  int difficulty_credit_bonus_pct() const;
  std::vector<AssistSettingRow> difficulty_assist_rows() const;
  size_t assist_list_cursor() const { return assist_list_cursor_; }
  void navigate_assist_list(ShellNavInput nav);
  bool step_assist_setting(std::string_view key, int delta = 1);
  std::string active_livery() const;
  std::string status_banner() const { return status_banner_; }
  const ShellEventEntry* selected_event() const;
  const ShellCarEntry* active_car() const;

  const cars::livery::LiveryDocument& livery_document() const { return livery_doc_; }
  void set_livery_document(const cars::livery::LiveryDocument& doc);
  int livery_tab() const { return livery_tab_; }
  void set_livery_tab(int tab);
  size_t livery_layer_count() const { return livery_doc_.layers.size(); }
  size_t livery_layer_cursor() const { return livery_layer_cursor_; }
  size_t livery_paint_row() const { return livery_paint_row_; }
  size_t livery_vinyl_row() const { return livery_vinyl_row_; }
  size_t livery_preset_idx() const { return livery_preset_idx_; }
  size_t livery_finish_style() const { return livery_finish_idx_; }
  size_t livery_paint_swatch() const { return livery_swatch_idx_; }
  size_t livery_shape_index() const { return livery_shape_idx_; }
  size_t livery_ink_index() const { return livery_ink_idx_; }
  std::string export_livery_text() const;
  bool import_livery_text(std::string_view text);
  void set_disc_vinyl_shapes(std::vector<std::string> shape_names);
  const std::vector<std::string>& disc_vinyl_shapes() const { return disc_vinyl_shapes_; }

  void render(ui::List& out_ui, uint32_t fb_w, uint32_t fb_h, std::string_view track_label,
              std::string_view active_car_label) const;
  void render_countdown_overlay(ui::List& out_ui, uint32_t fb_w, uint32_t fb_h, std::string_view label,
                                float progress_01, uint32_t accent) const;

 private:
  struct BenchmarkReadout {
    double zero_to_100_s = 3.8;
    double top_speed_kmh = 285.0;
    double lat_g_120 = 1.15;
    int pi = 500;
    std::string class_letter = "A";
  };

  bool has_fh2_career_events() const;
  const std::vector<Fh2StarterOption>& effective_starter_options() const;
  int first_claimable_barn_find_slot() const;
  uint32_t accent_color() const;
  uint32_t secondary_color() const;
  uint32_t card_bg_top() const;
  uint32_t card_bg_bottom() const;
  uint32_t card_border_color() const;
  void rebuild_garage_makes();
  void clamp_cursors();
  void recompute_car_performance(size_t car_idx);
  void apply_upgrades_to_tuning(size_t car_idx);
  uint64_t next_upgrade_cost(size_t cat, int current_tier) const;
  int next_upgrade_pi_delta(size_t cat, int current_tier) const;
  int max_upgrade_level(size_t cat) const;
  const ShellUpgradeOption* find_catalog_option(size_t cat, int level) const;
  const std::vector<ShellUpgradeOption>* active_car_upgrade_catalog() const;
  BenchmarkReadout compute_live_benchmarks(const ShellCarEntry* car) const;

  void init_default_livery();
  void apply_livery_finish(size_t finish_idx);
  void apply_livery_swatch(size_t swatch_idx);
  void load_livery_preset(size_t preset_idx);
  bool stamp_new_vinyl_layer();
  bool mirror_active_vinyl_layer();
  bool delete_active_vinyl_layer();
  bool reorder_active_vinyl_layer(int delta);

  ShellStepResult handle_input_main_menu(ShellNavInput nav);
  void handle_input_main_menu_fh2_confirm(ShellStepResult& res);
  void handle_input_main_menu_fm_confirm(ShellStepResult& res);
  ShellStepResult handle_input_event_picker(ShellNavInput nav);
  ShellStepResult handle_input_garage(ShellNavInput nav);
  ShellStepResult handle_input_upgrade_tuning(ShellNavInput nav);
  ShellStepResult handle_input_pre_race(ShellNavInput nav);
  ShellStepResult handle_input_post_race(ShellNavInput nav);
  ShellStepResult handle_input_livery(ShellNavInput nav);
  void handle_input_livery_paint(ShellNavInput nav, ShellStepResult& res);
  void handle_input_livery_vinyls(ShellNavInput nav, ShellStepResult& res);
  void handle_input_livery_layers(ShellNavInput nav, ShellStepResult& res);
  ShellStepResult handle_input_perks(ShellNavInput nav);
  ShellStepResult handle_input_starter_car(ShellNavInput nav);

  ShellStepResult handle_pointer_main_menu(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_event_picker(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_garage(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_upgrade_tuning(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_pre_race(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_post_race(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_livery(float lx, float ly, float vw, float vh, bool clicked);
  bool handle_pointer_livery_paint(float lx, float ly, float vw, float vh, bool clicked, ShellStepResult& res);
  bool handle_pointer_livery_vinyls(float lx, float ly, float vw, float vh, bool clicked, ShellStepResult& res);
  bool handle_pointer_livery_layers(float lx, float ly, float vw, float vh, bool clicked, ShellStepResult& res);
  ShellStepResult handle_pointer_perks(float lx, float ly, float vw, float vh, bool clicked);
  ShellStepResult handle_pointer_starter_car(float lx, float ly, float vw, float vh, bool clicked);

  void render_header_and_footer(ui::List& out_ui, float vw, float vh, std::string_view track_label,
                                std::string_view active_car_label) const;
  void render_main_menu(ui::List& out_ui, float vw, float vh, std::string_view active_car_label) const;
  void render_main_menu_rail(ui::List& out_ui, float rx0, float ry0, float rw, float ry1) const;
  void render_main_menu_vehicle_card(ui::List& out_ui, float cx0, float cy0, float cw, float ch,
                                     std::string_view active_car_label) const;
  void render_main_menu_fm4_card(ui::List& out_ui, float cx0, float sy0, float cw, float vh) const;
  void render_main_menu_fh2_card(ui::List& out_ui, float cx0, float sy0, float cw, float vh) const;
  void render_event_picker(ui::List& out_ui, float vw, float vh) const;
  void render_event_list_fh2(ui::List& out_ui, float rx0, float list_y0, float rw, float ry1) const;
  void render_event_list_generic(ui::List& out_ui, float rx0, float list_y0, float rw, float ry1) const;
  void render_event_detail_card(ui::List& out_ui, float cx0, float cy0, float cw, float ch) const;
  void render_event_secondary_card(ui::List& out_ui, float cx0, float sy0, float cw, float vh) const;
  void render_garage(ui::List& out_ui, float vw, float vh) const;
  void render_garage_list(ui::List& out_ui, const std::vector<size_t>& vis, float rx0, float list_y0, float rw,
                          float ry1) const;
  void render_garage_detail_card(ui::List& out_ui, size_t car_idx, float cx0, float cy0, float cw, float vh) const;
  void render_garage_fh2_actions(ui::List& out_ui, float cx0, float sh_y0, float cw, float vh) const;
  void render_upgrade_tuning(ui::List& out_ui, float vw, float vh) const;
  void render_upgrade_rows(ui::List& out_ui, float rx0, float list_y0, float rw, float ry1) const;
  void render_tuning_sliders(ui::List& out_ui, float rx0, float list_y0, float rw, float ry1) const;
  void render_workshop_benchmark_card(ui::List& out_ui, float cx0, float cy0, float cw, float ch) const;
  void render_pre_race(ui::List& out_ui, float vw, float vh, std::string_view track_label) const;
  void render_pre_race_grid(ui::List& out_ui, float lx0, float body_y0, float col_w, float body_y1) const;
  void render_pre_race_assists(ui::List& out_ui, float rx0, float body_y0, float col_w, float body_y1) const;
  void render_post_race(ui::List& out_ui, float vw, float vh) const;
  void render_post_race_standings(ui::List& out_ui, float lx0, float body_y0, float left_w, float body_y1) const;
  void render_post_race_rewards(ui::List& out_ui, float rx0, float body_y0, float right_w, float body_y1) const;
  void render_livery_editor(ui::List& out_ui, float vw, float vh) const;
  void render_livery_paint_tab(ui::List& out_ui, float vw, float vh) const;
  void render_livery_vinyls_tab(ui::List& out_ui, float vw, float vh) const;
  void render_livery_layers_tab(ui::List& out_ui, float vw, float vh) const;
  void render_livery_summary_card(ui::List& out_ui, float vw, float vh) const;
  void render_perks(ui::List& out_ui, float vw, float vh) const;
  void render_perks_grid(ui::List& out_ui, float vw, float vh) const;
  void render_perks_detail_card(ui::List& out_ui, float vw, float vh) const;
  void render_perks_wheelspin_panel(ui::List& out_ui, float vw, float vh) const;
  void render_starter_car(ui::List& out_ui, float vw, float vh) const;
  void render_starter_car_card(ui::List& out_ui, const Fh2StarterOption& opt, size_t opt_idx, bool sel, float cx0,
                               float cy0, float card_w, float card_h) const;
  void render_stat_bars(ui::List& out_ui, float x, float y, float width, const std::array<float, 5>& stats,
                        const std::array<float, 5>* preview_stats = nullptr) const;

  std::string game_id_ = "fm3";
  std::string badge_ = "FM3";
  shell_titles::ShellTitleProfile profile_{shell_titles::resolve_shell_title_profile(game_id_, badge_)};
  uint64_t credits_ = 50000;
  uint32_t driver_level_ = 1;
  uint64_t driver_xp_ = 0;

  ShellScreen screen_ = ShellScreen::kHidden;

  std::vector<ShellCarEntry> cars_;
  std::vector<std::array<float, 5>> base_car_stats_;
  std::vector<CarFittedUpgrades> car_upgrades_;
  std::vector<ShellUpgradeOption> default_available_upgrades_;
  std::unordered_map<std::string, std::vector<ShellUpgradeOption>> car_available_upgrades_;
  size_t active_car_idx_ = 0;
  bool dirty_physics_rebuild_ = false;

  std::vector<ShellEventEntry> events_;
  size_t selected_event_idx_ = 0;
  std::vector<Fh2CareerEventRow> fh2_career_events_;
  std::vector<Fh2StarterOption> fh2_starter_options_;
  std::vector<Fh2BarnFindRow> fh2_barn_finds_;
  std::vector<ShellFh2PerkEntry> fh2_perks_;
  int fh2_pause_tab_ = 0;

  drive::MotorsportTuning tuning_{};
  DrivingAssistsConfig assists_{};
  PostRaceSummary post_race_{};
  bool post_race_claimed_ = false;

  size_t main_cursor_ = 0;
  size_t event_cursor_ = 0;
  int garage_tab_ = 0;
  bool garage_sort_by_pi_ = false;
  size_t garage_cursor_ = 0;
  std::vector<std::string> garage_makes_{"ALL"};
  size_t garage_make_idx_ = 0;
  int upgrade_tab_ = 0;
  size_t upgrade_cursor_ = 0;
  size_t tuning_cursor_ = 0;
  int prerace_tab_ = 0;
  size_t prerace_cursor_ = 4;
  size_t assist_list_cursor_ = 0;
  size_t perk_cursor_ = 12;
  size_t starter_cursor_ = 0;

  size_t livery_idx_ = 0;
  cars::livery::LiveryDocument livery_doc_{};
  int livery_tab_ = 0;
  size_t livery_paint_row_ = 0;
  size_t livery_finish_idx_ = 1;
  size_t livery_swatch_idx_ = 0;
  size_t livery_preset_idx_ = 0;
  size_t livery_vinyl_row_ = 0;
  size_t livery_shape_idx_ = 0;
  size_t livery_ink_idx_ = 0;
  size_t livery_layer_cursor_ = 0;
  std::string saved_livery_snapshot_;
  std::vector<std::string> disc_vinyl_shapes_;

  std::string status_banner_;
  ShellContext context_{};
  std::array<float, 4> title_logo_uv_{0.0f, 0.0f, 0.0f, 0.0f};
  float title_logo_aspect_ = 2.4f;
  bool has_title_logo_ = false;
};

}  // namespace carview
