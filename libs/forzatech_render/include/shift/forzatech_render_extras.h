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
  SHIFT_RENDER_QUALITY_NEXTGEN = 6,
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
  SHIFT_VK_FEAT_DEFER_3D_INIT = 1u << 7,        // Phase-1 fast UI4+FMV create; defer 3D passes to mount/prewarm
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
  uint8_t quality_preset;   // ShiftRenderQualityPreset (0..4 preset base, 5 = custom, 6 = next-gen).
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
  uint8_t velocity_blur;    // 0=Off, 1=SOTA Low (9-tap), 2=SOTA High (13-tap), 3=Retail (5-tap).
  uint8_t vrs;              // 0=Off, 1=On.
  uint8_t tonemapper;       // 0=Hable, 1=AgX, 2=GTFilmic, 3=PbrNeutral.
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
  // ABI v30: Individual FH2 XB1 Next-Gen feature tiers (all 0 = Retail/Off).
  uint8_t weather_quality;     // 0=Off, 1=WetnessOnly, 2=DynamicPuddles, 3=Full (+RainVfx/Beading).
  uint8_t weather_preset;      // 0=Dry, 1=Dynamic, 2=Overcast, 3=Rain, 4=Storm.
  uint8_t atmosphere_quality;  // 0=Retail, 1=RayleighMie, 2=Full (+Airglow/MoonHalo/Rainbow).
  uint8_t cloud_shadows;       // 0=Off, 1=SingleLayer, 2=DualLayer.
  uint8_t pbr_ibl_quality;     // 0=Retail, 1=ShadowClamp+Fresnel+SpecAA, 2=Full (+DualClearcoat).
  uint8_t foliage_quality;     // 0=Retail, 1=BacklitSSS, 2=SSS+4HarmonicWind.
  uint8_t hdr_aa_mode;         // 0=LinearMSAA, 1=TonemapMSAA, 2=TAA, 3=UpscalerNativeAA.
  uint8_t bloom_grading_mode;  // 0=Retail, 1=DualBandHueCap, 2=Full (+WetGrading+CockpitExp).
  uint8_t headlight_shadows;   // 0=Off, 1=PlayerOnly, 2=PlayerAndNearest.
  uint8_t water_quality;       // 0=Retail, 1=Enhanced (4-Octave Normals + Depth + SSR).
  uint8_t nextgen_pad[2];
  float wetness_override;  // <0 = weather-driven, 0..1 = manual wetness override.
} ShiftNativeGraphicsDesc;

typedef struct ShiftCarThumbnailDesc {
  uint32_t struct_size;      // Must equal sizeof(ShiftCarThumbnailDesc).
  uint32_t track_id;         // 302 = UIThumbnail (288x160), 303 = UIThumBig (608x288).
  uint32_t width;            // Output width in pixels.
  uint32_t height;           // Output height in pixels.
  float view_mat_guest[16];  // Optional TU4 row-major guest world-to-camera matrix.
  float fov_deg;             // Vertical FOV in degrees (<= 0 uses retail default for track_id).
  float near_z;              // Near clip plane (<= 0 uses 0.1).
  float far_z;               // Far clip plane (<= near_z uses 20000.0).
  uint8_t has_view_mat;      // Nonzero when view_mat_guest holds a valid camera matrix.
  uint8_t prefer_slod;
  uint8_t exact_chassis_transform;
  uint8_t car_upgrade_flags;  // SHIFT_CAR_UPGRADE_* bitmask.
  int32_t car_id;
  char media_name[64];
  uint8_t has_paint_override;
  uint8_t paint_finish;         // 0=gloss, 1=metallic, 2=matte, 3=pearlescent, 4=chrome.
  uint8_t has_stripe_override;  // 0=auto, 1=unstriped, 2=striped.
  uint8_t reserved;
  float paint_rgb[3];
  float stripe_rgb[3];
  uint64_t stable_id;
} ShiftCarThumbnailDesc;

#ifdef __cplusplus
}
#endif
