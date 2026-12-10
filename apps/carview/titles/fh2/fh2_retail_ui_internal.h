// Internal shared state and helpers for decomposed FH2 retail UI4 translation units.
#pragma once

#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "fh1data/ui_scene.h"
#include "fh1data/xds.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "shift/vfs/vfs.h"
#include "titles/fh2/fh2_retail_ui.h"

namespace carview {

struct MapTileRgba {
  uint32_t w = 0;
  uint32_t h = 0;
  std::vector<uint8_t> rgba;
  bool attempted = false;
  bool valid = false;
};

struct ProfileColor {
  uint8_t r = 255;
  uint8_t g = 255;
  uint8_t b = 255;
  uint8_t a = 255;
};

struct ProfileRoadStyle {
  float width = 3.0f;
  float outline_width = 5.0f;
  ProfileColor edge{24, 28, 36, 230};
  ProfileColor core{210, 214, 222, 240};
};

struct Fh2MapProfile {
  bool parsed = false;
  std::unordered_map<std::string, ProfileRoadStyle> roads;
  ProfileColor route_edge{8, 74, 108, 225};
  ProfileColor route_core{32, 216, 255, 255};
  ProfileColor track_edge{92, 12, 42, 225};
  ProfileColor track_core{250, 48, 112, 255};
  std::unordered_map<std::string, std::pair<int, int>> icon_cells;
};

struct Fh2RetailUiBridge {
  static constexpr int kHighRows = 3;
  static constexpr int kHighCols = 5;
  static constexpr uint32_t kMapViewW = 1024;
  static constexpr uint32_t kMapViewH = 576;
  static constexpr uint32_t kMinimapSize = 224;

  shift::vfs::StreamingZipArchive ui_zip;
  shift::vfs::StreamingZipArchive tex_zip;
  shift::vfs::StreamingZipArchive horizon_zip;
  std::unordered_map<std::string, std::unique_ptr<fh1::UiScene>> scene_cache;
  std::unordered_set<std::string> failed_textures;
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  const shift::catalog::StringTableResolver* loc = nullptr;

  MapTileRgba low_map;
  std::array<MapTileRgba, kHighRows * kHighCols> high_tiles;
  int high_tile_order = 0;

  std::vector<uint8_t> viewport_rgba;
  std::array<float, 4> viewport_uv{0.0f, 0.0f, 0.0f, 0.0f};
  bool viewport_valid = false;
  float last_vis_u0 = -1.0f;
  float last_vis_v0 = -1.0f;
  float last_vis_u1 = -1.0f;
  float last_vis_v1 = -1.0f;
  uint32_t last_loaded_mask = 0u;

  std::vector<uint8_t> minimap_rgba;
  std::array<float, 4> minimap_uv{0.0f, 0.0f, 0.0f, 0.0f};

  std::string icon_sheet_lang;
  std::array<float, 4> icon_sheet_large_uv{0.0f, 0.0f, 0.0f, 0.0f};
  std::array<float, 4> icon_sheet_small_uv{0.0f, 0.0f, 0.0f, 0.0f};
  bool has_icon_sheet_large = false;
  bool has_icon_sheet_small = false;

  bool profiles_loaded = false;
  Fh2MapProfile full_profile;
  Fh2MapProfile mini_profile;
};

namespace fh2ui {

std::shared_ptr<Fh2RetailUiBridge> active_bridge();
void set_active_bridge(const std::shared_ptr<Fh2RetailUiBridge>& bridge);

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
std::string loc_lang_fallback(std::string_view lang, std::string_view en, std::string_view es, std::string_view fr,
                              std::string_view de, std::string_view it);
bool node_subtree_bounds(const SceneDraw& sd, int node, std::array<float, 4>& out_rect);
bool emit_node_hit(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, int node, uint32_t group, int index,
                   float dx_canvas = 0.0f, float dy_canvas = 0.0f, float stretch_x = 1.0f);
std::string class_sm_texture(std::string_view cls);
std::string class_lg_texture(std::string_view cls);
std::string clamp_text_width(const SceneDraw& sd, int node, std::string_view raw, float max_w);

bool read_bridge_asset(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, std::string_view rel_path,
                       std::vector<uint8_t>& out);
bool decode_xds_into_tile(std::span<const uint8_t> raw, MapTileRgba& dst);
void downsample_halving_to_limit(fh1::RgbaImage& img, uint32_t max_dim);
void ensure_map_profiles_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs);
void ensure_map_icon_sheets_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string_view lang);
std::array<float, 4> map_icon_cell_uv(const std::array<float, 4>& sheet_uv, int cx, int cy);
std::pair<int, int> resolve_profile_icon_cell(const Fh2MapProfile& prof, std::string_view key, int def_x, int def_y);
void ensure_low_map_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs);
void ensure_high_tile_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, int r, int c);
bool sample_map_uv_rgb(const Fh2RetailUiBridge& bridge, float u, float v, uint8_t out_rgb[3]);
bool update_map_viewport_composite(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, float vis_u0,
                                   float vis_v0, float vis_u1, float vis_v1, std::array<float, 4>& out_uv);

void bind_anthem_player_bar(SceneScreen& sc, int player_bar, const Fh2RetailMenuContext& ctx);
void prepare_inline_button_bar(SceneScreen& sc, int button_bar);
void draw_fh2_help_bar(ui::List& out_ui, float fw, float fh,
                       const std::vector<std::pair<std::string, std::string>>& prompts);

bool draw_fh2_gauge_analog(ui::List& l, const Fh2RetailHudInput& in, const SceneFrame& f);
bool draw_fh2_race_blocks(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);
void draw_fh2_skill_chain(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);
void draw_fh2_notification(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);
void draw_fh2_vo_subtitle(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);
void draw_fh2_mode_banner(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);
void draw_fh2_mirror_bezel(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);
void draw_fh2_retail_minimap(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val);

bool draw_fh2_title_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_fh2_loading_scene(const Fh2RetailMenuContext& ctx, const MultiGameUi4Host* ui4_host, float fw, float fh,
                            ui::List& out_ui);
bool draw_fh2_controls_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_fh2_pause_scene(const Fh2RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                          ui::List& out_ui);
bool draw_fh2_map_scene(Renderer* renderer, Ui4GpuBridge& bridge, MultiGameUi4Host& ui4_host,
                        const shift::ui::UiViewModel& vm, const Fh2RetailMenuContext& ctx, float fw, float fh,
                        ui::List& out_ui);
bool draw_fh2_starting_grid_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_fh2_prerace_assists_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                    ui::List& out_ui);
bool draw_fh2_post_race_scene(const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui);
bool draw_fh2_garage_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                           ui::List& out_ui);
bool draw_fh2_skill_tree_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                               ui::List& out_ui);
bool draw_fh2_event_hub_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                              ui::List& out_ui);
bool draw_fh2_upgrade_tuning_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                   ui::List& out_ui);
bool draw_fh2_paint_livery_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                 ui::List& out_ui);
bool draw_fh2_wheelspin_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                              ui::List& out_ui);

}  // namespace fh2ui
}  // namespace carview
