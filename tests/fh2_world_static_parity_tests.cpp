// Wave 1 Gate L1A: Xbox 360 FH2 Anthem & UI Showroom 100% static world,
// material, .bundle/BIX/CAFF texture, and vegetation/billboard parity gate
// with mandatory negative controls.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "fh1data/rmb.h"
#include "fh1data/world_texture.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"
#include "world/fh2_material_resolve.h"
#include "world/world.h"
#include "world/world_backend.h"
#include "world_static_parity_audit.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

class StubWorldBackend final : public world::IWorldBackend {
 public:
  std::unordered_map<std::string, bool> valid_hints;
  world::WorldManifest manifest_{};
  world::MeshCollisionWorld col_{};
  world::WorldBounds bounds_{};
  world::CircuitTrackLighting lighting_{};

  world::WorldKind kind() const override { return world::WorldKind::kOpenWorld; }
  const world::WorldManifest& manifest() const override { return manifest_; }
  bool loaded() const override { return true; }
  const world::ICollisionWorld& collision() const override { return col_; }
  const world::WorldBounds& bounds() const override { return bounds_; }
  const world::CircuitTrackLighting& lighting() const override { return lighting_; }
  std::span<const world::WorldTriangle> scenery_triangles() const override { return {}; }
  std::string summary() const override { return "StubWorldBackend"; }

  bool read_world_texture(uint32_t /*tex_record_id*/, std::string_view member_hint, ft360::WorldTexture& out,
                          std::string* /*error*/) const override {
    auto it = valid_hints.find(std::string(member_hint));
    if (it == valid_hints.end() || !it->second) return false;
    out = {};
    out.width = 4u;
    out.height = 4u;
    out.levels = 1u;
    out.blocks.levels.push_back({4u, 4u, std::vector<uint8_t>(64u, 0xFFu)});
    return true;
  }
};

world::WorldVisualBatch make_minimal_batch(const char* eff, const char* albedo_hint, uint32_t flags) {
  world::WorldVisualBatch b{};
  b.effect_name = eff;
  b.tex_member_hint = albedo_hint;
  b.tex_record_id = 0x100u;
  b.material_flags = flags;
  b.rmb_member = 42;
  b.vertices.resize(3u);
  b.indices = {0u, 1u, 2u};
  return b;
}

void test_fh2_material_family_contracts_and_negative_controls() {
  // 1. Verify FH2 effect families resolve expected blend/sampler/flag contracts.
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const std::vector<std::array<float, 4>> pc = {
      {2.0f, 2.0f, 4.0f, 4.0f}, {3.0f, 3.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 0.0f, 0.0f},
      {1.0f, 0.0f, 1.0f, 0.5f}, {1.0f, 0.5f, 0.2f, 0.0f}, {0.5f, 0.4f, 0.3f, 0.0f},
  };
  world::TrackMaterialSettings ts{};

  const auto vblnd3 = world::resolve_effect_material("H_VBLND3_222_SPEC_NORM_LM", slots, slots, pc, ts);
  check(vblnd3.material.layers == world::Layers::kVertexBlend && vblnd3.material.layer_b == 11u &&
            vblnd3.material.light_map == 17u,
        "L1A: H_VBLND3_222 resolves vertex blend + layer_b + lightmap");

  const auto foliage = world::resolve_effect_material("H_FOLIAGE_DIFF_NORM", slots, slots, pc, ts);
  check((foliage.material.mat_consts.shader_flags & world::kWmfFoliage) != 0u, "L1A: H_FOLIAGE sets kWmfFoliage flag");

  const auto water = world::resolve_effect_material("LAKE_SPEC_NORM_2", slots, slots, pc, ts);
  check(water.material.is_water != 0u && water.material.normal_map == 11u && water.material.layer_b == 12u &&
            water.material.mat_consts.cubemap_tex_record == 10u,
        "L1A: LAKE_* coastal water binds cubemap + dual normals");

  // 2. Positive control: valid batches pass with 0 placeholder_white & 0 layer_fallback.
  StubWorldBackend stub;
  stub.valid_hints["__bundle:10"] = true;
  stub.valid_hints["__bundle:11"] = true;
  stub.valid_hints["_0x00001234.bix"] = true;

  std::vector<world::WorldVisualBatch> batches;
  auto b0 = make_minimal_batch("H_VBLND3_222_SPEC_NORM_LM", "__bundle:10", world::kMatTextured);
  b0.layer_b_tex_id = 11u;
  b0.layer_b_tex_hint = "__bundle:11";
  b0.normal_map_tex_id = 0x1234u;
  b0.normal_map_tex_hint = "_0x00001234.bix";
  batches.push_back(b0);

  shift::parity_audit::TextureDecodeCache ok_cache;
  shift::parity_audit::WorldStaticAuditReport ok_rep{};
  shift::parity_audit::audit_world_visual_batches(stub, batches, "synth_fh2", ok_cache, ok_rep);
  check(ok_rep.ok() && ok_rep.total_batches == 1u, "L1A positive control passes with 0 fallbacks");

  // 3. Mandatory Negative Control 1: missing .bundle albedo MUST fail loudly and name the exact mesh/effect.
  {
    auto bad = batches;
    bad[0].tex_member_hint = "__bundle:999999";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc1_fh2", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.placeholder_white_draws == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("H_VBLND3_222_SPEC_NORM_LM") != std::string::npos &&
              nc_rep.failures[0].find("__bundle:999999") != std::string::npos,
          "L1A NC1: missing .bundle albedo fails loudly and names exact effect + hint");
  }

  // 4. Mandatory Negative Control 2: broken secondary layer_b slot MUST fail loudly and name slot=layer_b.
  {
    auto bad = batches;
    bad[0].layer_b_tex_hint = "__bundle:888888";
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad, "nc2_fh2", nc_cache, nc_rep);
    check(!nc_rep.ok() && nc_rep.layer_fallback_draws == 1u && !nc_rep.failures.empty() &&
              nc_rep.failures[0].find("slot=layer_b") != std::string::npos &&
              nc_rep.failures[0].find("__bundle:888888") != std::string::npos,
          "L1A NC2: missing secondary layer_b fails loudly and names slot + hint");
  }
}

