// Clean-room C ABI for embedding the Shift Engine native ForzaTech FMOD/XMA2
// audio engine (EnginePlayer, SfxEngine, RuntimeRadio, VoPlayer, WorldAcoustics,
// and AVX2/NEON DSP) inside an external host with zero SDL dependency.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(SHIFT_FORZATECH_AUDIO_EXPORTS)
#define SHIFT_AUDIO_API __declspec(dllexport)
#elif defined(SHIFT_FORZATECH_AUDIO_STATIC)
#define SHIFT_AUDIO_API
#else
#define SHIFT_AUDIO_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define SHIFT_AUDIO_API __attribute__((visibility("default")))
#else
#define SHIFT_AUDIO_API
#endif

#define SHIFT_FORZATECH_AUDIO_ABI_VERSION 10u
#define SHIFT_AUDIO_MAX_EXTRA_ROOTS 8u
#define SHIFT_AUDIO_CATEGORY_COUNT 22u
#define SHIFT_AUDIO_GROUP_COUNT 10u
#define SHIFT_AUDIO_MAX_CATEGORIES 32u
#define SHIFT_AUDIO_MAX_GROUPS 16u

typedef struct ShiftAudioContext ShiftAudioContext;

typedef struct ShiftAudioMountDesc {
  uint32_t abi_version;
  uint32_t sample_rate;  // 48000 default
  const char* game_root;
  const char* tu_path;     // Optional title update directory or zip
  const char* dlc_dir;     // Optional DLC directory
  const char* cache_dir;   // Optional decoded audio cache directory
  const char* world_name;  // e.g. "colorado", "anthem", or "coloradodirt"
  const char* game_id;     // Optional: "fh1" (default/auto) or "fh2"
  const char* initial_car_media;
  double idle_rpm;
  double redline_rpm;
  float spawn_pos[3];
  uint32_t mod_root_count;
  const char* mod_roots[SHIFT_AUDIO_MAX_EXTRA_ROOTS];
  uint32_t title_id;       // ShiftTitleId (0=auto, 1=FH1, 2=FH2, 3=FM3, 4=FM4)
  const char* disc2_path;  // Optional Disc 2 STFS/unpacked content directory or ISO path
} ShiftAudioMountDesc;

typedef struct ShiftAudioWheelState {
  float slip_ratio;
  float slip_angle;
  float wheel_rpm;
  float load;
  int16_t surface_index;
  uint8_t surface_group;
  uint8_t contact;
  float bottom_out_force;
  float susp_vel;
} ShiftAudioWheelState;

typedef struct ShiftAudioVehicleFrame {
  float position[3];
  float velocity[3];
  float right[3];
  float forward[3];
  double rpm;
  double idle_rpm;
  double redline_rpm;
  double throttle;
  double speed_mps;
  int32_t gear;  // -1=R, 0=N, 1..8=forward
  uint8_t shifting;
  uint8_t has_turbo;
  uint8_t has_supercharger;
  uint8_t in_race;
  uint8_t is_paused;
  uint8_t is_cockpit;
  uint8_t camera_view;  // 0=Follow, 1=Cockpit, 2=Hood, 3=Bumper
  uint8_t is_electric;
  float time_of_day_hours;
  float engine_damage;
  float drivetrain_damage;
  float active_aero_deploy;
  float turbo_psi;
  float turbo_norm_rpm;
  float supercharger_norm_rpm;
  float clutch_pos;
  float gear_ratio;
  float top_speed_mph;
  uint8_t bov_open;
  uint8_t sc_is_centrifugal;
  uint8_t reserved_fi[2];
  ShiftAudioWheelState wheels[4];
  float camera_position[3];
  float camera_right[3];
  float camera_forward[3];
  uint8_t has_camera_pose;
  uint8_t reserved_cam[3];
  float engine_torque;  // Normalized guest engine torque [-1..1] when has_engine_torque != 0 (ABI v8+).
  uint8_t has_engine_torque;
  uint8_t reserved_v8[3];
} ShiftAudioVehicleFrame;

typedef struct ShiftAudioShowcaseState {
  uint8_t active;
  uint8_t kind;  // 0=MustangP51, 1=HotAirBalloon, 2=StuntJet, 3=Biplane, 4=Helicopter
  uint8_t reserved[2];
  float position[3];
  float velocity[3];
  float speed_mps;
  float bank_rad;
  float pitch_rad;
} ShiftAudioShowcaseState;

