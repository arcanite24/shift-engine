// Title-pluggable HUD backend interface for shift_forzatech_render (FH1, FH2 360, FM3).
#pragma once

#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include "forzatech_hud_pois.h"
#include "forzatech_hud_retail.h"
#include "race/owt.h"
#include "shift/forzatech_render_api.h"
#include "ui.h"

namespace shift::forzatech_render {

struct ForzaTechHudDrawContext {
  carview::ui::List& list;
  RetailHudAssetHost& retail;
  const std::vector<StaticHudPoi>& static_pois;
  const std::vector<race::AiLinePoint>& circuit_route;
  float dt = 0.016f;
  float rpm_rate = 0.0f;
  float abs_flash = 0.0f;
  float tcs_flash = 0.0f;
  float stm_flash = 0.0f;
  float width = 1280.0f;
  float height = 720.0f;
  float scale = 1.0f;
  std::function<void()> draw_minimap;
};

class IForzaTechHudBackend {
 public:
  virtual ~IForzaTechHudBackend() = default;
  virtual std::string_view backend_id() const = 0;
  virtual bool uses_async_minimap() const = 0;
  virtual bool uses_horizon_skill_chain() const = 0;
  virtual void draw(const ShiftFrameDesc& frame, ForzaTechHudDrawContext& ctx) = 0;
};

std::unique_ptr<IForzaTechHudBackend> create_fh1_hud_backend();
std::unique_ptr<IForzaTechHudBackend> create_fh2_hud_backend();
std::unique_ptr<IForzaTechHudBackend> create_fm3_hud_backend();
std::unique_ptr<IForzaTechHudBackend> create_fm4_hud_backend();
std::unique_ptr<IForzaTechHudBackend> create_hud_backend_for_game(std::string_view game_id);

void draw_horizon_fallback_tachometer(carview::ui::List& list, const ShiftDrivingHudState& hud, float rpm_rate,
                                      float abs_flash, float tcs_flash, float real_t, float w, float h, float s);
void draw_horizon_fallback_race_and_skill(carview::ui::List& list, const ShiftDrivingHudState& hud, float w, float h,
                                          float s);

}  // namespace shift::forzatech_render
