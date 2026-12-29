// Clean-room C ABI for playtest session missing/fallback ledger recording in shift_forzatech_render (ABI v28+).
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(SHIFT_FORZATECH_RENDER_EXPORTS)
#define SHIFT_SESSION_API __declspec(dllexport)
#elif defined(SHIFT_FORZATECH_RENDER_STATIC)
#define SHIFT_SESSION_API
#else
#define SHIFT_SESSION_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define SHIFT_SESSION_API __attribute__((visibility("default")))
#else
#define SHIFT_SESSION_API
#endif

typedef struct ShiftRenderContext ShiftRenderContext;

typedef enum ShiftMissingCategory {
  SHIFT_MISSING_TEXTURE = 1,
  SHIFT_MISSING_SHADER_TECH = 2,
  SHIFT_MISSING_MATERIAL_FALLBACK = 3,
  SHIFT_MISSING_CAR_PART = 4,
  SHIFT_MISSING_CAR_FALLBACK = 5,
  SHIFT_MISSING_UI4_TEXTURE = 6,
  SHIFT_MISSING_UI4_OPCODE = 7,
  SHIFT_MISSING_WORLD_ASSET = 8,
  SHIFT_MISSING_PARTICLE_PROP = 9,
} ShiftMissingCategory;

typedef struct ShiftMissingEvent {
  uint32_t category;
  uint32_t count;
  uint64_t first_frame;
  uint64_t last_frame;
  int32_t car_id;
  float world_pos[3];
  char key[128];
  char detail[128];
} ShiftMissingEvent;

SHIFT_SESSION_API void shift_render_set_session_recording(ShiftRenderContext* ctx, uint8_t enabled);
SHIFT_SESSION_API uint32_t shift_render_drain_missing_events(ShiftRenderContext* ctx, ShiftMissingEvent* out_events,
                                                             uint32_t max_events);

#ifdef __cplusplus
}
#endif