void test_fh2_ctab_negative_controls() {
  StubWorldBackend stub;
  stub.valid_hints["__bundle:10"] = true;
  stub.valid_hints["__bundle:11"] = true;
  stub.valid_hints["__bundle:12"] = true;

  // NC-S1: drop secondary CTAB sampler (e.g. H_ROAD_DECAL mask) -> MUST fail loudly naming mesh + effect + slot!
  {
    shift::parity_audit::FxobjContractMap contracts;
    shift::parity_audit::FxobjContract c{};
    c.effect_key = "H_ROAD_DECAL_DIFF_SPEC_NORM_3_LM";
    c.parsed = true;
    c.ps_material_samplers = {
        {0, "DiffuseSampler"}, {1, "NormalMapSampler"}, {2, "CrosswalkMaskSampler"}, {7, "Light_MapSampler"}};
    contracts[c.effect_key] = c;

    auto b = make_minimal_batch("H_ROAD_DECAL_DIFF_SPEC_NORM_3_LM", "__bundle:10", world::kMatRoad);
    b.rmb_member = 777;
    b.normal_map_tex_id = 11u;
    b.normal_map_tex_hint = "__bundle:11";
    b.light_map_tex_id = 12u;
    b.light_map_tex_hint = "__bundle:12";
    // Deliberately drop s2 CrosswalkMaskSampler (splat unbound!).
    const std::array<world::WorldVisualBatch, 1> arr{b};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "nc_s1_anthem_road_decal", cache, rep, &contracts, true);
    check(!rep.ok() && rep.missing_ctab_samplers == 1u && !rep.failures.empty() &&
              rep.failures[0].find("nc_s1_anthem_road_decal") != std::string::npos &&
              rep.failures[0].find("CrosswalkMaskSampler") != std::string::npos &&
              rep.failures[0].find("s2") != std::string::npos,
          "NC-S1: dropped secondary CTAB sampler fails loudly naming mesh + effect + slot");
  }

  // NC-S2: unmapped .fxobj effect -> MUST fail loudly naming exact effect!
  {
    auto b = make_minimal_batch("UNMAPPED_SYNTHETIC_FXOBJ_99", "__bundle:10", world::kMatTextured);
    b.rmb_member = 888;
    const std::array<world::WorldVisualBatch, 1> arr{b};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "nc_s2_unmapped", cache, rep, nullptr, true);
    check(!rep.ok() && rep.unmapped_fxobj_effects == 1u && !rep.failures.empty() &&
              rep.failures[0].find("UNMAPPED_SYNTHETIC_FXOBJ_99") != std::string::npos,
          "NC-S2: unmapped .fxobj effect fails loudly naming exact effect");
  }

  // NC-S1b: water/sky/CLR_0 are NO LONGER blanket-exempt when albedo fails decode without a 0-sampler CTAB!
  {
    auto b = make_minimal_batch("LAKE_SPEC_NORM_2", "__bundle:999999", world::kMatWater);
    const std::array<world::WorldVisualBatch, 1> arr{b};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "nc_no_water_exempt", cache, rep, nullptr, true);
    check(!rep.ok() && rep.placeholder_white_draws == 1u,
          "L1A NC-v2: water batch is no longer blanket-exempt when albedo fails decode");
  }
}

