// Native FH1 driving HUD and circular tilted Colorado minimap for shift_forzatech_render.dll.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "forzatech_hud_retail.h"
#include "race/owt.h"
#include "screens/map/map_profile.h"
#include "shift/forzatech_render_api.h"
#include "traffic/roads.h"
#include "ui.h"

namespace carview {
class Renderer;
}  // namespace carview

namespace shift::vfs {
class VirtualFileSystem;
}  // namespace shift::vfs

namespace shift::forzatech_render {

class ForzaTechHud {
 public:
  void init(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& game_root,
            const std::string& world_name);

  void build_and_push(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h, carview::Renderer& renderer);

 private:
  void draw_tachometer(const ShiftDrivingHudState& hud, float dt, float real_t, float w, float h, float s);
  void draw_minimap(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float w, float h, float s);
  void draw_race_and_skill(const ShiftDrivingHudState& hud, float w, float h, float s);
  void draw_world_overlays(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float w, float h, float s);

  traffic::Roads roads_;
  RetailHudAssetHost retail_;
  bool roads_loaded_ = false;
  bool fonts_loaded_ = false;
  carview::MapProfileStyle map_style_{};
  carview::ui::List list_;
  std::vector<uint8_t> minimap_rgba_;
  std::vector<race::AiLinePoint> track_scratch_;
  std::vector<std::array<double, 2>> route_scratch_;
  double last_map_x_ = 1e9;
  double last_map_z_ = 1e9;
  float last_map_heading_ = 1e9f;
  size_t last_track_count_ = SIZE_MAX;
  bool minimap_uploaded_ = false;
  float prev_rpm_ = 0.0f;
  float rpm_rate_ = 0.0f;
  float abs_flash_ = 0.0f;
  float tcs_flash_ = 0.0f;
  float stm_flash_ = 0.0f;
};

}  // namespace shift::forzatech_render
