// Clean-room C ABI for playtest session missing-cue ledger and 10 s PCM ringbuffer in shift_forzatech_audio (ABI v10+).
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if !defined(SHIFT_AUDIO_API)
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
#endif

typedef struct ShiftAudioContext ShiftAudioContext;

typedef enum ShiftAudioMissingCategory {
  SHIFT_AUDIO_MISSING_FEV_EVENT = 1,
  SHIFT_AUDIO_MISSING_FSB_WAVE = 2,
  SHIFT_AUDIO_MISSING_XMA_MUSIC = 3,
  SHIFT_AUDIO_MISSING_VO_CUE = 4,
  SHIFT_AUDIO_MISSING_REVERB_XML = 5,
  SHIFT_AUDIO_MISSING_SURFACE = 6,
  SHIFT_AUDIO_STALL_DROPOUT = 7,
} ShiftAudioMissingCategory;

typedef struct ShiftAudioMissingEvent {
  uint32_t category;
  uint32_t count;
  uint64_t first_frame;
  uint64_t last_frame;
  int32_t car_id;
  float world_pos[3];
  char key[128];
  char detail[128];
} ShiftAudioMissingEvent;

SHIFT_AUDIO_API void shift_audio_set_session_recording(ShiftAudioContext* ctx, uint8_t enabled);
SHIFT_AUDIO_API uint32_t shift_audio_copy_recent_pcm(ShiftAudioContext* ctx, float* out_interleaved_lr,
                                                     uint32_t max_frames, uint32_t* out_sample_rate);
SHIFT_AUDIO_API uint32_t shift_audio_drain_missing_events(ShiftAudioContext* ctx, ShiftAudioMissingEvent* out_events,
                                                          uint32_t max_events);

#ifdef __cplusplus
}
#endif
