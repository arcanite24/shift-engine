// Structural zero-fallback contract tests for Slice 2:
//   - Serialized Xbox 360 D3DCommandBuffer PM4 uvOffsetScale decoding (no Pass-2 byte scanning)
//   - Explicit .fxobj-verified vertex layouts (no blind switch(stride) guessing)
//   - Zero silent modulo material_index % n_mt substitution in world_backend.cpp
//   - Full .bundle (type 1/3, including 4x4) slot support across all 8 samplers
//   - Exact .fxobj sampler slot wiring for ANIM_FLAG_DIFF_SPEC_NORM_3_LM (dual DXN normals),
//     H_VBLND_NORM*_MASK_*, stripped H_VBLND_NORM*, and H_DIFF_*_REFL_* Cube_MapSampler.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "fh1data/rmb.h"
#include "world/world.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

bool near_f(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}

std::string read_repo_file(const char* rel) {
  const std::filesystem::path p = std::filesystem::path(SHIFT_SOURCE_DIR) / rel;
  std::ifstream in(p, std::ios::binary);
  if (!in) return {};
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

struct AuditResult {
  bool ok = true;
  std::string defect;
};

AuditResult audit_zero_fallback_sources(std::string_view rmb_src, std::string_view backend_src,
                                        std::string_view bundle_src, std::string_view world_src) {
  if (backend_src.find("sub.material_index % n_mt") != std::string_view::npos) {
    return {false, "world_backend.cpp retains silent sub.material_index % n_mt texture substitution"};
  }
  if (backend_src.find("sub.material_index % model_eff_list->size()") != std::string_view::npos) {
    return {false, "world_backend.cpp retains silent sub.material_index % model_eff_list->size() substitution"};
  }
  if (rmb_src.find("header != 0x000F4000u && header != 0x001F4000u") != std::string_view::npos) {
    return {false, "rmb.cpp retains Pass-2 heuristic uvOffsetScale byte-scan"};
  }
  if (rmb_src.find("switch (stride)") != std::string_view::npos) {
    return {false, "rmb.cpp retains blind switch (stride) vertex layout guessing"};
  }
  if (bundle_src.find("it->second.width > 4u || it->second.height > 4u") != std::string_view::npos) {
    return {false, "world_bundle_textures.cpp drops 4x4 .bundle textures from slots 1..7"};
  }
  if (world_src.find("it->second.width > 4u || it->second.height > 4u") != std::string_view::npos) {
    return {false, "world.cpp drops 4x4 .bundle textures from slots 1..7"};
  }
  return {true, {}};
}

void push_be32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v >> 24));
  out.push_back(uint8_t(v >> 16));
  out.push_back(uint8_t(v >> 8));
  out.push_back(uint8_t(v));
}

void push_bef32(std::vector<uint8_t>& out, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, 4);
  push_be32(out, u);
}

void push_str(std::vector<uint8_t>& out, std::string_view s) {
  push_be32(out, uint32_t(s.size()));
  out.insert(out.end(), s.begin(), s.end());
}

