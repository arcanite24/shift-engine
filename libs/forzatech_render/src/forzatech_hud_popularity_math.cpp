// Pure, UI-free retail 947_HUD PopularityBar & DrivingSkill timing, formatting, and arc math.
#include "forzatech_hud_popularity_math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace shift::forzatech_render {
namespace {

constexpr float kPi = 3.14159265f;
constexpr double kRankAnimDuration = 1.35;

float smoothstep01(float x) {
  x = std::clamp(x, 0.0f, 1.0f);
  return x * x * (3.0f - 2.0f * x);
}

float ease_in_time(double t, double a, double b) {
  return smoothstep01(float((t - a) / std::max(1e-6, b - a)));
}

double step_hud_clock(SkillHudEventState& st, double real_time_s, float dt_sec) {
  const double clamped_dt = std::clamp(double(dt_sec), 0.0, 0.25);
  if (!st.clock_init) {
    st.clock_init = true;
    st.last_input_time_s = real_time_s;
    st.clock_s = (real_time_s > 0.0 && std::isfinite(real_time_s)) ? real_time_s : 0.0;
    return 0.0;
  }
  double adv = 0.0;
  if (std::isfinite(real_time_s) && real_time_s > st.last_input_time_s + 1e-6 &&
      (real_time_s - st.last_input_time_s) < 5.0) {
    adv = real_time_s - st.last_input_time_s;
  } else {
    adv = clamped_dt;
  }
  st.last_input_time_s = real_time_s;
  st.clock_s += adv;
  return adv;
}

void detect_skill_transitions(SkillHudEventState& st, const ShiftDrivingHudState& hud, double now) {
  const bool chain_live = (hud.skill_active != 0u) && (hud.skill_points > 0) && (hud.skill_failed == 0u);
  const float mult = std::max(1.0f, hud.skill_mult);
  if (chain_live && !st.was_active) {
    st.chain_started_s = now;
    st.last_skill_at_s = now;
    st.last_mult = mult;
    st.mult_changed_s = -1e9;
    st.prev_skill_name.clear();
    st.prev_skill_pts = 0;
  }
  if (chain_live) {
    st.live_points = hud.skill_points;
    if (std::fabs(mult - st.last_mult) > 1e-4f) {
      if (st.last_mult > 0.0f && now >= st.chain_started_s + 1e-3) st.mult_changed_s = now;
      st.last_mult = mult;
    }
    const std::string cur_nm(hud.skill_label);
    const int32_t cur_pts = (hud.skill_label_2[0] != '\0') ? int32_t(std::atoi(hud.skill_label_2)) : 0;
    if (!cur_nm.empty()) {
      if (!st.cur_skill_name.empty() && (st.cur_skill_name != cur_nm || cur_pts != st.cur_skill_pts)) {
        st.prev_skill_name = st.cur_skill_name;
        st.prev_skill_pts = st.cur_skill_pts;
        st.prev_skill_at_s = now;
        st.last_skill_at_s = now;
      } else if (st.cur_skill_name.empty()) {
        st.last_skill_at_s = now;
      }
      st.cur_skill_name = cur_nm;
      st.cur_skill_pts = cur_pts;
      st.cur_skill_combo = (hud.skill_is_combo != 0u);
    }
    if (hud.skill_has_prev != 0u && hud.skill_prev_label[0] != '\0') {
      if (st.prev_skill_name != hud.skill_prev_label) st.prev_skill_at_s = now;
      st.prev_skill_name = hud.skill_prev_label;
      st.prev_skill_pts = hud.skill_prev_pts;
    }
  } else {
    st.last_mult = 0.0f;
    st.cur_skill_name.clear();
    st.cur_skill_pts = 0;
    st.cur_skill_combo = false;
  }
  st.was_active = chain_live;

  const bool bank_seq_bump = (hud.pop_bank_seq != 0u && hud.pop_bank_seq != st.last_bank_seq);
  const bool guest_bank_edge =
      !chain_live && hud.pop_bank_seq == 0u && (hud.skill_banked != 0u && !st.last_guest_banked);
  if (bank_seq_bump || guest_bank_edge) {
    st.banked_at_s = now;
    const int32_t fallback_total = int32_t(std::llround(double(std::max(st.live_points, hud.skill_points)) * mult));
    st.banked_total = (hud.skill_banked_total > 0) ? hud.skill_banked_total : fallback_total;
    if (bank_seq_bump) st.last_bank_seq = hud.pop_bank_seq;
  }
  st.last_guest_banked = (hud.skill_banked != 0u);

  const bool lost_seq_bump = (hud.skill_lost_seq != 0u && hud.skill_lost_seq != st.last_lost_seq);
  const bool guest_fail_edge = (hud.skill_failed != 0u && !st.last_guest_failed);
  if (lost_seq_bump || guest_fail_edge) {
    st.lost_at_s = now;
    if (lost_seq_bump) st.last_lost_seq = hud.skill_lost_seq;
  }
  st.last_guest_failed = (hud.skill_failed != 0u);
}

void detect_popularity_transitions(SkillHudEventState& st, const ShiftDrivingHudState& hud, double now, double adv) {
  const double target_prog = std::clamp(double(hud.popularity_progress_01), 0.0, 1.0);
  if (st.anim_progress < 0.0) {
    st.anim_progress = target_prog;
  } else {
    const double rate = 1.0 - std::exp(-6.0 * std::max(0.0, adv));
    if (target_prog < st.anim_progress - 0.5) {
      st.anim_progress = target_prog;
    } else {
      st.anim_progress += (target_prog - st.anim_progress) * rate;
    }
  }
  st.last_progress = target_prog;

  const bool rank_seq_bump = (hud.pop_rank_up_seq != 0u && hud.pop_rank_up_seq != st.last_rank_up_seq);
  const bool rank_improved = !rank_seq_bump && hud.pop_rank_up_seq == 0u && st.last_rank > 0 &&
                             hud.popularity_rank > 0 && hud.popularity_rank < st.last_rank &&
                             (st.last_rank - hud.popularity_rank) <= 10;
  if (rank_seq_bump || rank_improved) {
    st.prev_rank = (hud.pop_prev_rank > 0 && hud.pop_prev_rank != hud.popularity_rank)
                       ? hud.pop_prev_rank
                       : (st.last_rank > 0 ? st.last_rank : hud.popularity_rank + 1);
    st.rank_up_at_s = now;
    if (rank_seq_bump) st.last_rank_up_seq = hud.pop_rank_up_seq;
  }
  if (hud.popularity_rank > 0) st.last_rank = hud.popularity_rank;

  const std::string ulk_title(hud.popularity_unlock_title);
  const bool ulk_active = (hud.popularity_unlock_active != 0u) && !ulk_title.empty();
  if (ulk_active && (!st.was_unlock_active || ulk_title != st.last_unlock_title)) {
    st.unlock_started_s = now;
    st.last_unlock_title = ulk_title;
  }
  st.was_unlock_active = ulk_active;
}

}  // namespace

