// FH2 Slice 4 freeroam activities, safe fast-travel teleport helpers,
// localized speed-camera labels, and garage/upgrade/paint/save persistence.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "freeroam/speed_zones.h"
#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "screens/shell_types.h"
#include "titles/fh2/fh2_audio_adapter.h"
#include "titles/fh2/fh2_skill_chain.h"
#include "titles/fh2/fh2_world_fx.h"

namespace shift::catalog {
class IRacingCatalog;
}

namespace world {
class ICollisionWorld;
}

namespace carview {

struct GameSession;
struct ShellStepResult;
struct Fh2AutoUpgradePreview;

void hydrate_fh2_garage_to_shell(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess);

void derive_fh2_audio_upgrades(const GameSession& s, const shift::games::fh2::Fh2OpenWorldSession* sess,
                               std::string_view media_name, shift::games::fh2::Fh2ActiveCarUpgrades& out);

void restore_fh2_car_paint_and_selection(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess,
                                         std::string_view media_name);

bool compute_fh2_auto_upgrade_plan(int cur_pi, int base_weight_kg, int base_power_kw, float base_lat_g,
                                   int target_class_id, Fh2AutoUpgradePreview& out_preview,
                                   CarFittedUpgrades& out_fitted);

std::string localize_fh2_speed_camera_name(const GameSession& s, std::string_view raw_id, int scoreboard_id,
                                           bool is_zone, std::string_view fallback);

void hide_fh2_smashed_bonus_boards(GameSession& s, const shift::games::fh2::Fh2OpenWorldSession& sess);

bool handle_fh2_bonus_board_smash(GameSession& s, const shift::games::fh2::Fh2OpenWorldSession& sess, size_t board_idx,
                                  std::vector<BoardDebrisParticle>& board_debris, uint64_t& debris_rng_state,
                                  Fh2SkillChainTracker& skill_chain, Fh2LiveAudioAdapter& audio_bridge,
                                  float& toast_timer, std::string& toast_title, std::string& toast_detail);

void trigger_fh2_speed_activity_audio_and_flash(GameSession& s, const freeroam::SpeedActivityEvent& sev,
                                                std::vector<Fh2SpeedTrapInstance>& speed_traps,
                                                Fh2LiveAudioAdapter& audio_bridge);

bool cancel_fh2_speed_zone_on_rewind(shift::games::fh2::Fh2OpenWorldSession* sess);

void drain_fh2_async_world_for_teleport(GameSession& s);

double sample_fh2_safe_road_ground_y(const world::ICollisionWorld& col, double x, double z, double ref_y);

void finalize_fh2_teleport_camera_and_state(GameSession& s, shift::games::fh2::Fh2OpenWorldSession* sess,
                                            Fh2LiveAudioAdapter& audio_bridge, std::string_view hub_name,
                                            bool play_audio_cue);

bool fh2_is_car_owned_in_garage(const shift::games::fh2::Fh2OpenWorldSession* sess,
                                const shift::catalog::IRacingCatalog* cat, int64_t car_id);

bool fh2_extract_saved_upgrades(const garage::Car& gcar, CarFittedUpgrades& out);

void fh2_store_fitted_upgrades(const CarFittedUpgrades& fitted, int active_pi, std::string_view game_id,
                               garage::Car& gcar);

void sync_fh2_shell_persistence(GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess,
                                const ShellStepResult& sres, Fh2LiveAudioAdapter& audio_bridge);

void sync_fh2_exit_state(const GameSession& s, shift::games::fh2::Fh2OpenWorldSession& sess);

void apply_fh2_saved_car_upgrades_and_tune(GameSession& s, const shift::games::fh2::Fh2SaveState& save,
                                           shift::games::fh2::Fh2RetailProfileMirror& retail_mirror);

}  // namespace carview