void test_fh2_r1_sumo_road_and_decal_contracts() {
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const std::array<uint32_t, 8> shared_c_slots = {10u, 11u, 12u, 13u, 14u, 10u, 16u, 17u};
  const std::vector<std::array<float, 4>> pc6 = {
      {2.0f, 2.0f, 4.0f, 4.0f}, {3.0f, 3.0f, 0.5f, 0.5f}, {1.5f, 1.5f, 0.0f, 0.0f},
      {1.0f, 0.0f, 0.8f, 0.5f}, {2.0f, 0.5f, 2.0f, 0.5f}, {0.6f, 0.4f, 0.2f, 0.0f},
  };
  const std::vector<std::array<float, 4>> pc4(pc6.begin(), pc6.begin() + 4);
  world::TrackMaterialSettings ts{};

  // 1. H_VBLND3_112_MODULATE_NOISE_AO_LM_SUMO: s0=A, s1=B, s2=Noise, s4=AO, s5=C (kept even if == s0), s6=Mod, s7=LM.
  {
    auto res =
        world::resolve_effect_material("H_VBLND3_112_MODULATE_NOISE_AO_LM", shared_c_slots, shared_c_slots, pc6, ts);
    world::refine_fh2_sumo_material("H_VBLND3_112_MODULATE_NOISE_AO_LM", "road", shared_c_slots, shared_c_slots, pc6,
                                    ts, res.material);
    const auto& mm = res.material;
    check(mm.albedo == 10u && mm.layer_b == 11u && mm.splat == 12u && mm.ao_map == 14u && mm.layer_c == 10u &&
              mm.spec_map == 16u && mm.light_map == 17u,
          "FH2-R1: H_VBLND3_112_MODULATE_NOISE binds s0..s7 incl. shared Blend_C, Noise, AO@s4, Modulate@s6");
    check((mm.is_road & (world::kRoadSurface | world::kRoadNoise | world::kRoadModulate)) ==
              (world::kRoadSurface | world::kRoadNoise | world::kRoadModulate),
          "FH2-R1: H_VBLND3_112_MODULATE_NOISE sets kRoadSurface|kRoadNoise|kRoadModulate");
    check((mm.mat_consts.shader_flags &
           (world::kWmfRoadNoise | world::kWmfRoadModulate | world::kWmfHasRoadC4 | world::kWmfHasC5Spec)) ==
                  (world::kWmfRoadNoise | world::kWmfRoadModulate | world::kWmfHasRoadC4 | world::kWmfHasC5Spec) &&
              (mm.mat_consts.shader_flags & world::kWmfSpecIsNormB) == 0u,
          "FH2-R1: H_VBLND3_112_MODULATE_NOISE low shader flags exact");
    check((mm.mat_consts.shader_flags_hi &
           (world::kWmfHiSumoVblnd3 | world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerCUv1)) ==
                  (world::kWmfHiSumoVblnd3 | world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerCUv1) &&
              (mm.mat_consts.shader_flags_hi & (world::kWmfHiSumoLayerBUv1 | world::kWmfHiSumoModUv1)) == 0u,
          "FH2-R1: H_VBLND3_112_MODULATE_NOISE UV routing (B=uv0, C=uv1, Mod=uv0)");
  }

  // 2. H_VBLND3_122_NORM1FADE_MODULATE_AO_LM_SUMO: B=uv1, C=uv1, Mod=uv1, s3=Normal (kWmfNm1Only), no kWmfSpecIsNormB.
  {
    auto res = world::resolve_effect_material("H_VBLND3_122_NORM1FADE_MODULATE_AO_LM", slots, slots, pc4, ts);
    world::refine_fh2_sumo_material("H_VBLND3_122_NORM1FADE_MODULATE_AO_LM", "road", slots, slots, pc4, ts,
                                    res.material);
    const auto& mm = res.material;
    check(mm.normal_map == 13u && mm.ao_map == 14u && mm.layer_c == 15u && mm.spec_map == 16u && mm.light_map == 17u,
          "FH2-R1: H_VBLND3_122_NORM1FADE_MODULATE binds Normal@s3, AO@s4, C@s5, Mod@s6, LM@s7");
    check((mm.mat_consts.shader_flags & world::kWmfNm1Only) != 0u &&
              (mm.mat_consts.shader_flags & (world::kWmfSpecIsNormB | world::kWmfHasRoadC4)) == 0u,
          "FH2-R1: H_VBLND3_122_NORM1FADE_MODULATE sets kWmfNm1Only and clears kWmfSpecIsNormB/kWmfHasRoadC4");
    const uint32_t want_hi = world::kWmfHiSumoVblnd3 | world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerBUv1 |
                             world::kWmfHiSumoLayerCUv1 | world::kWmfHiSumoModUv1;
    check((mm.mat_consts.shader_flags_hi & want_hi) == want_hi,
          "FH2-R1: H_VBLND3_122_NORM1FADE_MODULATE sets B/C/Mod UV1 + 2x modulate flags");
  }

  // 3. H_VBLND3_112_NORM_MOD_1_2_R_AO_LM_SUMO: s3=Normal without Nm1Only, C=uv1, Mod=uv0.
  {
    auto res = world::resolve_effect_material("H_VBLND3_112_NORM_MOD_1_2_R_AO_LM", slots, slots, pc4, ts);
    world::refine_fh2_sumo_material("H_VBLND3_112_NORM_MOD_1_2_R_AO_LM", "road", slots, slots, pc4, ts, res.material);
    const auto& mm = res.material;
    check(mm.normal_map == 13u && mm.ao_map == 14u && mm.spec_map == 16u &&
              (mm.mat_consts.shader_flags & (world::kWmfNm1Only | world::kWmfSpecIsNormB)) == 0u &&
              (mm.mat_consts.shader_flags_hi & (world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerCUv1)) ==
                  (world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerCUv1) &&
              (mm.mat_consts.shader_flags_hi & world::kWmfHiSumoModUv1) == 0u,
          "FH2-R1: H_VBLND3_112_NORM_MOD_1_2_R binds Normal@s3, AO@s4, Mod@s6 on uv0 without Nm1Only");
  }

  // 4. Non-modulate H_VBLND3_111_AO_LM_SUMO: AO@s6, shared C@s5 preserved, no modulate/UV1 flags.
  {
    auto res = world::resolve_effect_material("H_VBLND3_111_AO_LM", shared_c_slots, shared_c_slots, pc4, ts);
    world::refine_fh2_sumo_material("H_VBLND3_111_AO_LM", "terrain", shared_c_slots, shared_c_slots, pc4, ts,
                                    res.material);
    const auto& mm = res.material;
    check(mm.layer_c == 10u && mm.ao_map == 16u && mm.spec_map == world::kNoTexture &&
              (mm.mat_consts.shader_flags_hi & world::kWmfHiSumoVblnd3) != 0u &&
              (mm.mat_consts.shader_flags_hi &
               (world::kWmfHiSumoModulate2x | world::kWmfHiSumoLayerBUv1 | world::kWmfHiSumoLayerCUv1)) == 0u,
          "FH2-R1: non-modulate H_VBLND3_111_AO_LM binds shared C@s5 and AO@s6 with uv0");
  }
}

