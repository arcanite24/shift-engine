// Internal shared state and scene binders for decomposed ForzaTech 360 retail UI4 units.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "scene_screen.h"
#include "screens/map/map_profile.h"
#include "ui/ui4_retail_types.h"

namespace carview {

struct MapTileRgba {
  uint32_t w = 0;
  uint32_t h = 0;
  std::vector<uint8_t> rgba;
  bool attempted = false;
};

struct RetailUiBridge {
  static constexpr uint32_t kMinimapSize = 224;

  shift::vfs::StreamingZipArchive ui_zip;
  shift::vfs::StreamingZipArchive tex_zip;
  shift::vfs::StreamingZipArchive horizon_zip;
  std::vector<std::string> loading_backgrounds;
  std::unordered_map<std::string, std::unique_ptr<fh1::UiScene>> scene_cache;
  std::unordered_set<std::string> failed_textures;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  const shift::catalog::StringTableResolver* loc = nullptr;

  MapTileRgba low_map;
  std::vector<MapTileRgba> high_tiles;
  const MapTileLayer* map_layer(bool high) const;

  std::optional<std::array<float, 4>> map_content_uv;

  std::vector<uint8_t> minimap_rgba;

  std::string icon_sheet_lang;
  std::array<float, 4> icon_sheet_large_uv{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> icon_sheet_small_uv{0.0f, 0.0f, 0.0f, 0.0f};
  bool has_icon_sheet_large = false;
  bool has_icon_sheet_small = false;

  bool profiles_loaded = false;
  MapProfileStyle full_profile = default_minimap_profile();
  MapProfileStyle mini_profile = default_minimap_profile();
};

namespace ui4retail {

std::shared_ptr<RetailUiBridge> active_bridge();
void set_active_bridge(const std::shared_ptr<RetailUiBridge>& bridge);

std::string upper_utf8(std::string_view s);
int child(const SceneDraw& sd, int parent, std::string_view name);
int child_ci(const SceneDraw& sd, int parent, std::string_view name);
int child_path(const SceneDraw& sd, int parent, std::string_view path);
int first_text_child(const SceneDraw& sd, int parent);
void show_subtree_raised(SceneScreen& sc, int node, float root_alpha = 1.0f);
std::string format_credits(int64_t cr);
bool has_unformatted_placeholder(std::string_view s);
std::string loc_table_raw(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id);
std::string loc_table(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id,
                      std::string_view fallback, size_t max_len = 0u);
std::string loc_upper(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id,
                      std::string_view fallback, size_t max_len = 0u);
bool node_subtree_bounds(const SceneDraw& sd, int node, std::array<float, 4>& out_rect);
bool emit_node_hit(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, int node, uint32_t group, int index,
                   float dx_canvas = 0.0f, float dy_canvas = 0.0f, float stretch_x = 1.0f);
std::string class_sm_texture(std::string_view cls);
std::string class_lg_texture(std::string_view cls);
std::string clamp_text_width(const SceneDraw& sd, int node, std::string_view raw, float max_w);
std::string default_wristband_pb_texture(int driver_level);

void bind_player_bar(SceneScreen& sc, int player_bar, const RetailMenuContext& ctx);
void prepare_inline_button_bar(SceneScreen& sc, int button_bar);
void draw_retail_help_bar(ui::List& out_ui, float fw, float fh,
                          const std::vector<std::pair<std::string, std::string>>& prompts);
void populate_retail_loading_tip(const MultiGameUi4Host& ui4_host, const shift::catalog::StringTableResolver& loc,
                                 double anim_time_sec, RetailMenuContext& mctx);

// 947_HUD driving widgets
bool draw_gauge_analog(ui::List& l, const RetailHudInput& in, const SceneFrame& f);
bool draw_race_blocks(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);
void draw_skill_chain(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);
void draw_notification(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);
void draw_vo_subtitle(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);
void draw_mode_banner(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);
void draw_mirror_bezel(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);
void draw_retail_minimap(ui::List& l, const RetailHudInput& in, float fw, float fh, float sc_val);

// Overlays, boot/loading, controls, pause, car-select
bool draw_video_calibration_scene(const RetailMenuContext& ctx, const TitleMenu& video, float fw, float fh,
                                  ui::List& out_ui);
bool draw_title_scene(const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_controller_loading_scene(const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_loading_scene(const RetailMenuContext& ctx, const MultiGameUi4Host* ui4_host, float fw, float fh,
                        ui::List& out_ui);
bool draw_controls_scene(const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_pause_scene(const RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh, ui::List& out_ui);
void handle_pause_4tab_nav(GameSession& s, int nav_input, int current_tab, const std::function<void(int)>& set_tab,
                           size_t default_perk_cursor = 12u);
bool draw_retail_buy_car_scene(const MultiGameShell& shell, const RetailMenuContext& ctx, float fw, float fh,
                               ui::List& out_ui);
void draw_retail_my_cars_scene(const MultiGameShell& shell, const RetailMenuContext& ctx, size_t my_cars_cursor,
                               bool action_open, int action_cursor, float fw, float fh, ui::List& out_ui);

// World map scene
bool draw_world_map_scene(Renderer* renderer, Ui4GpuBridge& bridge, MultiGameUi4Host& ui4_host,
                          const shift::ui::UiViewModel& vm, const RetailMenuContext& ctx, float fw, float fh,
                          ui::List& out_ui);

// Race scenes
bool draw_starting_grid_scene(const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_prerace_assists_scene(const MultiGameShell& shell, const RetailMenuContext& ctx, float fw, float fh,
                                ui::List& out_ui);
bool draw_post_race_scene(const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_championship_event_modal(const RetailMenuContext& ctx, int cursor, std::string_view hub_title,
                                   std::string_view event_title, std::string_view event_subtitle,
                                   std::string_view division_name, std::string_view car_label, int divs_done,
                                   int divs_total, float fw, float fh, ui::List& out_ui);
bool draw_saving_loading_screen(const RetailMenuContext& ctx, const MultiGameUi4Host* ui4_host, bool saving_active,
                                double elapsed_s, float fw, float fh, ui::List& out_ui);
bool draw_grid_intro_banner(std::string_view hub_title, std::string_view event_title, double elapsed_s, float fw,
                            float fh, ui::List& out_ui);
bool draw_prerace_grid_menu(const RetailMenuContext& ctx, int cursor, std::string_view hub_title,
                            std::string_view event_title, float fw, float fh, ui::List& out_ui);
bool draw_countdown_words(double elapsed_s, bool is_go, double go_remaining_s, float fw, float fh, ui::List& out_ui);

// Upgrade shop scenes
void draw_auto_upgrade_classes_scene(const RetailMenuContext& ctx, int auto_class_cursor, float fw, float fh,
                                     ui::List& out_ui);
void draw_auto_upgrade_buy_modal_scene(const RetailMenuContext& ctx, const RetailAutoUpgradePreview& preview, float fw,
                                       float fh, ui::List& out_ui);
void draw_custom_upgrade_cats_scene(const RetailMenuContext& ctx, int custom_cat_cursor, float fw, float fh,
                                    ui::List& out_ui);

}  // namespace ui4retail
}  // namespace carview
