// Shared title-agnostic Anark UI4 scene-binding toolkit for native disc .fbf/.bsg/.bgf
// rendering across all ForzaTech titles (no hand-built fallback rectangles/modals).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "scene_screen.h"
#include "scene_timeline.h"
#include "ui/ui4_bgf_motion.h"

namespace carview {

// Persistent per-slot SceneTimeline cache so screens and HUD components drive
// authentic BGF slides, curves, and events smoothly across frames.
class Ui4SceneTimelineCache {
 public:
  SceneTimeline& acquire(std::string_view slot_key, const fh1::UiScene* scene, bool init_all_components = true);
  void reset_slot(std::string_view slot_key);
  void clear();

  // Drives a component's slide by name (switching only when target changes),
  // advances dt_sec, and writes timeline state into sc.bindings().
  bool drive_slide(SceneScreen& sc, std::string_view slot_key, std::string_view slide_name, float dt_sec,
                   uint32_t component = 0u, bool init_all_components = true, int apply_root = -1);

  // Drives a named sub-component node's slide (e.g. a HUD widget inside 947_HUD),
  // using lazy component init and subtree-scoped apply() for low overhead.
  bool drive_node_slide(SceneScreen& sc, std::string_view slot_key, int comp_node, std::string_view slide_name,
                        float dt_sec, int apply_root = -1);

  // Fires a BGF event on a cached timeline slot and advances dt_sec.
  int fire_event(SceneScreen& sc, std::string_view slot_key, std::string_view event_name, float dt_sec, int owner = -1,
                 bool init_all_components = true, int apply_root = -1);