typedef struct ShiftAudioOtherCar {
  uint32_t car_id;
  float position[3];
  float velocity[3];
  float rpm;
  float speed_mph;
  float throttle;
  float slip;
  uint8_t is_traffic;
  uint8_t archetype;
  uint8_t surface_group;
  uint8_t reserved;
  char media_name[64];
  float idle_rpm;
  float redline_rpm;
} ShiftAudioOtherCar;

typedef struct ShiftAudioStats {
  uint8_t ready;
  uint8_t sfx_decoding;
  uint8_t in_tunnel;
  uint8_t radio_off;
  int32_t radio_station;
  uint64_t blocks_rendered;
  uint64_t stalls;
  uint64_t underruns;
  float peak;
  double avg_block_ms;
  char active_car[64];
  char now_playing[96];
  float radio_popup_alpha;
  uint8_t radio_popup_is_press;
  uint8_t reserved_radio[3];
  char radio_station_name[48];
  char radio_track[96];
  char radio_artist[96];
} ShiftAudioStats;

// Snapshot modes matching audio::AudioSnapshotMode.
typedef enum ShiftAudioSnapshotMode {
  SHIFT_AUDIO_SNAP_FREEROAM = 0,
  SHIFT_AUDIO_SNAP_RACE = 1,
  SHIFT_AUDIO_SNAP_UI_EXTERIOR = 2,
  SHIFT_AUDIO_SNAP_UI_INTERIOR = 3,
  SHIFT_AUDIO_SNAP_LOADING = 4,
  SHIFT_AUDIO_SNAP_PAUSED = 5,
  SHIFT_AUDIO_SNAP_REWIND = 6,
  SHIFT_AUDIO_SNAP_VIDEO = 7,
} ShiftAudioSnapshotMode;

SHIFT_AUDIO_API int32_t shift_audio_create(uint32_t abi_version, ShiftAudioContext** out_ctx, char* err_buf,
                                           size_t err_cap);
SHIFT_AUDIO_API void shift_audio_destroy(ShiftAudioContext* ctx);

SHIFT_AUDIO_API int32_t shift_audio_mount_and_open(ShiftAudioContext* ctx, const ShiftAudioMountDesc* desc,
                                                   char* err_buf, size_t err_cap);
SHIFT_AUDIO_API int32_t shift_audio_set_world(ShiftAudioContext* ctx, const char* world_name, const char* ribbon_name,
                                              const float spawn_pos[3]);
SHIFT_AUDIO_API int32_t shift_audio_swap_car(ShiftAudioContext* ctx, const char* car_media, double idle_rpm,
                                             double redline_rpm, uint8_t has_turbo, uint8_t has_supercharger,
                                             char* err_buf, size_t err_cap);
SHIFT_AUDIO_API void shift_audio_push_vehicle_frame(ShiftAudioContext* ctx, const ShiftAudioVehicleFrame* frame);
SHIFT_AUDIO_API void shift_audio_push_other_cars(ShiftAudioContext* ctx, const ShiftAudioOtherCar* cars,
                                                 uint32_t count);
SHIFT_AUDIO_API void shift_audio_set_snapshot_mode(ShiftAudioContext* ctx, uint32_t mode);
SHIFT_AUDIO_API void shift_audio_set_race_audio_state(ShiftAudioContext* ctx, int32_t race_mode,
                                                      int32_t countdown_stage, int32_t race_kind, double sequence_s);
SHIFT_AUDIO_API void shift_audio_set_master_gain(ShiftAudioContext* ctx, float gain);
SHIFT_AUDIO_API void shift_audio_set_bus_gains(ShiftAudioContext* ctx, float engine, float opponents, float tyres,
                                               float wind, float ambience, float music);
SHIFT_AUDIO_API void shift_audio_set_full_dynamic_range(ShiftAudioContext* ctx, uint8_t on);
SHIFT_AUDIO_API void shift_audio_radio_press(ShiftAudioContext* ctx, int32_t dir);
SHIFT_AUDIO_API void shift_audio_radio_select(ShiftAudioContext* ctx, int32_t station, uint8_t user_change);
// Guest-authoritative deterministic radio/soundtrack track lock + seek (ABI v9+).
// Matches `track_key` case-insensitively against loaded station playlist / .lst / .xma stems
// (or `fmodname` / `title`), falling back to `track_index >= 0` when unresolved or empty.
// Returns 0 on success (including station-off), negative on invalid ctx/station/track.
SHIFT_AUDIO_API int32_t shift_audio_radio_select_track(ShiftAudioContext* ctx, int32_t station, const char* track_key,
                                                       int32_t track_index, uint32_t position_ms, uint8_t user_change);
