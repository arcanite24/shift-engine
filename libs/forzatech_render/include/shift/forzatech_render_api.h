// Clean-room C ABI for embedding the Shift Engine native ForzaTech Vulkan 1.3
// 3D renderer inside an external host via a borrowed VkDevice.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "shift/forzatech_parity_api.h"
#include "shift/forzatech_render_extras.h"
#include "shift/forzatech_render_hud_types.h"
#include "shift/forzatech_render_stats.h"
#include "shift/forzatech_session_api.h"
#include "shift/forzatech_title_types.h"
#include "shift/forzatech_ui4_stream_api.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(SHIFT_FORZATECH_RENDER_EXPORTS)
#define SHIFT_RENDER_API __declspec(dllexport)
#elif defined(SHIFT_FORZATECH_RENDER_STATIC)
#define SHIFT_RENDER_API
#else
#define SHIFT_RENDER_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define SHIFT_RENDER_API __attribute__((visibility("default")))
#else
#define SHIFT_RENDER_API
#endif

#define SHIFT_FORZATECH_RENDER_ABI_VERSION 30u
#define SHIFT_RENDER_MAX_EXTRA_ROOTS 16u
// Bitmask flags for ShiftCarState::car_upgrade_flags (ABI v25 compatible; uses byte 0 of former reserved_v12[2]).
#define SHIFT_CAR_UPGRADE_ROLL_CAGE (1u << 0)

// Opaque Vulkan handle equivalents (avoids leaking <vulkan/vulkan.h> into the ABI).
typedef void* ShiftVkHandle;
typedef uint64_t ShiftVkObject;
typedef void (*ShiftVkVoidFn)(void);
typedef ShiftVkVoidFn (*ShiftVkGetInstanceProcAddrFn)(ShiftVkHandle instance, const char* name);

typedef struct ShiftRenderContext ShiftRenderContext;

typedef struct ShiftBorrowedVulkanDesc {
  uint32_t abi_version;
  ShiftVkHandle instance;
  ShiftVkHandle physical_device;
  ShiftVkHandle device;
  ShiftVkGetInstanceProcAddrFn get_instance_proc_addr;
  uint32_t graphics_queue_family;
  ShiftVkHandle graphics_queue;
  ShiftVkHandle transfer_queue;  // Optional: NULL reuses graphics_queue.
  void* queue_lock_user;
  void (*lock_queue)(void* user, uint32_t queue_index);
  void (*unlock_queue)(void* user, uint32_t queue_index);
  const char* pipeline_cache_path;  // Optional UTF-8 cache path.
  uint32_t enabled_features;        // Bitmask of ShiftBorrowedVkFeatureBits enabled on borrowed VkDevice.
  uint32_t msaa;                    // 1, 2, or 4.
  uint32_t shadow_size;             // 0, 1024, 2048, or 4096.
  uint32_t shadow_cascades;         // 2 or 3.
  float anisotropy;                 // 1.0 .. 16.0.
  uint8_t rt_mode;                  // ShiftRenderRtMode.
  uint8_t quality_preset;           // ShiftRenderQualityPreset.
  uint8_t reverse_z;                // 1 = reversed-Z (near=1, far=0), 0 = standard.
  uint8_t reserved;
} ShiftBorrowedVulkanDesc;

typedef struct ShiftContentMountDesc {
  const char* game_root;  // Disc folder or ISO path.
  const char* tu_path;    // Optional title update package or directory.
  const char* dlc_dir;    // Optional DLC directory.
  uint32_t mod_root_count;
  const char* mod_roots[SHIFT_RENDER_MAX_EXTRA_ROOTS];
  const char* world_name;  // "colorado", "anthem", "ColoradoDirt", "LagunaSeca", "uiautoshow", etc.
  const char* game_id;     // Optional legacy string: "fh1" (default/auto), "fh2", "fm3", "fm4".
  double initial_focus_x;
  double initial_focus_z;
  float stream_radius_m;    // <= 0 uses platform default (500 m desktop, 350 m mobile).
  uint32_t title_id;        // ShiftTitleId (0 = auto-detect from game_id / VFS content).
  const char* disc2_path;   // Optional Disc 2 STFS/unpacked content directory or ISO path.
  const char* ribbon_name;  // Optional circuit ribbon (e.g. "ribbon_00", "01").
  uint32_t tod_index;       // Discrete Multi-TOD index (FM4 Races.TimeOfDayIndex; 0 = default).
} ShiftContentMountDesc;

