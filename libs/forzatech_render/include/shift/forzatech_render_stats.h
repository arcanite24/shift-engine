// Debug stats, GPU pass timing, and CPU breakdown structs for shift_forzatech_render C ABI.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHIFT_RENDER_MAX_GPU_PASSES 16u

typedef struct ShiftGpuPassTiming {
  char name[24];
  float gpu_ms;
} ShiftGpuPassTiming;

typedef struct ShiftNativeCpuBreakdown {
  float tod_lut_ms;
  float stream_poll_ms;
  float car_drain_ms;
  float world_life_ms;
  float hud_build_ms;
  float vk_record_ms;
  float total_ms;
} ShiftNativeCpuBreakdown;

typedef struct ShiftRenderDebugStats {
  uint32_t render_w;
  uint32_t render_h;
  uint32_t output_w;
  uint32_t output_h;
  uint32_t msaa;
  uint32_t resident_draws;
  uint32_t draws_drawn;
  uint32_t draws_culled;
  uint32_t hiz_culled;
  uint32_t shadow_draws;
  uint32_t world_triangles;
  uint32_t world_chunks;
  uint32_t world_tex_count;
  uint32_t upload_queue;
  uint32_t loaded_cars;
  uint32_t car_procedural_fallbacks;  // Non-zero means silent fallback box triggered (ABI v26+).
  uint32_t live_particles;
  uint32_t skid_segments;
  uint32_t crowd_spectators;
  uint32_t active_debris;
  uint32_t broken_props;
  uint64_t vram_used_bytes;
  uint64_t vram_budget_bytes;
  uint64_t world_tex_bytes;
  float gpu_frame_ms;
  float tod_hours;
  float adapted_luminance;
  float world_pos[3];
  uint8_t streaming_active;
  uint8_t has_tod;
  uint8_t has_lut;
  uint8_t vfx_ready;
  uint8_t crowds_ready;
  uint8_t smashables_ready;
  uint8_t reserved[2];
  char device_name[128];
  char features[96];
  uint32_t gpu_pass_count;
  ShiftGpuPassTiming gpu_passes[SHIFT_RENDER_MAX_GPU_PASSES];
  ShiftNativeCpuBreakdown cpu_ms;
} ShiftRenderDebugStats;

#ifdef __cplusplus
}
#endif