// Builds a minimal valid FH1 kind-6 .rmb.bin with a serialized Xbox 360 D3DCommandBuffer tail
// (including a decoy 0x000F4000 + (1,1,1,1) inside the CPU header BEFORE the physical PM4 magic).
std::vector<uint8_t> build_synthetic_rmb_with_d3d_cmdbuf(std::array<float, 4> real_uv, bool corrupt_magic) {
  std::vector<uint8_t> b;
  push_be32(b, 6u);                                 // kind = 6
  for (int i = 0; i < 4; ++i) push_bef32(b, 0.0f);  // box_min
  for (int i = 0; i < 4; ++i) push_bef32(b, 1.0f);  // box_max
  for (int i = 0; i < 16; ++i) push_bef32(b, (i % 5 == 0) ? 1.0f : 0.0f);
  for (int i = 0; i < 4; ++i) push_be32(b, 1u);
  push_be32(b, 1u);  // 1 object
  push_be32(b, 1u);  // object tag
  for (int i = 0; i < 12; ++i) push_bef32(b, 0.0f);
  push_be32(b, 1u);
  push_str(b, "obj0");
  push_be32(b, 3u);   // vertex_format
  push_be32(b, 3u);   // vertex_count
  push_be32(b, 20u);  // stride
  push_be32(b, 0u);   // zero pad
  b.resize(b.size() + 3u * 20u, 0u);
  push_be32(b, 1u);  // after vertices
  push_be32(b, 1u);  // 1 submesh
  push_be32(b, 1u);
  push_be32(b, 2u);
  push_str(b, "mat0");
  push_be32(b, 0u);
  push_be32(b, 4u);  // tri list
  push_be32(b, 0u);  // mat idx 0
  push_be32(b, 1u);
  for (int i = 0; i < 4; ++i) push_be32(b, 0u);
  for (int i = 0; i < 4; ++i) push_bef32(b, 1.0f);
  for (int i = 0; i < 4; ++i) push_bef32(b, 0.0f);
  push_be32(b, 4u);  // sub_ver
  push_be32(b, 0u);
  push_be32(b, 3u);  // 3 indices
  push_be32(b, 2u);  // 16-bit
  for (uint16_t idx : {uint16_t(0), uint16_t(1), uint16_t(2)}) {
    b.push_back(uint8_t(idx >> 8));
    b.push_back(uint8_t(idx));
  }
  push_be32(b, 0u);  // trailer

  // Material section
  for (int i = 0; i < 4; ++i) push_be32(b, 1u);
  push_be32(b, 1u);  // 1 material
  push_be32(b, 3u);  // mat tag
  push_be32(b, 0u);  // effect 0
  push_be32(b, 0u);  // word 2
  push_be32(b, 1u);
  push_be32(b, 0u);  // 0 vc
  push_be32(b, 1u);
  push_be32(b, 0u);  // 0 pc
  push_be32(b, 1u);
  push_be32(b, 8u);
  for (int i = 0; i < 8; ++i) push_be32(b, 0xFFFFFFFEu);
  push_be32(b, 1u);
  push_be32(b, 1u);
  push_str(b, "shaders\\track\\h_diff_1.fx");

  // Serialized Xbox 360 D3DCommandBuffer tail:
  //   w0=1, w1=0, w2=1, w3=cpu_hdr, w4=gpu_pm4_bytes, w5=fixup_bytes, w6=fixup_bytes, w7=0
  std::vector<uint8_t> pm4;
  push_be32(pm4, 0x80000000u);  // PM4 Type-2 NOP
  push_be32(pm4, 0x00074000u);  // PM4 Type-0 write of 8 dwords to c0 (note: 0x00074000, NOT 0x000F/0x001F!)
  for (float v : real_uv) push_bef32(pm4, v);
  for (int i = 0; i < 4; ++i) push_bef32(pm4, 1.0f);  // positionScale = (1,1,1,1)

  std::vector<uint8_t> cpu_hdr;
  // Deliberately embed a decoy 0x000F4000 + (99, 99, 99, 99) + (1,1,1,1) BEFORE the physical PM4 magic!
  push_be32(cpu_hdr, 0x000F4000u);
  for (int i = 0; i < 4; ++i) push_bef32(cpu_hdr, 99.0f);
  for (int i = 0; i < 4; ++i) push_bef32(cpu_hdr, 1.0f);
  for (int i = 0; i < 8; ++i) push_be32(cpu_hdr, 0u);

  const uint32_t w4 = uint32_t(pm4.size());
  const uint32_t w5 = 16u;
  push_be32(b, 1u);
  push_be32(b, 0u);
  push_be32(b, 1u);
  push_be32(b, uint32_t(cpu_hdr.size()));
  push_be32(b, w4);
  push_be32(b, w5);
  push_be32(b, w5);
  push_be32(b, 0u);
  b.insert(b.end(), cpu_hdr.begin(), cpu_hdr.end());
  push_be32(b, corrupt_magic ? 0xDEADBEEFu : 0x11223344u);
  push_be32(b, 0x55667789u);
  b.insert(b.end(), pm4.begin(), pm4.end());
  b.resize(b.size() + w5, 0u);
  return b;
}

void test_source_zero_fallback_contracts() {
  const std::string rmb = read_repo_file("libs/fh1data/src/rmb.cpp");
  const std::string backend = read_repo_file("libs/world/src/world_backend.cpp");
  const std::string bundle = read_repo_file("libs/world/src/world_bundle_textures.cpp");
  const std::string world = read_repo_file("libs/world/src/world.cpp");
  check(!rmb.empty() && !backend.empty() && !bundle.empty() && !world.empty(), "all 4 source files readable");

  const auto res = audit_zero_fallback_sources(rmb, backend, bundle, world);
  if (!res.ok) std::fprintf(stderr, "  source audit defect: %s\n", res.defect.c_str());
  check(res.ok, "zero-fallback source audit passes across rmb/world_backend/world_bundle_textures/world");

  // Mandatory negative controls: inject each defect and verify audit fails loudly naming the defect.
  const auto nc1 = audit_zero_fallback_sources("", "const size_t x = sub.material_index % n_mt;", "", "");
  check(!nc1.ok && nc1.defect.find("material_index % n_mt") != std::string::npos,
        "negative control 1: material_index % n_mt fails and names defect");
  const auto nc2 = audit_zero_fallback_sources("switch (stride) { case 20: break; }", "", "", "");
  check(!nc2.ok && nc2.defect.find("switch (stride)") != std::string::npos,
        "negative control 2: switch (stride) fails and names defect");
  const auto nc3 = audit_zero_fallback_sources("", "", "out = (it->second.width > 4u || it->second.height > 4u);", "");
  check(!nc3.ok && nc3.defect.find("4x4 .bundle") != std::string::npos,
        "negative control 3: 4x4 .bundle drop fails and names defect");
}

