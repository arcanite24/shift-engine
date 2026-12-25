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

// Bitmask flags for ShiftFrameDesc::frame_flags (ABI v13+).
enum ShiftFrameFlags {
  SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO = 1u << 0,
  SHIFT_FRAME_FLAG_AUTH_CROWDS = 1u << 1,
  SHIFT_FRAME_FLAG_AUTH_SKIDMARKS = 1u << 2,
  SHIFT_FRAME_FLAG_AUTH_PARTICLES = 1u << 3,
  SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS = 1u << 4,
  SHIFT_FRAME_FLAG_AUTH_LIGHTING = 1u << 5,
  SHIFT_FRAME_FLAG_AUTH_HUD = 1u << 6,
  SHIFT_FRAME_FLAG_AUTH_DIGITAL_GAUGES = 1u << 7,
};

// Live guest world lighting, atmospheric fog, and emissive-threshold constant bank
// (VS/PS c196, c197, c213, c214, c215, c221, c224, c241, c242, c248, c250, c251).
typedef struct ShiftAuthLightingState {
  uint8_t valid;
  uint8_t reserved[3];
  float sun_dir[4];            // c250: unit vector toward sun/moon in game frame
  float sun_color[4];          // c251: linear HDR sun/moon rgb, w = spec scale (20)
  float amb_color[4];          // c221: prop ambient rgb (0.7*sky + 0.3*ground)
  float sky_color[4];          // c196: hemisphere sky rgb (HLTopColour)
  float ground_color[4];       // c197: hemisphere ground rgb (HLBottomColour)
  float fog_consts[4];         // VS c241: x = FogStartDistance, w = fog_density_scale
  float fog_color[4];          // VS/PS c242: rgb = FogColour, w = FogSunScatterStartDistance
  float fog_consts2[4];        // VS c214: x = h_start, y = h_end, z = h_fade_amt, w = scatter_pow
  float fog_color2[4];         // VS c215: rgb = FogSunScatterColour, w = FogSunScatterRampupDistance
  float emissive_switch[4];    // VS/PS c213: x = SwitchOnLights [-1..1], y = lightmap_scale, z = emissive_scale
  float v2_lightmap_col2[4];   // VS/PS c248: V2LightmapColor2 (LightColor)
  float road_spec_params2[4];  // VS/PS c224: RoadSpecularParams2 (gloss, gloss2, darkPt, lightPt)
  float time_gain[4];          // VS/PS c249: TimeGain (x = live time s, y = sky gain, w = spec gain)
  // ABI v25: Live FM3/circuit world lightmap dark color, sky scale, road spec1, and L1 SH probe.
  float v2_lightmap_col1[4];       // VS/PS c247: V2LightmapColor1 (DarkColor, w > 0.5 when valid)
  float sky_scale[4];              // PS c222: SkyScale (x = sky_scale, w > 0.5 when valid)
  float road_spec_params1[4];      // PS c223: RoadSpecularParams1 (RoadSpec, RoadSpec2, RoadSkid, RoadSkid2)
  float track_lightmap_params[4];  // x = lm_scale, y = lm_bias, z = ao_floor, w = valid (> 0.5)
  float sh_l1_r[4];                // L1 .sh probe R [L0, L1y, L1z, L1x]
  float sh_l1_g[4];                // L1 .sh probe G [L0, L1y, L1z, L1x]
  float sh_l1_b[4];                // L1 .sh probe B [L0, L1y, L1z, L1x]
  uint8_t has_sh_l1;               // 1 when sh_l1_{r,g,b} carries a live guest L1 SH probe
  uint8_t pad_v25[3];
} ShiftAuthLightingState;

#define SHIFT_PARTICLE_EMITTER_LOCAL_SPACE (1u << 0)

typedef struct ShiftParticleEmitterState {
  char effect_name[48];     // Retail effects.zip XML stem (e.g. "Car_Tyre_Smoke")
  uint32_t first_particle;  // Start index into ShiftFrameDesc::particles
  uint32_t particle_count;  // Count of live particles owned by this emitter
  uint32_t flags;           // SHIFT_PARTICLE_EMITTER_* bitmask
  float world_mat[16];      // Row-major 4x4 emitter world transform (when LOCAL_SPACE set)
} ShiftParticleEmitterState;

