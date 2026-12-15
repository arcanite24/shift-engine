// Forza Horizon 2 session director: Southern Europe open world, Horizon Festival modes,
// road AI, skill chains, showcases, retail UI4/profile bridge, and live FTUE boot flow.
#pragma once

#include <memory>
#include <set>
#include <string>
#include <vector>
#include "audio/fmod_session_adapter.h"
#include "games/fh2/fh2_module.h"
#include "games/fh2/fh2_profile_export.h"
#include "games/fh2/fh2_session.h"
#include "games/fh2/fh2_showcases.h"
#include "runtime/async_task_slot.h"
#include "runtime/game_session_director.h"
#include "runtime/open_world_fx.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_ftue_screens.h"
#include "titles/fh2/fh2_garage_flow.h"
namespace carview {
enum class ShellNavInput : uint8_t;

struct RetailMenuContext;
struct RetailUiBridge;
class OpenWorldTrafficHost;
struct Fh2LiveShowdownState {
  bool active = false;
  size_t opponent_idx = 0;
  std::string opponent_name;
  std::array<double, 3> start_pos{};
  std::array<double, 3> finish_pos{};
  float finish_heading_rad = 0.0f;
  double distance_m = 804.67;
  double elapsed_s = 0.0;
};
struct Fh2CarMeetShowcaseCar {
  drive::Vec3 position{};
  drive::Quat orientation{};
  size_t asset_index = 0;
  std::array<float, 3> paint{0.85f, 0.14f, 0.14f};
};
enum class Fh2RaceFlowPhase : uint8_t {
  kNone = 0,
  kEventEntryMenu,
  kSavingLoading,
  kGridIntro,
  kPreRaceMenu,
  kStartingGridView,
  kDifficultyView,
  kCountdown,
  kRacing,
};
struct Fh2RaceUiFlowState {
  Fh2RaceFlowPhase phase = Fh2RaceFlowPhase::kNone;
  double phase_elapsed_s = 0.0;
  double go_banner_remaining_s = 0.0;
  int event_menu_cursor = 0;
  int prerace_menu_cursor = 0;
  int64_t pending_car_id = 0;
  int pending_event_id = 0;
  double pending_tod_s = 0.0;
  std::string hub_title;
  std::string event_title;
  std::string event_subtitle;
  std::string division_name;
  std::string pending_car_label;
  int divisions_done = 0;
  int divisions_total = 0;
  bool grid_prepared = false;
  bool point_to_point = false;
  std::array<double, 3> finish_pos{};
  double finish_heading = 0.0;
  Ui4WorkTransition grid_load_tx{};
  bool crossed_start_line = false;
  double race_clock_s = 0.0;
  double lap_clock_s = 0.0;
};
class Fh2SessionDirector final : public ITitleSessionDirector {
 public:
  Fh2SessionDirector();
  ~Fh2SessionDirector() override;
  TitleSessionCaps caps() const override;
  bool mount_and_open_catalog(GameSession& s, int& out_exit_code) override;
  bool open_world_backend(GameSession& s, int& out_exit_code) override;
  std::string preferred_world_dir_stem(const GameSession& s) const override;
  std::string default_showroom_cam_seq(const GameSession& s, std::string_view room) const override;
  std::string override_initial_car_media(const GameSession& s, std::string_view mode_lo) const override;
  std::vector<std::string> discover_hot_swap_tracks(const GameSession& s) const override;
  int adjust_effective_ai_count(const GameSession& s, int current_ai_count, bool ai_count_explicit,
                                std::string_view mode_lo) const override;
  void on_gpu_ready(GameSession& s) override;
  void on_ui_init_before_host(GameSession& s) override;
  void on_base_vehicle_params_ready(GameSession& s) override;
  void on_world_and_grid_ready(GameSession& s) override;
  void init_title_audio(GameSession& s, bool start_muted) override;
  bool load_engine_audio_for_car(GameSession& s, std::string_view media_name, double redline_rpm,
                                 bool& out_handled) override;
  void push_vehicle_audio(GameSession& s, const drive::Vehicle& v) override;
  void on_audio_settings_changed(GameSession& s, const AudioConfig& cfg) override;
  void shutdown_title_audio(GameSession& s) override;
  void get_initial_shell_progression(const GameSession& s, uint64_t& start_cr, uint32_t& start_lv,
                                     uint64_t& start_xp) const override;
  bool is_car_owned_in_garage(int64_t car_id) const override;
  void on_shell_ready(GameSession& s) override;
  void ensure_title_shell_artwork(GameSession& s) override;
  bool reload_world_or_hub(GameSession& s, std::string_view target_name, uint32_t target_laps,
                           bool& out_success) override;
  void on_after_car_swap(GameSession& s, std::string_view media_name) override;
  RewindAuxSnapshot build_rewind_aux(const GameSession& s) const override;
  void record_rewind_sidecar(GameSession& s, double vfx_time) override;
  void capture_pre_rewind_sidecar(GameSession& s, double vfx_time) override;
  void restore_rewind_sidecar_at(GameSession& s, double time_s, bool truncate_after) override;
  void restore_pre_rewind_sidecar(GameSession& s) override;
  void reset_rewind_sidecar(GameSession& s) override;
  void sync_assists(GameSession& s) override;
  const traffic::Roads* active_roads_for_surface() const override;
  void get_extra_contact_rival(drive::Vehicle*& out_veh, std::array<float, 3>& out_extents,
                               void*& out_dmg_mods) override;
  void on_tod_hour_changed(double hour) override;
  bool apply_parking_brake() const override {
    const auto st = boot_flow_.controller().stage();
    return race_ui_flow_.phase == Fh2RaceFlowPhase::kEventEntryMenu ||
           st == shift::games::fh2::Fh2FlowStage::kFestivalArrive ||
           st == shift::games::fh2::Fh2FlowStage::kStarterCarPicker;
  }
  bool pause_sim_on_map_overlay() const override { return true; }
  bool is_driving_input_blocked(const GameSession& s) const override;
  bool override_player_drive_input(GameSession& s, const drive::Input& raw_in, drive::Input& out_in) override;
  void pre_step_field(GameSession& s, float dt_sec) override;
  void step_extra_vehicles(GameSession& s, float dt_sec) override;
  void post_step_field(GameSession& s, bool interactive_player, const drive::Input& player_in, float dt_sec,
                       const std::vector<drive::CarContactEvent>& car_contacts) override;
  void on_post_race_award(GameSession& s, uint32_t finish_pos, uint32_t total_racers, uint64_t base_cr,
                          uint64_t total_award_cr, uint32_t xp_earned, bool clean_lap) override;
  void on_shell_credits_mutated(GameSession& s, const ShellStepResult& sres) override;
  void begin_interactive_frame(GameSession& s) override;
  void on_sdl_event(GameSession& s, const SDL_Event& ev, bool overlay_open, int px_w, int px_h, bool& running,
                    bool& out_consumed) override;
  void on_interactive_actions(GameSession& s, const MultiGameControlActions& actions, bool overlay_open,
                              float dt_sec) override;
  bool on_toggle_pause_from_hud(GameSession& s) override;
  void on_toggle_map_opened(GameSession& s) override;
  void on_overlay_nav(GameSession& s, int screen_id, int nav_input, bool& out_handled) override;
  void on_photo_captured(GameSession& s, const std::string& png_path) override;
  void handle_title_pointer(GameSession& s, float mx_px, float my_px, int px_w, int px_h, bool clicked,
                            bool overlay_open, const std::vector<ui::HitZone>& hits, bool& out_handled) override;
  void try_handle_restart_race(GameSession& s, bool& out_handled) override;
  void update_radio_hud(GameSession& s, std::string_view label, bool eligible, float dt_sec) override;
  bool step_and_render_blocking_flow(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                                     ui::List& out_ui) override;
  void handle_shell_result(GameSession& s, const ShellStepResult& sres) override;
  void augment_audio_telemetry(const GameSession& s, audio::LiveAudioTelemetry& tel) const override;
  PostCalibrationFn post_calibration_fn(const GameSession& s) const override;
  void calibrate_tod_state(world::TodState& tod_state) const override;
  std::string build_career_status(const GameSession& s) const override;
  std::string active_hub_name(const GameSession& s) const override;
  void get_ui_progression(const GameSession& s, int64_t& credits, int64_t& xp, int& level) const override;
  void augment_ui_view_model(const GameSession& s, shift::ui::UiViewModel& vm, double sim_time_s) const override;
  bool render_title_shell_screen(GameSession& s, double anim_time_s, uint32_t fb_w, uint32_t fb_h,
                                 ui::List& out_ui) override;
  void append_minimap_markers(const GameSession& s, std::vector<MinimapCarMarker>& out) const override;
  void append_extra_poses(GameSession& s, bool dusk_or_night, bool night_lights,
                          std::vector<GpuCarPose>& poses) override;
  const traffic::GpsNavigator* driving_line_gps() const override;
  bool use_vertex_color_driving_line() const override { return true; }
  void push_title_vfx(GameSession& s, const std::array<float, 3>& cam_eye, float sim_time_s,
                      std::vector<world::ParticleSprite>& alpha_sprites,
                      std::vector<world::ParticleSprite>& add_sprites,
                      std::vector<CheckpointArchGpuPose>& frame_checkpoints) override;
  void populate_mode_overlay(const GameSession& s, bool capture_clean_photo, HudModeOverlay& ov) const override;
  void augment_mode_overlay_hud(const GameSession& s, const float vp[16], const std::array<float, 3>& eye,
                                bool fullscreen_overlay, HudModeOverlay& ov) const override;
  TitleHudHooks make_title_hud_hooks(GameSession& s, double anim_time_s) override;
  void render_post_hud_overlays(GameSession& s, double anim_time_s, uint32_t fb_w, uint32_t fb_h,
                                ui::List& out_ui) override;
  bool eval_title_camera(const GameSession& s, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                         std::array<float, 3>& out_eye, float& out_near_z, float& out_far_z,
                         std::string& out_cam_name) const override;
  void save_session(GameSession& s) override;
  void export_profile(const GameSession& s, const std::filesystem::path& out_dir, double driven_m,
                      double peak_spd_mps) override;
  void attach_parity_hooks(GameSession& s, MultiGameHeadlessParityCallbacks& cb) override;
 private:
  void populate_speed_traps(GameSession& s);
  void sync_ocean_and_post_zone(GameSession& s, bool log_startup);
  void sync_showcase_pgeo_model(GameSession& s, std::string_view hint = {});
  void setup_fnf_finish_waypoint(GameSession& s);
  bool fast_travel_to_world_pos(GameSession& s, double wx, double wz, std::string_view label, bool is_hub);
  void toggle_map_waypoint_from_selection(GameSession& s, int hub_index = -1);
  void teleport_to_coastal_spawn(GameSession& s);
  void teleport_to_festival_point(GameSession& s, const std::array<double, 3>& target_pos, double heading_rad,
                                  bool is_autoshow_stage);
  void repopulate_world_traffic_and_traps(GameSession& s);
  void apply_boot_flow_actions(GameSession& s, const shift::games::fh2::Fh2FlowActions& flow_act);
  void commit_starter_selection(GameSession& s, const shift::games::fh2::Fh2FlowActions& flow_act);
  const shift::games::fh2::Fh2BucketListDef* find_nearby_bucket_list(double px, double pz) const;
  bool find_nearby_festival_or_hub(const GameSession& s, double px, double pz, std::string& out_label) const;
  const shift::games::fh2::Fh2EventTriggerDef* find_nearby_event_trigger(const GameSession& s) const;
  void apply_tod_hour(GameSession& s, double hour, bool reset_exposure);
  void clear_active_side_modes(GameSession& s);
  void ensure_race_ai_grid(GameSession& s, size_t desired_total_cars);
  shift::games::fh2::Fh2CarEligibilityInput build_eligibility_for_car(const shift::catalog::CatalogCar* cc) const;
  void handle_pause_page(GameSession& s, ShellNavInput nav);
  bool setup_championship_route(GameSession& s);
  void store_freeroam_return(const GameSession& s);
  bool prepare_destination_championship_grid(GameSession& s);
  void start_race_green_flag(GameSession& s);
  void abort_race_to_freeroam(GameSession& s);
  bool start_championship_live(GameSession& s, int64_t champ_id);
  bool launch_next_championship_stage(GameSession& s);
  bool start_road_trip_live(GameSession& s, int hub_idx);
  bool start_bucket_list_live_core(GameSession& s, int bl_id);
  bool start_bucket_list_live(GameSession& s, int bl_id);
  bool start_h2h_live(GameSession& s, uint8_t h2h_ai_diff = 3u);
  bool enter_car_meet_live(GameSession& s, std::string_view hub_key);
  bool start_car_meet_showdown_live(GameSession& s);
  void cycle_event_entry_car(GameSession& s);
  bool apply_event_entry_car(GameSession& s);
  bool handle_race_flow_sdl_event(GameSession& s, const SDL_Event& ev);
  bool step_and_render_race_flow(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);
  bool handle_freeroam_ui_sdl_event(GameSession& s, const SDL_Event& ev);
  bool step_and_render_freeroam_ui(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);
  bool handle_garage_flow_sdl_event(GameSession& s, const SDL_Event& ev);
  bool step_and_render_garage_flow(GameSession& s, float dt_sec, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);
  bool eval_garage_camera(const GameSession& s, uint32_t fb_w, uint32_t fb_h, float out_vp[16],
                          std::array<float, 3>& out_eye, float& out_near_z, float& out_far_z,
                          std::string& out_cam_name) const;
  bool enter_garage_workshop_bay(GameSession& s, bool is_paint_shop);
  void exit_garage_workshop_bay(GameSession& s);
  bool preview_auto_upgrade_class(const GameSession& s, int target_class_id, Fh2AutoUpgradePreview& out) const;
  bool apply_auto_upgrade_class(GameSession& s, int target_class_id);
  void apply_garage_paint_color(GameSession& s, const std::array<float, 3>& rgb, int finish_tab, bool save);
  void update_world_map_cursor(GameSession& s, float dt_sec);
  void open_first_destination_map(GameSession& s);
  void draw_world_map_cursor_and_modals(const GameSession& s, float fw, float fh, ui::List& out_ui) const;
  void sync_shell_and_map_state(GameSession& s, std::string_view wheelspin_label_override = {});
  void populate_shell_career_events(GameSession& s, bool open_destination_picker = false);
  void populate_shell_starter_options(GameSession& s);
  void populate_shell_barn_finds(GameSession& s);
  void populate_shell_perks(GameSession& s);
  void sync_garage_ownership_to_shell(GameSession& s);
  void handle_shell_launch_mode(GameSession& s, const ShellStepResult& sres);
  RetailMenuContext build_retail_menu_ctx(const GameSession& s, double anim_time_sec) const;
  bool is_traffic_suppressed(const GameSession& s) const;
  void queue_async_save(const GameSession& s);
  void step_speed_and_roads(GameSession& s);
  void step_boards_and_barns(GameSession& s, const drive::Vec3& p_now);
  void settle_championship_stage(GameSession& s);
  void step_championship_stage(GameSession& s, const drive::Vec3& p_now);
  void step_side_modes(GameSession& s, const drive::Vec3& p_now);
  void step_skill_bank_and_timers(GameSession& s, const OpenWorldSkillStepSummary& skill_step, float step_dt_f);
  void populate_mode_toasts(const GameSession& s, HudModeOverlay& ov) const;
  void populate_mode_event_banner(const GameSession& s, HudModeOverlay& ov) const;
  void populate_mode_freeroam_banner(const GameSession& s, HudModeOverlay& ov) const;
  void snap_initial_freeroam_spawn(GameSession& s);
  void load_traffic_and_drivatar_pools(GameSession& s);
  void configure_traffic_host(GameSession& s);
  void trigger_boot_mode(GameSession& s);
  shift::games::fh2::Fh2GameModule fh2_mod_;
  ft360::Forza360Layout layout_{};
  std::unique_ptr<shift::games::fh2::Fh2OpenWorldSession> fh2_session_;
  shift::games::fh2::Fh2RetailProfileMirror retail_mirror_{};
  bool have_retail_mirror_ = false;
  shift::games::fh2::Fh2SaveState preloaded_save_{};
  bool has_preloaded_save_ = false;
  int last_starter_preview_paint_idx_ = -1;
  std::shared_ptr<RetailUiBridge> retail_ui_;
  RetailUiCallbacks retail_ui_cb_{};
  FmodSessionAdapter audio_bridge_;
  Fh2BootFlowHost boot_flow_;
  shift::games::fh2::Fh2FlowInput flow_in_{};
  double flow_stage_driven_m_ = 0.0;
  drive::Vec3 flow_last_pos_{};
  bool boot_flow_registered_ = false;
  bool arrival_handoff_active_ = false;
  double arrival_handoff_elapsed_s_ = 0.0;
  shift::games::fh2::Fh2ShowcaseDirector showcase_dir_;
  std::set<int> completed_showcases_;
  std::unique_ptr<OpenWorldTrafficHost> traffic_host_;
  freeroam::SkillsData skills_data_{freeroam::SkillsData::make_default(5.0)};
  freeroam::SkillTracker skill_chain_{skills_data_, 0.0, 0};
  DrivingSkillSampling skill_sampling_;
  float skill_banked_timer_ = 0.0f;
  std::string skill_banked_title_;
  std::string skill_banked_detail_;
  OpenWorldHeadToHeadDuel h2h_;
  WaveDRewindSidecarRing rewind_sidecar_;
  std::vector<size_t> traffic_asset_indices_;
  std::vector<size_t> drivatar_asset_indices_;
  std::vector<std::string> traffic_asset_media_;
  std::vector<std::string> drivatar_asset_media_;
  std::vector<OpenWorldSpeedTrapInstance> speed_traps_;
  std::vector<BoardDebrisParticle> board_debris_;
  uint64_t debris_rng_state_ = 0x534D415348424F44ULL;
  std::vector<uint8_t> prev_board_smashed_;
  std::vector<shift::games::fh2::Fh2BarnState> prev_barn_states_;
  size_t prev_car_challenges_completed_ = 0u;
  std::array<float, 3> festival_anchor_{0.0f, 0.0f, 0.0f};
  float festival_anchor_heading_ = 0.0f;
  bool has_festival_anchor_ = false;
  bool map_waypoint_active_ = false;
  std::array<double, 3> map_waypoint_pos_{0.0, 0.0, 0.0};
  int map_waypoint_hub_idx_ = -1;
  float map_stick_x_ = 0.0f;
  float map_stick_y_ = 0.0f;
  bool intro_active_ = false;
  bool intro_picker_opened_ = false;
  double intro_driven_m_ = 0.0;
  drive::Vec3 intro_last_pos_{};
  bool intro_has_last_pos_ = false;
  bool champ_stage_awarded_ = false;
  bool champ_next_stage_ready_ = false;
  int champ_last_completed_stage_ = 0;
  Fh2RaceUiFlowState race_ui_flow_{};
  Fh2FreeroamUiFlowState freeroam_ui_{};
  Fh2GarageFlowState garage_flow_{};
  Ui4ScreenStack ui_stack_{};
  bool seeded_spawn_roads_ = false;
  std::array<double, 3> pre_workshop_pos_{0.0, 0.0, 0.0};
  double pre_workshop_heading_ = 0.0;
  double pre_workshop_tod_hour_ = 12.0;
  bool pre_workshop_had_tod_ = false;
  bool has_race_start_line_ = false;
  std::array<double, 2> race_start_line_pos_{0.0, 0.0};
  std::array<double, 2> race_start_line_dir_{1.0, 0.0};
  bool has_freeroam_return_ = false, return_clock_paused_ = false;
  double freeroam_return_tod_hour_ = 13.0;
  std::array<double, 3> freeroam_return_pos_{0.0, 0.0, 0.0};
  double freeroam_return_heading_ = 0.0;
  bool bl_was_active_ = false;
  int bl_active_id_ = 0;
  double bl_peak_kmh_ = 0.0;
  size_t h2h_rival_asset_idx_ = 0;
  std::array<float, 3> h2h_rival_paint_{0.92f, 0.14f, 0.62f};
  std::array<float, 3> h2h_rival_extents_{0.95f, 0.68f, 2.25f};
  drive::Vehicle::DamageMods h2h_rival_sim_damage_{};
  Fh2LiveShowdownState showdown_{};
  std::vector<Fh2CarMeetShowcaseCar> car_meet_cars_;
  bool car_meet_active_ = false;
  bool fnf_active_ = false;
  int fnf_event_idx_ = 0;
  bool fnf_has_finish_ = false;
  std::array<double, 3> fnf_finish_pos_{};
  float speed_trap_flash_timer_ = 0.0f;
  float speed_trap_banner_timer_ = 0.0f;
  double speed_trap_banner_kmh_ = 0.0;
  double speed_trap_banner_best_kmh_ = 0.0;
  bool speed_trap_banner_pb_ = true;
  bool speed_trap_banner_is_zone_ = false;
  std::string speed_trap_banner_name_;
  float board_toast_timer_ = 0.0f;
  std::string board_toast_title_;
  std::string board_toast_detail_;
  float fast_travel_banner_timer_ = 0.0f;
  std::string fast_travel_banner_title_;
  std::string fast_travel_banner_detail_;
  DrivingRadioHudState radio_hud_;
  Ui4AtlasSlot logo_slot_{};
  uint64_t last_shell_credits_ = 0;
  std::unique_ptr<RetailMenuContext> cached_hud_menu_ctx_;
  struct AsyncSavePayload {
    std::filesystem::path state_root;
    shift::games::fh2::Fh2SaveState state;
  };
  std::unique_ptr<AsyncTaskSlot<AsyncSavePayload>> async_save_;
};

}  // namespace carview
