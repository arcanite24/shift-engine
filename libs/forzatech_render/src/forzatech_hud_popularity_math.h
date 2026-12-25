// Pure, UI-free retail 947_HUD PopularityBar & DrivingSkill timing, formatting, and arc math.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "shift/forzatech_render_hud_types.h"

namespace shift::forzatech_render {

// Oracle-calibrated 947_HUD constants (SPEC-UI-LAYOUTS / apps/carview/hud_screen.cpp).
inline constexpr float kPopDiscFillRadius = 31.0f;
inline constexpr float kPopDiscFillWidth = 5.0f;
inline constexpr float kPopDiscFillStartRad = -2.356f;
inline constexpr float kPopDiscFillSweepRad = 4.712f;
inline constexpr float kPopDiscTextMaxWidth = 36.0f;
inline constexpr float kPopDiscSuffixGap = 1.0f;
inline constexpr float kSkillCenterX = 640.0f;
inline constexpr float kSkillScoreGap = 6.0f;
inline constexpr float kSkillLineGap = 4.0f;
inline constexpr float kSkillQueueIconGap = 26.0f;
inline constexpr double kSkillBankSeconds = 2.62;
inline constexpr double kSkillLostSeconds = 2.2;
inline constexpr double kPopRankSeconds = 4.0;
inline constexpr double kPopDiscSeconds = 4.07;
inline constexpr double kPopDiscFadeFrom = 3.67;
inline constexpr double kPopDiscShowSeconds = 1.401;
inline constexpr double kScoreAbortSeconds = 0.6;
inline constexpr double kScoreShowMs = 300.0;
inline constexpr double kSkillShowSeconds = 0.6;
inline constexpr double kSkillWarnSeconds = 1.2;
inline constexpr double kSkillWarnHoldSeconds = 1.0;
inline constexpr double kMultAnimateSeconds = 0.3;
inline constexpr double kSkillPrevQueueSeconds = 1.4;
inline constexpr double kPopUnlockSeconds = 4.5;
// carview::ui::rgba packs ARGB (0xAARRGGBB).
inline constexpr uint32_t kSkillInkYellow = 0xFFDAFF00u;   // rgba(0xDA, 0xFF, 0x00, 255)
inline constexpr uint32_t kPopDiscInkDark = 0xFF141416u;   // rgba(20, 20, 22, 255)
inline constexpr uint32_t kSkillInkLostRed = 0xFFEC342Cu;  // rgba(236, 52, 44, 255)

std::string format_skill_thousands(int64_t v);
const char* popularity_rank_suffix(int rank);
float compute_popularity_text_fit_scale(float measured_total_w, float max_width = kPopDiscTextMaxWidth);
bool should_draw_popularity_rank_overlay(float disc_alpha, bool value_scale_inactive, float text_alpha);

struct PopularityArcSpan {
  float radius = kPopDiscFillRadius;
  float width = kPopDiscFillWidth;
  float start_rad = kPopDiscFillStartRad;
  float end_rad = kPopDiscFillStartRad;
};

PopularityArcSpan compute_popularity_arc(float progress_01, float scale = 1.0f);

struct PopularityBadgeAnimFrame {
  int display_rank = 250;
  float radial_progress = 0.05f;
  float disc_scale = 1.0f;
  float flip_phase = 0.0f;
  float text_scale_y = 1.0f;
  float text_offset_y = 0.0f;
  float text_alpha = 1.0f;
  float ring_flash_alpha = 0.0f;
  float ring_flash_angle = 0.0f;
  float skill_pulse_alpha = 0.0f;
};

struct SkillHudEventState {
  double clock_s = 0.0;
  double last_input_time_s = -1.0;
  bool clock_init = false;

  bool was_active = false;
  double chain_started_s = -1e9;
  double last_skill_at_s = -1e9;
  double banked_at_s = -1e9;
  double lost_at_s = -1e9;
  double rank_up_at_s = -1e9;
  double mult_changed_s = -1e9;
  double prev_skill_at_s = -1e9;
  double unlock_started_s = -1e9;

  uint32_t last_bank_seq = 0u;
  uint32_t last_lost_seq = 0u;
  uint32_t last_rank_up_seq = 0u;
  int32_t last_rank = 0;
  int32_t prev_rank = 0;
  float last_mult = 0.0f;
  int32_t live_points = 0;
  int32_t banked_total = 0;
  bool last_guest_banked = false;
  bool last_guest_failed = false;

  double last_progress = -1.0;
  double anim_progress = -1.0;
  double last_skill_timer = -1.0;
  double last_skill_timer_change_s = -1e9;

  std::string cur_skill_name;
  int32_t cur_skill_pts = 0;
  bool cur_skill_combo = false;
  std::string prev_skill_name;
  int32_t prev_skill_pts = 0;

  bool was_unlock_active = false;
  std::string last_unlock_title;
};

// Advance wall-clock timers (independent of render FPS) and detect transitions.
// Returns true if any skill/popularity/unlock animation is currently active.
bool advance_skill_hud_state(SkillHudEventState& st, const ShiftDrivingHudState& hud, double real_time_s, float dt_sec);

PopularityBadgeAnimFrame evaluate_popularity_badge_state(const SkillHudEventState& st, const ShiftDrivingHudState& hud,
                                                         double time_s);

struct DrivingSkillTimelinePlan {
  bool show_score_group = false;
  bool chain_live = false;
  bool banked = false;
  bool lost = false;
  const char* score_slide = "";
  double score_ms = 0.0;
  const char* total_slide = "DEFAULT";
  double total_ms = 0.0;
  int32_t shown_points = 0;
  const char* mult_slide = "SHOWN";
  double mult_ms = 0.0;
  bool show_skill1 = false;
  const char* skill1_slide = "SHOWNSKILL";
  double skill1_ms = 0.0;
  bool show_skill2 = false;
  float skill2_alpha = 0.0f;
  bool draw_fallback_fade = false;
  float fallback_fade = 1.0f;
};

DrivingSkillTimelinePlan plan_driving_skill_frame(const SkillHudEventState& st, const ShiftDrivingHudState& hud);

struct PopularityBarPlan {
  bool visible = false;
  bool disc_banked = false;
  bool rank_up = false;
  bool leveling = false;
  int32_t display_rank = 250;
  const char* slide = "HIDE";
  double slide_ms = 0.0;
  float fade_alpha = 1.0f;
  PopularityBadgeAnimFrame badge{};
};

PopularityBarPlan plan_popularity_bar_frame(const SkillHudEventState& st, const ShiftDrivingHudState& hud);

struct PopularityUnlockPlan {
  bool visible = false;
  double age_s = 0.0;
  double life_s = kPopUnlockSeconds;
  float alpha = 0.0f;
};

PopularityUnlockPlan plan_popularity_unlock_frame(const SkillHudEventState& st, const ShiftDrivingHudState& hud);

// Pure car nametag helpers (measured on 4K f27215/xenos.png: BARAN star leader, FROST opponent).
struct CarNametagLod {
  float scale = 1.0f;
  float alpha = 1.0f;
  bool visible = true;
};

std::string format_nametag_surname_upper(std::string_view full_name);
CarNametagLod compute_car_nametag_lod(double distance_m, bool is_leader);

}  // namespace shift::forzatech_render
