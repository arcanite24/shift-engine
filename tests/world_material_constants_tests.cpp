#include "fh1data/archive.h"
#include "fh1data/placements.h"
#include "fh1data/rmb.h"
#include "fh1data/world_texture.h"
#include "render/world_material_ssbo.h"
#include "render/world_tangent_pack.h"
#include "world/gr2_parser.h"
#include "world/world.h"
#include "world/world_anim.h"
#include "world/world_material_constants.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_lake_water_constants() {
  std::array<uint32_t, 8> slots{};
  slots.fill(world::kNoTexture);
  std::array<uint32_t, 8> fslots{};
  fslots.fill(world::kNoTexture);
  fslots[0] = 101u;  // 6-face CAFF cubemap
  fslots[1] = 202u;  // normal map 1
  fslots[2] = 303u;  // normal map 2

  std::vector<std::array<float, 4>> pc = {
      {0.04f, 0.03f, 0.02f, 1.0f},   // c0: scroll speeds
      {0.25f, 0.35f, 0.02f, 0.08f},  // c1: normal tiling & offset
      {0.06f, 0.14f, 0.18f, 0.85f},  // c2: water colour + opacity
      {0.05f, 0.12f, 0.16f, 0.45f},  // c3: reflection tint + power
      {1.0f, 0.2f, 0.7f, 0.15f},     // c4: Fresnel params
  };
  std::array<std::array<float, 4>, 4> vc{};
  vc[3] = {0.0f, 1.25f, 0.0f, 0.0f};  // calm pond (waveAmp == 0)

  const world::TrackMaterialSettings ts{};
  const auto res = world::resolve_effect_material("LAKE_ANIM_NORM_OPAC_REFL_3", slots, fslots, pc, ts, 0u, vc);
  const auto& mm = res.material;
  check(mm.is_water == 1, "LAKE_* sets is_water");
  check(mm.albedo == world::kNoTexture, "LAKE_* clears albedo");
  check(mm.normal_map == 202u && mm.layer_b == 303u, "LAKE_* maps normal_map & layer_b from file slots 1 & 2");
  check(mm.mat_consts.cubemap_tex_record == 101u, "LAKE_* preserves cubemap slot 0");
  check((mm.mat_consts.shader_flags & world::kWmfWaterCube) != 0u, "LAKE_* sets kWmfWaterCube");
  check((mm.mat_consts.shader_flags & world::kWmfHasWaterConst) != 0u, "LAKE_* sets kWmfHasWaterConst");
  check(std::fabs(mm.mat_consts.wave_vs[0]) < 1e-6f && std::fabs(mm.mat_consts.wave_vs[1] - 1.25f) < 1e-5f,
        "LAKE_* preserves calm-pond wave_vs == (0, 1.25)");
  check(std::fabs(mm.mat_consts.c4[2] - 0.7f) < 1e-5f, "LAKE_* preserves pixel c4");
}

void test_blnd_and_road_flags() {
  std::array<uint32_t, 8> slots{};
  slots.fill(world::kNoTexture);
  slots[0] = 10u;
  slots[1] = 11u;
  slots[2] = 12u;
  slots[3] = 13u;
  slots[4] = 14u;
  slots[5] = 15u;
  slots[6] = 16u;
  slots[7] = 17u;

  std::vector<std::array<float, 4>> pc = {
      {2.0f, 2.0f, 4.0f, 4.0f},  {3.0f, 3.0f, 5.0f, 5.0f},   {1.5f, 1.5f, 0.0f, 0.0f},
      {1.0f, 0.0f, 0.85f, 0.0f}, {0.5f, 0.25f, 0.75f, 1.0f}, {0.4f, 0.6f, 0.8f, 0.0f},
  };
  const world::TrackMaterialSettings ts{};

  const auto blnd2b_stripped = world::resolve_effect_material("H_BLND2B_NORM1_AO", slots, slots, pc, ts, 0u);
  check((blnd2b_stripped.material.mat_consts.shader_flags & world::kWmfSplatGreen) != 0u,
        "H_BLND2B sets kWmfSplatGreen");
  check(blnd2b_stripped.material.normal_map == world::kNoTexture,
        "H_BLND2B_NORM1 honors retail stripped-normal finding");
  check((blnd2b_stripped.material.mat_consts.shader_flags & world::kWmfHasC5Spec) != 0u, "H_BLND2B populates c5 spec");

  const auto blnd2b_nm1 = world::resolve_effect_material("H_BLND2B_SPEC_NM1_AO", slots, slots, pc, ts, 0u);
  check(blnd2b_nm1.material.normal_map != world::kNoTexture, "H_BLND2B_SPEC_NM1 keeps normal map");
  check((blnd2b_nm1.material.mat_consts.shader_flags & world::kWmfNm1Only) != 0u, "H_BLND2B_SPEC_NM1 sets kWmfNm1Only");

  const auto blnd3_nm2 = world::resolve_effect_material("H_BLND3_NM2_AO", slots, slots, pc, ts, 0u);
  check((blnd3_nm2.material.mat_consts.shader_flags & world::kWmfSpecIsNormB) != 0u,
        "H_BLND3_NM2 sets kWmfSpecIsNormB");

  const auto road =
      world::resolve_effect_material("H_ROAD_DIFF2_NOISE_MODULATE_SPEC_NORM_AO", slots, slots, pc, ts, 0u);
  check((road.material.mat_consts.shader_flags & world::kWmfRoadModulate) != 0u, "H_ROAD sets kWmfRoadModulate");
  check((road.material.mat_consts.shader_flags & world::kWmfHasRoadC4) != 0u, "H_ROAD populates c4");
  check((road.material.mat_consts.shader_flags & world::kWmfHasC5Spec) != 0u, "H_ROAD populates c5");

  const auto vblnd = world::resolve_effect_material("H_VBLND3_OVLY_MASK", slots, slots, pc, ts, 0u);
  check((vblnd.material.mat_consts.shader_flags & world::kWmfVblndOvly) != 0u, "H_VBLND3_OVLY_MASK sets kWmfVblndOvly");

  const auto add = world::resolve_effect_material("ADD_DIFF_OPAC_RGBA", slots, slots, pc, ts, 0u);
  check((add.material.mat_consts.shader_flags & world::kWmfAddScroll) != 0u, "ADD_DIFF_OPAC_RGBA sets kWmfAddScroll");
  check(std::fabs(add.material.mat_consts.c0[0] - 2.0f) < 1e-5f, "ADD_DIFF_OPAC_RGBA keeps scroll c0.xy");

  const auto tree = world::resolve_effect_material("TREE_DIFF_OPAC_DIRLIGHT_2_2SD", slots, slots, pc, ts, 0u);
  check((tree.material.mat_consts.shader_flags & world::kWmfFoliage) != 0u, "TREE_* sets kWmfFoliage");

  // P1 structural fixture: maintown_golden Draw #1961 (ANIM_FLAG_DIFF_SPEC_NORM_3_LM) vs #1962 (ANIM_FLAGPOLE).
  std::vector<std::array<float, 4>> flag_pc = {
      {0.50f, 0.80f, 0.01f, 60.0f},
      {0.25f, 0.50f, 0.25f, 1.00f},
      {0.25f, 0.25f, 2.00f, 0.00f},
  };
  const auto flag = world::resolve_effect_material("ANIM_FLAG_DIFF_SPEC_NORM_3_LM", slots, slots, flag_pc, ts, 0u);
  check(flag.material.blend == world::Blend::kOpaque, "ANIM_FLAG_DIFF_SPEC_NORM_3_LM is opaque (#1961)");
  check(flag.material.normal_map == 11u && flag.material.spec_map == 12u, "ANIM_FLAG binds s1 & s2 DXN normals");
  check((flag.material.mat_consts.shader_flags & world::kWmfSpecIsNormB) != 0u, "ANIM_FLAG sets kWmfSpecIsNormB");
  check((flag.material.mat_consts.shader_flags & world::kWmfAnimFlagWave) != 0u, "ANIM_FLAG sets kWmfAnimFlagWave");
  check(std::fabs(flag.material.mat_consts.c0[3] - 60.0f) < 1e-4f, "ANIM_FLAG preserves pc0");

  const auto pole = world::resolve_effect_material("ANIM_FLAGPOLE_DIFF_SPEC_1_LM", slots, slots, flag_pc, ts, 0u);
  check(pole.material.blend == world::Blend::kOpaque, "ANIM_FLAGPOLE is opaque (#1962)");
  check(pole.material.normal_map == world::kNoTexture, "ANIM_FLAGPOLE does NOT bind stale s1 normal_map");
  check((pole.material.mat_consts.shader_flags & world::kWmfSpecIsNormB) == 0u, "ANIM_FLAGPOLE does NOT set NormB");

  const auto bunting_op = world::resolve_effect_material("BUNTING_DIFF_1", slots, slots, flag_pc, ts, 0u);
  const auto bunting_mk = world::resolve_effect_material("BUNTING_DIFF_FADE_MASK_1", slots, slots, flag_pc, ts, 0u);
  check(bunting_op.material.blend == world::Blend::kOpaque, "BUNTING_DIFF_1 is opaque");
  check(bunting_mk.material.blend == world::Blend::kCoverage, "BUNTING_DIFF_FADE_MASK_1 is coverage");
}

