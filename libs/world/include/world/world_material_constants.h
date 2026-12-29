#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <tuple>

namespace world {

// Exact shader feature flags carried in WorldMaterialConstants::shader_flags -> WorldMaterialGpu::meta.x.
constexpr uint32_t kWmfSpecIsNormB = 1u << 0;  // spec_map holds Layer B normal map (replaces BC5 textureLod sniff)
constexpr uint32_t kWmfSplatGreen = 1u << 1;   // H_BLND2B: Blend_A/B weight reads Splat.g instead of Splat.r
constexpr uint32_t kWmfFoliage = 1u << 2;    // TREE_* / DIFF_TREEBEND* / H_FOLIAGE* / GRASS (replaces is_green_cutout)
constexpr uint32_t kWmfNm1Only = 1u << 3;    // H_BLND2/3_SPEC_NM1_AO: normal mask = c3.z*(1-Splat.r)*(1-Splat.g)
constexpr uint32_t kWmfWaterCube = 1u << 4;  // LAKE_*: sample bound 6-face CAFF cubemap
constexpr uint32_t kWmfDecalMask = 1u << 5;  // H_VBLND_DECAL*_MASK*
constexpr uint32_t kWmfRefl = 1u << 6;       // authored cubemap reflection (_REFL)
constexpr uint32_t kWmfHasLmParams = 1u << 7;       // TrackLightMapParams authored
constexpr uint32_t kWmfInterior = 1u << 8;          // H_INT_* hub interior
constexpr uint32_t kWmfRoadModulate = 1u << 9;      // H_ROAD*_*MODULATE*: uses c2.xy UV1 tiling & COLOR0.b
constexpr uint32_t kWmfAddScroll = 1u << 10;        // ADD_DIFF_OPAC_RGBA scroll period in c0.xy
constexpr uint32_t kWmfHasC5Spec = 1u << 11;        // per-layer specular scales authored in c5.xyz
constexpr uint32_t kWmfHasRoadC4 = 1u << 12;        // exact H_ROAD / H_VBLND contrast/noise weights in c4.xyzw
constexpr uint32_t kWmfRoadBlend = 1u << 13;        // H_ROAD_*_BLEND_*: alpha = (1-COLOR.b)*(1-smoothstep(100,200,d))
constexpr uint32_t kWmfVblndOvly = 1u << 14;        // H_VBLND*_OVLY_MASK*: Blend_C weight multiplies Blend_C.a
constexpr uint32_t kWmfHasWaterConst = 1u << 15;    // LAKE_* c0..c4 & wave_vs authored from .rmb.bin
constexpr uint32_t kWmfHasNormalStr = 1u << 16;     // c3.z holds authored normal strength
constexpr uint32_t kWmfTreeTrunkBend = 1u << 17;    // DIFF_TREEBEND*: trunk pivot bend only (no leaf flutter)
constexpr uint32_t kWmfTreeLeafFlutter = 1u << 18;  // TREE_*: canopy bend + leaf flutter from vc360_7/8
constexpr uint32_t kWmfVblndOpac =
    1u << 19;  // H_VBLND_*_OPAC*: 1-sat(0.5+(COLOR.r-0.5)*c4.x+(noise.r-0.5)*c4.y) & COLOR.a^2
constexpr uint32_t kWmfBuntingWave =
    1u << 20;  // BUNTING_*: vc360_4/5 local +Y/+Z wave masked by COLOR.gr, backface-culled
constexpr uint32_t kWmfAnimFlagWave =
    1u << 21;  // ANIM_FLAG_*: vc360_3..6 wind-aligned cloth wave masked by uv1.x & COLOR.a
constexpr uint32_t kWmfWaterNormalB =
    1u << 22;  // LAKE_*: slot 2 secondary normal map bound in layer_b (replaces bit-22 alias)
constexpr uint32_t kWmfRoadNoise =
    1u << 23;  // H_ROAD*_*NOISE* / H_VBLND*_OVLY: splat holds road noise (replaces bit-21 alias)
constexpr uint32_t kWmfDecalNoise = 1u << 24;  // H_VBLND_DECAL* / H_VBLND_*_OPAC*: splat holds decal noise/mask
constexpr uint32_t kWmfFm3RoadModulate =
    1u << 25;  // FM3 ROAD_BLND_*/RDEDG: spec_map holds macro road wear (replaces bit-22 alias)
constexpr uint32_t kWmfFm3RoadDiffSpec3 =
    1u << 26;  // FM3 ROAD_BLND_DIFF_SPEC_3: road_base = Road + c1, mix(road_base * c2, road_base, Skids.r)
constexpr uint32_t kWmfFm3TerrBlend =
    1u << 27;  // FM3 TERR_BLND_SPEC_3 / TERR_2_BLND_SPEC_3: Blend_A *= c0.rgb before Splat.rgb mix
constexpr uint32_t kWmfFm3TerrVclr =
    1u << 28;  // FM3 TERR_*_VCLR_*: Blend_A *= COLOR0.rgb, Blend_B = mix(Blend_B, Blend_B * c2.rgb, COLOR0.a)
constexpr uint32_t kWmfFm3Shldr4ClrMask =
    1u << 29;  // FM3 SHLDR_4CLR_BLND_MASK_2: Paint_Mask (s1) * c2 + Diff_Spec (s0), mix(base*c0, base+c4, s2)
constexpr uint32_t kWmfFm3BarrOvrly =
    1u << 30;  // FM3 BARR_*_OVRLY*: albedo = Diffuse (s1) * Skid_Texture (s0 @ v_uv1 * c0.xy)
constexpr uint32_t kWmfTreeNoAnimShadow =
    1u << 31;  // Retired: FH2 TREE_*_NOANIM s13 ShadowMaskSamp is deferred headlights, not CSM sun shadow

// High-word shader feature flags carried in WorldMaterialConstants::shader_flags_hi -> WorldMaterialGpu::meta.z.
constexpr uint32_t kWmfHiFm4HdriLogLuv = 1u << 0;    // FM4 HS_SKY_DIFF_HDRI_1: LogLuv HDRI sky decode
constexpr uint32_t kWmfHiFm4Circuit = 1u << 1;       // FM4 track circuit shading (V2Lightmap + road spec + exp2 fog)
constexpr uint32_t kWmfHiFm4ProjLightmap = 1u << 2;  // FM4 projTrackLightmap (s13 / c212)
constexpr uint32_t kWmfHiFm4DynamicCubeLogLuv = 1u << 3;  // FM4 b0 bDoDynamicCubeLogLuv
constexpr uint32_t kWmfHiSumoVblnd3 = 1u << 4;            // FH2 H_VBLND3_*_SUMO: never apply COLOR0.a^2 darkening
constexpr uint32_t kWmfHiSumoModulate2x = 1u << 5;        // FH2 H_VBLND3_*_MOD*: (2*Modulate - 1)*COLOR0.a + 1
constexpr uint32_t kWmfHiSumoLayerBUv1 = 1u << 6;         // FH2 H_VBLND3_122_*: Blend_B samples TEXCOORD1 * c0.zw
constexpr uint32_t kWmfHiSumoLayerCUv1 = 1u << 7;         // FH2 H_VBLND3_112/122_*: Blend_C samples TEXCOORD1 * c1.xy
constexpr uint32_t kWmfHiSumoModUv1 = 1u << 8;            // FH2 H_VBLND3_122_*_MOD*: Modulate samples TEXCOORD1 * c2.xy
constexpr uint32_t kWmfHiFm3RoadOpac = 1u << 9;     // FM3 RDDET/RDLINE_*_OPAC*: alpha = Diffuse.a (Z-ro + decal bias)
constexpr uint32_t kWmfHiFm3RdlineBlnd = 1u << 10;  // FM3 RDLINE_BLND_DIFF_OPAC_2: mix(c0.rgb, s0.rgb, s1.r) * c1.z
constexpr uint32_t kWmfHiSeaAnim = 1u << 11;        // FH2 SEA_ANIM_NORM_GRAD_REFL_2/3: s2=NoiseMapSampler, world-XZ UVs
constexpr uint32_t kWmfHiSeaAnimFoam = 1u << 12;   // FH2 SEA_ANIM_NORM_GRAD_REFL_3: noise.y whitecap foam + depth alpha
constexpr uint32_t kWmfHiFm3RdedgLow3 = 1u << 13;  // FM3 RDEDG_BLND_DIFF_SPEC_LOW_3: mix(A+c0, B*c2, Blend_Value.r)
constexpr uint32_t kWmfHiFm3ShldrDiffSpec1 = 1u << 14;  // FM3 SHLDR_DIFF_SPEC_1: s0.rgb * c0.z (TC0 * c0.xy)
constexpr uint32_t kWmfHiFm3RdedgBump4 =
    1u << 15;  // FM3 UI_/RDEDG_BLND_DIFF_SPEC_BUMP_4: s0=Road, s1=Skids, s2=Shoulder, s3=BumpBlend
constexpr uint32_t kWmfHiFm3ShldrVclrMix3 =
    1u << 16;  // FM3 SHLDR_BLND_SPEC_VCLR_MIX_3: rotated Blend_A/A1 + COLOR0 + Blend_B*c2 by s2.b/.r
constexpr uint32_t kWmfHiFm3BarrWrapSun =
    1u << 17;  // FM3 UI_BARR_SHAD_DIFF_SPEC_NORM_*NOLM_2: sunColor * (sat(N.L+0.25) + sat(-N.L+0.25))
constexpr uint32_t kWmfHiFm3RoadOvly2 =
    1u << 18;  // FM3 ROAD_DIFF_SPEC_OVLY_* / SHLDR_DIFF_SPEC_OVLY_VENDOR_2: Photoshop Overlay(s0, s1)
constexpr uint32_t kWmfHiFm3RdedgOvly3 =
    1u << 19;  // FM3 RDEDG_OVLY_BLND_DIFF_SPEC_3: mix(Blend_A, Blend_B, s2.a) overlaid with s2.rgb
constexpr uint32_t kWmfHiFm3OceanAnim =
    1u << 20;  // FM3 OCEAN_ANIM_NORM_REFL_5: s0=CubeMap, s1=NormalMapA, pc[0..2], vc360_7/8, V2Lightmap + opaque alpha
constexpr uint32_t kWmfHiFh2TreeTrunkNoShadow =
    1u << 21;  // FH2 DIFF_TREEBEND_1_NOANIM: compact 2-pc/2-vc trunks; s13 is deferred headlights (no CSM shadow)
constexpr uint32_t kWmfHiReflEmissive =
    1u << 22;  // FH1 H_DIFF_SPEC_REFL_EMISSIVE_AO_4*: SpecularMap.g window glow (never on plain REFL_AO_4)
constexpr uint32_t kWmfHiFm4TintC0C1z =
    1u << 23;  // FM4 DIFF_SPEC_TINT_1 / DIFF_SPEC_TINT_VLIT_1: Diffuse(c1.xy) * c0.rgb * c1.z
constexpr uint32_t kWmfHiFm4RoadVclr1 = 1u << 24;  // FM4 ROAD_VCLR_1: Road(world.xz * c1.x) * COLOR0.rgb + c0.rgb
constexpr uint32_t kWmfHiFm4ShldrMul2 = 1u << 25;  // FM4 SHLDR_BLND_SPEC_2: Blend_A(c1.xy) * Blend_B(c0.xy) * c0.z
constexpr uint32_t kWmfHiFm4TerrVclrMul =
    1u << 26;  // FM4 SHLDR_BLND_SPEC_3 / TERR_BLND_SPEC_3 / DUALMIX_4: mix(A*c0, B*c2, sp.g) * COLOR0.rgb * c1.z
constexpr uint32_t kWmfHiFm4ShldrSpec6 =
    1u << 27;  // FM4 SHLDR_BLND_spec_6.fx: base=mix(A,B,sp.g), mix(base*c0, base, Skid_Map) * COLOR0.rgb
constexpr uint32_t kWmfHiFm4ShldrDeposit5 =
    1u << 28;  // FM4 SHLDR_BLND_SPEC_DEPOSIT_5 / SHLDR_DIFF_SPEC_DEPOSIT_UV2_5: sigmoid heightMap deposit blend

// Discrete shader effect family ID carried in WorldMaterialConstants::effect_family_id -> WorldMaterialGpu::meta.w.
enum class WorldEffectFamilyId : uint32_t {
  kGeneric = 0u,
  kFm4Road = 1u,
  kFm4Terrain = 2u,
  kFm4Shoulder = 3u,
  kFm4Barrier = 4u,
  kFm4Sky = 5u,
  kFm4HomespaceHdriSky = 6u,
  kFm4Foliage = 7u,
  kFm4Water = 8u,
  kFm4Decal = 9u,
};

struct WorldMaterialConstants {
  std::array<float, 4> c0{1.0f, 1.0f, 1.0f, 1.0f};
  std::array<float, 4> c1{1.0f, 1.0f, 1.0f, 1.0f};
  std::array<float, 4> c2{1.0f, 1.0f, 0.0f, 0.0f};
  std::array<float, 4> c3{1.0f, 0.0f, 1.0f, 0.0f};
  std::array<float, 4> c4{1.0f, 0.0f, 1.0f, 0.0f};
  std::array<float, 4> c5{1.0f, 1.0f, 1.0f, 0.0f};
  std::array<float, 2> wave_vs{0.05f, 1.0f};  // LAKE_* vc360_3.xy (waveAmp, waveSpeed)
  uint32_t shader_flags = 0u;
  uint32_t shader_flags_hi = 0u;
  uint32_t effect_family_id = 0u;
  uint32_t cubemap_tex_record = 0xFFFFFFFFu;  // kNoTexture; preserved LAKE_* slot 0 record

  auto key() const {
    return std::make_tuple(c0, c1, c2, c3, c4, c5, wave_vs, shader_flags, shader_flags_hi, effect_family_id,
                           cubemap_tex_record);
  }
  bool operator==(const WorldMaterialConstants& o) const { return key() == o.key(); }
};

}  // namespace world