typedef struct ShiftWheelState {
  float local_centre[3];
  float steer_rad;
  float spin_rad;
  float omega_rad_s;
  float radius;
  float slip_ratio;
  float slip_angle;
  uint8_t surface_index;
  uint8_t contact;
  uint8_t right_side;
  uint8_t has_contact_pos;
  float contact_pos[3];     // Exact Havok world tire-road contact point (when has_contact_pos != 0)
  float contact_normal[3];  // Optional world contact normal (zero -> raycast/car-up fallback)
} ShiftWheelState;

typedef struct ShiftCarState {
  uint64_t stable_id;
  int32_t car_id;
  char media_name[64];
  double position[3];
  float orientation_quat[4];  // (x, y, z, w)
  float velocity[3];
  float paint_rgb[3];
  uint8_t paint_finish;  // 0=gloss, 1=metallic, 2=matte, 3=pearlescent, 4=chrome
  uint8_t is_player;
  uint8_t is_cockpit_view;
  uint8_t prefer_slod;
  float steer_wheel_rad;
  float brake_glow_front;
  float brake_glow_rear;
  float active_aero_deploy;
  float fade_alpha;
  float dynamic_lights_amount[4];
  float dynamic_lights_2[4];
  float dynamic_lights_3[4];
  uint8_t has_lamp_vectors;
  uint8_t has_wheel_suspension;
  uint8_t has_paint_override;
  uint8_t backfire_pulse;
  float rpm_norm;
  float throttle;
  float speed_mps;
  int8_t gear;
  uint8_t handbrake;
  uint8_t shifting;
  uint8_t exact_chassis_transform;  // 1 = position is exact .carbin chassis origin (skip static lift/pitch)
  uint8_t driver_hands_mode;        // 0 = Race (red gloves / Driver02), 1 = Free Roam (bare / Driver01), 2 = Rally
  uint8_t has_stripe_override;      // 0 = auto, 1 = unstriped, 2 = striped (stripe_rgb valid)
  uint8_t car_upgrade_flags;        // SHIFT_CAR_UPGRADE_* bitmask (0 = stock/unset; ABI v25 compatible)
  uint8_t reserved_v12;             // Optional OEM Combo_Colors.Sequence (0 = unset, 1..255; ABI v30 compatible)
  float stripe_rgb[3];
  ShiftWheelState wheels[4];
  uint32_t bone_offset;  // Autovista *_SLOD first bone index into ShiftFrameDesc::anim_bones (ABI v26+).
  uint16_t bone_count;   // Number of articulated bones for this car (0 = none).
  uint16_t pad_v26;
} ShiftCarState;

// Checkpoint, driving-line, animated-object, and HUD structs live in forzatech_render_hud_types.h.

