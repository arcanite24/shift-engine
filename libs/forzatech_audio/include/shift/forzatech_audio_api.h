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

#define SHIFT_FORZATECH_AUDIO_ABI_VERSION 1u
#define SHIFT_AUDIO_MAX_EXTRA_ROOTS 8u

typedef struct ShiftAudioContext ShiftAudioContext;

typedef struct ShiftAudioMountDesc {
  uint32_t abi_version;
  uint32_t sample_rate;  // 48000 default
  const char* game_root;
  const char* tu_path;     // Optional title update directory or zip
  const char* dlc_dir;     // Optional DLC directory
  const char* cache_dir;   // Optional decoded audio cache directory
  const char* world_name;  // e.g. "colorado" or "coloradodirt"
  const char* initial_car_media;
  double idle_rpm;
  double redline_rpm;
  float spawn_pos[3];
  uint32_t mod_root_count;
  const char* mod_roots[SHIFT_AUDIO_MAX_EXTRA_ROOTS];
} ShiftAudioMountDesc;

typedef struct ShiftAudioWheelState {
  float slip_ratio;
  float slip_angle;
  float wheel_rpm;
  float load;
  int16_t surface_index;
  uint8_t surface_group;
  uint8_t contact;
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
  uint8_t reserved[2];
  float time_of_day_hours;
  ShiftAudioWheelState wheels[4];
} ShiftAudioVehicleFrame;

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
SHIFT_AUDIO_API int32_t shift_audio_swap_car(ShiftAudioContext* ctx, const char* car_media, double idle_rpm,
                                             double redline_rpm, uint8_t has_turbo, uint8_t has_supercharger,
                                             char* err_buf, size_t err_cap);
SHIFT_AUDIO_API void shift_audio_push_vehicle_frame(ShiftAudioContext* ctx, const ShiftAudioVehicleFrame* frame);
SHIFT_AUDIO_API void shift_audio_push_other_cars(ShiftAudioContext* ctx, const ShiftAudioOtherCar* cars,
                                                 uint32_t count);
SHIFT_AUDIO_API void shift_audio_set_snapshot_mode(ShiftAudioContext* ctx, uint32_t mode);
SHIFT_AUDIO_API void shift_audio_set_master_gain(ShiftAudioContext* ctx, float gain);
SHIFT_AUDIO_API void shift_audio_radio_press(ShiftAudioContext* ctx, int32_t dir);
SHIFT_AUDIO_API void shift_audio_set_radio_off(ShiftAudioContext* ctx, uint8_t off);
SHIFT_AUDIO_API void shift_audio_trigger_ui(ShiftAudioContext* ctx, uint32_t cue);

// Lock-free synchronous stereo 48 kHz float32 PCM pull (interleaved L, R).
// Returns number of stereo frames written (0 if engine not yet open/ready).
SHIFT_AUDIO_API int32_t shift_audio_render_stereo(ShiftAudioContext* ctx, float* out_interleaved_lr, int32_t frames);
SHIFT_AUDIO_API int32_t shift_audio_get_stats(ShiftAudioContext* ctx, ShiftAudioStats* out_stats);

#ifdef __cplusplus
}
#endif