SHIFT_AUDIO_API void shift_audio_set_radio_off(ShiftAudioContext* ctx, uint8_t off);
SHIFT_AUDIO_API void shift_audio_trigger_ui(ShiftAudioContext* ctx, uint32_t cue);
SHIFT_AUDIO_API void shift_audio_play_ui_event(ShiftAudioContext* ctx, const char* play_name, const char* scene,
                                               float gain);
SHIFT_AUDIO_API void shift_audio_trigger_vo(ShiftAudioContext* ctx, const char* trigger_id, uint8_t interrupt,
                                            int32_t variant);
SHIFT_AUDIO_API void shift_audio_trigger_satnav(ShiftAudioContext* ctx, uint32_t cue_id);
SHIFT_AUDIO_API void shift_audio_trigger_freeroam_stinger(ShiftAudioContext* ctx, uint32_t kind);
SHIFT_AUDIO_API void shift_audio_set_homespace_mode(ShiftAudioContext* ctx, int32_t mode);
SHIFT_AUDIO_API void shift_audio_set_rewinding(ShiftAudioContext* ctx, uint8_t active);
SHIFT_AUDIO_API void shift_audio_radio_trigger(ShiftAudioContext* ctx, uint32_t kind, const char* gameplay_event);
SHIFT_AUDIO_API void shift_audio_trigger_collision(ShiftAudioContext* ctx, float rel_speed_mps, const float pos[3],
                                                   uint8_t is_car_on_car, uint8_t is_break, int16_t surface_type_index,
                                                   const char* prop_stem);
SHIFT_AUDIO_API void shift_audio_trigger_landing(ShiftAudioContext* ctx, float impact_speed_mps, float air_time_s,
                                                 const float pos[3], uint8_t surface_hint);
// Guest-authoritative live mixer category gains & active snapshot groups (ABI v6/v7).
typedef struct ShiftAudioAuthMixDesc {
  uint32_t valid;
  uint32_t category_count;                             // Live category count (e.g. 22 on FH1/FH2, <= 32)
  uint32_t group_count;                                // Live snapshot group count (e.g. 10 on FH1/FH2, <= 16)
  uint32_t car_dsp_mode;                               // 0=Off, 1=Rewind, 2=Countdown, 3=Cockpit
  float category_gains[SHIFT_AUDIO_MAX_CATEGORIES];    // Live clamped product across active snapshot groups [0..1]
  int32_t group_snapshot_ids[SHIFT_AUDIO_MAX_GROUPS];  // Live active snapshot enum ID per group
} ShiftAudioAuthMixDesc;

SHIFT_AUDIO_API void shift_audio_sync_dynamics_snapshots(ShiftAudioContext* ctx, const int32_t group_snapshot_ids[9]);
SHIFT_AUDIO_API void shift_audio_sync_auth_mix(ShiftAudioContext* ctx, const ShiftAudioAuthMixDesc* mix);
SHIFT_AUDIO_API void shift_audio_set_dialog_ducking(ShiftAudioContext* ctx, uint8_t active);
SHIFT_AUDIO_API void shift_audio_set_ambience_state(ShiftAudioContext* ctx, float in_race, float pre_race,
                                                    float camera_type, float crowd_excitement);
SHIFT_AUDIO_API void shift_audio_push_showcase(ShiftAudioContext* ctx, const ShiftAudioShowcaseState* showcase);
SHIFT_AUDIO_API void shift_audio_trigger_firework(ShiftAudioContext* ctx, float dist_m, float pan_lr, float gain);
SHIFT_AUDIO_API void shift_audio_set_pa_emitter(ShiftAudioContext* ctx, uint8_t active, const float pos[3],
                                                float min_dist, float max_dist);

// Lock-free synchronous stereo 48 kHz float32 PCM pull (interleaved L, R).
// Returns number of stereo frames written (0 if engine not yet open/ready).
SHIFT_AUDIO_API int32_t shift_audio_render_stereo(ShiftAudioContext* ctx, float* out_interleaved_lr, int32_t frames);
SHIFT_AUDIO_API int32_t shift_audio_get_stats(ShiftAudioContext* ctx, ShiftAudioStats* out_stats);

#ifdef __cplusplus
}
#endif

#include "shift/forzatech_audio_session_api.h"