typedef struct ShiftFrameDesc {
  uint64_t frame_seq;
  double view_proj_d[16];  // Column-major Vulkan clip-from-world matrix.
  double eye_d[3];
  float near_plane;
  float far_plane;
  float proj00;
  float proj11;
  float jitter_uv_x;
  float jitter_uv_y;
  float time_of_day_sec;  // Seconds since midnight [0..86400).
  float real_time_sec;
  float dt_sec;
  uint8_t is_paused;
  uint8_t is_showroom;
  uint8_t rearview_mirror_enabled;
  uint8_t want_motion_vectors;
  uint32_t track_id;
  uint32_t game_mode;
  uint32_t camera_mode;
  uint8_t is_rewinding;
  uint8_t race_started;
  uint8_t post_fx_flags;       // Bitmask of ShiftPostFxFlags.
  uint8_t hud_only_diff_mode;  // Nonzero to render HUD onto cleared transmittance target.
  float race_time_s;
  float mirror_vp[16];
  float mirror_eye[3];
  uint32_t car_count;
  const ShiftCarState* cars;
  uint32_t checkpoint_count;
  const ShiftCheckpointState* checkpoints;
  uint32_t driving_line_vertex_count;
  const ShiftDrivingLineVertex* driving_line_vertices;
  uint32_t animated_object_count;
  const ShiftAnimatedObjectState* animated_objects;
  const ShiftDrivingHudState* hud;
  float tunnel_blend;         // [0..1] live guest COpenWorldReverb / CAudioDynamics tunnel blend
  float screen_fade_rgba[4];  // Live guest screen fade overlay RGBA (render_thread + 5840)
  uint32_t smashable_body_count;
  const ShiftSmashableBodyState* smashable_bodies;
  uint8_t guest_smashables_authoritative;
  uint8_t wristband_tier;  // 0=default/unset, 1..7 = Yellow/Green/Blue/Pink/Orange/Purple/Gold
  uint8_t reserved_v9[2];
  uint32_t hidden_world_object_count;
  const ShiftHiddenWorldObject* hidden_world_objects;
  uint32_t frame_flags;  // SHIFT_FRAME_FLAG_* bitmask (ABI v13+)
  uint32_t crowd_spectator_count;
  const ShiftCrowdSpectatorState* crowd_spectators;
  uint64_t crowd_layout_hash;
  uint32_t skid_quad_count;
  const ShiftSkidQuadState* skid_quads;
  uint64_t skid_layout_hash;
  uint32_t particle_emitter_count;
  const ShiftParticleEmitterState* particle_emitters;
  uint32_t particle_count;
  const ShiftParticleState* particles;
  uint64_t particle_layout_hash;
  uint32_t hidden_world_oid_count;
  const uint32_t* hidden_world_oids;
  uint64_t hidden_world_oids_hash;
  const ShiftAuthLightingState* auth_lighting;
  uint32_t anim_bone_count;
  const ShiftAnimBone32* anim_bones;
  uint8_t gameplay_phase;       // ShiftGameplayPhase (ABI v24+).
  uint8_t tod_preset_b_active;  // Nonzero when guest ToD preset B is active (FH2 TimeOfDayA/B).
  uint8_t reserved_v24[2];
  float tod_preset_blend;  // [0..1] blend from TimeOfDayA (0) to TimeOfDayB (1).
  const ShiftCircuitHudExt* circuit_hud_ext;
  const ShiftHorizonHudExt* horizon_hud_ext;
  uint32_t tod_index;  // Live guest discrete Multi-TOD index (FM4 CTrackPresentation+5200; ABI v26+).
  uint32_t pad_v26_frame;
  uint32_t world_marker_count;  // Live guest 3D world event/festival pins (ABI v27+; Sumo_Marker SDF).
  uint32_t pad_v27_markers;
  const ShiftWorldMarkerState* world_markers;
} ShiftFrameDesc;

typedef struct ShiftRenderTargetDesc {
  ShiftVkHandle cmd;  // Recording VkCommandBuffer outside any render pass.
  ShiftVkObject color_image;
  ShiftVkObject color_view;
  uint32_t color_format;        // VkFormat (e.g. VK_FORMAT_A2B10G10R10_UNORM_PACK32).
  uint32_t color_final_layout;  // VkImageLayout on return.
  uint32_t width;
  uint32_t height;
} ShiftRenderTargetDesc;

