// GPU 2D UI Bridge for shift::ui::AnarkUiRuntime + In-Cockpit DigitalGauge RTT Host.
// Translates backend-neutral shift::ui::UiDrawCommand lists into carview::ui::List
// GPU instances and shelf-packs decoded UI/gauge textures into Renderer's GPU UI atlas.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "renderer.h"
#include "shift/ui/anark_runtime.h"
#include "shift/ui/loading_defs.h"
#include "shift/vfs/vfs.h"
#include "ui.h"

namespace carview {

// Loads disc .dt vector fonts and optional fontmap.xml directly through VFS
// and registers them with carview::ui. Returns count of distinct .dt fonts parsed.
size_t load_disc_vfonts_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id = {});

struct Ui4AtlasSlot {
  uint32_t x = 0;
  uint32_t y = 0;
  uint32_t w = 0;
  uint32_t h = 0;
  std::array<float, 4> uv{0.0f, 0.0f, 0.0f, 0.0f};
  uint64_t last_used_frame = 0;
  bool valid = false;
};

class Ui4GpuBridge {
 public:
  static constexpr uint32_t kRegionX0 = 2048;
  static constexpr uint32_t kRegionY0 = 2048;
  static constexpr uint32_t kRegionSize = 2048;

  Ui4AtlasSlot upload_rgba(Renderer* renderer, std::string_view key, uint32_t w, uint32_t h,
                           std::span<const uint8_t> rgba, bool force_update = false, uint32_t max_dim = 0);

  Ui4AtlasSlot resolve_texture(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                               std::string_view archive_vpath, std::string_view tex_path, uint32_t max_dim = 0);

  Ui4AtlasSlot resolve_car_thumbnail(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs, int32_t car_ordinal,
                                     std::string_view media_name, uint32_t max_dim = 256);

  Ui4AtlasSlot resolve_manufacturer_logo(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                                         std::string_view make_name, uint32_t max_dim = 128);

  Ui4AtlasSlot resolve_horizon_sprite(Renderer* renderer, const shift::vfs::VirtualFileSystem& vfs,
                                      std::string_view rel_path, uint32_t max_dim = 0);

  void emit_to_ui_list(Renderer* renderer, const shift::vfs::VirtualFileSystem* vfs, std::string_view archive_vpath,
                       std::span<const shift::ui::UiDrawCommand> cmds, float src_w, float src_h, float dst_x,
                       float dst_y, float dst_w, float dst_h, ui::List& out_list);

  void advance_frame() { ++atlas_frame_; }
  uint64_t atlas_frame() const { return atlas_frame_; }
  size_t cached_texture_count() const { return slots_.size(); }

 private:
  static constexpr uint64_t kRetireDelayFrames = 4u;
  bool find_cached_slot(Renderer* renderer, const std::string& key, Ui4AtlasSlot& out_slot);
  const shift::vfs::StreamingZipArchive* get_cached_archive(const shift::vfs::VirtualFileSystem& vfs,
                                                            std::string_view archive_vpath);
  Ui4AtlasSlot lookup_cached_slot(std::string_view archive_vpath, std::string_view tex_path) const;
  Ui4AtlasSlot decode_and_upload_xds(Renderer* renderer, std::string_view cache_key, std::span<const uint8_t> raw,
                                     uint32_t max_dim);

  uint32_t cursor_x_ = kRegionX0;
  uint32_t cursor_y_ = kRegionY0;
  uint32_t shelf_h_ = 0;
  uint64_t atlas_frame_ = 0;
  std::unordered_map<std::string, Ui4AtlasSlot> slots_;
  const shift::vfs::VirtualFileSystem* cached_vfs_ = nullptr;
  std::unordered_map<std::string, std::unique_ptr<shift::vfs::StreamingZipArchive>> archive_cache_;
  bool mfr_logo_index_built_ = false;
  std::vector<std::string> mfr_logo_members_;
};

// Southern Europe Anthem world (wx, wz) <-> Horizon.zip map UV [0..1] calibration.
bool fh2_map_world_to_uv(double wx, double wz, float& out_u, float& out_v);
bool fh2_map_uv_to_world(float u, float v, double& out_wx, double& out_wz);

enum class MultiGameUiScreen : uint8_t {
  kHud = 0,
  kPause = 1,
  kMapOrSeason = 2,
  kPreRace = 3,
  kPostRace = 4,
  kTitle = 5,
  kLoading = 6,
  kControls = 7,
};