void test_fh2_r1_decal_and_negative_controls() {
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const std::vector<std::array<float, 4>> pc6 = {
      {2.0f, 2.0f, 4.0f, 4.0f}, {3.0f, 3.0f, 0.5f, 0.5f}, {1.5f, 1.5f, 0.0f, 0.0f},
      {1.0f, 0.0f, 0.8f, 0.5f}, {2.0f, 0.5f, 2.0f, 0.5f}, {0.6f, 0.4f, 0.2f, 0.0f},
  };
  world::TrackMaterialSettings ts{};

  // 5. H_VBLND_DECAL_MASK_BIAS_LM & NC-FH2-R1 negative control (dropping Noise/Modulate/Blend_C MUST fail loudly).
  {
    const auto decal = world::resolve_effect_material("H_VBLND_DECAL_MASK_BIAS_LM", slots, slots, pc6, ts);
    check(decal.material.blend == world::Blend::kAlpha && decal.material.layers == world::Layers::kVertexFade &&
              decal.material.splat == 12u && decal.material.light_map == 17u &&
              (decal.material.mat_consts.shader_flags & (world::kWmfDecalMask | world::kWmfDecalNoise)) ==
                  (world::kWmfDecalMask | world::kWmfDecalNoise),
          "FH2-R1: H_VBLND_DECAL_MASK_BIAS_LM binds alpha VertexFade + Noise@s2 + LM@s7");

    StubWorldBackend stub;
    for (int id = 10; id <= 17; ++id) stub.valid_hints["__bundle:" + std::to_string(id)] = true;
    shift::parity_audit::FxobjContractMap contracts;
    shift::parity_audit::FxobjContract c{};
    c.effect_key = "H_VBLND3_112_MODULATE_NOISE_AO_LM_SUMO";
    c.parsed = true;
    c.ps_material_samplers = {{0, "Blend_ASampler"}, {1, "Blend_BSampler"},   {2, "Noise_Sampler"},   {4, "AO_Sampler"},
                              {5, "Blend_CSampler"}, {6, "Modulate_Sampler"}, {7, "Light_MapSampler"}};
    contracts[c.effect_key] = c;

    auto ok_b = make_minimal_batch("H_VBLND3_112_MODULATE_NOISE_AO_LM_SUMO", "__bundle:10", world::kMatRoad);
    ok_b.layer_b_tex_id = 11u;
    ok_b.layer_b_tex_hint = "__bundle:11";
    ok_b.splat_tex_id = 12u;
    ok_b.splat_tex_hint = "__bundle:12";
    ok_b.ao_map_tex_id = 14u;
    ok_b.ao_map_tex_hint = "__bundle:14";
    ok_b.layer_c_tex_id = 15u;
    ok_b.layer_c_tex_hint = "__bundle:15";
    ok_b.spec_map_tex_id = 16u;
    ok_b.spec_map_tex_hint = "__bundle:16";
    ok_b.light_map_tex_id = 17u;
    ok_b.light_map_tex_hint = "__bundle:17";
    auto decal_b = make_minimal_batch("H_VBLND_DECAL_MASK_BIAS_LM", "__bundle:10", world::kMatDecal);
    const std::array<world::WorldVisualBatch, 2> ok_arr{ok_b, decal_b};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport ok_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, ok_arr, "fh2_r1_pos", cache, ok_rep, &contracts, true);
    check(ok_rep.ok() && ok_rep.road_modulate_batches == 1u && ok_rep.road_decal_batches == 1u,
          "FH2-R1 positive control: H_VBLND3_112_MODULATE_NOISE + H_VBLND_DECAL counted & pass CTAB");

    // Negative control: drop s2 Noise_Sampler and s6 Modulate_Sampler -> MUST fail loudly naming both.
    auto bad_b = ok_b;
    bad_b.splat_tex_id = 0u;
    bad_b.splat_tex_hint.clear();
    bad_b.spec_map_tex_id = 0u;
    bad_b.spec_map_tex_hint.clear();
    const std::array<world::WorldVisualBatch, 1> bad_arr{bad_b};
    shift::parity_audit::TextureDecodeCache nc_cache;
    shift::parity_audit::WorldStaticAuditReport nc_rep{};
    shift::parity_audit::audit_world_visual_batches(stub, bad_arr, "nc_fh2_r1", nc_cache, nc_rep, &contracts, true);
    check(
        !nc_rep.ok() && nc_rep.missing_ctab_samplers == 2u &&
            nc_rep.missing_sampler_by_effect.count("H_VBLND3_112_MODULATE_NOISE_AO_LM_SUMO:s2(Noise_Sampler)") == 1u &&
            nc_rep.missing_sampler_by_effect.count("H_VBLND3_112_MODULATE_NOISE_AO_LM_SUMO:s6(Modulate_Sampler)") == 1u,
        "NC-FH2-R1: dropping Noise_Sampler & Modulate_Sampler fails loudly naming effect + slots");
  }
}

