// Forza Motorsport 3 session director: disc mounting, VFS circuit/ribbon discovery,
// motorsport career/calendar/events, carperfpred.bin PI evaluation, and mode HUD overlays.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "games/fm3/fm3_module.h"
#include "games/fm3/fm3_session.h"
#include "runtime/game_session_director.h"

namespace carview {

class Fm3SessionDirector final : public ITitleSessionDirector {
 public:
  TitleSessionCaps caps() const override;
  bool mount_and_open_catalog(GameSession& s, int& out_exit_code) override;
  bool open_world_backend(GameSession& s, int& out_exit_code) override;
  std::vector<std::string> discover_hot_swap_tracks(const GameSession& s) const override;
  void on_base_vehicle_params_ready(GameSession& s) override;
  void on_world_and_grid_ready(GameSession& s) override;
  void get_initial_shell_progression(const GameSession& s, uint64_t& start_cr, uint32_t& start_lv,
                                     uint64_t& start_xp) const override;
  bool is_car_owned_in_garage(int64_t car_id) const override;
  std::vector<ShellEventEntry> build_initial_shell_events(const GameSession& s) const override;
  void on_shell_ready(GameSession& s) override;
  void on_after_car_swap(GameSession& s, std::string_view media_name) override;
  bool reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t target_laps,
                           bool& out_success) override;
  void sync_assists(GameSession& s) override;
  void post_step_field(GameSession& s, bool interactive_player, const drive::Input& player_in, float dt_sec,
                       const std::vector<drive::CarContactEvent>& car_contacts) override;
  void handle_shell_result(GameSession& s, const ShellStepResult& sres) override;
  std::string build_career_status(const GameSession& s) const override;
  void get_ui_progression(const GameSession& s, int64_t& credits, int64_t& xp, int& level) const override;
  void augment_ui_view_model(const GameSession& s, shift::ui::UiViewModel& vm, double sim_time_s) const override;
  void populate_mode_overlay(const GameSession& s, bool capture_clean_photo, HudModeOverlay& ov) const override;
  void on_post_race_award(GameSession& s, uint32_t finish_pos, uint32_t total_racers, uint64_t base_cr,
                          uint64_t total_award_cr, uint32_t xp_earned, bool clean_lap) override;
  void on_shell_credits_mutated(GameSession& s, const ShellStepResult& sres) override;
  void save_session(GameSession& s) override;

 private:
  void ensure_session_initialized(GameSession& s);
  void evaluate_active_vehicle_pi(GameSession& s, bool log_summary);
  void start_active_race_mode(GameSession& s, uint32_t target_laps);
  void sync_shell_garage_to_session(GameSession& s);
  shift::games::fm3::Fm3CarSpec build_active_car_spec(const GameSession& s) const;
  std::string resolve_ribbon(const GameSession& s, std::string_view track_name, std::string_view req_ribbon) const;
  std::string resolve_track_target(const GameSession& s, int64_t track_id, int32_t ribbon_index,
                                   const std::vector<std::string>& avail_tracks, size_t fallback_idx) const;
  ShellEventEntry make_shell_event_entry(const GameSession& s, const shift::games::fm3::Fm3EventDef& ev,
                                         bool from_calendar, const std::vector<std::string>& avail_tracks,
                                         const std::vector<garage::ClassBand>& bands, size_t fallback_idx) const;

  shift::games::fm3::Fm3GameModule fm3_mod_;
  std::unique_ptr<shift::games::fm3::Fm3MotorsportSession> fm3_session_;
  shift::games::fm3::Fm3BenchmarkStats last_benchmarks_{};
  bool has_benchmarks_ = false;
  std::string active_track_name_;
  std::string active_ribbon_name_ = "ribbon_00";
  int64_t active_event_id_ = 0;
};

}  // namespace carview