MultiGameUiScreen parse_multi_game_ui_screen(std::string_view name);
const char* multi_game_ui_screen_name(MultiGameUiScreen screen);
bool is_fullscreen_overlay_screen(MultiGameUiScreen screen);

struct Fh2WorldMapState {
  std::array<float, 4> frame_uv{0.0f, 0.0f, 1.0f, 1.0f};
  float zoom = 1.0f;
  float pan_u = 0.0f;
  float pan_v = 0.0f;
  int filter_mode = 0;
  uint32_t filter_mask = 0x1FDu;
  int64_t fast_travel_cost_cr = 10000;
  bool fast_travel_free = false;
};

class MultiGameUi4Host {
 public:
  static constexpr size_t kScreenCount = 8;

  bool init(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id, std::string* error = nullptr);

  bool has_disc_scene(MultiGameUiScreen s) const;
  std::string active_scene_name() const;
  std::string scene_name(MultiGameUiScreen s) const;
  size_t loaded_scene_count() const;
  size_t last_cmd_count() const { return last_cmd_count_; }
  MultiGameUiScreen active_screen() const { return active_screen_; }
  void set_screen(MultiGameUiScreen s) { active_screen_ = s; }
  void cycle_screen();

  std::pair<std::string, std::string> loading_tip_keys(size_t index = 0) const;
  size_t loading_tip_count() const { return loading_tips_.size(); }
  const shift::ui::LoadingDefsCatalog& loading_defs() const { return loading_defs_; }
  const shift::ui::LoadingTipEntry* select_loading_tip(std::string_view group_name, double elapsed_s) const;

  bool render_active(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::UiViewModel& vm, float dt,
                     uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);

  Fh2WorldMapState& fh2_map_state() { return fh2_map_state_; }
  const Fh2WorldMapState& fh2_map_state() const { return fh2_map_state_; }
  void fh2_map_pan_delta(float du, float dv);

 private:
  struct ScreenSlot {
    bool loaded = false;
    std::string archive_vpath;
    std::string scene_stem;
    std::unique_ptr<shift::ui::AnarkUiRuntime> runtime;
  };

  void render_title_screen(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::UiViewModel& vm, uint32_t fb_w,
                           uint32_t fb_h, ui::List& out_ui);
  void render_loading_screen(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::UiViewModel& vm, uint32_t fb_w,
                             uint32_t fb_h, ui::List& out_ui);
  void render_controls_screen(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::UiViewModel& vm, uint32_t fb_w,
                              uint32_t fb_h, ui::List& out_ui);

  const shift::vfs::VirtualFileSystem* vfs_ = nullptr;
  std::string game_id_;
  MultiGameUiScreen active_screen_ = MultiGameUiScreen::kHud;
  std::array<ScreenSlot, kScreenCount> slots_{};
  std::vector<shift::ui::UiDrawCommand> last_cmds_;
  size_t last_cmd_count_ = 0;
  float map_anim_time_ = 0.0f;
  Fh2WorldMapState fh2_map_state_{};
  shift::ui::LoadingDefsCatalog loading_defs_{};
  std::vector<std::pair<std::string, std::string>> loading_tips_;
};

class DigitalGaugeRttHost {
 public:
  static constexpr uint32_t kRttWidth = 256;
  static constexpr uint32_t kRttHeight = 128;

  bool load_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view preferred_dash = {},
                     std::string* error = nullptr);

  bool loaded() const { return loaded_; }
  const std::string& archive_vpath() const { return archive_vpath_; }
  const std::string& scene_stem() const { return scene_stem_; }
  size_t last_draw_cmd_count() const { return last_cmds_.size(); }
  std::span<const shift::ui::UiDrawCommand> last_commands() const { return last_cmds_; }
  static constexpr uint32_t kGaugeRttGroupId = 0xD1617A1u;

  Ui4AtlasSlot update_rtt(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::DigitalGaugeTelemetry& tel,
                          float dt_seconds);

  void append_hud_widget(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::DigitalGaugeTelemetry& tel, float x,
                         float y, float w, float h, ui::List& ui_list);

  std::span<const uint8_t> rtt_rgba() const { return rtt_rgba_; }

 private:
  bool loaded_ = false;
  std::string archive_vpath_;
  std::string scene_stem_;
  shift::ui::AnarkUiRuntime runtime_;
  std::vector<shift::ui::UiDrawCommand> last_cmds_;
  std::vector<uint8_t> rtt_rgba_;
  Ui4AtlasSlot rtt_slot_{};
};

}  // namespace carview
