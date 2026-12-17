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

namespace shift::forzatech_render {

class RetailHudAssetHost {
 public:
  struct State;
  bool init(const shift::vfs::VirtualFileSystem& vfs);
  bool ready() const { return ready_; }

  bool draw_gauge_analog(carview::ui::List& l, const ShiftDrivingHudState& hud, float rpm_rate, float abs_flash,
                         float tcs_flash, float stm_flash, float fw, float fh, float sc_val) const;
  bool draw_race_blocks(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh, float sc_val) const;
  void draw_skill_chain(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh, float sc_val) const;
  void draw_radio_station(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                          float sc_val) const;
  void draw_notifications_and_prompts(carview::ui::List& l, const ShiftDrivingHudState& hud, float fw, float fh,
                                      float sc_val) const;
  bool minimap_icon_sheet_uv(std::array<float, 4>& uv_out) const;

 private:
  std::shared_ptr<State> state_;
  bool ready_ = false;
};

}  // namespace shift::forzatech_render