std::string format_skill_thousands(int64_t v) {
  const bool neg = v < 0;
  std::string raw = std::to_string(neg ? -v : v);
  std::string out;
  out.reserve(raw.size() + raw.size() / 3u + (neg ? 1u : 0u));
  if (neg) out.push_back('-');
  for (size_t i = 0u; i < raw.size(); ++i) {
    if (i > 0u && ((raw.size() - i) % 3u) == 0u) out.push_back(',');
    out.push_back(raw[i]);
  }
  return out;
}

const char* popularity_rank_suffix(int rank) {
  const int r = std::abs(rank);
  const int mod100 = r % 100;
  if (mod100 >= 11 && mod100 <= 13) return "TH";
  switch (r % 10) {
    case 1:
      return "ST";
    case 2:
      return "ND";
    case 3:
      return "RD";
    default:
      return "TH";
  }
}

float compute_popularity_text_fit_scale(float measured_total_w, float max_width) {
  if (measured_total_w <= 0.0f || max_width <= 0.0f) return 1.0f;
  return std::min(1.0f, max_width / measured_total_w);
}

bool should_draw_popularity_rank_overlay(float disc_alpha, bool value_scale_inactive, float text_alpha) {
  return !value_scale_inactive && disc_alpha > 1e-3f && text_alpha > 1e-3f;
}

PopularityArcSpan compute_popularity_arc(float progress_01, float scale) {
  const float p = std::clamp(progress_01, 0.0f, 1.0f);
  return {kPopDiscFillRadius * scale, kPopDiscFillWidth * scale, kPopDiscFillStartRad,
          kPopDiscFillStartRad + p * kPopDiscFillSweepRad};
}

bool advance_skill_hud_state(SkillHudEventState& st, const ShiftDrivingHudState& hud, double real_time_s,
                             float dt_sec) {
  const double adv = step_hud_clock(st, real_time_s, dt_sec);
  if (hud.skill_hud_disabled != 0u) return false;
  detect_skill_transitions(st, hud, st.clock_s);
  detect_popularity_transitions(st, hud, st.clock_s, adv);
  const auto skill_plan = plan_driving_skill_frame(st, hud);
  const auto pop_plan = plan_popularity_bar_frame(st, hud);
  const auto ulk_plan = plan_popularity_unlock_frame(st, hud);
  return skill_plan.show_score_group || skill_plan.show_skill1 || skill_plan.show_skill2 || pop_plan.visible ||
         ulk_plan.visible;
}