void audit_fh2_showroom(const shift::vfs::VirtualFileSystem& vfs, const char* sr_name) {
  world::WorldManifest m{};
  m.game_id = "fh2";
  m.world_name = sr_name;
  m.ribbon_name = "ribbon_00";
  m.kind = world::WorldKind::kOpenWorld;
  m.bin_zip_vpath = std::string("media/tracks/") + sr_name + "/bin.zip";
  m.col_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/" + sr_name + "_track_00.col";
  m.pvs_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/" + sr_name + "_00.pvs";
  m.hex_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/" + sr_name + "_00.hex";
  m.pvsz_lookup_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/pvszlookup_00.dat";
  m.filename_map_vpath = std::string("media/tracks/") + sr_name + "/ribbon_00/filenamemap_00.dat";
  m.track_settings_vpath = std::string("media/tracks/") + sr_name + "/tracksettings.xml";
  m.cubemap_vpath = std::string("media/tracks/") + sr_name + "/staticcarcubemap.xpr";
  m.is_showroom = true;
  world::OpenWorldBackend sr;
  std::string err;
  const bool opened = sr.open_from_vfs(vfs, m, 0.0, 0.0, 250.0, &err);
  check(opened, sr_name);
  if (!opened) return;
  shift::parity_audit::TextureDecodeCache sr_cache;
  shift::parity_audit::WorldStaticAuditReport sr_rep{};
  shift::parity_audit::audit_world_visual_batches(sr, sr.visual_batches(), sr_name, sr_cache, sr_rep);
  std::printf("L1A %s audit: batches=%zu unique_tex=%zu white=%zu layer_fb=%zu\n", sr_name, sr_rep.total_batches,
              sr_rep.unique_textures_tested, sr_rep.placeholder_white_draws, sr_rep.layer_fallback_draws);
  for (const auto& f : sr_rep.failures) std::fprintf(stderr, "  SR_FAIL: %s\n", f.c_str());
  check(sr_rep.total_batches > 0u && sr_rep.placeholder_white_draws == 0u && sr_rep.layer_fallback_draws == 0u,
        "L1A corpus: FH2 showroom 0 placeholder_white & 0 layer_fallback");
}

