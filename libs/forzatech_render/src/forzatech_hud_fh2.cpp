// Xbox 360 FH2 Stage 4 HUD backend (100% retail 947_HUD assets + ShiftHorizonHudExt bindings).
#include "forzatech_hud_backend.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "forzatech_hud_retail_internal.h"

namespace shift::forzatech_render {
namespace {

using namespace hud_retail_detail;

void draw_fh2_satnav_widget(carview::SceneScreen& sc, carview::ui::List& list, const ShiftHorizonHudExt& ext, float w,
                            float h, float s) {
  if (ext.satnav_prompt[0] == '\0') return;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("SatNavCommands");
  if (root < 0) return;
  sc.bindings().fit_text = false;
  sc.show(root, 1.0f);
  if (const int main_n = find_child(sd, root, "Main"); main_n >= 0) {
    sc.show(main_n, 1.0f);
    if (const int cmds = find_child(sd, main_n, "Commands"); cmds >= 0) {
      sc.show(cmds, 1.0f);
      for (int c : sd.children_of(cmds)) sc.hide(c);
      if (const int item1 = find_child(sd, cmds, "SatNavCommandItem1"); item1 >= 0) {
        show_all(sc, item1, 1.0f);
        sc.text(find_child(sd, item1, "TEXT_NAME"), ext.satnav_prompt);
      }
    }
  }
  if (const int vm = find_child(sd, root, "VoiceMic"); vm >= 0) {
    sc.show(vm, 1.0f);
    if (const int say = find_child(sd, vm, "SAY_GPS"); say >= 0) {
      sc.show(say, 1.0f);
      sc.text(say, ext.satnav_prompt);
    }
    sc.hide(find_child(sd, vm, "VOICE_MIC_Unavailable"));
  }
  sc.draw(list, make_hud_frame(HudAnchor::kBottomLeft, w, h, s), root);
}

void draw_fh2_road_trip_banner(carview::SceneScreen& sc, carview::ui::List& list, const ShiftDrivingHudState& hud,
                               const ShiftHorizonHudExt& ext, float w, float h, float s) {
  if (ext.road_trip_dest[0] == '\0' || hud.instruction_active != 0u) return;
  const carview::SceneDraw& sd = sc.scene();
  const int inst = sc.node("HUDInstruction");
  if (inst < 0) return;
  sc.bindings().fit_text = false;
  sc.show(inst, 1.0f);
  sc.hide(find_child(sd, inst, "ObjectiveMiddle"));
  const int bot = find_child(sd, inst, "ObjectiveBottom");
  if (bot < 0) return;
  show_all(sc, bot, 1.0f);
  const int bar = find_child(sd, bot, "Bar");
  if (const int t1 = direct_child(sd, bar, "Text"); t1 >= 0) sc.text(t1, ext.road_trip_dest);
  sc.hide(direct_child(sd, bar, "Text2"));
  sc.hide(direct_child(sd, bar, "Icon"));
  sc.draw(list, make_hud_frame(HudAnchor::kTop, w, h, s), inst);
}

void draw_fh2_xp_bar(carview::SceneScreen& sc, carview::ui::List& list, const ShiftHorizonHudExt& ext, float w, float h,
                     float s) {
  if (ext.driver_level == 0u || (ext.xp_next_level == 0u && ext.bucket_list_active == 0u)) return;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("XP_Bar");
  if (root < 0) return;
  sc.bindings().fit_text = false;
  show_all(sc, root, 1.0f);
  sc.text(find_child(sd, root, "TEXT_CURRENT_LEVEL"), std::to_string(ext.driver_level));
  sc.text(find_child(sd, root, "TEXT_NEXT_LEVEL"), std::to_string(ext.driver_level + 1u));
  if (const int xp_txt = find_child(sd, root, "TEXT_XP_GAINED"); xp_txt >= 0) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%u XP", ext.xp_total);
    sc.text(xp_txt, buf);
  }
  if (const int fill = find_child(sd, root, "FillBar"); fill >= 0 && ext.xp_next_level > 0u) {
    const float frac = std::clamp(float(ext.xp_total) / float(ext.xp_next_level), 0.0f, 1.0f);
    for (int c : sd.children_of(fill)) {
      const auto r = sd.rect(c);
      sc.at(c).visible_width = std::max(0.0f, (r[2] - r[0]) * frac);
    }
  }
  sc.draw(list, make_hud_frame(HudAnchor::kTop, w, h, s), root);
}

void draw_fh2_horizon_ext(RetailHudAssetHost& retail, carview::ui::List& list, const ShiftDrivingHudState& hud,
                          const ShiftHorizonHudExt& ext, bool show_xp_bar, float w, float h, float s) {
  if (!retail.ready()) return;
  if (ext.satnav_prompt[0] != '\0') {
    if (carview::SceneScreen* sc = retail.acquire_hud_screen()) draw_fh2_satnav_widget(*sc, list, ext, w, h, s);
  }
  if (ext.road_trip_dest[0] != '\0' && hud.instruction_active == 0u) {
    if (carview::SceneScreen* sc = retail.acquire_hud_screen()) draw_fh2_road_trip_banner(*sc, list, hud, ext, w, h, s);
  }
  if (show_xp_bar && ext.driver_level > 0u && (ext.xp_next_level > 0u || ext.bucket_list_active != 0u)) {
    if (carview::SceneScreen* sc = retail.acquire_hud_screen()) draw_fh2_xp_bar(*sc, list, ext, w, h, s);
  }
}

class Fh2HudBackend final : public IForzaTechHudBackend {
 public:
  std::string_view backend_id() const override { return "fh2"; }
  bool uses_async_minimap() const override { return true; }
  bool uses_horizon_skill_chain() const override { return true; }