void test_d3d_cmdbuf_pm4_uv_decoding() {
  const std::array<float, 4> expected{0.25f, -0.50f, 3.50f, 7.25f};
  const auto data = build_synthetic_rmb_with_d3d_cmdbuf(expected, /*corrupt_magic=*/false);
  fh1::RenderModel model{};
  std::string err;
  check(fh1::parse_render_model(data, model, &err), "synthetic rmb geometry parses");
  check(fh1::parse_render_materials(data, model, &err), "synthetic rmb materials parse");
  check(model.uv_offset_scale.size() == 1u,
        "exact D3DCommandBuffer PM4 extracts 1 uvOffsetScale (even 8-dword 0x00074000)");
  if (model.uv_offset_scale.size() == 1u) {
    check(near_f(model.uv_offset_scale[0][0], expected[0]) && near_f(model.uv_offset_scale[0][1], expected[1]) &&
              near_f(model.uv_offset_scale[0][2], expected[2]) && near_f(model.uv_offset_scale[0][3], expected[3]),
          "decoded uvOffsetScale matches physical PM4 stream and ignores CPU-header decoy (99,99,99,99)");
  }

  // Negative control: corrupted physical PM4 magic must NOT fall back to scanning CPU header decoy!
  const auto bad_data = build_synthetic_rmb_with_d3d_cmdbuf(expected, /*corrupt_magic=*/true);
  fh1::RenderModel bad_model{};
  check(fh1::parse_render_model(bad_data, bad_model, &err), "corrupt-magic rmb geometry parses");
  check(fh1::parse_render_materials(bad_data, bad_model, &err), "corrupt-magic rmb materials parse");
  check(bad_model.uv_offset_scale.empty(),
        "negative control 4: corrupt D3DCommandBuffer magic yields empty uv_offset_scale (never eats decoy)");
}

void test_vertex_layout_no_stride_guessing() {
  const auto diff20 = fh1::rmb_vertex_layout("H_DIFF_1", 20);
  check(diff20.known && diff20.normal == 12 && diff20.texcoord[0] == 16, "H_DIFF_1@20 exact");
  const auto flag32 = fh1::rmb_vertex_layout("ANIM_FLAG_DIFF_SPEC_NORM_3_LM", 32);
  check(flag32.known && flag32.texcoord[0] == 12 && flag32.colour == 16 && flag32.tangent == 20 &&
            flag32.texcoord[1] == 24 && flag32.texcoord[2] == 28,
        "ANIM_FLAG_DIFF_SPEC_NORM_3_LM@32 exact");
  const auto road36 = fh1::rmb_vertex_layout("H_ROAD_DIFF3_NORM1_NOISE_AO_LM", 36);
  check(road36.known && road36.normal == 12 && road36.texcoord[2] == 24 && road36.tangent == 28 && road36.colour == 32,
        "H_ROAD_DIFF3_NORM1_NOISE_AO_LM@36 exact");
  const auto vmask32 = fh1::rmb_vertex_layout("H_VBLND_NORM1_MASK_AO", 32);
  check(vmask32.known && vmask32.normal == 12 && vmask32.texcoord[0] == 16 && vmask32.texcoord[1] == 20 &&
            vmask32.texcoord[2] == 24 && vmask32.colour == 28,
        "H_VBLND_NORM1_MASK_AO@32 exact");
  const auto hint28 = fh1::rmb_vertex_layout("H_INT_DIFF_SPEC_REFL_NORM_AO_LM", 28);
  check(hint28.known && hint28.normal == 12 && hint28.texcoord[0] == 16 && hint28.tangent == 20 &&
            hint28.texcoord[1] == 24 && hint28.colour == -1,
        "H_INT_DIFF_SPEC_REFL_NORM_AO_LM@28 exact");

  // Negative control 5: unknown effect name MUST fail loudly (known == false), never blind switch(stride)!
  for (uint32_t st : {16u, 20u, 24u, 28u, 32u, 36u}) {
    const auto unk = fh1::rmb_vertex_layout("UNKNOWN_UNVERIFIED_EFFECT", st);
    check(!unk.known, "negative control 5: unknown effect must return known == false (no switch(stride) guessing)");
  }
}