 private:
  struct Entry {
    const fh1::UiScene* scene = nullptr;
    SceneTimeline timeline;
  };
  std::unordered_map<std::string, Entry> entries_;
};

Ui4SceneTimelineCache& ui4_timeline_cache();

// Reusable SceneDraw / SceneScreen traversal, layout, and hit-zone helpers.
namespace ui4kit {
struct DeferredHit {
  int node = -1;
  uint32_t group = 0;
  int index = -1;
  float dx = 0.0f;
  float stretch_x = 1.0f;
};
void bind_tab_strip(SceneScreen& sc, const SceneDraw& sd, int tc, std::span<const std::string> labels, int active_tab,
                    bool show_notif, int enabled, std::vector<DeferredHit>& hits);
int select_grid(SceneScreen& sc, const SceneDraw& sd, int tab, int count);
void fit_tile_highlight(SceneScreen& sc, const SceneDraw& sd, int btn);
void bind_tall_tile_icon(SceneScreen& sc, const SceneDraw& sd, int btn, std::string_view icon_node,
                         std::string_view tex_key);
void bind_hub_progress_stats(SceneScreen& sc, const SceneDraw& sd, int tile_node, int done, int total);
void bind_tile_ratio(SceneScreen& sc, const SceneDraw& sd, int parent_set, std::string_view child_name,
                     const std::string& num, const std::string& denom);

int find_child(const SceneDraw& sd, int parent, std::string_view name);
int find_child_ci(const SceneDraw& sd, int parent, std::string_view name);
int find_child_path(const SceneDraw& sd, int parent, std::string_view path);
int find_first_text(const SceneDraw& sd, int parent);
float animated_node_y(SceneScreen& sc, int node);

// Shows a node and lifts zero-opacity descendants to full opacity so hidden
// BGF-gated subtrees render crisply when explicitly activated.
void show_subtree_raised(SceneScreen& sc, int node, float root_alpha = 1.0f);

// Hides direct children of parent (or top-level root nodes when parent < 0)
// except those listed in keep_nodes.
void hide_siblings_except(SceneScreen& sc, int parent, std::span<const int> keep_nodes);

// Truncates raw text with "..." so its measured width stays within max_w canvas px.
std::string clamp_text_width(const SceneDraw& sd, int node, std::string_view raw, float max_w);

// Sets text on a scene text node, scaling down (down to min_scale) before truncating
// to stay strictly within max_w canvas pixels.
void bind_fitted_text(SceneScreen& sc, int node, std::string_view raw, float max_w, uint32_t tint = 0u,
                      float min_scale = 0.55f);

// Emits a clickable HitZone from the scene node's real cropped canvas bounds.
bool emit_scene_hit(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, int node, uint32_t group, int index,
                    float dx_canvas = 0.0f, float dy_canvas = 0.0f, float stretch_x = 1.0f);

// Maps a controller prompt key ("A", "B", "X", "Y", "LB", "RB", "LT", "RT", "START",
// "BACK", "LS", "RS", "DPAD") to its retail UI4 controller texture key.
std::string controller_button_texture_key(std::string_view button);

// Binds an inline or standalone BUTTON_BAR_SCENE ButtonBar subtree (HelpButton0..6)
// with controller glyph textures, localized labels, and sequential horizontal layout.
// Returns count of bound buttons; emits clickable kHitButton (or custom group) zones
// when out_hits is non-null.
struct ButtonPrompt {
  std::string button;
  std::string label;
};

struct ButtonHitSlot {
  std::array<float, 4> rect{};
  int prompt_index = -1;
};

int bind_scene_button_bar(SceneScreen& sc, int button_bar_node, std::span<const ButtonPrompt> prompts,
                          std::vector<ButtonHitSlot>* out_hit_slots = nullptr, bool show_grad = true);

// Draws the standalone retail BUTTON_BAR_SCENE with clickable HitZones.
bool draw_retail_button_bar_scene(ui::List& out_ui, float fw, float fh, std::span<const ButtonPrompt> prompts,
                                  uint32_t hit_group = ui4::kHitButton, bool show_grad = false);

// Draws a retail saving/loading spinner toast from 035_D_LOADING / H_MESSAGE_POPUP.
bool draw_retail_saving_spinner(ui::List& out_ui, std::string_view label, double anim_time_s, float alpha, float fw,
                                float fh, bool fullscreen_dark = false);

// ---- Native Retail Modal Scene Binders (H_MESSAGE_POPUP / Anth_MESSAGE_OPTIONS_POPUP / H_POPUP_MENU) ----

struct ModalSpec {
  std::string title;
  std::string message;
  std::vector<std::string> options;  // Empty -> info/confirm H_MESSAGE_POPUP; non-empty -> selectable options
  int selected_option = 0;
  std::vector<ButtonPrompt> prompts;
  bool draw_footer = true;
  bool show_spinner = false;
  float spinner_angle_rad = 0.0f;
  float bg_alpha = 0.72f;
  uint32_t selected_tint = ui::rgba(242, 82, 29, 255);
  uint32_t unselected_tint = ui::rgba(250, 251, 253, 255);
  uint32_t selected_text_tint = ui::rgba(255, 255, 255, 255);
  uint32_t unselected_text_tint = ui::rgba(20, 22, 26, 255);
};

// Renders a retail message modal via H_MESSAGE_POPUP (no options) or
// Anth_MESSAGE_OPTIONS_POPUP / H_MESSAGE_POPUP_MENU (with Yes/No options).
bool draw_retail_message_modal(ui::List& out_ui, const ModalSpec& spec, float fw, float fh, float dt_sec = 0.0f);

// Renders a retail action-list popup menu via H_POPUP_MENU (e.g. "SELECT AN ACTION").
bool draw_retail_popup_menu(ui::List& out_ui, const ModalSpec& spec, float fw, float fh, float dt_sec = 0.0f);

// ---- Native Retail Grid Menu Scene Binder (Grid_Menu/Group/Grid_Menu_01) ----

struct GridTileSpec {
  std::string title;
  std::string desc;
  std::string bg_texture;    // Optional texture swap on White_BG / photo node
  uint32_t bg_tint = 0u;     // 0 = keep scene/default white tint
  uint32_t title_tint = 0u;  // 0 = keep scene default
  uint32_t desc_tint = 0u;   // 0 = keep scene default
  float max_title_w = 240.0f;
  bool hide_desc = false;
  int hit_index = -1;
};

struct GridMenuConfig {
  std::string scene_name;
  std::string title_prefix;  // TitleTapeText_Previous (breadcrumb prefix)
  std::string title_main;    // TitleTapeText (active screen title)
  int selected_tile = 0;
  float bg_fade_alpha = 0.50f;
  uint32_t highlight_tint = ui::rgba(242, 82, 29, 255);
  bool show_player_bar = true;
  std::vector<GridTileSpec> tiles;
  std::vector<ButtonPrompt> prompts;
};

// Prepares a Grid_Menu_01 scene's TitleTape and Button_0..N tiles inside `sc`.
// Caller may bind PlayerBar or scene-specific extra nodes before calling sc.draw().
// Populates out_tile_nodes with bound tile node indices for HitZone emission.
bool bind_retail_grid_menu(SceneScreen& sc, const GridMenuConfig& cfg, std::vector<int>* out_tile_nodes = nullptr);

// Emits HitZones for all tile nodes returned by bind_retail_grid_menu().
void emit_grid_menu_hits(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, std::span<const int> tile_nodes,
                         std::span<const GridTileSpec> tiles);

// ---- Shared 108_C_BUY_CARSELECT Showcase Card Binder ----

struct CarSelect108CardSpec {
  std::string make_name;
  std::string model_name;
  int year = 1998;
  int pi = 500;
  std::string class_badge_tex;  // Large class badge texture key (e.g. T:UI4/Icons/Class/Class_B_LG)
  std::string drivetrain = "RWD";
  int engine_placement_id = 1;  // 1=Front, 2=Mid, 3=Rear
  std::string bucket_title;     // Empty -> hide BUCKET block
  std::string bucket_value;
  bool show_price = false;
  std::string price_text;
  std::array<float, 5> stats_0_10{5.0f, 5.0f, 5.0f, 5.0f, 5.0f};
  bool hide_car_thumb = false;
};

// Binds CAR_STATS (TitleBar, INFO, LOGO, CLASS_SM, DRIVETRAIN, BUCKET, PRICE, STATS)
// on a 108_C_BUY_CARSELECT scene, hiding unused placeholder flags/tokens/badges.
void bind_car_select_108_card(SceneScreen& sc, const SceneDraw& sd, const CarSelect108CardSpec& spec,
                              std::array<float, 4>* out_car_rect = nullptr,
                              std::vector<ui4motion::StatBarDrawSpec>* out_stat_bars = nullptr);

struct CarSelect108SlotInput {
  int hit_index = -1;
  bool empty = false;
  bool selected = false;
  bool equipped = false;
  bool has_thumb = false;
  std::array<float, 4> thumb_uv{0.0f, 0.0f, 0.0f, 0.0f};
};

struct CarSelect108SlotDraw {
  int hit_index = -1;
  std::array<float, 4> rect{};
  float dy = 0.0f;
  bool has_thumb = false;
  std::array<float, 4> thumb_uv{0.0f, 0.0f, 0.0f, 0.0f};
};

// Binds TitleTape with a single active title (hiding TitleTapeText_Previous and fitting the yellow tape).
void bind_single_title_tape(SceneScreen& sc, const SceneDraw& sd, std::string_view title);

// Binds CAR_LIST carousel slots (CAR_LIST_ITEM_0..14) on 108_C_BUY_CARSELECT with smooth glide
// and focused-card pop-up elevation; returns effective list_dx and slot draw overlays.
float bind_car_select_108_carousel(SceneScreen& sc, const SceneDraw& sd, std::span<const CarSelect108SlotInput> slots,
                                   float target_left_x, float rh_scale, float glide_dx, float focus_pop_01,
                                   std::vector<CarSelect108SlotDraw>& out_slots);

// Renders scaled 108_C_BUY_CARSELECT stat bar fills, hero thumbnail, and carousel slot thumbnails + HitZones.
void draw_car_select_108_overlays(ui::List& out_ui, const SceneFrame& f, float rh_scale, float list_dx,
                                  std::span<const ui4motion::StatBarDrawSpec> stat_bars,
                                  const std::array<float, 4>* hero_rect, bool has_hero_thumb,
                                  const std::array<float, 4>& hero_uv,
                                  std::span<const CarSelect108SlotDraw> slot_draws);

// ---- Shared H_POST_RACE_CREDITS_BREAKDOWN Rewards Screen ----

struct PostRaceCreditRow {
  std::string label;
  std::string bonus;
  std::string value;
  bool show_credit_icon = true;
};

struct PostRaceCreditsSpec {
  std::string title;
  std::vector<PostRaceCreditRow> rows;
  std::string total_label = "TOTAL";
  std::string total_value;
  std::string balance_label = "BALANCE";
  std::string balance_value;
  std::vector<ButtonPrompt> prompts;
};

// Draws the retail H_POST_RACE_CREDITS_BREAKDOWN awards scene (replaces bare popups).
bool draw_post_race_credits_breakdown(ui::List& out_ui, const PostRaceCreditsSpec& spec, float fw, float fh);

// ---- Shared 114_C_BUY_BUYCAR_COLOR / 501_C_LIV_COLOR Paint Picker ----

struct PaintColorSceneSpec {
  std::string title = "PAINT COLOR";
  std::vector<std::string> tabs;
  int active_tab = 0;
  bool show_bumpers = false;
  bool use_list_strip = false;  // true -> COLOR_LIST (LIV_PAINT_LIST_CHIP1..20), false -> COLOR_GRID (240 chips)
  std::vector<uint32_t> swatches_rgba;
  int selected_index = 0;
  bool hide_player_bar = true;
};

// Binds 114_C_BUY_BUYCAR_COLOR (or 501_C_LIV_COLOR fallback) in either horizontal factory-swatch strip mode
// or 240-chip palette grid mode, returning bound chip node indices for HitZone emission.
bool bind_paint_color_scene(SceneScreen& sc, const PaintColorSceneSpec& spec,
                            std::vector<int>* out_chip_nodes = nullptr);

}  // namespace ui4kit
}  // namespace carview