void sweep_anthem_world(world::OpenWorldBackend& anthem, const shift::parity_audit::FxobjContractMap& fx_contracts,
                        bool strict_v2, shift::parity_audit::WorldStaticAuditReport& anthem_rep, size_t& tiles_swept,
                        size_t& unique_rmbs) {
  shift::parity_audit::TextureDecodeCache anthem_cache;
  std::set<int32_t> audited_rmbs;
  const auto wb = anthem.bounds();
  const double min_x = wb.valid ? std::max(-7000.0, double(wb.min_pt[0])) : -6000.0;
  const double max_x = wb.valid ? std::min(12000.0, double(wb.max_pt[0])) : 11000.0;
  const double min_z = wb.valid ? std::max(-10500.0, double(wb.min_pt[2])) : -9500.0;
  const double max_z = wb.valid ? std::min(6500.0, double(wb.max_pt[2])) : 5000.0;
  constexpr double kStep = 2400.0;
  constexpr double kRadius = 1800.0;
  for (double gx = min_x; gx <= max_x + kStep * 0.5; gx += kStep) {
    for (double gz = min_z; gz <= max_z + kStep * 0.5; gz += kStep) {
      ++tiles_swept;
      (void)anthem.update_visual_stream(gx, gz, kRadius);
      std::vector<world::WorldVisualBatch> fresh;
      for (const auto& b : anthem.visual_batches()) {
        if (b.rmb_member >= 0 && !audited_rmbs.insert(b.rmb_member).second) continue;
        fresh.push_back(b);
      }
      if (fresh.empty()) continue;
      const std::string tile_lbl = "Anthem(" + std::to_string(int(gx)) + "," + std::to_string(int(gz)) + ")";
      shift::parity_audit::audit_world_visual_batches(anthem, fresh, tile_lbl, anthem_cache, anthem_rep, &fx_contracts,
                                                      strict_v2);
    }
  }
  unique_rmbs = audited_rmbs.size();
}