typedef struct ShiftRenderFrameOutput {
  ShiftVkObject depth_image;
  ShiftVkObject depth_view;
  uint32_t depth_width;
  uint32_t depth_height;
  ShiftVkObject motion_image;
  ShiftVkObject motion_view;
  uint32_t motion_width;
  uint32_t motion_height;
  float adapted_luminance;
  uint32_t loaded_world_chunks;
  uint32_t loaded_car_assets;
  uint8_t world_streaming_active;
  uint8_t output_is_pre_gamma_sqrt;
  uint8_t firework_detonations;
  uint8_t reserved;
  float gpu_frame_ms;
  uint32_t gpu_pass_count;
  ShiftGpuPassTiming gpu_passes[SHIFT_RENDER_MAX_GPU_PASSES];
  ShiftNativeCpuBreakdown cpu_ms;
} ShiftRenderFrameOutput;

SHIFT_RENDER_API int32_t shift_render_create(const ShiftBorrowedVulkanDesc* vk_desc, ShiftRenderContext** out_ctx,
                                             char* err_buf, size_t err_cap);
SHIFT_RENDER_API void shift_render_destroy(ShiftRenderContext* ctx);
SHIFT_RENDER_API int32_t shift_render_mount_content(ShiftRenderContext* ctx, const ShiftContentMountDesc* mount,
                                                    char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_set_world(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                double focus_z, char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_prewarm(ShiftRenderContext* ctx, uint32_t width, uint32_t height,
                                              uint32_t color_format, char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_prewarm_ex(ShiftRenderContext* ctx, uint32_t width, uint32_t height,
                                                 uint32_t color_format, uint8_t want_motion_vectors, char* err_buf,
                                                 size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_has_car_asset(ShiftRenderContext* ctx, uint64_t stable_id);
SHIFT_RENDER_API int32_t shift_render_prewarm_car(ShiftRenderContext* ctx, int32_t car_id, const char* media_name,
                                                  uint64_t stable_id);
SHIFT_RENDER_API int32_t shift_render_prime_spawn(ShiftRenderContext* ctx, const char* world_name, double focus_x,
                                                  double focus_z, int32_t player_car_id, const char* player_media_name,
                                                  uint64_t player_stable_id, uint8_t* out_ready, char* err_buf,
                                                  size_t err_cap);
SHIFT_RENDER_API void shift_render_reset_auto_exposure(ShiftRenderContext* ctx);
SHIFT_RENDER_API int32_t shift_render_get_title_caps(uint32_t title_id, ShiftTitleCapabilities* out_caps);

SHIFT_RENDER_API int32_t shift_render_set_car_livery_rgba(ShiftRenderContext* ctx, uint64_t stable_id,
                                                          const uint8_t* rgba, uint32_t width, uint32_t height,
                                                          char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_set_car_livery_blocks(ShiftRenderContext* ctx, uint64_t stable_id,
                                                            const uint8_t* data, size_t data_bytes, uint32_t width,
                                                            uint32_t height, uint32_t format, char* err_buf,
                                                            size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_compose_car_livery(ShiftRenderContext* ctx, uint64_t stable_id,
                                                         const char* car_media_name, const ShiftVinylLayerDesc* layers,
                                                         uint32_t layer_count, uint32_t size, char* err_buf,
                                                         size_t err_cap);
SHIFT_RENDER_API void shift_render_clear_car_livery(ShiftRenderContext* ctx, uint64_t stable_id);
SHIFT_RENDER_API int32_t shift_render_set_car_digital_gauge_rgba(ShiftRenderContext* ctx, uint64_t stable_id,
                                                                 const uint8_t* rgba, uint32_t width, uint32_t height,
                                                                 char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_set_car_digital_gauge_blocks(ShiftRenderContext* ctx, uint64_t stable_id,
                                                                   const uint8_t* data, size_t data_bytes,
                                                                   uint32_t width, uint32_t height, uint32_t format,
                                                                   char* err_buf, size_t err_cap);
SHIFT_RENDER_API void shift_render_clear_car_digital_gauge(ShiftRenderContext* ctx, uint64_t stable_id);

SHIFT_RENDER_API void shift_render_set_car_damage(ShiftRenderContext* ctx, uint64_t stable_id, float body_dirt,
                                                  float tyre_dirt, float overall_damage, uint32_t detached_mask);
SHIFT_RENDER_API void shift_render_set_car_damage_ex(ShiftRenderContext* ctx, uint64_t stable_id,
                                                     const ShiftCarDamageDesc* desc);
SHIFT_RENDER_API void shift_render_trigger_collision_vfx(ShiftRenderContext* ctx, const double pos[3],
                                                         const float normal[3], const float vel[3], float rel_speed_mps,
                                                         uint8_t should_spark, uint8_t glass_shatter);
SHIFT_RENDER_API void shift_render_trigger_collision_vfx_ex(ShiftRenderContext* ctx, const double pos[3],
                                                            const float normal[3], const float vel[3],
                                                            float rel_speed_mps, int32_t surface_index,
                                                            uint8_t is_scrape, uint8_t glass_shatter);
SHIFT_RENDER_API void shift_render_trigger_world_vfx(ShiftRenderContext* ctx, uint32_t kind, const double pos[3],
                                                     const float dir[3], float intensity);
SHIFT_RENDER_API int32_t shift_render_record_frame(ShiftRenderContext* ctx, const ShiftFrameDesc* frame,
                                                   const ShiftRenderTargetDesc* target,
                                                   ShiftRenderFrameOutput* out_info, char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_record_hud_overlay(ShiftRenderContext* ctx, const ShiftFrameDesc* frame,
                                                         const ShiftRenderTargetDesc* target, char* err_buf,
                                                         size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_submit_ui4_stream(ShiftRenderContext* ctx,
                                                        const ShiftUi4FixedFuncCommandStream* stream, char* err_buf,
                                                        size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_car_thumbnail_rgba(ShiftRenderContext* ctx, const ShiftCarThumbnailDesc* desc,
                                                         uint8_t* out_rgba, size_t out_rgba_bytes, char* err_buf,
                                                         size_t err_cap);

SHIFT_RENDER_API int32_t shift_render_set_quality(ShiftRenderContext* ctx, uint32_t msaa, uint32_t shadow_size,
                                                  uint32_t shadow_cascades, uint8_t rt_mode, uint8_t quality_preset,
                                                  char* err_buf, size_t err_cap);
SHIFT_RENDER_API int32_t shift_render_set_graphics(ShiftRenderContext* ctx, const ShiftNativeGraphicsDesc* desc,
                                                   char* err_buf, size_t err_cap);
SHIFT_RENDER_API void shift_render_trim_caches(ShiftRenderContext* ctx);
SHIFT_RENDER_API int32_t shift_render_get_debug_stats(ShiftRenderContext* ctx, ShiftRenderDebugStats* out_stats);

// Native WMV9 / WMA Pro FMV playback onto the borrowed Vulkan target + host stereo PCM pull.
SHIFT_RENDER_API int32_t shift_fmv_open_file(ShiftRenderContext* ctx, const char* path_utf8, const char* language,
                                             uint32_t target_w, uint32_t target_h, uint8_t loop, char* err_buf,
                                             size_t err_cap);
SHIFT_RENDER_API int32_t shift_fmv_open_vfs(ShiftRenderContext* ctx, const char* vpath_utf8, const char* language,
                                            uint32_t target_w, uint32_t target_h, uint8_t loop, char* err_buf,
                                            size_t err_cap);
SHIFT_RENDER_API void shift_fmv_close(ShiftRenderContext* ctx);
SHIFT_RENDER_API int32_t shift_fmv_update(ShiftRenderContext* ctx, double dt_sec, uint8_t audio_synced,
                                          uint8_t* out_finished);
SHIFT_RENDER_API int32_t shift_fmv_read_audio_stereo(ShiftRenderContext* ctx, float* out_interleaved_lr,
                                                     int32_t frames);
SHIFT_RENDER_API int32_t shift_fmv_record_frame(ShiftRenderContext* ctx, const ShiftRenderTargetDesc* target,
                                                char* err_buf, size_t err_cap);

#ifdef __cplusplus
}
#endif