PopularityBadgeAnimFrame evaluate_popularity_badge_state(const SkillHudEventState& st, const ShiftDrivingHudState& hud,
                                                         double time_s) {
  PopularityBadgeAnimFrame out;
  const int rank = std::max(1, hud.popularity_rank);
  out.display_rank = rank;

  const double since_bank = time_s - st.banked_at_s;
  const double since_rank = time_s - st.rank_up_at_s;
  const double since_skill = time_s - st.last_skill_at_s;

  double prog = (st.anim_progress >= 0.0) ? std::clamp(st.anim_progress, 0.0, 1.0)
                                          : std::clamp(double(hud.popularity_progress_01), 0.0, 1.0);
  if (st.anim_progress < 0.0 && since_bank >= 0.0 && since_bank < 0.85) {
    const float k = smoothstep01(float(since_bank / 0.85));
    prog *= double(0.25f + 0.75f * k);
  }
  out.radial_progress = float(std::clamp(prog, 0.05, 1.0));

  if (since_rank >= 0.0 && since_rank < kRankAnimDuration) {
    const float u = std::clamp(float(since_rank / kRankAnimDuration), 0.0f, 1.0f);
    if (u <= 0.22f) {
      out.disc_scale = 1.0f + 0.24f * std::sin((u / 0.22f) * 0.5f * kPi);
    } else {
      const float v = (u - 0.22f) / 0.78f;
      out.disc_scale = 1.0f + 0.24f * std::exp(-5.0f * v) * std::cos(v * 2.0f * kPi * 1.15f) * (1.0f - v);
    }
    const int old_rank = (st.prev_rank > 0 && st.prev_rank != rank) ? st.prev_rank : (rank + 1);
    const float fp = std::clamp((u - 0.08f) / 0.56f, 0.0f, 1.0f);
    out.flip_phase = fp;
    if (u < 0.08f) {
      out.display_rank = old_rank;
    } else if (fp < 0.5f) {
      const float h = fp * 2.0f;
      out.display_rank = old_rank;
      out.text_scale_y = std::max(0.12f, std::cos(h * 0.5f * kPi));
      out.text_offset_y = -9.5f * h;
      out.text_alpha = std::clamp(1.0f - 0.75f * h * h, 0.15f, 1.0f);
    } else if (u < 0.64f) {
      const float h = (fp - 0.5f) * 2.0f;
      out.display_rank = rank;
      out.text_scale_y = std::max(0.12f, std::sin(h * 0.5f * kPi));
      out.text_offset_y = 9.5f * (1.0f - h);
      out.text_alpha = std::clamp(0.25f + 0.75f * h, 0.25f, 1.0f);
    }
    const float flash_in = std::sin(std::clamp(u / 0.16f, 0.0f, 1.0f) * 0.5f * kPi);
    const float flash_out = 1.0f - smoothstep01((u - 0.20f) / 0.80f);
    out.ring_flash_alpha = std::clamp(flash_in * flash_out, 0.0f, 1.0f);
    out.ring_flash_angle = -0.5f * kPi + u * (3.0f * kPi);
  }

  if (hud.skill_active != 0u) {
    const float skill_kick =
        (since_skill >= 0.0 && since_skill < 0.45) ? (1.0f - ease_in_time(since_skill, 0.0, 0.45)) : 0.0f;
    const float breath = 0.16f + 0.12f * (0.5f + 0.5f * std::sin(float(time_s) * 6.5f));
    const float mult_boost = std::min(0.24f, std::max(0.0f, hud.skill_mult - 1.0f) * 0.06f);
    out.skill_pulse_alpha = std::clamp(breath + mult_boost + 0.42f * skill_kick, 0.0f, 0.92f);
    out.disc_scale = std::max(out.disc_scale, 1.0f + 0.055f * skill_kick);
  }
  if (since_bank >= 0.0 && since_bank < 1.2) {
    const float bu = float(since_bank / 1.2);
    const float bank_kick =
        std::sin(std::clamp(bu / 0.18f, 0.0f, 1.0f) * 0.5f * kPi) * (1.0f - smoothstep01((bu - 0.18f) / 0.82f));
    out.skill_pulse_alpha = std::max(out.skill_pulse_alpha, 0.72f * bank_kick);
    out.disc_scale = std::max(out.disc_scale, 1.0f + 0.10f * bank_kick);
  }
  return out;
}

