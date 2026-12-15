// Internal shared tables, layouts, and helpers for decomposed apps/carview/screens/shell_*.cpp TUs.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "screens/shell_host.h"

namespace carview::shell_detail {

struct UpgradeCategorySpec {
  const char* name;
  const char* short_desc;
  uint64_t base_cost;
  std::array<int, 3> pi_deltas;
  std::array<float, 5> max_stat_bonus;
};

struct Fh2PerkSpec {
  const char* title;
  const char* effect_desc;
  int cost_sp;
};

struct ResolvedFh2Perk {
  int id = 0;
  int row = 0;
  int col = 0;
  int cost_sp = 1;
  std::string title;
  std::string desc;
};

struct PerksLayout {
  float gx0 = 20.0f;
  float gy0 = 68.0f;
  float gw = 800.0f;
  float gy1 = 672.0f;
  float grid_x0 = 38.0f;
  float grid_y0 = 134.0f;
  float tile_gap = 10.0f;
  float tile_w = 140.0f;
  float tile_h = 90.0f;
  float cx0 = 892.0f;
  float cy0 = 68.0f;
  float cw = 368.0f;
  float cy1 = 672.0f;
  float unlock_btn_y0 = 344.0f;
  float unlock_btn_h = 48.0f;
  float spin_btn_y0 = 604.0f;
  float spin_btn_h = 52.0f;
};

struct StarterCarLayout {
  size_t visible_cards = 3;
  float mw = 1120.0f;
  float mh = 568.0f;
  float mx0 = 80.0f;
  float my0 = 76.0f;
  float card_gap = 22.0f;
  float card_w = 340.0f;
  float card_h = 380.0f;
  float cards_x0 = 108.0f;
  float cards_y0 = 188.0f;
  float prompt_y0 = 588.0f;
  float prompt_h = 40.0f;
};

struct BarnFindCounts {
  size_t found = 0;
  size_t ready = 0;
  size_t total = 0;
};

struct PaintFinishSpec {
  const char* name;
  cars::livery::VinylFinish finish;
  float roughness;
  float metallic;
};

struct PaintSwatchSpec {
  const char* full_name;
  const char* short_name;
  std::array<float, 3> rgb;
};

struct LiveryPresetSpec {
  const char* label;
  const char* key;
  std::array<uint32_t, 3> dots;
};

struct VinylShapeSpec {
  const char* full_name;
  const char* short_name;
  cars::livery::VinylShapeKind shape;
  float default_scale_x;
  float default_scale_y;
};

struct VinylInkSpec {
  const char* name;
  std::array<float, 4> rgba;
};

struct LiveryEditorLayout {
  float rx0 = 20.0f, ry0 = 68.0f, rw = 360.0f, ry1 = 672.0f;
  float inner_x0 = 34.0f, inner_w = 332.0f;
  float tab_y0 = 80.0f, tab_h = 28.0f, tab_gap = 6.0f, tab_w = 106.0f;
  float finish_y0 = 144.0f, finish_h = 30.0f, finish_gap = 6.0f;
  float swatch_y0 = 248.0f, swatch_cell_h = 72.0f, swatch_gap = 8.0f;
  float preset_y0 = 438.0f, preset_h = 46.0f, preset_gap = 8.0f;
  float shape_y0 = 142.0f, shape_h = 40.0f, shape_gap = 6.0f;
  float slider_y0 = 242.0f, slider_step = 50.0f, slider_h = 46.0f;
  float slider_track_x0 = 44.0f, slider_track_x1 = 356.0f;
  float ink_y0 = 468.0f, ink_h = 34.0f, ink_gap = 6.0f;
  float vbtn_stamp_y0 = 518.0f, vbtn_stamp_h = 38.0f;
  float vbtn_row2_y0 = 562.0f, vbtn_row2_h = 36.0f;
  float vbtn_row3_y0 = 604.0f, vbtn_row3_h = 36.0f, vbtn_gap = 8.0f;
  float layer_list_y0 = 160.0f, layer_row_step = 53.0f, layer_row_h = 47.0f;
  size_t layer_max_vis = 8;
  float layer_bar_y0 = 598.0f, layer_bar_h = 42.0f, layer_bar_gap = 6.0f;
  float cw = 300.0f, cx0 = 960.0f, cy0 = 68.0f, ch = 476.0f;
  bool show_right_card = true;
  float rcta_apply_y0 = 438.0f, rcta_apply_h = 40.0f;
  float rcta_sub_y0 = 486.0f, rcta_sub_h = 38.0f;
};

constexpr size_t kLiveryVinylRowCount = 11;

const std::array<UpgradeCategorySpec, MultiGameShell::kUpgradeCategoryCount>& upgrade_specs();
const std::array<const char*, 4>& engine_swap_tier_names();
const std::array<const char*, 4>& drivetrain_swap_tier_names();
const std::array<const char*, 4>& aspiration_swap_tier_names();
const std::array<const char*, 4>& tier_names();
const std::array<const char*, 5>& stat_names();
const std::array<Fh2PerkSpec, MultiGameShell::kFh2PerkCount>& fh2_perk_specs();
const std::array<PaintFinishSpec, MultiGameShell::kPaintFinishCount>& paint_finishes();
const std::array<PaintSwatchSpec, MultiGameShell::kPaintSwatchCount>& paint_swatches();
const std::array<LiveryPresetSpec, MultiGameShell::kLiveryPresetCount>& livery_presets();
const std::array<VinylShapeSpec, MultiGameShell::kVinylShapeCount>& vinyl_shapes();
const std::array<VinylInkSpec, MultiGameShell::kVinylInkCount>& vinyl_inks();

ResolvedFh2Perk resolve_fh2_perk_at(const std::vector<ShellFh2PerkEntry>& perks, size_t idx);
int fh2_perk_id_at(const std::vector<ShellFh2PerkEntry>& perks, size_t idx);
bool fh2_perk_unlocked_id(uint32_t mask, int perk_id);
bool fh2_perk_unlocked(uint32_t mask, size_t idx);
bool fh2_perk_adjacent_to_unlocked_grid(const std::vector<ShellFh2PerkEntry>& perks, uint32_t mask, size_t idx);
size_t fh2_perk_unlocked_count(uint32_t mask);
PerksLayout compute_perks_layout(float vw, float vh);
StarterCarLayout compute_starter_car_layout(float vw, float vh, size_t total_opts);
BarnFindCounts compute_barn_find_counts(const std::vector<Fh2BarnFindRow>& barns);

const char* vinyl_shape_label(cars::livery::VinylShapeKind kind);
const char* vinyl_side_label(cars::livery::VinylSide side);
uint32_t rgb_to_u32(const std::array<float, 3>& rgb, uint8_t alpha = 255u);
uint32_t rgba_to_u32(const std::array<float, 4>& c);
float wrap_deg_0_355(float deg);
LiveryEditorLayout compute_livery_layout(float vw, float vh);

std::string sanitize_ui_text(std::string_view s);
std::string fit_text(std::string_view raw, const ui::TextStyle& style, float max_w);
float draw_fitted_text(ui::List& out_ui, float x, float y, std::string_view raw, const ui::TextStyle& base_style,
                       float max_w, float min_size = 0.0f);
void draw_wrapped_text(ui::List& out_ui, float x, float y, std::string_view raw, const ui::TextStyle& style,
                       float max_w, float line_step, int max_lines, float min_size = 7.0f);

uint32_t fh2_wristband_color(std::string_view name);
uint32_t fh2_career_category_color(std::string_view mode, std::string_view category);
std::string fh2_career_category_label(const Fh2CareerEventRow& row);
bool uv_rect_valid(const std::array<float, 4>& uv);
void draw_make_logo_icon(ui::List& out_ui, float x0, float y0, float w, float h, std::array<float, 4> uv,
                         uint32_t bg = ui::rgba(20, 26, 38, 215));
void draw_car_thumbnail_banner(ui::List& out_ui, float x0, float y0, float w, float h, std::array<float, 4> thumb_uv,
                               const std::array<float, 4>* make_logo_uv = nullptr);
float garage_detail_card_height(bool has_thumb, float extra_h);
std::string format_number_commas(uint64_t v);
std::string format_credits(uint64_t cr);
std::string format_lap_time(double sec);
int compute_assists_bonus_pct(const DrivingAssistsConfig& cfg);
const char* suggested_line_label(SuggestedLineMode m);
uint32_t class_badge_color(std::string_view cls);
void draw_class_pi_badge(ui::List& out_ui, float x, float y, float h, std::string_view cls, int pi);
bool point_in_rect(float x, float y, float x0, float y0, float x1, float y1);
double quantize_slider(double min_v, double max_v, double step, double t01);

}  // namespace carview::shell_detail