void test_tangent_oct_roundtrip() {
  const std::array<std::array<float, 3>, 8> dirs = {{
      {1.0f, 0.0f, 0.0f},
      {-1.0f, 0.0f, 0.0f},
      {0.0f, 1.0f, 0.0f},
      {0.0f, 0.0f, 1.0f},
      {0.0f, 0.0f, -1.0f},
      {0.57735027f, 0.57735027f, 0.57735027f},
      {-0.57735027f, 0.57735027f, -0.57735027f},
      {0.26726124f, -0.53452248f, -0.80178373f},
  }};
  for (const auto& d : dirs) {
    const int16_t p = carview::pack_octahedral_tangent_s16(d[0], d[1], d[2]);
    const auto u = carview::unpack_octahedral_tangent_s16(p);
    const float dot = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    check(dot > 0.998f, "octahedral tangent round-trip dot > 0.998");
  }
  check(carview::pack_tangent_sign_s8({0.0f, 0.0f, 0.0f}, 1.0f) == 0, "zero tangent packs sign 0");
  check(carview::pack_tangent_sign_s8({1.0f, 0.0f, 0.0f}, 1.0f) == 127, "positive tangent packs +127");
  check(carview::pack_tangent_sign_s8({1.0f, 0.0f, 0.0f}, -1.0f) == -127, "negative tangent packs -127");
}

void test_material_table_dedup() {
  carview::WorldMaterialTable table;
  world::WorldMaterialConstants a{};
  a.shader_flags = world::kWmfFoliage;
  world::WorldMaterialConstants b = a;
  world::WorldMaterialConstants c{};
  c.shader_flags = world::kWmfRoadModulate;

  const uint32_t ia = table.intern(a, 1.4f, 0.05f, 0u);
  const uint32_t ib = table.intern(b, 1.4f, 0.05f, 0u);
  const uint32_t ic = table.intern(c, 1.4f, 0.05f, 2u);
  check(ia == ib, "identical WorldMaterialConstants deduplicate to same SSBO index");
  check(ic != ia, "distinct WorldMaterialConstants allocate distinct SSBO index");
  check(table.entries()[ic].meta[1] == 2u, "cubemap slot stored in meta.y");
  static_assert(sizeof(carview::WorldMaterialGpu) == 128u, "WorldMaterialGpu must stay 128 bytes");
}

void write_be32(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
  buf[off + 0] = uint8_t((v >> 24) & 0xFFu);
  buf[off + 1] = uint8_t((v >> 16) & 0xFFu);
  buf[off + 2] = uint8_t((v >> 8) & 0xFFu);
  buf[off + 3] = uint8_t(v & 0xFFu);
}

void write_bef32(std::vector<uint8_t>& buf, size_t off, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, sizeof(u));
  write_be32(buf, off, u);
}

