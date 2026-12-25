// Clean-room C ABI for deterministic runtime parity manifest & depth readback.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ShiftRenderContext ShiftRenderContext;

typedef enum ShiftParityDumpFlags {
  SHIFT_PARITY_DUMP_MANIFEST = 1u << 0,      // Write native_manifest.json.
  SHIFT_PARITY_DUMP_DEPTH = 1u << 1,         // Read back linearized depth buffer -> native_depth.f32.
  SHIFT_PARITY_DUMP_DRAIN_STREAM = 1u << 2,  // Reserved: report pending async stream state.
} ShiftParityDumpFlags;

typedef struct ShiftParityManifestSummary {
  uint32_t render_w;
  uint32_t render_h;
  uint32_t msaa;
  uint32_t quality_preset;
  uint32_t world_chunks;
  uint32_t resident_draws;
  uint32_t draws_drawn;
  uint32_t draws_culled;
  uint32_t trees_drawn;
  uint32_t placeholder_white_draws;
  uint32_t layer_fallback_draws;
  uint32_t upload_queue_pending;
  uint32_t loaded_cars;
  uint32_t crowd_spectators;
  uint32_t live_particles;
  uint32_t skid_segments;
  uint32_t active_debris;
  uint32_t broken_props;
  uint32_t hidden_world_oid_count;
  uint64_t hidden_world_oids_hash;
  float adapted_luminance;
  float tod_hours;
  float sun_dir[3];
  float sun_color[3];
  float amb_color[3];
  float fog_params[4];
  float emissive_threshold;
  float lightmap_gain;
  int32_t lut_zone_id;
  uint8_t auth_lighting_active;
  uint8_t streaming_active;
  uint8_t vrs_active;
  uint8_t strict_retail_clean;
} ShiftParityManifestSummary;

#if defined(_WIN32)
#if defined(SHIFT_FORZATECH_RENDER_EXPORTS)
#define SHIFT_PARITY_API __declspec(dllexport)
#elif defined(SHIFT_FORZATECH_RENDER_STATIC)
#define SHIFT_PARITY_API
#else
#define SHIFT_PARITY_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define SHIFT_PARITY_API __attribute__((visibility("default")))
#else
#define SHIFT_PARITY_API
#endif

SHIFT_PARITY_API int32_t shift_render_get_parity_summary(ShiftRenderContext* ctx,
                                                         ShiftParityManifestSummary* out_summary);
SHIFT_PARITY_API int32_t shift_render_dump_frame_manifest(ShiftRenderContext* ctx, const char* output_dir_utf8,
                                                          uint32_t dump_flags, char* err_buf, size_t err_cap);

#ifdef __cplusplus
}
#endif
