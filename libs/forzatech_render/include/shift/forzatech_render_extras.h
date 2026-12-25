// Clean-room C ABI supplementary structs for livery, car damage, and native graphics controls.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ShiftRenderQualityPreset {
  SHIFT_RENDER_QUALITY_LOW = 0,
  SHIFT_RENDER_QUALITY_MEDIUM = 1,
  SHIFT_RENDER_QUALITY_HIGH = 2,
  SHIFT_RENDER_QUALITY_ULTRA = 3,
  SHIFT_RENDER_QUALITY_RETAIL = 4,
  SHIFT_RENDER_QUALITY_CUSTOM = 5,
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

typedef struct ShiftCarDamageDesc {
  float body_dirt;
  float tyre_dirt;
  float overall_damage;
  uint32_t detached_mask;      // bits 0..7: bumperf, bumperr, mirrorl, mirrorr, wing, exhaust, exhaustl, exhaustr
  uint32_t glass_broken_mask;  // bits 0..4: front, rear, left, right, top
  float glass_damage[5];       // 1 - exp(-part_dmg) for [0]=front, [1]=rear, [2]=left, [3]=right, [4]=top
  uint8_t has_voxel_grid;
  uint8_t reserved[3];
  float bbox_min[3];
  float bbox_max[3];
  const float* voxel_grid_8000;  // Optional float[1000][8] (32,000 B) 10x10x10 car-space damage voxels
} ShiftCarDamageDesc;

typedef struct ShiftNativeGraphicsDesc {
  uint32_t struct_size;     // Must equal sizeof(ShiftNativeGraphicsDesc).
  uint8_t quality_preset;   // ShiftRenderQualityPreset (0..4 preset base, 5 = custom).
  uint8_t apply_overrides;  // 0 = preset defaults only; 1 = apply granular fields below.
  uint8_t msaa;             // 1, 2, or 4 (0 = keep current).
  uint8_t shadow_cascades;  // 2 or 3 (0 = keep current).
  uint32_t shadow_size;     // 0 = keep current, 512..4096.
  float anisotropy;         // 1.0 .. 16.0 (<= 0 = keep preset).
  float mip_bias;           // -1.0 .. +0.5.
  uint8_t texture_cap;      // 0=Full, 1=High(2048), 2=Med(1024), 3=Low(512).
  uint8_t ssao;             // 0=Off, 1=Low, 2=Med, 3=High.
  uint8_t contact_shadows;  // 0=Off, 1=On.
  uint8_t ssr;              // 0=Off, 1=Low, 2=High.
  uint8_t volumetric_fog;   // 0=Off, 1=Low, 2=High.
  uint8_t shadow_pcss;      // 0=Off, 1=On.
  uint8_t shadow_distance;  // 0=Default, 1=Far, 2=Ultra.
  uint8_t velocity_blur;    // 0=Off, 1=Low, 2=High.
  uint8_t vrs;              // 0=Off, 1=On.
  uint8_t tonemapper;       // 0=Hable, 1=ACES, 2=AgX, 3=Reinhard.
  uint8_t car_detail;       // 0=Default, 1=Ultra.
  uint8_t hex_tiling;       // 0=Off, 1=On.
  uint8_t model_lod;        // 0=Low, 1=Med, 2=High, 3=Ultra.
  uint8_t draw_distance;    // 0=Low, 1=Med, 2=High, 3=Ultra.
  uint8_t max_lod;          // 0=Off, 1=Force LOD0/Mip0.
  uint8_t rt_mode;          // ShiftRenderRtMode (0=Off, 1=Hybrid, 2=PathTrace).
  uint8_t rt_bounces;       // 1..4.
  uint8_t rt_spp;           // 1..4.
  uint8_t rt_denoise;       // 0=Off, 1=On.
  uint8_t reserved;
} ShiftNativeGraphicsDesc;

#ifdef __cplusplus
}
#endif