void test_gr2_v7_parser() {
  world::Gr2AnimationSummary bad{};
  const std::vector<uint8_t> junk(128, 0xAA);
  check(!world::parse_gr2_v7_summary(junk, bad), "gr2 rejects invalid magic");

  // Build minimal uncompressed BE Granny2 v7 file with 1 section, 1 animation (dur=12.5s, step=1/30s).
  std::vector<uint8_t> buf(0x300, 0);
  const uint8_t magic[16] = {0xB5, 0x95, 0x11, 0x0E, 0x4B, 0xB5, 0xA5, 0x6A,
                             0x50, 0x28, 0x28, 0xEB, 0x04, 0xB3, 0x78, 0x25};
  std::memcpy(buf.data(), magic, 16);
  write_be32(buf, 0x20, 7u);     // version
  write_be32(buf, 0x2C, 0x48u);  // sections_rel -> table at 0x68
  write_be32(buf, 0x30, 1u);     // section_count
  write_be32(buf, 0x3C, 0u);     // root_sec
  write_be32(buf, 0x40, 0u);     // root_off
  // Section 0 header at 0x68 (44 bytes): data at 0x100 (sz=0x100), relocs at 0x200 (cnt=3).
  write_be32(buf, 0x68 + 0, 0u);       // compression = none
  write_be32(buf, 0x68 + 4, 0x100u);   // data_off
  write_be32(buf, 0x68 + 8, 0x100u);   // data_sz
  write_be32(buf, 0x68 + 12, 0x100u);  // expanded_sz
  write_be32(buf, 0x68 + 28, 0x200u);  // reloc_off
  write_be32(buf, 0x68 + 32, 3u);      // reloc_cnt
  // Root FileInfo at s0+0x00: anim_cnt=1 at +0x4C, anim_arr ptr at +0x50 -> s0+0x60.
  write_be32(buf, 0x100 + 0x4C, 1u);
  // Animation struct at s0+0x70: name ptr (+0 -> s0+0x90), duration=12.5 (+4), time_step=0.033333 (+8).
  write_bef32(buf, 0x100 + 0x74, 12.5f);
  write_bef32(buf, 0x100 + 0x78, 1.0f / 30.0f);
  std::memcpy(buf.data() + 0x100 + 0x90, "FerrisWheel", 12);
  // Relocs at 0x200: (0x50 -> 0:0x60), (0x60 -> 0:0x70), (0x70 -> 0:0x90).
  write_be32(buf, 0x200 + 0, 0x50u);
  write_be32(buf, 0x200 + 4, 0u);
  write_be32(buf, 0x200 + 8, 0x60u);
  write_be32(buf, 0x200 + 12, 0x60u);
  write_be32(buf, 0x200 + 16, 0u);
  write_be32(buf, 0x200 + 20, 0x70u);
  write_be32(buf, 0x200 + 24, 0x70u);
  write_be32(buf, 0x200 + 28, 0u);
  write_be32(buf, 0x200 + 32, 0x90u);

  world::Gr2AnimationSummary ok{};
  check(world::parse_gr2_v7_summary(buf, ok), "gr2 parses valid BE v7 animation");
  check(ok.valid && ok.version == 7u && ok.section_count == 1u, "gr2 header fields match");
  check(std::fabs(ok.duration_sec - 12.5f) < 1e-4f, "gr2 duration_sec == 12.5");
  check(std::fabs(ok.time_step_sec - (1.0f / 30.0f)) < 1e-4f, "gr2 time_step_sec == 1/30");
  check(ok.animation_name == "FerrisWheel", "gr2 animation_name matches");
}

const char* blend_name(world::Blend b) {
  switch (b) {
    case world::Blend::kOpaque:
      return "opaque";
    case world::Blend::kCoverage:
      return "coverage";
    case world::Blend::kAlpha:
      return "alpha";
    case world::Blend::kAdditive:
      return "additive";
  }
  return "unknown";
}

void write_slot_entry(std::FILE* f, int slot, const char* role, bool& first) {
  if (!first) std::fprintf(f, ", ");
  first = false;
  std::fprintf(f, "\"%d\": \"%s\"", slot, role);
}

void write_draw_manifest_entry(std::FILE* f, int draw_idx, const char* eff, const world::MeshMaterial& mm,
                               bool trailing_comma) {
  std::fprintf(f, "    {\"draw_index\": %d, \"effect\": \"%s\", \"blend_mode\": \"%s\", \"bound_material_slots\": {",
               draw_idx, eff, blend_name(mm.blend));
  bool first = true;
  if (mm.albedo != world::kNoTexture) write_slot_entry(f, 0, "albedo", first);
  if (mm.normal_map != world::kNoTexture) write_slot_entry(f, 1, "normal_map", first);
  if (mm.spec_map != world::kNoTexture && (mm.mat_consts.shader_flags & world::kWmfSpecIsNormB) != 0u) {
    write_slot_entry(f, 2, "normal_map_b", first);
  }
  std::fprintf(f, "}}%s\n", trailing_comma ? "," : "");
}

int dump_p0_p1_manifest(const char* out_path) {
  std::array<uint32_t, 8> slots{};
  slots.fill(world::kNoTexture);
  slots[0] = 100u;  // s0 Diffuse_TextureSampler (64x256 DXT1)
  slots[1] = 101u;  // s1 FlagNormalASampler (128x64 DXN)
  slots[2] = 102u;  // s2 FlagNormalBSampler (128x64 DXN)
  std::vector<std::array<float, 4>> flag_pc = {
      {0.50f, 0.80f, 0.01f, 60.0f},
      {0.25f, 0.50f, 0.25f, 1.00f},
      {0.25f, 0.25f, 2.00f, 0.00f},
  };
  std::vector<std::array<float, 4>> pole_pc = {
      {0.01f, 60.0f, 0.0f, 0.0f},
  };
  const world::TrackMaterialSettings ts{};
  const auto flag_res = world::resolve_effect_material("ANIM_FLAG_DIFF_SPEC_NORM_3_LM", slots, slots, flag_pc, ts, 0u);
  const auto pole_res = world::resolve_effect_material("ANIM_FLAGPOLE_DIFF_SPEC_1_LM", slots, slots, pole_pc, ts, 0u);

  std::FILE* f = std::fopen(out_path, "wb");
  if (!f) {
    std::fprintf(stderr, "cannot open manifest output: %s\n", out_path);
    return 1;
  }
  std::fprintf(f, "{\n  \"draws\": [\n");
  write_draw_manifest_entry(f, 1961, "ANIM_FLAG_DIFF_SPEC_NORM_3_LM", flag_res.material, true);
  write_draw_manifest_entry(f, 1962, "ANIM_FLAGPOLE_DIFF_SPEC_1_LM", pole_res.material, false);
  std::fprintf(f, "  ],\n  \"dedup_checks\": []\n}\n");
  std::fclose(f);
  return 0;
}