int run_fh2_corpus_gate(bool strict_v2) {
  const char* iso_env = std::getenv("SHIFT_FH2_ISO");
  if (!iso_env || !*iso_env) iso_env = std::getenv("SHIFT_FH2_ROOT");
  if (!iso_env || !*iso_env) {
    std::printf("fh2_world_static_parity_tests --corpus: SHIFT_FH2_ISO/SHIFT_FH2_ROOT unset, skipping (77)\n");
    return 77;
  }
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path root(iso_env);
  if (!fs::exists(root, ec)) {
    std::printf("fh2_world_static_parity_tests --corpus: path missing: %s, skipping (77)\n", iso_env);
    return 77;
  }

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (fs::is_regular_file(root, ec) && shift::core::iends_with_ascii(root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(root, &err);
    check(iso != nullptr, "L1A corpus: open FH2 ISO");
    if (!iso) return 1;
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc, 0);
  } else {
    auto dm = shift::vfs::DirectoryMount::open(root, &err);
    check(dm != nullptr, "L1A corpus: open FH2 directory");
    if (!dm) return 1;
    vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);
  }
  if (const char* tu_env = std::getenv("SHIFT_FH2_TU"); tu_env && *tu_env && fs::exists(tu_env, ec)) {
    shift::vfs::TitleUpdateMountStats st{};
    check(shift::vfs::mount_title_update_path(vfs, fs::path(tu_env), st, 30, &err), "L1A corpus: mount TU2");
  }

  // 1. Load 100% of Anthem retail .fxobj CTAB contracts & verify .bundle / .rmb.bin / .pgeo inventory in bin.zip.
  shift::vfs::StreamingZipArchive anthem_zip;
  check(anthem_zip.open(vfs, "media/tracks/anthem/bin.zip", &err), "L1A corpus: open Anthem bin.zip via VFS");
  shift::parity_audit::FxobjContractMap fx_contracts;
  const size_t fx_loaded = shift::parity_audit::load_fxobj_contracts_from_zip(anthem_zip, fx_contracts);
  (void)shift::parity_audit::load_fxobj_contracts_from_vfs(vfs, "media/shaders/track", fx_contracts);
  const auto bundle_members = anthem_zip.list_members_with_suffix(".bundle");
  const auto rmb_members = anthem_zip.list_members_with_suffix(".rmb.bin");
  const auto pgeo_members = anthem_zip.list_members_with_suffix(".pgeo");
  size_t total_bundle_entries = 0u;
  size_t failed_bundles = 0u;
  for (const auto& bm : bundle_members) {
    std::vector<uint8_t> bytes;
    std::vector<fh1::BundleEntry> entries;
    if (!anthem_zip.read_member(bm, bytes, nullptr) || !fh1::parse_bundle(bytes, entries, nullptr)) {
      ++failed_bundles;
      continue;
    }
    total_bundle_entries += entries.size();
  }
  std::printf("L1A Anthem archive: fxobj_ctab=%zu rmb=%zu pgeo=%zu bundles=%zu(entries=%zu fail=%zu)\n", fx_loaded,
              rmb_members.size(), pgeo_members.size(), bundle_members.size(), total_bundle_entries, failed_bundles);
  check(fx_loaded >= 50u && !bundle_members.empty() && failed_bundles == 0u,
        "L1A corpus: Anthem .fxobj CTAB contracts & .bundle files parse cleanly");

  // 2. Open Anthem via OpenWorldBackend and sweep 100% of world bounds (all biomes, H_ROAD_DECAL*, 3D markers).
  world::OpenWorldBackend anthem;
  const world::WorldManifest anthem_manifest = world::make_fh2_anthem_manifest();
  const double spawn_x = double(anthem_manifest.default_spawn[0]);
  const double spawn_z = double(anthem_manifest.default_spawn[2]);
  check(anthem.open_from_vfs(vfs, anthem_manifest, spawn_x, spawn_z, 600.0, &err),
        "L1A corpus: OpenWorldBackend opens Anthem");
  check(anthem.fpvs_version() == 0x33u, "L1A corpus: Anthem FPVS version == 0x33");

  shift::parity_audit::WorldStaticAuditReport anthem_rep{};
  size_t tiles_swept = 0u, unique_rmbs = 0u;
  sweep_anthem_world(anthem, fx_contracts, strict_v2, anthem_rep, tiles_swept, unique_rmbs);
  std::printf(
      "L1A Anthem 100%% sweep: tiles=%zu unique_rmbs=%zu batches=%zu ctab_checked=%zu unique_tex=%zu ok=%zu "
      "white=%zu layer_fb=%zu missing_ctab=%zu unmapped_fx=%zu veg=%zu bb=%zu water=%zu road=%zu road_decal=%zu "
      "road_mod=%zu\n",
      tiles_swept, unique_rmbs, anthem_rep.total_batches, anthem_rep.ctab_contracts_checked,
      anthem_rep.unique_textures_tested, anthem_rep.decoded_textures_ok, anthem_rep.placeholder_white_draws,
      anthem_rep.layer_fallback_draws, anthem_rep.missing_ctab_samplers, anthem_rep.unmapped_fxobj_effects,
      anthem_rep.vegetation_batches, anthem_rep.billboard_batches, anthem_rep.water_batches, anthem_rep.road_batches,
      anthem_rep.road_decal_batches, anthem_rep.road_modulate_batches);
  for (const auto& [k, cnt] : anthem_rep.missing_sampler_by_effect) {
    std::fprintf(stderr, "  ANTHEM_MISSING_CTAB_SAMPLER: %s count=%zu\n", k.c_str(), cnt);
  }
  for (const auto& u : anthem_rep.unmapped_effects_set) {
    std::fprintf(stderr, "  ANTHEM_UNMAPPED_EFFECT: %s\n", u.c_str());
  }
  for (const auto& f : anthem_rep.failures) std::fprintf(stderr, "  ANTHEM_FAIL: %s\n", f.c_str());
  check(anthem_rep.total_batches > 0u && anthem_rep.ok(),
        "L1A corpus: Anthem 100% sweep passes with 0 white/fallback/missing-CTAB/unmapped effects");
  check(anthem_rep.road_decal_batches > 0u && anthem_rep.road_modulate_batches > 0u,
        "L1A corpus: Anthem emits H_VBLND_DECAL* road decals and H_VBLND3_*_MOD* modulated road surfaces");
  check(anthem_rep.billboard_batches > 0u || anthem_rep.vegetation_batches > 0u,
        "L1A corpus: Anthem emits kind-2 vegetation / kind-7 tree billboards");
  check(anthem_rep.missing_sampler_by_effect.count("SEA_ANIM_NORM_GRAD_REFL_2:s2(NoiseMapSampler)") == 0u &&
            anthem_rep.missing_sampler_by_effect.count("SEA_ANIM_NORM_GRAD_REFL_3:s2(NoiseMapSampler)") == 0u,
        "FH2-R5 corpus: SEA_ANIM_NORM_GRAD_REFL_2/3 have 0 missing s2(NoiseMapSampler) CTAB samplers");

  // 3. Audit all 3 FH2 UI Showrooms (uiautoshow, uipaintshop, uiworkshop) via 100% VFS.
  for (const char* sr_name : {"uiautoshow", "uipaintshop", "uiworkshop"}) {
    audit_fh2_showroom(vfs, sr_name);
  }

  return g_fail == 0 ? 0 : 1;
}