DrivingSkillTimelinePlan plan_driving_skill_frame(const SkillHudEventState& st, const ShiftDrivingHudState& hud) {
  DrivingSkillTimelinePlan p;
  if (hud.skill_hud_disabled != 0u) return p;
  const double now = st.clock_s;
  const double since_bank = now - st.banked_at_s;
  const double since_lost = now - st.lost_at_s;
  p.banked = (since_bank >= 0.0 && since_bank < kSkillBankSeconds);
  p.lost = (since_lost >= 0.0 && since_lost < kSkillLostSeconds);
  p.chain_live = (hud.skill_active != 0u) && (hud.skill_points > 0) && (hud.skill_failed == 0u);
  p.show_score_group = p.chain_live || p.banked || p.lost;
  if (!p.show_score_group) return p;

  if (p.chain_live) {
    p.score_slide = "SHOW";
    p.score_ms = std::max(0.0, (now - st.chain_started_s) * 1000.0);
    p.total_slide = "DEFAULT";
    p.shown_points = hud.skill_points;
    const double since_mult = now - st.mult_changed_s;
    const bool anim_m = (since_mult >= 0.0 && since_mult < kMultAnimateSeconds);
    p.mult_slide = anim_m ? "ANIMATE" : "SHOWN";
    p.mult_ms = anim_m ? (since_mult * 1000.0) : 0.0;
  } else if (p.lost) {
    p.score_slide = (since_lost < kScoreAbortSeconds) ? "ABORT" : "HIDE";
    p.score_ms = (since_lost < kScoreAbortSeconds ? since_lost : since_lost - kScoreAbortSeconds) * 1000.0;
    p.total_slide = "DEFAULT";
    p.shown_points = (hud.skill_points > 0) ? hud.skill_points : st.live_points;
    p.fallback_fade = 1.0f - float(std::clamp((since_lost - 1.5) / 0.7, 0.0, 1.0));
    p.draw_fallback_fade = true;
  } else {
    p.score_slide = "SHOW";
    p.score_ms = kScoreShowMs;
    p.total_slide = "BANK";
    p.total_ms = std::max(0.0, since_bank * 1000.0);
    p.shown_points = (st.banked_total > 0) ? st.banked_total : hud.skill_banked_total;
    p.fallback_fade = 1.0f - float(std::clamp((since_bank - 2.0) / 0.3, 0.0, 1.0));
    p.draw_fallback_fade = true;
  }

  if (p.chain_live && hud.skill_label[0] != '\0') {
    p.show_skill1 = true;
    const bool combo = (hud.skill_is_combo != 0u);
    const double since_skill = now - st.last_skill_at_s;
    const double rem_s =
        (hud.skill_timer_01 > 0.0f && hud.skill_timer_01 <= 1.0f) ? double(hud.skill_timer_01) * 4.5 : 99.0;
    if (rem_s < kSkillWarnSeconds && since_skill >= kSkillShowSeconds) {
      p.skill1_slide = combo ? "WARNINGCOMBO" : "WARNINGSKILL";
      p.skill1_ms = std::min(kSkillWarnSeconds - rem_s, kSkillWarnHoldSeconds) * 1000.0;
    } else if (since_skill >= 0.0 && since_skill < kSkillShowSeconds) {
      p.skill1_slide = combo ? "SHOWCOMBO" : "SHOWSKILL";
      p.skill1_ms = since_skill * 1000.0;
    } else {
      p.skill1_slide = combo ? "SHOWNCOMBO" : "SHOWNSKILL";
      p.skill1_ms = 0.0;
    }
    const double since_prev = now - st.prev_skill_at_s;
    if (!st.prev_skill_name.empty() && since_prev >= 0.0 && since_prev < kSkillPrevQueueSeconds) {
      p.show_skill2 = true;
      p.skill2_alpha = float(std::clamp(1.0 - (since_prev / kSkillPrevQueueSeconds), 0.0, 1.0)) * 0.72f;
    }
  }
  return p;
}