size_t count_nonterrain_real_bundle_slots(
    const fh1::RmbMaterial& m, const std::string& eff, const std::vector<uint32_t>* tlist,
    const fh1::PvsObjectTable& pvs, const std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>>& bundle_dims) {
  if (!tlist || eff.rfind("H_BLND", 0) == 0 || eff.rfind("H_VBLND", 0) == 0) return 0;
  size_t hits = 0;
  for (size_t sl = 1; sl < std::min<size_t>(m.slots.size(), 8u); ++sl) {
    const int32_t sv = m.slots[sl];
    if (sv < 0 || size_t(sv) >= tlist->size()) continue;
    const uint32_t rec = (*tlist)[size_t(sv)];
    if (rec >= pvs.textures.size()) continue;
    const uint8_t ty = pvs.textures[rec].type;
    if (ty != fh1::kPvsTextureNone && ty != fh1::kPvsTexturePlaceholder) continue;
    auto it = bundle_dims.find(rec);
    if (it != bundle_dims.end() && (it->second.first > 4u || it->second.second > 4u)) ++hits;
  }
  return hits;
}

int audit_colorado_corpus(const char* game_root) {
  namespace fs = std::filesystem;
  const fs::path root(game_root);
  const fs::path pvs_path = root / "media/tracks/colorado/Ribbon_00/Colorado_00.pvs";
  const fs::path zip_path = root / "media/tracks/colorado/bin.zip";
  std::ifstream pvs_in(pvs_path, std::ios::binary);
  if (!pvs_in) {
    std::fprintf(stderr, "cannot open %s\n", pvs_path.string().c_str());
    return 1;
  }
  std::vector<uint8_t> pvs_bytes((std::istreambuf_iterator<char>(pvs_in)), {});
  fh1::PvsObjectTable pvs{};
  std::string err;
  if (!fh1::parse_object_table(pvs_bytes, pvs, &err)) {
    std::fprintf(stderr, "parse_object_table failed: %s\n", err.c_str());
    return 1;
  }
  auto zip = fh1::Archive::open(zip_path, &err);
  if (!zip) {
    std::fprintf(stderr, "open bin.zip failed: %s\n", err.c_str());
    return 1;
  }
  std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> bundle_dims;
  std::unordered_set<std::string> seen_bundles, seen_rmbs;
  for (const auto& mem : zip->members()) {
    if (!mem.name.ends_with(".bundle") || !seen_bundles.insert(mem.name).second) continue;
    const auto rr = zip->read(mem);
    std::vector<fh1::BundleEntry> entries;
    if (!rr.ok() || !fh1::parse_bundle(rr.data, entries, nullptr)) continue;
    for (const auto& e : entries) bundle_dims.emplace(e.record, std::make_pair(e.width, e.height));
  }
  size_t bundle_real = 0, bundle_stub = 0;
  for (const auto& [rec, wh] : bundle_dims) {
    if (wh.first > 4u || wh.second > 4u)
      ++bundle_real;
    else
      ++bundle_stub;
  }
  size_t rmb_total = 0, rmb_geo_fail = 0, rmb_mat_fail = 0, rmb_uv_mismatch = 0;
  size_t sub_total = 0, sub_no_mat = 0, sub_unknown_layout = 0, nonterrain_real_bundle_slots = 0;
  for (const auto& mem : zip->members()) {
    if (!mem.name.ends_with(".rmb.bin") || !seen_rmbs.insert(mem.name).second) continue;
    ++rmb_total;
    const auto rr = zip->read(mem);
    if (!rr.ok()) {
      ++rmb_geo_fail;
      continue;
    }
    fh1::RenderModel model;
    if (!fh1::parse_render_model(rr.data, model, nullptr)) {
      ++rmb_geo_fail;
      continue;
    }
    if (!fh1::parse_render_materials(rr.data, model, nullptr)) {
      ++rmb_mat_fail;
      continue;
    }
    size_t nsubs = 0;
    for (const auto& o : model.objects) nsubs += o.submeshes.size();
    if (!model.uv_offset_scale.empty() && model.uv_offset_scale.size() != nsubs) ++rmb_uv_mismatch;
    const size_t dot = mem.name.find('.');
    const unsigned long member = dot != std::string::npos ? std::strtoul(mem.name.c_str() + dot + 1, nullptr, 10) : 0;
    const std::vector<uint32_t>* tlist =
        (member >= 1 && member - 1 < pvs.model_textures.size()) ? &pvs.model_textures[member - 1] : nullptr;
    for (const auto& o : model.objects) {
      for (const auto& s : o.submeshes) {
        ++sub_total;
        if (s.material_index >= model.materials.size()) {
          ++sub_no_mat;
          continue;
        }
        const auto& m = model.materials[s.material_index];
        const std::string& eff = model.effects[m.effect];
        if (!fh1::rmb_vertex_layout(eff, o.stride).known) ++sub_unknown_layout;
        nonterrain_real_bundle_slots += count_nonterrain_real_bundle_slots(m, eff, tlist, pvs, bundle_dims);
      }
    }
  }
  std::printf(
      "CORPUS_AUDIT: rmbs=%zu geo_fail=%zu mat_fail=%zu uv_mismatch=%zu subs=%zu no_mat=%zu unknown_layout=%zu "
      "bundles=%zu(real=%zu,stub=%zu) nonterrain_real_bundle_slots=%zu\n",
      rmb_total, rmb_geo_fail, rmb_mat_fail, rmb_uv_mismatch, sub_total, sub_no_mat, sub_unknown_layout,
      bundle_dims.size(), bundle_real, bundle_stub, nonterrain_real_bundle_slots);
  return 0;
}

