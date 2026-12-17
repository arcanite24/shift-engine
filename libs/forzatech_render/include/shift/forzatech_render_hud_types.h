// Clean-room C ABI data types for HUD, checkpoints, and animated world objects.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Bitmask flags for ShiftFrameDesc::post_fx_flags.
enum ShiftPostFxFlags {
  SHIFT_POST_FX_DISABLE_MOTION_BLUR = 1u << 0,
  SHIFT_POST_FX_DISABLE_BLOOM = 1u << 1,
  SHIFT_POST_FX_DISABLE_DOF = 1u << 2,
  SHIFT_POST_FX_TEMPORAL_UPSCALER = 1u << 3,
  SHIFT_POST_FX_CAMERA_CUT = 1u << 4,
};

typedef struct ShiftCheckpointState {
  float center[3];
  float heading_rad;
  float width_m;
  float accent_rgb[3];
  float indicator_a[3];     // Retail SCheckpoint + 48 indicator beacon A.
  float indicator_b[3];     // Retail SCheckpoint + 64 indicator beacon B.
  uint8_t indicator_count;  // 1 (Street/Nemesis) or 2 (Showcase/Finish).
  uint8_t is_active;        // 1 for the active next_gate.
  uint8_t is_finish;
  uint8_t reserved;
} ShiftCheckpointState;

typedef struct ShiftDrivingLineVertex {
  float position[3];
  float half_width[3];
  float normal[3];
  float arc_length_m;
  float color_rgba[4];
} ShiftDrivingLineVertex;

typedef struct ShiftAnimatedObjectState {
  char pgeo_name[64];
  double pos[3];
  float quat[4];  // (x, y, z, w)
  float scale;
  float anim_time_s;
  uint8_t kind;  // 0=generic, 1=helicopter, 2=biplane, 3=p51, 4=balloon, 5=jet
  uint8_t reserved[3];
} ShiftAnimatedObjectState;

typedef struct ShiftMinimapBlip {
  double world_x;
  double world_z;
  float world_y;
  float heading_rad;
  uint32_t color_rgba;
  uint8_t kind;          // 0=traffic/AI, 1=race opponent, 2=race leader, 3=POI
  uint8_t poi_icon_id;   // MapIconSheetSmall cell index when kind==3
  uint8_t is_new;        // Nonzero to draw retail New.xds badge
  uint8_t is_completed;  // Nonzero if event/activity completed
  uint8_t car_class_id;  // 0=none, 1=E..7=R1
  uint8_t pad_b;
  int16_t car_pi;
  char label[32];
} ShiftMinimapBlip;

typedef struct ShiftHudLeaderboardRow {
  int32_t place;
  float gap_s;
  uint8_t is_player;
  uint8_t reserved[3];
  char name[32];
} ShiftHudLeaderboardRow;

typedef struct ShiftHudRoutePoint {
  double world_x;
  double world_z;
} ShiftHudRoutePoint;

typedef struct ShiftDrivingHudState {
  uint8_t enabled;
  uint8_t metric_units;
  uint8_t in_race;
  uint8_t circuit;
  uint8_t digital_gauge;
  uint8_t wrong_way;
  uint8_t countdown_digit;  // 0=none, 1..3=3..1, 4=GO
  uint8_t radio_popup_visible;
  float speed_mps;
  float rpm;
  float redline_rpm;
  float max_rpm;
  int8_t gear;  // -1=R, 0=N, 1..8=forward
  uint8_t abs_enabled;
  uint8_t abs_active;
  uint8_t tcs_enabled;
  uint8_t tcs_active;
  uint8_t stm_enabled;
  uint8_t stm_active;
  uint8_t show_minimap;
  double player_x;
  double player_z;
  float player_heading_rad;
  int32_t place;
  int32_t total_cars;
  int32_t lap;
  int32_t total_laps;
  float progress_01;
  float countdown_progress_01;
  double race_time_s;
  double current_lap_s;
  double last_lap_s;
  double best_lap_s;
  uint8_t skill_active;
  uint8_t skill_banked;
  uint8_t skill_failed;
  uint8_t has_gps_dest;
  int32_t skill_points;
  float skill_mult;
  float skill_timer_01;
  char skill_label[48];
  char skill_label_2[48];
  int32_t popularity_rank;
  float popularity_progress_01;
  uint8_t radio_station_id;
  uint8_t sponsor_active;
  uint8_t prompt_has_world_pos;
  uint8_t radio_off;
  float radio_popup_alpha;
  char radio_track[64];
  char radio_artist[64];
  char sponsor_name[32];
  char sponsor_desc[64];
  int32_t sponsor_progress;
  int32_t sponsor_target;
  double gps_dest_x;
  double gps_dest_z;
  uint32_t blip_count;
  const ShiftMinimapBlip* blips;
  uint32_t leaderboard_count;
  const ShiftHudLeaderboardRow* leaderboard;
  uint32_t gps_route_count;
  const ShiftHudRoutePoint* gps_route;
  float prompt_world_pos[3];
  char prompt_title[64];
  char prompt_action[32];
} ShiftDrivingHudState;

#ifdef __cplusplus
}
#endif