typedef struct ShiftParticleState {
  float pos[3];        // Position (world space, or emitter-local when LOCAL_SPACE set)
  float vel[3];        // Velocity (m/s)
  float size_x;        // Live width (m)
  float size_y;        // Live height (m)
  float age_sec;       // Current age (s)
  float lifetime_sec;  // Total lifetime (s)
  float rotation_rad;  // Current spin angle (rad)
  float rand_seed;     // Per-particle random seed [0..255] for flipbook/gradient row
} ShiftParticleState;

typedef struct ShiftSkidVertexState {
  float pos[3];
  float u;
  float v;
  uint32_t argb;  // D3DCOLOR (0xAARRGGBB)
} ShiftSkidVertexState;

typedef struct ShiftSkidQuadState {
  ShiftSkidVertexState v[4];  // Quad corners [i0, i1, i2, i3]
} ShiftSkidQuadState;

#define SHIFT_CROWD_FLAG_WALKER (1u << 0)
#define SHIFT_CROWD_FLAG_EXTRA (1u << 1)
#define SHIFT_CROWD_FLAG_HAS_SCALE (1u << 2)

typedef struct ShiftCrowdSpectatorState {
  float pos[3];
  float yaw_rad;
  float scale;
  uint8_t crowd_class;  // 0..27 0-based index into spectators.xml <crowdclass>
  uint8_t model_seed;   // guest runtime model slot offset (or deterministic seed)
  uint8_t flags;        // SHIFT_CROWD_FLAG_* bitmask
  uint8_t pad0;
  uint8_t lm_rgb[3];  // retail per-spectator night lightmap RGB (0..255)
  uint8_t pad1;
} ShiftCrowdSpectatorState;

#define SHIFT_ANIM_OBJ_FLAG_MESH_GROUP (1u << 0)
#define SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM (1u << 1)
#define SHIFT_ANIM_OBJ_FLAG_AFFINE_3X4 (1u << 2)
#define SHIFT_ANIM_OBJ_FLAG_SKINNED (1u << 3)

typedef struct ShiftAnimBone32 {
  float trans[3];
  uint16_t rot_f16[9];  // IEEE-754 half, row-major 3x3 rotation
  uint16_t pad;
} ShiftAnimBone32;