int audit_pgeo_corpus(const char* game_root) {
  namespace fs = std::filesystem;
  const fs::path root(game_root);
  std::string err;
  auto ar = fh1::Archive::open(root / "media/animatedobjects.zip", &err);
  if (!ar) {
    std::fprintf(stderr, "open animatedobjects.zip failed: %s\n", err.c_str());
    return 1;
  }
  size_t total = 0, kind4 = 0, kind5 = 0, parse_fail = 0, zero_sm = 0;
  size_t sm_total = 0, sm_no_uv = 0, sm_bad_tex = 0;
  for (const auto& m : ar->members()) {
    if (!m.name.ends_with(".pgeo") && !m.name.ends_with(".PGEO")) continue;
    ++total;
    const auto rd = ar->read(m);
    world::AnimatedPgeoObject obj{};
    if (!rd.ok() || !world::parse_animated_pgeo(rd.data, obj, true)) {
      ++parse_fail;
      continue;
    }
    if (obj.kind == 5u) {
      ++kind5;
      continue;
    }
    if (obj.kind == 4u) ++kind4;
    if (obj.submeshes.empty()) {
      ++zero_sm;
      std::printf("  ZERO_SM: %s (kind=%u geom=%u gr2=%u tex=%zu)\n", obj.name.c_str(), obj.kind, obj.geom_bytes,
                  obj.gr2_bytes, obj.textures.size());
      continue;
    }
    size_t obj_no_uv = 0, obj_bad_tex = 0;
    for (const auto& sm : obj.submeshes) {
      ++sm_total;
      if (!sm.has_uvs) {
        ++sm_no_uv;
        ++obj_no_uv;
      }
      if (sm.tex_index < 0 || size_t(sm.tex_index) >= obj.textures.size()) {
        ++sm_bad_tex;
        ++obj_bad_tex;
      }
    }
    if (obj_no_uv > 0 || obj_bad_tex > 0 || obj.category == world::AnimatedPgeoCategory::kWindmill ||
        obj.category == world::AnimatedPgeoCategory::kAircraft ||
        obj.category == world::AnimatedPgeoCategory::kFerrisWheel) {
      std::printf("  PGEO: %-36s cat=%u subs=%2zu tex=%2zu no_uv=%zu bad_tex=%zu\n", obj.name.c_str(),
                  unsigned(obj.category), obj.submeshes.size(), obj.textures.size(), obj_no_uv, obj_bad_tex);
    }
  }
  std::printf("PGEO_AUDIT: total=%zu kind4=%zu kind5=%zu parse_fail=%zu zero_sm=%zu subs=%zu no_uv=%zu bad_tex=%zu\n",
              total, kind4, kind5, parse_fail, zero_sm, sm_total, sm_no_uv, sm_bad_tex);
  return 0;
}

