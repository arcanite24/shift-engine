// Retail FH1 Anark UI4 (947_HUD) PopularityBar, DrivingSkill 5-timeline, and PopularityUnlock drawer.
#pragma once

#include "forzatech_hud_popularity_math.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/forzatech_render_hud_types.h"

namespace shift::forzatech_render {

struct SkillPopularityRuntimeState {
  SkillHudEventState events;
  carview::SceneTimeline score_tl;
  carview::SceneTimeline total_tl;
  carview::SceneTimeline mult_tl;
  carview::SceneTimeline skill_tl;
  carview::SceneTimeline skill2_tl;
  carview::SceneTimeline pop_tl;
  carview::SceneTimeline pop_unlock_tl;
  bool last_animating = false;
};

// Advance wall-clock animation state independent of FPS. Returns true while any animation is active.
bool tick_skill_popularity_state(SkillPopularityRuntimeState& rt, const ShiftDrivingHudState& hud, double real_time_s,
                                 float dt_sec);

// Draw 947_HUD DrivingSkill (5 independent subtree timelines), PopularityBar (radial arc + card-flip),
// and PopularityUnlock banner.
void draw_popularity_and_skills(carview::SceneScreen& sc, carview::ui::List& l, const ShiftDrivingHudState& hud,
                                SkillPopularityRuntimeState& rt, float fw, float fh, float sc_val);

}  // namespace shift::forzatech_render
