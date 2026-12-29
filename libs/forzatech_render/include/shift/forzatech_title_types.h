// Clean-room C ABI title identity, gameplay phase, capability, and title-extended HUD types.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ShiftTitleId {
  SHIFT_TITLE_AUTO = 0,
  SHIFT_TITLE_FH1 = 1,
  SHIFT_TITLE_FH2 = 2,
  SHIFT_TITLE_FM3 = 3,
  SHIFT_TITLE_FM4 = 4,
} ShiftTitleId;

typedef enum ShiftWorldMode {
  SHIFT_WORLD_MODE_AUTO = 0,
  SHIFT_WORLD_MODE_OPEN_WORLD = 1,
  SHIFT_WORLD_MODE_CIRCUIT = 2,
  SHIFT_WORLD_MODE_POINT_TO_POINT = 3,
  SHIFT_WORLD_MODE_SHOWROOM = 4,
} ShiftWorldMode;

typedef enum ShiftGameplayPhase {
  SHIFT_GAMEPLAY_PHASE_FREEROAM = 0,
  SHIFT_GAMEPLAY_PHASE_PRERACE_GRID = 1,
  SHIFT_GAMEPLAY_PHASE_RACING = 2,
  SHIFT_GAMEPLAY_PHASE_POSTRACE = 3,
  SHIFT_GAMEPLAY_PHASE_SHOWROOM = 4,
  SHIFT_GAMEPLAY_PHASE_PHOTO_MODE = 5,
  SHIFT_GAMEPLAY_PHASE_CUTSCENE = 6,
} ShiftGameplayPhase;

// FM3 / FM4 circuit telemetry HUD extension (ABI v24+; Rivals & Top Gear fields ABI v26+).
typedef struct ShiftCircuitHudExt {
  float fuel_fraction;
  float tyre_wear[4];
  float tyre_temp_c[4];
  float damage_zones[6];
  uint8_t clean_lap;
  uint8_t in_pit_lane;
  uint8_t sector_index;
  uint8_t digital_gauge_mode;
  float lap_split_delta_s;
  float best_lap_s;
  float last_lap_s;
  // ABI v26: FM4 Rivals & Top Gear Car Bowling / Autocross challenge fields.
  float rival_gap_s;
  char rival_name[32];
  uint32_t challenge_score;
  uint32_t challenge_target;
  uint16_t pins_knocked;
  uint16_t pins_total;
  uint8_t challenge_mode;  // 0=standard race, 1=rivals, 2=topgear_bowling, 3=autocross
  uint8_t reserved_v26[3];
} ShiftCircuitHudExt;

// Xbox 360 FH2 / Horizon HUD extension (ABI v24+).
typedef struct ShiftHorizonHudExt {
  uint32_t xp_total;
  uint32_t driver_level;
  uint32_t xp_next_level;
  float skill_multiplier;
  int32_t skill_bank;
  uint8_t bucket_list_active;
  uint8_t reserved[3];
  char road_trip_dest[64];
  char satnav_prompt[128];
} ShiftHorizonHudExt;

// 3D world-space event / festival marker pin (ABI v27+; Sumo_Marker SDF billboard).
typedef struct ShiftWorldMarkerState {
  double pos[3];
  uint32_t color_rgba;  // Packed 0xRRGGBBAA (0 = default color for kind).
  float stem_height_m;  // Vertical tether stem height in meters (<= 0 uses kind default: 42m hub / 26m event).
  uint8_t kind;         // 0=generic, 1=festival_hub (H), 2=race, 3=xp/smash, 4=bucket_list.
  uint8_t poi_icon_id;
  uint8_t is_completed;
  uint8_t is_active;
} ShiftWorldMarkerState;

// Static title capabilities queried via shift_render_get_title_caps().
typedef struct ShiftTitleCapabilities {
  uint32_t title_id;
  uint32_t default_world_mode;
  uint8_t has_dynamic_tod;
  uint8_t has_tod_preset_blend;
  uint8_t has_circuit_ribbons;
  uint8_t has_digital_gauges;
  uint8_t has_horizon_skills;
  uint8_t has_disc2_stfs;
  uint8_t radio_player_stations;
  uint8_t radio_off_index;
  uint8_t radio_3d_pa_stations;
  uint8_t uses_loose_xma_soundtrack;
  uint8_t reserved[2];
  char default_world[32];
  char fallback_car_media[32];
} ShiftTitleCapabilities;

#ifdef __cplusplus
}
#endif