PopularityBarPlan plan_popularity_bar_frame(const SkillHudEventState& st, const ShiftDrivingHudState& hud) {
  PopularityBarPlan p;
  if (hud.skill_hud_disabled != 0u || hud.popularity_rank <= 0) return p;
  const double now = st.clock_s;
  const double since_bank = now - st.banked_at_s;
  const double since_rank = now - st.rank_up_at_s;
  p.disc_banked = (since_bank >= 0.0 && since_bank < kPopDiscSeconds);
  p.rank_up = (since_rank >= 0.0 && since_rank < kPopRankSeconds);
  const bool force_vis = (hud.popularity_visible != 0u);
  p.visible = p.disc_banked || p.rank_up || force_vis;
  if (!p.visible) return p;

  p.badge = evaluate_popularity_badge_state(st, hud, now);
  p.display_rank = std::max(1, p.badge.display_rank);
  p.leveling = p.rank_up && since_rank >= 0.0 && since_rank < kPopDiscShowSeconds;
  const bool showing = p.disc_banked && since_bank < kPopDiscShowSeconds;
  if (p.leveling) {
    p.slide = (p.display_rank == 1) ? "LEVEL_UP_FINAL" : "LEVEL_UP";
    p.slide_ms = since_rank * 1000.0;
  } else if (!p.disc_banked) {
    p.slide = "SHOWN";
    p.slide_ms = 0.0;
  } else if (showing) {
    p.slide = "SHOW";
    p.slide_ms = since_bank * 1000.0;
  } else {
    p.slide = "HIDE";
    p.slide_ms = (since_bank - kPopDiscShowSeconds) * 1000.0;
  }
  p.fade_alpha =
      p.disc_banked
          ? 1.0f - float(std::clamp((since_bank - kPopDiscFadeFrom) / (kPopDiscSeconds - kPopDiscFadeFrom), 0.0, 1.0))
          : 1.0f;
  return p;
}

PopularityUnlockPlan plan_popularity_unlock_frame(const SkillHudEventState& st, const ShiftDrivingHudState& hud) {
  PopularityUnlockPlan p;
  if (hud.skill_hud_disabled != 0u || hud.popularity_unlock_active == 0u || hud.popularity_unlock_title[0] == '\0') {
    return p;
  }
  const double age = st.clock_s - st.unlock_started_s;
  if (age < 0.0 || age >= kPopUnlockSeconds) return p;
  p.visible = true;
  p.age_s = age;
  p.life_s = kPopUnlockSeconds;
  const float in_a = float(std::clamp(age / 0.25, 0.0, 1.0));
  const float out_a = float(std::clamp((kPopUnlockSeconds - age) / 0.50, 0.0, 1.0));
  p.alpha = std::min(in_a, out_a);
  return p;
}

namespace {

bool is_model_year_token(std::string_view tok) {
  if (tok.size() == 3u && tok[0] == '\'' && tok[1] >= '0' && tok[1] <= '9' && tok[2] >= '0' && tok[2] <= '9') {
    return true;
  }
  if (tok.size() == 4u && tok[0] >= '1' && tok[0] <= '2') {
    for (char ch : tok) {
      if (ch < '0' || ch > '9') return false;
    }
    return true;
  }
  return false;
}

}  // namespace

std::string format_nametag_surname_upper(std::string_view full_name) {
  while (!full_name.empty() && full_name.back() == ' ') full_name.remove_suffix(1u);
  while (!full_name.empty() && full_name.front() == ' ') full_name.remove_prefix(1u);
  if (full_name.empty()) return {};
  const size_t sp = full_name.rfind(' ');
  const std::string_view last =
      (sp != std::string_view::npos && sp + 1u < full_name.size()) ? full_name.substr(sp + 1u) : full_name;
  // Never chop a car model name (e.g. "McLaren MP4-12C '12") down to just a model-year token ("'12").
  const std::string_view chosen = (sp != std::string_view::npos && is_model_year_token(last)) ? full_name : last;
  std::string out(chosen);
  for (char& ch : out) {
    if (ch >= 'a' && ch <= 'z') ch = char(ch - ('a' - 'A'));
  }
  return out;
}

CarNametagLod compute_car_nametag_lod(double distance_m, bool is_leader) {
  constexpr double kMinDistM = 4.0;
  constexpr double kFullAlphaM = 55.0;
  constexpr double kMaxDistM = 140.0;
  if (distance_m < kMinDistM) return {1.0f, 0.0f, false};
  if (distance_m > kMaxDistM && !is_leader) return {0.55f, 0.0f, false};
  const float scale = std::clamp(float(0.55 + 10.0 / (std::max(distance_m, 0.0) + 12.0)), 0.55f, 1.0f);
  if (distance_m <= kFullAlphaM) return {scale, 1.0f, true};
  if (distance_m >= kMaxDistM) return {scale, is_leader ? 0.55f : 0.0f, is_leader};
  const float fade = 1.0f - smoothstep01(float((distance_m - kFullAlphaM) / (kMaxDistM - kFullAlphaM)));
  const float alpha = is_leader ? std::max(0.55f, fade) : fade;
  return {scale, alpha, alpha > 0.03f};
}

}  // namespace shift::forzatech_render