typedef struct ShiftAnimatedObjectState {
  char pgeo_name[64];
  double pos[3];
  float quat[4];  // (x, y, z, w)
  float scale;
  float anim_time_s;
  uint8_t kind;          // 0=generic, 1=helicopter, 2=biplane, 3=p51, 4=balloon, 5=jet
  uint8_t flags;         // SHIFT_ANIM_OBJ_FLAG_* bitmask
  uint16_t mesh_group;   // mesh group index when (flags & SHIFT_ANIM_OBJ_FLAG_MESH_GROUP)
  float basis_3x3[9];    // Row-vector local X,Y,Z axes in world (when SHIFT_ANIM_OBJ_FLAG_AFFINE_3X4)
  uint64_t instance_id;  // Stable guest runtime instance identity (rt_obj << 16 | mesh_group)
  uint32_t bone_offset;  // First bone in ShiftFrameDesc::anim_bones (when SHIFT_ANIM_OBJ_FLAG_SKINNED)
  uint16_t bone_count;   // Number of 32-byte bones for this skinned object
  uint16_t pad_v23;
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

typedef struct ShiftMinimapBarnFindZone {
  double world_x;
  double world_z;
  float radius_x_m;
  float radius_z_m;
} ShiftMinimapBarnFindZone;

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
  uint8_t notify_active;  // 1 when a bottom CombinedNotification toast is active
  uint8_t notify_kind;    // 0=generic, 1=discount_sign, 2=sponsor, 3=barn_find
  uint8_t notify_icon;    // 0=MiscIcon, 1=SponsorScaler, 2=MailIcon
  uint8_t notify_pad0;
  uint32_t notify_seq;      // Monotonic ID incremented on each new notification
  int32_t notify_arg0;      // e.g. discount signs found count
  int32_t notify_arg1;      // e.g. discount signs total count (100)
  float notify_age_s;       // Seconds elapsed since toast appeared
  float notify_life_s;      // Total toast duration in seconds (default 4.5f)
  char notify_title[96];    // Fallback English title (TEXT2, white)
  char notify_message[96];  // Fallback English detail (TEXT1, yellow)
  char notify_tag[48];      // Optional tag pill (RankIcon/TEXT3), empty to hide
  uint32_t barn_find_zone_count;
  const ShiftMinimapBarnFindZone* barn_find_zones;
  uint8_t speed_trap_active;
  uint8_t speed_trap_pb;
  uint8_t autosave_active;
  uint8_t instruction_active;
  uint8_t instruction_bottom;
  uint8_t popularity_visible;
  uint8_t hud_pad[2];
  float speed_trap_kmh;
  float speed_trap_flash_alpha;
  char speed_trap_name[64];
  char instruction_text[128];
  // ABI v19: Guest-authoritative activation prompt icon & wristband ring metadata.
  uint8_t prompt_icon_id;  // 0..13 MapIconSheetSmall POI cell index, or 0xFF when unset
  uint8_t prompt_has_ring;
  uint8_t prompt_locked;
  uint8_t hud_pad_v19;
  uint32_t prompt_ring_rgba;      // Packed ABGR wristband ring tint (0 = default/none)
  uint32_t prompt_raw_icon_type;  // Live guest prompt icon enum (0..43)
  // ABI v20: Guest-authoritative PopularityBar & DrivingSkill 5-timeline state (947_HUD).
  int32_t skill_banked_total;    // Exact banked total (chain_points * mult) from TU4 BankSkillChain
  uint32_t pop_bank_seq;         // Monotonic ID incremented each time a chain banks
  uint32_t skill_lost_seq;       // Monotonic ID incremented each time a chain breaks/aborts
  uint32_t pop_rank_up_seq;      // Monotonic ID incremented when popularity rank improves (e.g. 250 -> 249)
  int32_t pop_prev_rank;         // Rank prior to the most recent rank-up (e.g. 250 when rank is 249)
  uint32_t popularity_points;    // Live total popularity points (CFameManager + 0x04)
  uint32_t popularity_next_pts;  // Threshold for next better rank (rank - 1)
  int32_t skill_prev_pts;        // Previous skill's points for Skill2 queue
  char skill_prev_label[48];     // Previous skill's name for Skill2 queue
  uint8_t skill_is_combo;        // 1 when active skill is a combo/special (tid >= 27)
  uint8_t skill_has_prev;        // 1 when skill_prev_label/skill_prev_pts is valid
  uint8_t popularity_unlock_active;
  uint8_t popularity_unlock_show;  // 1 when ShowMe call-to-action should display
  char popularity_unlock_title[96];
  char popularity_unlock_action[48];
  uint8_t skill_hud_disabled;  // 1 when guest Options/PopularitySkills disables skill/pop HUD
  uint8_t hud_pad_v20[3];
} ShiftDrivingHudState;

typedef struct ShiftSmashableBodyState {
  uint32_t slot_id;             // 0..383 CWorldCollObjMan slot
  int32_t global_index;         // PhysicsDefinitions GlobalIndex (-1 if unknown)
  int32_t child_index;          // -1 = intact parent, >=0 = ChildRenderModelIndices[global][child]
  int32_t render_model_member;  // coloradoout.NNNNN.rmb.bin (-1 -> resolve via global/child)
  float pos[3];                 // live Havok world position (game frame)
  float quat[4];                // live Havok orientation (x, y, z, w)
  float origin_pos[3];          // intact static placement position (for hiding static scenery)
  float hide_radius;
  int16_t surface_type_index;
  uint8_t newly_broken;   // 1 on first frame slot appears -> hide static prop + BI_* burst
  uint8_t is_persistent;  // 1 for Discount Sign (Flyer)
} ShiftSmashableBodyState;

typedef struct ShiftHiddenWorldObject {
  float pos[3];               // world position in game frame
  float radius_m;             // match radius around pos
  int32_t rmb_member_filter;  // -1 = any prop at pos; >= 0 = specific coloradoout.NNNNN.rmb.bin member
  uint8_t persistent;         // 1 = permanent (smashed discount signs / barn find state)
  uint8_t reserved[3];
} ShiftHiddenWorldObject;

#ifdef __cplusplus
}
#endif