std::string read_repo_text(const char* rel_path) {
  namespace fs = std::filesystem;
  fs::path p(rel_path);
  for (int up = 0; up < 5 && !fs::exists(p); ++up) p = fs::path("..") / p;
  std::ifstream in(p, std::ios::binary);
  if (!in) return {};
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

struct ShaderContractAudit {
  bool ok = true;
  std::string offending_family;
};

ShaderContractAudit audit_bitflag_uniqueness(const std::vector<std::pair<std::string, uint32_t>>& named_bits) {
  uint32_t used = 0u;
  for (const auto& [name, bit] : named_bits) {
    if (bit == 0u || (bit & (bit - 1u)) != 0u || (used & bit) != 0u) {
      return {false, "world_frag_bitflag_collision:" + name};
    }
    used |= bit;
  }
  return {true, {}};
}

ShaderContractAudit audit_lamp_cover_transmittance(std::array<float, 3> trans_rgb) {
  // Retail PS#287 on a ruby-red taillight LightsSampler texel (0.12, 0.005, 0.004) must preserve
  // deep red hue (R/G >= 3.0) and never wash out to clear neutral gray.
  if (trans_rgb[1] <= 0.0f || (trans_rgb[0] / trans_rgb[1]) < 3.0f || trans_rgb[1] > 0.20f) {
    return {false, "car_lamp_cover_ps287_chroma_washout"};
  }
  return {true, {}};
}

void test_p8_world_frag_zero_overloaded_bitflags() {
  const std::string wf = read_repo_text("apps/carview/shaders/world_frag.glsl");
  check(!wf.empty(), "world_frag.glsl readable for P8a shader contract audit");
  if (!wf.empty()) {
    check(wf.find("kFlagRoadNoise = kFlagDecalNoise") == std::string::npos,
          "world_frag.glsl must not alias kFlagRoadNoise onto kFlagDecalNoise");
    check(wf.find("kFlagRoadModulate = kFlagWaterNormalB") == std::string::npos,
          "world_frag.glsl must not alias kFlagRoadModulate onto kFlagWaterNormalB");
    check(wf.find("kFlagDriver = kFlagWaterNormalB") == std::string::npos,
          "world_frag.glsl must not alias kFlagDriver onto kFlagWaterNormalB");
  }
  // Mandatory negative control: injecting a bitflag collision must fail and name the collision.
  const auto neg_collide = audit_bitflag_uniqueness(
      {{"kWmfRoadModulate", world::kWmfRoadModulate}, {"kWmfInjectedCollide", world::kWmfRoadModulate}});
  check(!neg_collide.ok && neg_collide.offending_family.find("world_frag_bitflag_collision") != std::string::npos,
        "negative control: injected bitflag collision must fail and name world_frag_bitflag_collision");

  // Verify all dedicated WorldMaterialConstants::shader_flags bits are pairwise disjoint.
  const auto wmf_unique = audit_bitflag_uniqueness({
      {"kWmfSpecIsNormB", world::kWmfSpecIsNormB},
      {"kWmfSplatGreen", world::kWmfSplatGreen},
      {"kWmfFoliage", world::kWmfFoliage},
      {"kWmfNm1Only", world::kWmfNm1Only},
      {"kWmfWaterCube", world::kWmfWaterCube},
      {"kWmfDecalMask", world::kWmfDecalMask},
      {"kWmfRefl", world::kWmfRefl},
      {"kWmfHasLmParams", world::kWmfHasLmParams},
      {"kWmfInterior", world::kWmfInterior},
      {"kWmfRoadModulate", world::kWmfRoadModulate},
      {"kWmfAddScroll", world::kWmfAddScroll},
      {"kWmfHasC5Spec", world::kWmfHasC5Spec},
      {"kWmfHasRoadC4", world::kWmfHasRoadC4},
      {"kWmfRoadBlend", world::kWmfRoadBlend},
      {"kWmfVblndOvly", world::kWmfVblndOvly},
      {"kWmfHasWaterConst", world::kWmfHasWaterConst},
      {"kWmfHasNormalStr", world::kWmfHasNormalStr},
      {"kWmfTreeTrunkBend", world::kWmfTreeTrunkBend},
      {"kWmfTreeLeafFlutter", world::kWmfTreeLeafFlutter},
      {"kWmfVblndOpac", world::kWmfVblndOpac},
      {"kWmfBuntingWave", world::kWmfBuntingWave},
      {"kWmfAnimFlagWave", world::kWmfAnimFlagWave},
      {"kWmfWaterNormalB", world::kWmfWaterNormalB},
      {"kWmfRoadNoise", world::kWmfRoadNoise},
      {"kWmfDecalNoise", world::kWmfDecalNoise},
      {"kWmfFm3RoadModulate", world::kWmfFm3RoadModulate},
  });
  check(wmf_unique.ok, "all WorldMaterialConstants::shader_flags bits must be pairwise disjoint");

  // Verify dedicated non-colliding flags on LAKE_* / H_ROAD_* / H_VBLND_DECAL*.
  std::array<uint32_t, 8> slots{};
  slots.fill(world::kNoTexture);
  slots[0] = 10u;
  slots[1] = 11u;
  slots[2] = 12u;
  slots[6] = 16u;
  const world::TrackMaterialSettings ts{};
  const auto lake_ok = world::resolve_effect_material("LAKE_ANIM_NORM_OPAC_REFL_3", slots, slots, {}, ts, 0u);
  check(lake_ok.material.layer_b == 12u && (lake_ok.material.mat_consts.shader_flags & world::kWmfWaterNormalB) != 0u,
        "LAKE_* binds layer_b and sets kWmfWaterNormalB");
  const auto road_ok = world::resolve_effect_material("H_ROAD_DIFF2_NOISE_MODULATE_AO_LM", slots, slots, {}, ts, 0u);
  check((road_ok.material.mat_consts.shader_flags & (world::kWmfRoadNoise | world::kWmfRoadModulate)) ==
            (world::kWmfRoadNoise | world::kWmfRoadModulate),
        "H_ROAD_*_NOISE_MODULATE sets dedicated kWmfRoadNoise and kWmfRoadModulate");
  const auto decal_ok = world::resolve_effect_material("H_VBLND_DECAL_NOISE_BIAS_LM", slots, slots, {}, ts, 0u);
  check((decal_ok.material.mat_consts.shader_flags & world::kWmfDecalNoise) != 0u,
        "H_VBLND_DECAL_NOISE sets dedicated kWmfDecalNoise");
  // Negative control: dropping slot 2 on LAKE_* must clear layer_b and kWmfWaterNormalB.
  auto slots_drop = slots;
  slots_drop[2] = world::kNoTexture;
  const auto lake_drop =
      world::resolve_effect_material("LAKE_ANIM_NORM_OPAC_REFL_3", slots_drop, slots_drop, {}, ts, 0u);
  check(lake_drop.material.layer_b == world::kNoTexture &&
            (lake_drop.material.mat_consts.shader_flags & world::kWmfWaterNormalB) == 0u,
        "negative control: dropped slot 2 on LAKE_ANIM_NORM_OPAC_REFL_3 leaves layer_b and kWmfWaterNormalB unset");
}

void test_p8_car_lamp_cover_ps287_contract() {
  const std::string sf = read_repo_text("apps/carview/shaders/car_families/car_glass_lamp_family.glsl");
  const std::string cp = read_repo_text("apps/carview/shaders/car_families/car_cockpit_family.glsl");
  check(!sf.empty(), "car_glass_lamp_family.glsl readable for P8b PS#287 contract audit");
  if (!sf.empty()) {
    const size_t p2 = sf.find("vec4 eval_car_lamp_multiply_pass(");
    const size_t p2_end = (p2 != std::string::npos) ? sf.find("bool eval_car_glass_material(", p2) : std::string::npos;
    check(p2 != std::string::npos && p2_end != std::string::npos, "eval_car_lamp_multiply_pass block located");
    if (p2 != std::string::npos && p2_end != std::string::npos) {
      const std::string blk = sf.substr(p2, p2_end - p2);
      check(blk.find("clear_trans") == std::string::npos,
            "kCarPassMode == 2 (glass_mul_) must not use heuristic clear_trans/chroma washout");
      check(blk.find("0.03310") != std::string::npos,
            "kCarPassMode == 2 (glass_mul_) must apply retail PS#287 DarkValues floor (0.03310)");
      check(blk.find("damage_map") != std::string::npos,
            "kCarPassMode == 2 (glass_mul_) must honor retail PS#287 DamageLightsSampler mask");
    }
  }
  // Exact retail PS#287 transmittance on ruby-red taillight LightsSampler texel (0.12, 0.005, 0.004):
  const std::array<float, 3> ps287_red{std::clamp(0.12f + 0.03310f, 0.0f, 1.0f),
                                       std::clamp(0.005f + 0.03310f, 0.0f, 1.0f),
                                       std::clamp(0.004f + 0.03310f, 0.0f, 1.0f)};
  check(audit_lamp_cover_transmittance(ps287_red).ok,
        "retail PS#287 transmittance preserves deep ruby-red taillight lens color");
  // Mandatory negative control: old clear_trans/chroma heuristic washes ruby-red into neutral gray!
  const float chroma = std::clamp((0.12f - 0.004f) * 2.5f, 0.0f, 1.0f);
  const std::array<float, 3> old_heuristic{
      std::lerp(std::lerp(0.92f, 0.45f, 0.35f), std::clamp(0.12f * 0.62f, 0.05f, 1.0f), chroma),
      std::lerp(std::lerp(0.94f, 0.45f, 0.35f), std::clamp(0.005f * 0.62f, 0.05f, 1.0f), chroma),
      std::lerp(std::lerp(0.96f, 0.45f, 0.35f), std::clamp(0.004f * 0.62f, 0.05f, 1.0f), chroma)};
  const auto neg_wash = audit_lamp_cover_transmittance(old_heuristic);
  check(
      !neg_wash.ok && neg_wash.offending_family == "car_lamp_cover_ps287_chroma_washout",
      "negative control: heuristic clear_trans/chroma washout must fail and name car_lamp_cover_ps287_chroma_washout");
  // P8b Pass 2 (retail shaders_v16 PS#288): additive lamp cover reflection must NOT inject
  // non-retail sun specular (cov_spec) and must convert sqrt-space Fresnel into linear HDR (F_cov * F_cov).
  if (!sf.empty()) {
    const size_t p_add = sf.find("if (kIsGlassAdd || ((flags & kFlagCover) != 0u && submat == 8u))");
    const size_t p_add_end = (p_add != std::string::npos) ? sf.find("if (submat == 6u)", p_add) : std::string::npos;
    check(p_add != std::string::npos && p_add_end != std::string::npos, "Pass 2 glass_add block located");
    if (p_add != std::string::npos && p_add_end != std::string::npos) {
      const std::string ablk = sf.substr(p_add, p_add_end - p_add);
      check(ablk.find("cov_spec") == std::string::npos,
            "Pass 2 glass_add (PS#288) must not add non-retail sun specular (cov_spec)");
      check(ablk.find("F_cov * F_cov") != std::string::npos,
            "Pass 2 glass_add (PS#288) must convert sqrt-space Fresnel to linear HDR via F_cov * F_cov");
    }
  }
  // P8c (retail cockpit_headliner #1187/#1190 + PS#318 gauge self-shadowing):
  const std::string sh_cpp = read_repo_text("apps/carview/showroom_shadows.cpp");
  check(!sh_cpp.empty(), "showroom_shadows.cpp readable for P8c cockpit self-shadow contract");
  if (!sh_cpp.empty()) {
    check(sh_cpp.find("!cockpit_camera_active_ && d.cockpit_role >= 0") != std::string::npos,
          "showroom_shadows.cpp must allow cockpit_role >= 0 cabin/binnacle self-shadowing in cockpit camera");
  }
  if (!cp.empty()) {
    check(cp.find("submat == 23u") != std::string::npos &&
              (cp.find("cp_hemi_k = in_cockpit_interior ? 4.0") != std::string::npos ||
               cp.find("cp_hemi_k = in_cockpit_interior ? (is_v11_cp ? 1.0 : 4.0)") != std::string::npos ||
               cp.find("cp_hemi_k = in_cockpit_interior ? (is_v11_cp ? 1.0 : (is_fm4_cp ? 8.0 : 4.0))") !=
                   std::string::npos),
          "car_cockpit_family.glsl must apply retail #1187/#1190 L0 SH ambient * 4.0 on submat == 23u");
  }
  // Negative control: un-squared F_cov=0.27 on linear sky env=3.0 blasts +0.81 white glare (> 0.25 ceiling).
  auto audit_pass2_glare = [](float f_lin, float sky_env_lin) -> ShaderContractAudit {
    return (f_lin * sky_env_lin > 0.25f) ? ShaderContractAudit{false, "car_lamp_cover_ps288_linear_glare"}
                                         : ShaderContractAudit{true, {}};
  };
  const float f_straight = 0.27f;  // mix(0.40, 0.10, pow(0.85, 5))
  check(audit_pass2_glare(f_straight * f_straight, 3.0f).ok,
        "linearized PS#288 F_cov^2 keeps straight-on lamp cover sheen subtle");
  const auto neg_glare = audit_pass2_glare(f_straight, 3.0f);
  check(!neg_glare.ok && neg_glare.offending_family == "car_lamp_cover_ps288_linear_glare",
        "negative control: un-squared sqrt-space Fresnel in linear HDR must fail and name "
        "car_lamp_cover_ps288_linear_glare");
}

void test_slice6a_tree_fxobj_parity() {
  const std::array<uint32_t, 8> slots = {10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u};
  const world::TrackMaterialSettings ts{};
  // Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD_NOANIM (74/81 Colorado mats): vc[] starts at c3 (vc360_3..9).
  const std::vector<std::array<float, 4>> tree_pc = {{1.0f, 1.0f, 0.0f, 0.0f}};
  const std::array<std::array<float, 4>, 7> tree_vc = {{
      {1.0f, 0.0f, 0.0f, 0.0f},     // vc360_3: amb_w = 1.0
      {0.5f, 0.0f, 0.0f, 0.0f},     // vc360_4: sun_w = 0.5
      {6.8f, 50.0f, 500.0f, 1.0f},  // vc360_5: canopy_center_y = 6.8 m
      {4.0f, 65.0f, 45.0f, 0.0f},   // vc360_6
      {1.2f, 0.0f, 0.0f, 13.0f},    // vc360_7: branch sway
      {0.1f, 0.1f, 0.1f, 0.6f},     // vc360_8: ao_strength = 0.6
      {10.0f, 0.8f, 0.0f, 0.0f},    // vc360_9: ao_y_scale = 10.0, ao_radius = 0.8 m
  }};
  const auto tr =
      world::resolve_effect_material("TREE_DIFF_OPAC_DIRLIGHT_2_2SD_NOANIM", slots, slots, tree_pc, ts, 0u, tree_vc);
  const auto& mc = tr.material.mat_consts;
  check((mc.shader_flags & world::kWmfFoliage) != 0u, "TREE_*_NOANIM sets kWmfFoliage");
  check((mc.shader_flags & world::kWmfTreeLeafFlutter) == 0u, "TREE_*_NOANIM stays static (no flutter flag)");
  check(std::fabs(mc.c1[0] - 1.0f) < 1e-4f && std::fabs(mc.c1[1] - 0.5f) < 1e-4f,
        "TREE_* preserves vc360_3.x amb_w & vc360_4.x sun_w");
  check(std::fabs(mc.c1[2] - 6.8f) < 1e-4f && std::fabs(mc.c1[3] - 10.0f) < 1e-4f,
        "TREE_* preserves vc360_5.x canopy_center_y & vc360_9.x ao_y_scale");
  check(std::fabs(mc.c5[2] - 0.8f) < 1e-4f && std::fabs(mc.c5[3] - 0.6f) < 1e-4f,
        "Slice 4: TREE_* preserves vc360_9.y ao_radius in c5.z & vc360_8.w ao_strength in c5.w");

  // Retail DIFF_TREEBEND_1_NOANIM (52/58 Colorado mats): vc[0]=vc360_3, vc[1]=vc360_4, pc[1..3]=amb/sun/height_pow.
  const std::vector<std::array<float, 4>> trunk_pc = {
      {1.0f, 1.0f, 1.0f, 0.0f},
      {0.9f, 0.0f, 0.0f, 0.0f},
      {0.8f, 0.0f, 0.0f, 0.0f},
      {10.0f, 0.8f, 0.0f, 0.0f},
  };
  const std::array<std::array<float, 4>, 2> trunk_vc = {{
      {0.0f, 0.0f, 9.73f, 10.0f},  // vc360_3.z = height_scale, vc360_3.w = ao_center_y
      {0.5f, 1.0f, 5.0f, 0.0f},    // vc360_4.x = ao_str, vc360_4.y = ao_y_scale, vc360_4.z = ao_radius
  }};
  const auto tk = world::resolve_effect_material("DIFF_TREEBEND_1_NOANIM", slots, slots, trunk_pc, ts, 0u, trunk_vc);
  const auto& tmc = tk.material.mat_consts;
  check(std::fabs(tmc.c1[0] - 0.9f) < 1e-4f && std::fabs(tmc.c1[1] - 0.8f) < 1e-4f,
        "DIFF_TREEBEND preserves pc1/pc2 amb_w & sun_w");
  check(std::fabs(tmc.c1[2] - 10.0f) < 1e-4f && std::fabs(tmc.c1[3] - 1.0f) < 1e-4f &&
            std::fabs(tmc.c5[2] - 5.0f) < 1e-4f && std::fabs(tmc.c5[3] - 0.5f) < 1e-4f,
        "DIFF_TREEBEND preserves vc360_3.w ao_center_y, vc360_4.y ao_y_scale, vc360_4.z ao_radius, vc360_4.x ao_str");
  check(std::fabs(tmc.c4[2] - 9.73f) < 1e-4f && std::fabs(tmc.c3[1] - 0.8f) < 1e-4f,
        "Slice 4: DIFF_TREEBEND preserves vc360_3.z height_scale and pc3.y height_pow");

  auto audit_tree_shaders = [](const std::string& tr_src, const std::string& fol_src,
                               const std::string& sh_src) -> ShaderContractAudit {
    if (sh_src.find("0.75") == std::string::npos || sh_src.find("kFlagGrass") == std::string::npos) {
      return {false, "tree_shadow_cutoff_too_dense"};
    }
    if (tr_src.find("vec3(0.24)") != std::string::npos || tr_src.find("vec3(0.26)") != std::string::npos) {
      return {false, "tree_kcoverage_washout_floor"};
    }
    if (tr_src.find("tree_xz + vec3(up) * dy_c") == std::string::npos) {
      return {false, "tree_missing_3d_spherical_canopy_normal"};
    }
    const bool has_ao_c5z = tr_src.find("wmat.c5.z") != std::string::npos ||
                            tr_src.find("world_materials[mat_idx].c5.z") != std::string::npos;
    if (tr_src.find("ao_1 * ao_1") == std::string::npos || !has_ao_c5z)
      return {false, "tree_missing_3d_ellipsoidal_ao_sq"};
    if (tr_src.find("flag_c0x + (1.0 - flag_c0x)") == std::string::npos) {
      return {false, "anim_flag_missing_retail_backlit_transmittance"};
    }
    if (fol_src.find("2.0 * max(v_colour.rgb, vec3(0.0))") == std::string::npos ||
        fol_src.find("1.85 * bb_tint") != std::string::npos) {
      return {false, "billboard_tint_divergence"};
    }
    // Retail Draw #1411/#1733 (kind-7 CProceduralModels tree billboards) PS has ZERO ShadowMaskSamp (s13)
    // sampling; calling sun_shadow() inside eval_world_tree_billboard self-shadows against X-card proxies.
    const size_t bb_pos = fol_src.find("eval_world_tree_billboard(");
    const size_t bb_end =
        (bb_pos != std::string::npos) ? fol_src.find("eval_world_proc_vegetation(", bb_pos) : std::string::npos;
    if (bb_pos != std::string::npos && bb_end != std::string::npos) {
      const std::string bb_blk = fol_src.substr(bb_pos, bb_end - bb_pos);
      if (bb_blk.find("sun_shadow(") != std::string::npos) {
        return {false, "billboard_self_shadow_regression"};
      }
      if (bb_blk.find("0.40 + 0.60 * max(dot(bb_n, bb_sun), 0.0)") == std::string::npos ||
          bb_blk.find("frame.ambient_color.rgb") == std::string::npos) {
        return {false, "billboard_missing_retail_draw1733_lighting"};
      }
    }
    if (tr_src.find("if (!is_3d_tree && !is_bb_shadow") == std::string::npos) {
      return {false, "billboard_fallback_path_self_shadow"};
    }
    return {true, {}};
  };
  const std::string tr_src = read_repo_text("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string fol_src = read_repo_text("apps/carview/shaders/world_families/world_foliage_family.glsl");
  const std::string sh_src = read_repo_text("apps/carview/shaders/shadow.frag");
  const auto r = audit_tree_shaders(tr_src, fol_src, sh_src);
  check(r.ok, r.offending_family.c_str());
  // Negative controls.
  const auto nc1 = audit_tree_shaders(tr_src, fol_src, "a < 0.42");
  check(!nc1.ok && nc1.offending_family == "tree_shadow_cutoff_too_dense",
        "negative control: 0.42 tree shadow cutoff must fail");
  const auto nc2 = audit_tree_shaders("vec3(0.24)", fol_src, sh_src);
  check(!nc2.ok && nc2.offending_family == "tree_kcoverage_washout_floor",
        "negative control: 0.24 kCoverage floor must fail");
  const auto nc3 = audit_tree_shaders(tr_src, "1.85 * bb_tint", sh_src);
  check(!nc3.ok && nc3.offending_family == "billboard_tint_divergence",
        "negative control: 1.85 * bb_tint divergence must fail");
  const auto nc4 = audit_tree_shaders("tree_rel_h", fol_src, sh_src);
  check(!nc4.ok && nc4.offending_family == "tree_missing_3d_spherical_canopy_normal",
        "negative control: 2D flat canopy normal must fail");
  const auto nc5 = audit_tree_shaders("tree_xz + vec3(up) * dy_c", fol_src, sh_src);
  check(!nc5.ok && nc5.offending_family == "tree_missing_3d_ellipsoidal_ao_sq",
        "negative control: missing 3D ellipsoidal ao^2 must fail");
  const auto nc6 = audit_tree_shaders("tree_xz + vec3(up) * dy_c; ao_1 * ao_1; wmat.c5.z;", fol_src, sh_src);
  check(!nc6.ok && nc6.offending_family == "anim_flag_missing_retail_backlit_transmittance",
        "negative control: missing ANIM_FLAG retail backlit transmittance must fail");
  const std::string bad_bb =
      "2.0 * max(v_colour.rgb, vec3(0.0)); eval_world_tree_billboard( sun_shadow(v_position); "
      "eval_world_proc_vegetation(";
  const auto nc7 = audit_tree_shaders(tr_src, bad_bb, sh_src);
  check(!nc7.ok && nc7.offending_family == "billboard_self_shadow_regression",
        "negative control: injecting sun_shadow into eval_world_tree_billboard must fail");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc >= 3 && std::strcmp(argv[1], "--dump-manifest") == 0) {
    return dump_p0_p1_manifest(argv[2]);
  }
  if (argc >= 3 && std::strcmp(argv[1], "--audit-corpus") == 0) {
    return audit_colorado_corpus(argv[2]);
  }
  if (argc >= 3 && std::strcmp(argv[1], "--audit-pgeo") == 0) {
    return audit_pgeo_corpus(argv[2]);
  }
  test_lake_water_constants();
  test_blnd_and_road_flags();
  test_tangent_oct_roundtrip();
  test_material_table_dedup();
  test_gr2_v7_parser();
  test_p8_world_frag_zero_overloaded_bitflags();
  test_p8_car_lamp_cover_ps287_contract();
  test_slice6a_tree_fxobj_parity();
  if (g_fail != 0) {
    std::fprintf(stderr, "world_material_constants_tests: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("world_material_constants_tests: PASS\n");
  return 0;
}