void test_fh2_r5_sea_anim_water_and_negative_controls() {
  const std::array<uint32_t, 8> slots = {
      10u, 11u, 12u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture};
  const std::vector<std::array<float, 4>> pc = {
      {1.2f, 0.9f, 2.0f, 0.45f}, {0.01f, 0.04f, 0.07f, 1.0f}, {0.20f, 0.92f, 0.04f, 1.0f}};
  const std::vector<std::array<float, 4>> vc = {{10.0f, 16.0f, 0.02f, -0.015f}, {3.0f, 1.0f, 0.0f, 0.0f}};
  world::TrackMaterialSettings ts{};

  auto r2 = world::resolve_effect_material("SEA_ANIM_NORM_GRAD_REFL_2", slots, slots, pc, ts, 0u, vc);
  world::refine_fh2_sumo_material("SEA_ANIM_NORM_GRAD_REFL_2", "sea", slots, slots, pc, ts, r2.material);
  check(r2.material.is_water == 1u && r2.material.blend == world::Blend::kAlpha && r2.material.normal_map == 11u &&
            r2.material.splat == 12u && r2.material.layer_b == world::kNoTexture &&
            r2.material.mat_consts.cubemap_tex_record == 10u &&
            (r2.material.mat_consts.shader_flags & (world::kWmfWaterCube | world::kWmfHasWaterConst)) ==
                (world::kWmfWaterCube | world::kWmfHasWaterConst) &&
            (r2.material.mat_consts.shader_flags_hi & world::kWmfHiSeaAnim) != 0u &&
            (r2.material.mat_consts.shader_flags_hi & world::kWmfHiSeaAnimFoam) == 0u,
        "FH2-R5: SEA_ANIM_NORM_GRAD_REFL_2 binds s0=cube, s1=normal, s2=splat(Noise) + kWmfHiSeaAnim (no foam)");

  auto r3 = world::resolve_effect_material("SEA_ANIM_NORM_GRAD_REFL_3", slots, slots, pc, ts, 0u, vc);
  world::refine_fh2_sumo_material("SEA_ANIM_NORM_GRAD_REFL_3", "sea", slots, slots, pc, ts, r3.material);
  check(r3.material.splat == 12u && r3.material.layer_b == world::kNoTexture &&
            (r3.material.mat_consts.shader_flags_hi & (world::kWmfHiSeaAnim | world::kWmfHiSeaAnimFoam)) ==
                (world::kWmfHiSeaAnim | world::kWmfHiSeaAnimFoam),
        "FH2-R5: SEA_ANIM_NORM_GRAD_REFL_3 binds s2=splat(Noise) + kWmfHiSeaAnim|kWmfHiSeaAnimFoam");

  // Positive + Negative control against CTAB contract for SEA_ANIM_NORM_GRAD_REFL_3 s2(NoiseMapSampler).
  StubWorldBackend stub;
  stub.valid_hints["__bundle:10"] = true;
  stub.valid_hints["__bundle:11"] = true;
  stub.valid_hints["__bundle:12"] = true;
  shift::parity_audit::FxobjContractMap contracts;
  shift::parity_audit::FxobjContract c{};
  c.effect_key = "SEA_ANIM_NORM_GRAD_REFL_3";
  c.parsed = true;
  c.ps_material_samplers = {{1, "NormalMapSampler"}, {2, "NoiseMapSampler"}};
  contracts[c.effect_key] = c;

  auto b = make_minimal_batch("SEA_ANIM_NORM_GRAD_REFL_3", "", world::kMatWater);
  b.tex_record_id = 0u;
  b.mat_consts = r3.material.mat_consts;
  b.normal_map_tex_id = 11u;
  b.normal_map_tex_hint = "__bundle:11";
  b.splat_tex_id = 12u;
  b.splat_tex_hint = "__bundle:12";
  {
    const std::array<world::WorldVisualBatch, 1> arr{b};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "fh2_r5_sea3_ok", cache, rep, &contracts, true);
    check(rep.ok() && rep.missing_ctab_samplers == 0u, "FH2-R5: SEA_ANIM_3 with s2 splat passes strict CTAB audit");
  }
  b.splat_tex_id = 0u;
  b.splat_tex_hint.clear();
  {
    const std::array<world::WorldVisualBatch, 1> arr{b};
    shift::parity_audit::TextureDecodeCache cache;
    shift::parity_audit::WorldStaticAuditReport rep{};
    shift::parity_audit::audit_world_visual_batches(stub, arr, "fh2_r5_sea3_nc", cache, rep, &contracts, true);
    check(!rep.ok() && rep.missing_ctab_samplers == 1u && !rep.failures.empty() &&
              rep.failures[0].find("NoiseMapSampler") != std::string::npos &&
              rep.failures[0].find("s2") != std::string::npos,
          "FH2-R5 NC: dropping s2 NoiseMapSampler on SEA_ANIM_3 fails loudly naming NoiseMapSampler + s2");
  }
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  bool strict_v2 = true;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--corpus") corpus = true;
    if (arg == "--strict-v2") {
      corpus = true;
      strict_v2 = true;
    }
  }
  if (corpus) return run_fh2_corpus_gate(strict_v2);
  test_fh2_material_family_contracts_and_negative_controls();
  test_fh2_ctab_negative_controls();
  test_fh2_r1_sumo_road_and_decal_contracts();
  test_fh2_r1_decal_and_negative_controls();
  test_fh2_r5_sea_anim_water_and_negative_controls();
  if (g_fail == 0) {
    std::printf("fh2_world_static_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_world_static_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
