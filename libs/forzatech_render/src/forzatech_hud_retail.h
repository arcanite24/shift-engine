// Retail FH1 Anark UI4 (947_HUD) asset mount & renderer for shift_forzatech_render.dll.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "fh1data/ui_scene.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "ui.h"

namespace shift::vfs {
class VirtualFileSystem;
}  // namespace shift::vfs

namespace carview {
class SceneScreen;
}  // namespace carview

namespace shift::forzatech_render {

class RetailHudAssetHost {
 public:
  struct State;
  bool init(const shift::vfs::VirtualFileSystem& vfs);
  bool ready() const { return ready_; }
  carview::SceneScreen* acquire_hud_screen() const;

  bool draw_gauge_analog(carview::ui::List& l, const ShiftDrivingHudState& hud, float rpm_rate, float abs_flash,
                         float tcs_flash, float stm_flash, float fw, float fh, float sc_val,
                         float fuel_fraction = -1.0f) const;
  bool draw_race_blocks(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh, float sc_val) const;
  bool tick_skill_chain(const ShiftDrivingHudState& hud, double real_time_s, float dt_sec) const;
  void draw_skill_chain(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh, float sc_val) const;
  void draw_radio_station(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                          float sc_val) const;
  void draw_notifications_and_prompts(carview::ui::List& l, const ShiftDrivingHudState& hud, uint32_t frame_flags,
                                      float fw, float fh, float sc_val) const;
  void draw_world_nametags(carview::ui::List& l, const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float fw,
                           float fh, float sc_val) const;
  bool minimap_icon_sheet_uv(std::array<float, 4>& uv_out) const;
  bool minimap_large_icon_sheet_uv(std::array<float, 4>& uv_out) const;
  bool has_split_gear_hud() const { return split_gear_hud_; }

 private:
  std::shared_ptr<State> state_;
  bool ready_ = false;
  bool split_gear_hud_ = false;
};

struct MinimapIconSheets {
  std::array<float, 4> sheet_uv{};
  bool has_sheet = false;
  float du = 0.0f;
  float dv = 0.0f;
  std::array<float, 4> large_uv{};
  bool has_large = false;
  float ldu = 0.0f;
  float ldv = 0.0f;
  bool split_hud = false;

  std::array<float, 4> cell(int col, int row) const {
    return {sheet_uv[0] + float(col) * du, sheet_uv[1] + float(row) * dv, sheet_uv[0] + float(col + 1) * du,
            sheet_uv[1] + float(row + 1) * dv};
  }
};

void draw_minimap_poi_icon(carview::ui::List& list, const MinimapIconSheets& sheets, float px, float py, float sc,
                           float s, uint8_t icon_id, uint32_t fallback_col, bool is_new, bool is_completed);

}  // namespace shift::forzatech_render