  void draw(const ShiftFrameDesc& frame, ForzaTechHudDrawContext& ctx) override {
    if (!frame.hud) return;
    if (ctx.draw_minimap) ctx.draw_minimap();
    if (!ctx.retail.draw_gauge_analog(ctx.list, *frame.hud, ctx.rpm_rate, ctx.abs_flash, ctx.tcs_flash, ctx.stm_flash,
                                      ctx.width, ctx.height, ctx.scale)) {
      draw_horizon_fallback_tachometer(ctx.list, *frame.hud, ctx.rpm_rate, ctx.abs_flash, ctx.tcs_flash,
                                       frame.real_time_sec, ctx.width, ctx.height, ctx.scale);
    }
    if (!ctx.retail.draw_race_blocks(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale)) {
      if (frame.hud->in_race) {
        draw_horizon_fallback_race_and_skill(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale);
      }
    }
    ctx.retail.draw_skill_chain(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale);
    ctx.retail.draw_radio_station(ctx.list, *frame.hud, ctx.width, ctx.height, ctx.scale);
    ctx.retail.draw_notifications_and_prompts(ctx.list, *frame.hud, frame.frame_flags, ctx.width, ctx.height,
                                              ctx.scale);
    ctx.retail.draw_world_nametags(ctx.list, *frame.hud, frame, ctx.width, ctx.height, ctx.scale);
    if (frame.horizon_hud_ext) {
      const bool show_xp = tick_xp_bar_visibility(*frame.hud, *frame.horizon_hud_ext, ctx.dt);
      draw_fh2_horizon_ext(ctx.retail, ctx.list, *frame.hud, *frame.horizon_hud_ext, show_xp, ctx.width, ctx.height,
                           ctx.scale);
    }
  }

 private:
  bool tick_xp_bar_visibility(const ShiftDrivingHudState& hud, const ShiftHorizonHudExt& ext, float dt) {
    if (!xp_initialized_) {
      xp_initialized_ = true;
      prev_xp_total_ = ext.xp_total;
      prev_driver_level_ = ext.driver_level;
      prev_rank_up_seq_ = hud.pop_rank_up_seq;
      return false;
    }
    if (ext.xp_total > prev_xp_total_ || ext.driver_level > prev_driver_level_ ||
        hud.pop_rank_up_seq != prev_rank_up_seq_) {
      xp_bar_timer_s_ = 4.0f;
    }
    prev_xp_total_ = ext.xp_total;
    prev_driver_level_ = ext.driver_level;
    prev_rank_up_seq_ = hud.pop_rank_up_seq;
    if (xp_bar_timer_s_ > 0.0f) {
      xp_bar_timer_s_ = std::max(0.0f, xp_bar_timer_s_ - std::clamp(dt, 0.0f, 0.25f));
      return true;
    }
    return false;
  }

  bool xp_initialized_ = false;
  uint32_t prev_xp_total_ = 0u;
  uint32_t prev_driver_level_ = 0u;
  uint32_t prev_rank_up_seq_ = 0u;
  float xp_bar_timer_s_ = 0.0f;
};

}  // namespace

std::unique_ptr<IForzaTechHudBackend> create_fh2_hud_backend() {
  return std::make_unique<Fh2HudBackend>();
}

}  // namespace shift::forzatech_render
