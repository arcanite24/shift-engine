// Clean-room C ABI for embedding the Shift Engine native ForzaTech Vulkan 1.3
// 3D renderer inside an external host via a borrowed VkDevice.
#pragma once

#include <stddef.h>
#include <stdint.h>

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

#define SHIFT_FORZATECH_RENDER_ABI_VERSION 2u
#define SHIFT_RENDER_MAX_EXTRA_ROOTS 16u

// Opaque Vulkan handle equivalents (avoids leaking <vulkan/vulkan.h> into the ABI).
typedef void* ShiftVkHandle;
typedef uint64_t ShiftVkObject;
typedef void (*ShiftVkVoidFn)(void);
typedef ShiftVkVoidFn (*ShiftVkGetInstanceProcAddrFn)(ShiftVkHandle instance, const char* name);

typedef struct ShiftRenderContext ShiftRenderContext;

typedef enum ShiftRenderQualityPreset {
  SHIFT_RENDER_QUALITY_LOW = 0,
  SHIFT_RENDER_QUALITY_MEDIUM = 1,
  SHIFT_RENDER_QUALITY_HIGH = 2,
  SHIFT_RENDER_QUALITY_ULTRA = 3,
} ShiftRenderQualityPreset;

typedef enum ShiftRenderRtMode {
  SHIFT_RENDER_RT_OFF = 0,
  SHIFT_RENDER_RT_HYBRID = 1,
  SHIFT_RENDER_RT_PATHTRACE = 2,
} ShiftRenderRtMode;

typedef enum ShiftBorrowedVkFeatureBits {
  SHIFT_VK_FEAT_SAMPLER_ANISOTROPY = 1u << 0,
  SHIFT_VK_FEAT_BC_COMPRESSION = 1u << 1,
  SHIFT_VK_FEAT_DEPTH_CLAMP = 1u << 2,
  SHIFT_VK_FEAT_GPU_DRIVEN = 1u << 3,           // multiDrawIndirect + drawIndirectFirstInstance + nonUniformIndexing
  SHIFT_VK_FEAT_DRAW_INDIRECT_COUNT = 1u << 4,  // Vk1.2 drawIndirectCount
  SHIFT_VK_FEAT_VRS = 1u << 5,                  // VK_KHR_fragment_shading_rate
  SHIFT_VK_FEAT_RAY_QUERY = 1u << 6,            // BDA + AS + RayQuery + descriptorIndexing
} ShiftBorrowedVkFeatureBits;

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
  const char* world_name;  // "colorado", "ColoradoDirt", "uiautoshow", "uiworkshop", "uipaintshop".
  double initial_focus_x;
  double initial_focus_z;
  float stream_radius_m;  // <= 0 uses platform default (500 m desktop, 350 m mobile).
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
  uint8_t reserved;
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
  uint8_t reserved;
  ShiftWheelState wheels[4];
} ShiftCarState;

typedef struct ShiftCheckpointState {
  float center[3];
  float heading_rad;
  float width_m;
  float accent_rgb[3];
  uint8_t is_finish;
  uint8_t reserved[3];
} ShiftCheckpointState;

typedef struct ShiftDrivingLineVertex {
  float position[3];
  float color_rgba[4];
} ShiftDrivingLineVertex;

typedef struct ShiftMinimapBlip {
  double world_x;
  double world_z;
  float world_y;
  float heading_rad;
  uint32_t color_rgba;
  uint8_t kind;  // 0=traffic/AI, 1=race opponent, 2=race leader, 3=POI
  uint8_t reserved[3];
  char label[32];
} ShiftMinimapBlip;

typedef struct ShiftDrivingHudState {
  uint8_t enabled;
  uint8_t metric_units;
  uint8_t in_race;
  uint8_t circuit;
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
  double race_time_s;
  uint8_t skill_active;
  uint8_t has_gps_dest;
  uint8_t reserved[2];
  int32_t skill_points;
  float skill_mult;
  float skill_timer_01;
  char skill_label[48];
  double gps_dest_x;
  double gps_dest_z;
  uint32_t blip_count;
  const ShiftMinimapBlip* blips;
  char prompt_title[64];
  char prompt_action[32];
} ShiftDrivingHudState;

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
  float mirror_vp[16];
  float mirror_eye[3];
  uint32_t car_count;
  const ShiftCarState* cars;
  uint32_t checkpoint_count;
  const ShiftCheckpointState* checkpoints;
  uint32_t driving_line_vertex_count;
  const ShiftDrivingLineVertex* driving_line_vertices;
  const ShiftDrivingHudState* hud;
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
  uint8_t reserved[2];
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

typedef enum ShiftLiveryFormat {
  SHIFT_LIVERY_FMT_RGBA8 = 0,
  SHIFT_LIVERY_FMT_BC1 = 1,
  SHIFT_LIVERY_FMT_BC3 = 3,
} ShiftLiveryFormat;

typedef struct ShiftVinylLayerDesc {
  const char* shape_path;  // Livery.zip member or built-in ("@rect", "@circle", "@stripe", "@star").
  int32_t plane;           // 0=full, 1=top, 2=left, 3=right, 4=front, 5=rear, 6=wing.
  float x;
  float y;
  float scale_x;
  float scale_y;
  float rot_deg;
  float skew;
  uint32_t rgb;
  float alpha;
  uint8_t flip_x;
  uint8_t flip_y;
  uint8_t is_mask;
  uint8_t reserved;
} ShiftVinylLayerDesc;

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
SHIFT_RENDER_API void shift_render_set_car_damage(ShiftRenderContext* ctx, uint64_t stable_id, float body_dirt,
                                                  float tyre_dirt, float overall_damage, uint32_t detached_mask);

SHIFT_RENDER_API int32_t shift_render_record_frame(ShiftRenderContext* ctx, const ShiftFrameDesc* frame,
                                                   const ShiftRenderTargetDesc* target,
                                                   ShiftRenderFrameOutput* out_info, char* err_buf, size_t err_cap);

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
} ShiftRenderDebugStats;

SHIFT_RENDER_API int32_t shift_render_set_quality(ShiftRenderContext* ctx, uint32_t msaa, uint32_t shadow_size,
                                                  uint32_t shadow_cascades, uint8_t rt_mode, uint8_t quality_preset,
                                                  char* err_buf, size_t err_cap);
SHIFT_RENDER_API void shift_render_trim_caches(ShiftRenderContext* ctx);
SHIFT_RENDER_API int32_t shift_render_get_debug_stats(ShiftRenderContext* ctx, ShiftRenderDebugStats* out_stats);

// Native WMV9 / WMA Pro FMV playback onto the borrowed Vulkan target + host stereo PCM pull.
SHIFT_RENDER_API int32_t shift_fmv_open_file(ShiftRenderContext* ctx, const char* path_utf8, const char* language,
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