void test_fxobj_sampler_slot_contracts() {
  std::array<uint32_t, 8> slots{10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const world::TrackMaterialSettings ts{};

  // 1. ANIM_FLAG_DIFF_SPEC_NORM_3_LM (#1961): s0=albedo, s1=normal_map (FlagNormalA),
  //    s2=spec_map (FlagNormalB, kWmfSpecIsNormB), s7=light_map (including 4x4 .bundle!).
  const auto flag = world::resolve_effect_material(
      "ANIM_FLAG_DIFF_SPEC_NORM_3_LM", slots, slots,
      {{0.5f, 0.8f, 0.01f, 60.0f}, {0.25f, 0.5f, 0.25f, 1.0f}, {0.25f, 0.25f, 2.0f, 0.0f}}, ts, 0u);
  check(flag.material.albedo == 10u && flag.material.normal_map == 11u && flag.material.spec_map == 12u &&
            flag.material.light_map == 17u,
        "ANIM_FLAG_DIFF_SPEC_NORM_3_LM binds s0/s1/s2/s7");
  check((flag.material.mat_consts.shader_flags & (world::kWmfAnimFlagWave | world::kWmfSpecIsNormB)) ==
            (world::kWmfAnimFlagWave | world::kWmfSpecIsNormB),
        "ANIM_FLAG_DIFF_SPEC_NORM_3_LM sets kWmfAnimFlagWave | kWmfSpecIsNormB");

  // Negative control 6: dropping slot 2 on ANIM_FLAG_DIFF_SPEC_NORM_3_LM clears FlagNormalB.
  auto flag_drop_s2 = slots;
  flag_drop_s2[2] = world::kNoTexture;
  const auto flag_nc =
      world::resolve_effect_material("ANIM_FLAG_DIFF_SPEC_NORM_3_LM", flag_drop_s2, flag_drop_s2, {}, ts, 0u);
  check(flag_nc.material.spec_map == world::kNoTexture &&
            (flag_nc.material.mat_consts.shader_flags & world::kWmfSpecIsNormB) == 0u,
        "negative control 6: dropped s2 on ANIM_FLAG clears spec_map and kWmfSpecIsNormB");

  // 2. H_VBLND_NORM_MASK_AO_LM (non-_OVLY): .fxobj binds 0=Blend_A, 1=Blend_B, 2=Noise_Sampler,
  //    3=NormalMapSampler, 4=NormalMapBSampler, 5=AO_Sampler, 6=Modulate_Sampler, 7=Light_MapSampler.
  const auto vmask = world::resolve_effect_material("H_VBLND_NORM_MASK_AO_LM", slots, slots, {}, ts, 0u);
  check(vmask.material.albedo == 10u && vmask.material.layer_b == 11u && vmask.material.splat == 12u &&
            vmask.material.normal_map == 13u && vmask.material.ao_map == 15u && vmask.material.light_map == 17u,
        "H_VBLND_NORM_MASK_AO_LM binds s0/s1/s2(Noise)/s3(NormA)/s5(AO)/s7(LM)");
  check((vmask.material.mat_consts.shader_flags & world::kWmfRoadNoise) != 0u,
        "H_VBLND_NORM_MASK_AO_LM sets kWmfRoadNoise for s2 Noise_Sampler");

  // 3. H_VBLND_NORM_AO_LM (no _MASK): .fxobj has NO NormalMapSampler (stripped)!
  const auto vstripped = world::resolve_effect_material("H_VBLND_NORM_AO_LM", slots, slots, {}, ts, 0u);
  check(vstripped.material.normal_map == world::kNoTexture,
        "H_VBLND_NORM_AO_LM without _MASK leaves normal_map unbound matching retail .fxobj");

  // 4. H_DIFF_SPEC_OPAC_REFL_NORM_3: .fxobj binds s2 = Cube_MapSampler!
  const auto refl = world::resolve_effect_material("H_DIFF_SPEC_OPAC_REFL_NORM_3", slots, slots, {}, ts, 0u);
  check(refl.material.normal_map == 11u && refl.material.mat_consts.cubemap_tex_record == 12u,
        "H_DIFF_SPEC_OPAC_REFL_NORM_3 binds s1 NormalMap and s2 Cube_MapSampler");
}

}  // namespace

int main() {
  test_source_zero_fallback_contracts();
  test_d3d_cmdbuf_pm4_uv_decoding();
  test_vertex_layout_no_stride_guessing();
  test_fxobj_sampler_slot_contracts();
  if (g_fail != 0) {
    std::fprintf(stderr, "rmb_zero_fallback_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("rmb_zero_fallback_tests: ALL PASSED\n");
  return 0;
}
