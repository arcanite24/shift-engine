// Unit tests for Pillar 2 Shared Graphics Core:
// 1. PGEO billboard File-Frame -> Game-Frame Z negation, axis negation, near/far filtering & fade=2
// 2. PlacedLodDeduplicator sibling sub-object retention (tree trunk + canopy) vs coarser LOD suppression
// 3. world_backend_render_source material packing (anim_flag, bark/trunk opacity, anchor, road/emissive/far)
// 4. session_post vignette opacity (min==max==1.0) & desaturate monochrome-washout protection
// 5. tod_post_sync Fog_Templates.xml multiplier application, tunnel/sun bounds & wind normalization
// 6. WorldPropsOverlay ocean horizon alpha fade (no fogless dark band) & VFS carlight resolution

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "drive_cli.h"
#include "fh2_pgeo_billboards.h"
#include "pgeo_anim_bridge.h"
#include "render/contact_shadow.h"
#include "render/showroom_vfs_assets.h"
#include "render/tod_post_sync.h"
#include "render/world_lights.h"
#include "render/world_props_overlay.h"
#include "renderer.h"
#include "runtime/session_post.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "titles/shared/vfs_carbin_bake.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/material_profile.h"
#include "world/sky_lighting.h"
#include "world/tod.h"
#include "world/world.h"
#include "world/world_backend.h"
#include "world/world_pvs.h"
#include "world_backend_lod.h"
#include "world_pvs_lod_order0_checks.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

bool near_f(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

class StubWorldBackend final : public world::IWorldBackend {
 public:
  world::WorldKind kind() const override { return world::WorldKind::kOpenWorld; }
  const world::WorldManifest& manifest() const override { return manifest_; }
  bool loaded() const override { return true; }
  const world::ICollisionWorld& collision() const override { return collision_; }
  const world::WorldBounds& bounds() const override { return bounds_; }
  const world::CircuitTrackLighting& lighting() const override { return lighting_; }
  std::span<const world::WorldTriangle> scenery_triangles() const override { return {}; }
  std::string summary() const override { return "stub"; }

  bool read_world_texture(uint32_t tex_record_id, std::string_view /*member_hint*/, ft360::WorldTexture& out,
                          std::string* /*error*/) const override {
    if (tex_record_id == 0u) return false;
    out = ft360::WorldTexture{};
    out.width = 4;
    out.height = 4;
    out.levels = 1;
    out.blocks.format = fh1::XdsBlockFormat::kRgba8;
    fh1::XdsBlockLevel lvl{};
    lvl.width = 4;
    lvl.height = 4;
    lvl.blocks.assign(4u * 4u * 4u, 255u);
    if (tex_record_id == 19u) lvl.blocks[3] = 0;  // billboard cutout
    out.blocks.levels.push_back(std::move(lvl));
    return true;
  }

 private:
  world::WorldManifest manifest_{};
  world::MeshCollisionWorld collision_{};
  world::WorldBounds bounds_{};
  world::CircuitTrackLighting lighting_{};
};

world::WorldVisualBatch make_quad_batch(const std::array<float, 3>& origin, float size) {
  world::WorldVisualBatch b{};
  b.vertices.resize(4);
  b.vertices[0].pos = {origin[0] - size, origin[1], origin[2] - size};
  b.vertices[1].pos = {origin[0] + size, origin[1], origin[2] - size};
  b.vertices[2].pos = {origin[0] + size, origin[1] + size * 2.0f, origin[2] + size};
  b.vertices[3].pos = {origin[0] - size, origin[1] + size * 2.0f, origin[2] + size};
  b.indices = {0u, 1u, 2u, 0u, 2u, 3u};
  b.aabb_min = {origin[0] - size, origin[1], origin[2] - size};
  b.aabb_max = {origin[0] + size, origin[1] + size * 2.0f, origin[2] + size};
  return b;
}

void test_pgeo_crowd_preserves_authored_spectators() {
  fh1::PgeoTile tile{};
  tile.kind = 3u;
  tile.name = "crowd_hub";
  tile.box_min = {10.0f, 3.0f, -19.0f};
  tile.box_max = {12.0f, 4.0f, -17.0f};
  tile.crowd_chars = {
      {{10.0f, 3.0f, -19.0f}, 0.0f, 0u},
      {{11.0f, 4.0f, -17.0f}, 1.5707963f, 2u},
      {{12.0f, 3.0f, -19.0f}, 0.0f, 0u},
  };
  world::StreamedPgeoExtras extras;
  world::collect_pgeo_extra_tile(tile, 10.0, -19.0, 125.0, {}, extras);
  world::publish_streamed_pgeo_extras(std::move(extras));
  const world::SpectatorCatalog catalog{};
  std::vector<world::AnimatedWorldPlacement> placements;
  std::vector<world::CrowdCluster> crowds(1);
  CHECK(world::sync_streamed_pgeo_to_anim_state(&catalog, catalog, placements, crowds));
  CHECK(crowds.size() == 4u);
  if (crowds.size() == 4u) {
    for (size_t i = 0; i < tile.crowd_chars.size(); ++i) {
      CHECK(crowds[i + 1u].origin == tile.crowd_chars[i].position);
      CHECK(crowds[i + 1u].count == 1 && crowds[i + 1u].spacing == 0.0f);
    }
    // Retail Spectators.xml crowdclass indices: flags=0 -> Sit, flags=2 -> Barrier (standing -> GigCheer01 fallback).
    CHECK(crowds[1].crowdclass == "Sit" && crowds[2].crowdclass == "GigCheer01");
    CHECK(std::fabs(crowds[2].face_x - 1.0f) < 1e-5f && std::fabs(crowds[2].face_z) < 1e-5f);
  }

  world::publish_streamed_pgeo_extras({});
  CHECK(world::sync_streamed_pgeo_to_anim_state(&catalog, catalog, placements, crowds));
  CHECK(crowds.size() == 1u);
}

void test_pgeo_billboard_z_negation_and_filters() {
  fh1::PvsObjectTable pvs{};
  fh1::PvsTexture tex{};
  tex.id = 0x12345678u;
  tex.type = fh1::kPvsTextureBix;
  pvs.textures.push_back(tex);

  fh1::PgeoTile tile{};
  tile.box_min = {100.0f, 10.0f, -5100.0f};
  tile.box_max = {300.0f, 50.0f, -4900.0f};
  tile.references.push_back({0u, 0u});
  fh1::PgeoGroup grp{};
  grp.key = 0u;
  tile.groups.push_back(grp);

  // Valid billboard at z = -5100 + 100 = -5000 (consistent with props.cpp tile.box_min + bb.base).
  fh1::PgeoBillboard valid_bb{};
  valid_bb.group = 0u;
  valid_bb.base = {25.0f, 2.0f, 100.0f};
  valid_bb.axis = {0.0f, 0.8f, 0.6f};
  valid_bb.half_width = 4.0f;
  valid_bb.height = 10.0f;
  valid_bb.near = 60.0f;
  valid_bb.far = 900.0f;
  valid_bb.tint = {128, 128, 128, 255};
  tile.billboards.push_back(valid_bb);

  // Invalid billboard with near > far (must be filtered out).
  fh1::PgeoBillboard bad_range = valid_bb;
  bad_range.near = 1200.0f;
  bad_range.far = 200.0f;
  tile.billboards.push_back(bad_range);

  // Invalid billboard with NaN far (must be filtered out).
  fh1::PgeoBillboard nan_bb = valid_bb;
  nan_bb.far = std::numeric_limits<float>::quiet_NaN();
  tile.billboards.push_back(nan_bb);

  world::PgeoBillboardCollector collector;
  collector.append_tile(tile, pvs, 125.0, -5000.0, 1500.0);
  std::vector<world::WorldVisualBatch> batches;
  collector.flush_into(batches);

  CHECK(collector.emitted_sprites == 1u);
  CHECK(batches.size() == 1u);
  if (!batches.empty()) {
    const auto& b = batches[0];
    CHECK(b.layers == 4u);
    CHECK(b.lod_tier == 2u);
    CHECK(b.vertices.size() == 4u);
    CHECK(near_f(b.vertices[0].pos[0], 125.0f));
    CHECK(near_f(b.vertices[0].pos[1], 12.0f));
    CHECK(near_f(b.vertices[0].pos[2], -5000.0f));
    CHECK(near_f(b.vertices[0].normal[1], 0.8f));
    CHECK(near_f(b.vertices[0].normal[2], 0.6f));
  }
}

void test_world_lod_coverage_between_recenters() {
  fh1::PvsObjectTable table;
  table.objects.resize(1);
  table.objects[0].member = 1;
  table.objects[0].field_6 = world::pvs_flags::kLod0;
  table.model_lists_zero_based = false;
  table.model_obbs.resize(1);
  table.model_obbs[0].values = {1, 0, 0, 0, 1, 0, 0, 0, 1, 140, 0, 0, 10, 1, 10};
  fh1data::PvszPlacement pl{};
  pl.distances = {100, 1000, 8000};
  const std::array<double, 3> focus{};
  CHECK(!world::pvs_placement_visible_main(table, 0, pl, focus));
  CHECK(!world::pvs_placement_visible_main(table, 0, pl, focus, 30));
  CHECK(world::pvs_placement_visible_main(table, 0, pl, focus, 31));
  pl.position[0] = 1;
  CHECK(!world::pvs_placement_visible_main(table, 0, pl, focus, 30));
  CHECK(world::pvs_placement_visible_main(table, 0, pl, focus, 32));
  pl.position[0] = 0;
  table.objects[0].field_4 = world::pvs_flags::kShadowOnly >> 16;
  CHECK(!world::pvs_placement_visible_main(table, 0, pl, focus, 120));
}

void test_placed_lod_deduplicator_keeps_trunk_and_canopy() {
  fh1::PvsObjectTable pvs{};
  pvs.objects.resize(3);
  // oid 0: tree trunk LOD0 (field_2 = +1 points to sibling canopy at same LOD0 rank).
  pvs.objects[0].member = 500u;
  pvs.objects[0].field_2 = 1;
  pvs.objects[0].field_6 = static_cast<uint16_t>(world::pvs_flags::kLod0);
  // oid 1: tree canopy LOD0 (field_2 = +1 points to coarser LOD2 at oid 2).
  pvs.objects[1].member = 501u;
  pvs.objects[1].field_2 = 1;
  pvs.objects[1].field_6 = static_cast<uint16_t>(world::pvs_flags::kLod0);
  // oid 2: canopy LOD2 (coarser tier of oid 1).
  pvs.objects[2].member = 502u;
  pvs.objects[2].field_2 = 0;
  pvs.objects[2].field_6 = static_cast<uint16_t>(world::pvs_flags::kLod2);

  fh1::Placement pl{};
  pl.linear = {{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};
  pl.offset = {10.0, 0.0, 20.0};

  world::PlacedLodDeduplicator dedup;
  std::vector<world::PlacedPropWork> items;
  CHECK(dedup.try_add(pvs, 500u, 0u, 10.0, 0.0, -20.0, 0.0, 0.0, 200.0, pl, items));
  CHECK(dedup.try_add(pvs, 501u, 1u, 10.0, 0.0, -20.0, 0.0, 0.0, 200.0, pl, items));
  // Coarser LOD2 at the same chain must be suppressed.
  CHECK(!dedup.try_add(pvs, 502u, 2u, 10.0, 0.0, -20.0, 0.0, 0.0, 200.0, pl, items));
  CHECK(items.size() == 2u);

  // accept_emitted_rmb keeps distinct sub-object material groups (bark vs canopy) at the same LOD00.
  fh1::RenderModel trunk_rmb{};
  fh1::RmbObject trunk_obj{};
  trunk_obj.name = "Tree_Cypress_LOD00";
  trunk_obj.vertex_count = 16;
  trunk_obj.stride = 16;
  fh1::RmbSubmesh trunk_sub{};
  trunk_sub.material = "cypress_bark";
  trunk_obj.submeshes.push_back(trunk_sub);
  trunk_rmb.objects.push_back(trunk_obj);

  fh1::RenderModel canopy_rmb{};
  fh1::RmbObject canopy_obj{};
  canopy_obj.name = "Tree_Cypress_LOD00";
  canopy_obj.vertex_count = 16;
  canopy_obj.stride = 16;
  fh1::RmbSubmesh canopy_sub{};
  canopy_sub.material = "cypress_leaves";
  canopy_obj.submeshes.push_back(canopy_sub);
  canopy_rmb.objects.push_back(canopy_obj);

  fh1::RenderModel canopy_lod2 = canopy_rmb;
  canopy_lod2.objects[0].name = "Tree_Cypress_LOD02";

  CHECK(dedup.accept_emitted_rmb(20, -40, trunk_rmb, false, nullptr));
  CHECK(dedup.accept_emitted_rmb(20, -40, canopy_rmb, false, nullptr));
  CHECK(!dedup.accept_emitted_rmb(20, -40, canopy_lod2, false, nullptr));
}

void test_indexed_world_matches_expanded_corners() {
  StubWorldBackend backend;
  auto smooth = make_quad_batch({100.f, 4.f, -320.f}, 1.f);
  smooth.indices.insert(smooth.indices.end(), {3u, 4u, 0u});  // discard invalid triangle
  smooth.vertices[0].uv0 = {0.25f, 0.75f};
  auto flat = make_quad_batch({150.f, 4.f, -320.f}, 1.f);
  flat.vertices[2].pos[1] += 2.f;
  for (auto& v : flat.vertices) v.normal = {};
  auto tree = make_quad_batch({170.f, 4.f, -320.f}, 1.f);
  tree.tex_record_id = 19;
  tree.layers = 4;
  tree.lod_tier = 2;
  tree.indices = {0, 1, 2, 2, 3, 0};  // different per-triangle fade anchors
  auto split = make_quad_batch({256.f, 4.f, -320.f}, 1.f);
  split.indices = {0, 1, 2, 2, 3, 0};  // shared vertices on opposite sides of a draw boundary
  const std::vector<world::WorldVisualBatch> batches{smooth, flat, tree, split};
  carview::WorldTriangles indexed;
  size_t tris = 0, tex = 0;
  std::string error;
  CHECK(carview::build_world_triangles_from_batches(backend, batches, {}, nullptr, 100., -300., indexed, tris, tex,
                                                    error));
  CHECK(tris == 8);
  CHECK(indexed.positions.size() == 16);
  CHECK(indexed.corner_indices.size() == 24);
  CHECK(indexed.positions.front() == (std::array<float, 3>{-1.f, 4.f, -21.f}));
  auto expanded = indexed;
  auto expand = [&indexed](auto& data) {
    const auto src = data;
    data.clear();
    for (uint32_t i : indexed.corner_indices) data.push_back(src.at(i));
  };
  expand(expanded.positions);
  expand(expanded.normals);
  expand(expanded.uv0);
  expand(expanded.uv1);
  expand(expanded.uv2);
  expand(expanded.vertex_colours);
  expanded.corner_indices.clear();
  const auto actual = carview::build_world(indexed);
  const auto reference = carview::build_world(expanded);
  CHECK(actual.indices == reference.indices);
  CHECK(actual.triangles == 8);
  CHECK(actual.textured_vertices.size() == reference.textured_vertices.size());
  CHECK(actual.draws.size() == reference.draws.size());
  for (size_t i = 0; i < actual.textured_vertices.size(); ++i)
    CHECK(std::memcmp(&actual.textured_vertices[i], &reference.textured_vertices.at(i), sizeof(carview::WorldVertex)) ==
          0);
  for (size_t i = 0; i < actual.draws.size(); ++i) {
    const auto& a = actual.draws[i];
    const auto& b = reference.draws.at(i);
    CHECK(a.first_index == b.first_index && a.index_count == b.index_count);
    CHECK(a.flags_u32 == b.flags_u32 && a.prop_reach == b.prop_reach);
    for (int k = 0; k < 3; ++k) CHECK(a.box_min[k] == b.box_min[k] && a.box_max[k] == b.box_max[k]);
  }
}

void test_render_source_foliage_flag_and_bark() {
  StubWorldBackend backend;
  world::MaterialProfile profile{};

  // 1. Foliage canopy: anim_flag=4 (3D tree sway), NOT anim_flag=1 (cloth flag), cutout_alpha=-1.
  world::WorldVisualBatch foliage = make_quad_batch({120.0f, 5.0f, -340.0f}, 3.0f);
  foliage.tex_record_id = 10u;
  foliage.effect_name = "TREE_DIFF_SPEC";
  foliage.material_flags = world::kMatTextured | world::kMatCutout | world::kMatFoliage;
  foliage.blend_mode = 1u;

  // 2. Animated cloth flag: anim_flag=1.
  world::WorldVisualBatch flag = make_quad_batch({150.0f, 6.0f, -350.0f}, 2.0f);
  flag.tex_record_id = 11u;
  flag.effect_name = "ANIM_FLAG_DIFF";
  flag.material_flags = world::kMatTextured | world::kMatCutout;
  flag.blend_mode = 1u;

  // 3. Opaque tree bark/trunk: no kMatCutout/kMatFoliage -> blend=0, anim_flag=0.
  world::WorldVisualBatch bark = make_quad_batch({120.0f, 2.0f, -340.0f}, 1.0f);
  bark.tex_record_id = 12u;
  bark.effect_name = "H_DIFF_NORM";
  bark.material_flags = world::kMatTextured;
  bark.blend_mode = 0u;

  const std::vector<world::WorldVisualBatch> batches = {foliage, flag, bark};
  carview::WorldTriangles out{};
  size_t tris = 0;
  size_t tex_used = 0;
  std::string err;
  CHECK(carview::build_world_triangles_from_batches(backend, batches, profile, nullptr, 100.0, -300.0, out, tris,
                                                    tex_used, err));
  CHECK(tris == 6u);
  CHECK(out.materials.size() == 3u);
  for (const auto& wt : out.textures) {
    CHECK(wt && wt->cutout_alpha == int8_t(-1));
  }

  bool saw_tree_sway = false;
  bool saw_cloth_flag = false;
  bool saw_opaque_bark = false;
  for (const auto& m : out.materials) {
    if (m.anim_flag == world::kAnimTreeSway) {
      saw_tree_sway = true;
      CHECK(m.is_grass == 0u);
    }
    if (m.anim_flag == world::kAnimFlagCloth) saw_cloth_flag = true;
    if (m.blend == 0u && m.anim_flag == 0u && m.is_road == 0u) saw_opaque_bark = true;
  }
  CHECK(saw_tree_sway);
  CHECK(saw_cloth_flag);
  CHECK(saw_opaque_bark);

  bool any_nonzero_instance = false;
  for (const auto& inst : out.instance) {
    if (std::fabs(inst[0]) > 1.0f || std::fabs(inst[1]) > 1.0f || std::fabs(inst[2]) > 1.0f) {
      any_nonzero_instance = true;
      break;
    }
  }
  CHECK(any_nonzero_instance);
}

void test_render_source_road_emissive_and_far_materials() {
  StubWorldBackend backend;
  world::MaterialProfile profile{};

  world::WorldVisualBatch bldg = make_quad_batch({200.0f, 0.0f, -400.0f}, 8.0f);
  bldg.tex_record_id = 13u;
  bldg.light_map_tex_id = 14u;
  bldg.layer_c_tex_id = 15u;
  bldg.effect_name = "H_DIFF_EMIS_LM";
  bldg.material_flags = world::kMatTextured | world::kMatEmissive;
  bldg.has_lm_params = true;
  bldg.lm_scale = 1.5f;
  bldg.ao_floor = 0.08f;

  world::WorldVisualBatch road = make_quad_batch({100.0f, 0.0f, -300.0f}, 10.0f);
  road.tex_record_id = 16u;
  road.splat_tex_id = 17u;
  road.spec_map_tex_id = 18u;
  road.effect_name = "H_ROAD_DIFF2_NOISE_MODULATE";
  road.material_flags = world::kMatTextured | world::kMatRoad;
  road.is_road = world::kRoadSurface;
  road.road_spec_scale = 0.78f;
  road.road_glossiness = 44.0f;

  world::WorldVisualBatch bb = make_quad_batch({300.0f, 15.0f, -500.0f}, 4.0f);
  bb.tex_record_id = 19u;
  bb.effect_name = "TREE_BILLBOARD";
  bb.material_flags = world::kMatTextured | world::kMatCutout | world::kMatFoliage;
  bb.blend_mode = 1u;
  bb.layers = 4u;
  bb.lod_tier = 2u;

  world::WorldVisualBatch hill = make_quad_batch({600.0f, 20.0f, -900.0f}, 100.0f);
  hill.tex_record_id = 20u;
  hill.effect_name = "H_BLND1_SPEC";
  hill.material_flags = world::kMatTextured;

  const std::vector<world::WorldVisualBatch> batches = {bldg, road, bb, hill};
  carview::WorldTriangles out{};
  size_t tris = 0;
  size_t tex_used = 0;
  std::string err;
  CHECK(carview::build_world_triangles_from_batches(backend, batches, profile, nullptr, 100.0, -300.0, out, tris,
                                                    tex_used, err));
  CHECK(tris == 8u);
  CHECK(out.materials.size() == 4u);

  bool saw_dual_emis = false;
  bool saw_road_bits = false;
  bool saw_bb_fade = false;
  bool saw_uberlod_far = false;
  for (const auto& m : out.materials) {
    if (m.is_emissive_map == world::kEmissiveDualLm) {
      saw_dual_emis = true;
      CHECK(near_f(m.decal_noise_c4[0], 1.5f));
      CHECK(near_f(m.decal_noise_c4[1], 0.08f));
    }
    if ((m.is_road & (world::kRoadSurface | world::kRoadNoise | world::kRoadModulate)) ==
        (world::kRoadSurface | world::kRoadNoise | world::kRoadModulate)) {
      saw_road_bits = true;
      CHECK(near_f(m.decal_noise_c4[0], 0.78f));
      CHECK(near_f(m.decal_noise_c4[1], 44.0f));
    }
    if (m.layers == 4u) {
      CHECK(m.fade == 2u);
      CHECK(m.anim_flag == 0u);
      saw_bb_fade = true;
    }
    if (m.far == 2u) saw_uberlod_far = true;
  }
  CHECK(saw_dual_emis);
  CHECK(saw_road_bits);
  CHECK(saw_bb_fade);
  CHECK(saw_uberlod_far);
}

void test_session_post_vignette_and_desaturate_guard() {
  carview::DriveConfig cfg;
  cfg.post_on = true;
  cfg.bloom_flag = 1;
  cfg.low_preset = false;
  cfg.exposure_given = -1.0;

  world::TodSystem tod_sys{};
  tod_sys.post_config.tonemap_delay = 0.05f;
  tod_sys.zones.vignette_templates["top"] = world::VignetteTemplate{};

  world::TodState tod_state{};
  tod_state.vignette_amount = 1.0f;
  tod_state.desat_amount_mult = 1.0f;

  world::PostZoneBlender blender{};
  // Simulate FH2 template where DesatAmount=0.0 (monochrome bug) and min==max==1.0 (vignette=0 bug).
  blender.color.desat_amount = 0.0f;
  blender.vig_top.color[0] = 0.0f;
  blender.vig_top.color[1] = 0.0f;
  blender.vig_top.color[2] = 0.0f;
  blender.vig_top.color[3] = 0.0f;
  blender.vig_top.min_intensity = 1.0f;
  blender.vig_top.max_intensity = 1.0f;
  blender.vig_bottom.color[0] = 0.0f;
  blender.vig_bottom.color[1] = 0.0f;
  blender.vig_bottom.color[2] = 0.0f;
  blender.vig_bottom.color[3] = 0.65f;
  blender.vig_bottom.min_intensity = 1.0f;
  blender.vig_bottom.max_intensity = 1.0f;

  world::CircuitTrackLighting tl{};
  world::SkyLightingSample sky{};
  float vp[16] = {1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const carview::CameraProjParams cam = carview::compute_vulkan_proj_params(52.0f, 16.0f / 9.0f, 0.25f, 4500.0f);

  const carview::PostSettings ps =
      carview::build_session_post_settings(cfg, /*has_tod=*/true, tod_sys, tod_state, blender, tl, sky, false, false,
                                           false, false, vp, cam, 1.0f / 60.0f, 1.0f);

  CHECK(ps.desaturate >= 0.82f && ps.desaturate <= 1.15f);
  CHECK(ps.vig_top_opacity > 0.9f);
  CHECK(near_f(ps.vig_bot_opacity, 0.65f));
  CHECK(ps.auto_exposure);
  CHECK(near_f(ps.adapt_alpha * (2.0f - ps.adapt_alpha), 0.05f));

  // Also test low non-zero desaturation value gets clamped safely >= 0.82.
  blender.color.desat_amount = 0.40f;
  const carview::PostSettings ps2 =
      carview::build_session_post_settings(cfg, /*has_tod=*/true, tod_sys, tod_state, blender, tl, sky, false, false,
                                           false, false, vp, cam, 1.0f / 30.0f, 1.0f);
  CHECK(ps2.desaturate >= 0.82f);
  CHECK(near_f(ps2.adapt_alpha, 0.05f));
  cfg.headless = true;
  const auto snap = carview::build_session_post_settings(cfg, true, tod_sys, tod_state, blender, tl, sky, false, false,
                                                         false, false, vp, cam, 0.0f, 1.0f);
  CHECK(snap.adapt_alpha == 1.0f);
}

void test_shadow_direction_uses_vehicle_rotation_and_falls_back_to_sun() {
  world::TodSystem tod;
  CHECK(tod.post_config.load_xml(R"xml(<TrackSettings>
    <OverrideShadowLightDirection value="1"/>
    <ShadowLightDirection x="0.75" y="-0.65" z="0.59"/>
  </TrackSettings>)xml"));
  const float rotated[16] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 4, 5, 6, 1};
  const auto state = tod.evaluate({});
  const auto sun = carview::transform_render_direction(rotated, state.sun_dir);
  const auto shadow = carview::shadow_direction_in_model_space(state, rotated, sun);
  CHECK(shadow != sun);
  CHECK(near_f(shadow[0], state.shadow_light_dir[2]));
  CHECK(near_f(shadow[1], state.shadow_light_dir[1]));
  CHECK(near_f(shadow[2], -state.shadow_light_dir[0]));
  CHECK(tod.post_config.load_xml("<TrackSettings/>"));
  CHECK(carview::shadow_direction_in_model_space(tod.evaluate({}), rotated, sun) == sun);
}

void test_vfs_factory_finish_uses_stock_selection_and_xml() {
  const std::array<shift::catalog::CatalogPaintSwatch, 2> swatches{
      {{{218.0f / 255.0f, 218.0f / 255.0f, 219.0f / 255.0f}, false, 1},
       {{229.0f / 255.0f, 120.0f / 255.0f, 10.0f / 255.0f}, true, 7}}};
  cars::bake::Bake car;
  car.car.media_name = "paint_fixture";
  carview::append_vfs_oem_colours(swatches, {}, car.car.colours);
  CHECK(car.car.colours[0].rgb == 0xDADADBu && !car.car.colours[0].metallic);
  CHECK(car.car.colours[1].rgb == 0xE5780Au && car.car.colours[1].metallic && car.car.colours[1].sequence == 7);
  cars::bake::Model body;
  cars::bake::Part panel;
  panel.name = "body";
  panel.lod_vertices.resize(25);
  panel.lod_vertices[1].position = {1.0f, 0.0f, 0.0f};
  panel.lod_vertices[2].position = {0.0f, 1.0f, 0.0f};
  auto& paint_draw = panel.subsections.emplace_back();
  paint_draw.technique = "body";
  paint_draw.material = cars::bake::MaterialClass::kPaint;
  paint_draw.lod = 1;
  paint_draw.indices = {0, 1, 2};
  body.parts.push_back(std::move(panel));
  car.models.push_back(std::move(body));

  carview::VfsCarPaint paint;
  paint.settings.normal.specular_cube_scalar = 0.5f;
  carview::add_vfs_color_override(paint, car.car.colours, 7, R"xml(<ShaderSettings>
    <SpecularCubeScalar value="0.75"/><SpecularAmount2 value="5"/><SpecularPower2 value="6"/>
    <SpecularAmount3 value="3"/><SpecularPower3 value="3"/>
  </ShaderSettings>)xml");
  carview::store_vfs_car_paint(nullptr, 0u, std::move(paint));
  carview::Renderer renderer;
  for (bool guest : {false, true}) {
    carview::Showroom showroom(renderer);
    if (guest) showroom.set_guest();
    carview::ShowroomOptions options;
    options.prefer_lod1 = guest;
    options.colour = 1u;
    const carview::VfsCarPaintScope scope(options, nullptr, 0u);
    std::string error;
    CHECK(showroom.load_from_bakes(car, {}, {}, {}, {}, options, error));
    CHECK(near_f(showroom.frame().paint_shader_a[2], 0.75f));
    CHECK(near_f(showroom.frame().paint_shader_b[0], 5.0f) && near_f(showroom.frame().paint_shader_b[1], 6.0f));
    CHECK(near_f(showroom.frame().paint_shader_b[2], 3.0f) && near_f(showroom.frame().paint_shader_b[3], 3.0f));
    carview::apply_vfs_body_paint(showroom, swatches[0].rgb, cars::PaintFinish::kMetallic);
    CHECK(showroom.colour_index() == 0u && near_f(showroom.frame().paint_finish[0], 0.0f));
    carview::apply_vfs_body_paint(showroom, {0.2f, 0.3f, 0.4f}, cars::PaintFinish::kMatte);
    CHECK(near_f(showroom.frame().paint_finish[0], 2.0f));
    carview::apply_vfs_body_paint(showroom, swatches[1].rgb, cars::PaintFinish::kMetallic);
    CHECK(showroom.colour_index() == 1u && near_f(showroom.frame().paint_shader_a[2], 0.75f));
  }
  carview::clear_vfs_car_paint(nullptr);
  carview::Showroom showroom(renderer);
  carview::ShowroomOptions options;
  std::string error;
  CHECK(showroom.load_from_bakes(car, {}, {}, {}, {}, options, error));
  CHECK(showroom.car_shader_overrides().color_overrides.empty());
  CHECK(near_f(showroom.frame().paint_shader_a[2], cars::ShaderSettingsSet{}.normal.specular_cube_scalar));
}

void test_contact_shadow_receiver() {
  struct Banked : drive::Ground {
    bool raycast(const drive::Vec3& from, const drive::Vec3&, double, drive::Hit& hit) const override {
      const double z = from.z - 200.0;
      hit.distance = from.y - (z > 0 ? 0.2 * z : 0.0);
      return true;
    }
  } road;
  const float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const double origin[2] = {100, 200};
  carview::ContactShadowPush push{};
  push.model[0] = push.model[5] = push.model[10] = push.model[15] = 1;
  float strength = 1, clearance = 0;
  carview::fit_contact_shadow(push, road, world, origin, true, strength, clearance);
  CHECK(near_f(push.model[13], 0.032f) && near_f(strength, 1));
  CHECK(near_f(push.edge_height[1], 0) && near_f(push.edge_height[5], 0.2f));
  push.model[13] = 2;
  carview::fit_contact_shadow(push, road, world, origin, true, strength, clearance);
  CHECK(near_f(strength, 0));
}

void test_authored_night_lights_and_live_reflection_gain() {
  fh1::PgeoTile tile{};
  tile.kind = 6u;
  tile.light_glows.push_back({{9.0f, 0.0f, 0.0f}, {0.20f, 0.40f, 0.80f}, 19.0f});
  world::StreamedPgeoExtras extras;
  world::collect_pgeo_extra_tile(tile, 0.0, 0.0, 100.0, {}, extras);
  world::publish_streamed_pgeo_extras(std::move(extras));
  const auto glows = carview::collect_world_light_glows(nullptr);
  world::publish_streamed_pgeo_extras({});
  CHECK(glows.size() == 1u);
  if (glows.empty()) return;
  CHECK(near_f(glows[0].point.radius, 19.0f) && !near_f(glows[0].radius, glows[0].point.radius));

  world::WorldGlow lamp{};
  lamp.position = {4.0f, 0.0f, 0.0f};
  lamp.radius = 0.44f;
  lamp.point = {{1.0f, 0.86f, 0.68f}, 28.0f, 6.5f, true};
  const std::array fixtures{glows[0], lamp};
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const float eye[3]{};
  float pos[6][4]{}, color[6][4]{};
  int count = 4;
  carview::fill_showroom_world_point_lights(fixtures, identity, eye, 0.0f, 0.0f, pos, color, count);
  CHECK(count == 4);
  carview::fill_showroom_world_point_lights(fixtures, identity, eye, 0.0f, 1.0f, pos, color, count);
  CHECK(count == 6);
  CHECK(near_f(pos[4][3], 19.0f) && near_f(color[4][0], 0.20f) && near_f(color[4][1], 0.40f) &&
        near_f(color[4][2], 0.80f));
  CHECK(near_f(pos[5][3], 28.0f) && near_f(color[5][0], 6.5f) && near_f(color[5][1], 0.86f * 6.5f) &&
        near_f(color[5][2], 0.68f * 6.5f));
  count = 0;
  carview::fill_showroom_world_point_lights(fixtures, identity, eye, 0.30f, 0.0f, pos, color, count);
  CHECK(count == 2 && near_f(color[0][0], 0.10f) && near_f(color[1][0], 3.25f));
  const auto intensity = [&](float x) {
    lamp.position[0] = x;
    count = 0;
    carview::fill_showroom_world_point_lights({&lamp, 1}, identity, eye, 1, 0, pos, color, count);
    return count ? color[0][0] : 0.0f;
  };
  CHECK(near_f(intensity(50), 3.25f));
  CHECK(near_f(intensity(64), 0) && near_f(intensity(65), 0));
  float tint[4]{};
  carview::compute_night_reflect_tint(1.0f, tint);
  CHECK(near_f(tint[0], 0.1032f) && near_f(tint[1], 0.1128f) && near_f(tint[2], 0.162f));
  carview::compute_night_reflect_tint(1.0f, tint, true);
  CHECK(near_f(tint[0], 1.0f) && near_f(tint[1], 1.0f) && near_f(tint[2], 1.0f) && near_f(tint[3], 1.0f));
}

void test_tod_post_sync_zone_fog_and_helpers() {
  world::TodState tod{};
  tod.fog_color = {0.20f, 0.30f, 0.40f};
  tod.fog_density = 0.04f;
  tod.fog_start = 500.0f;
  tod.fog_sun_scatter_color = {0.50f, 0.40f, 0.30f};
  tod.fog_sun_scatter_power = 4.0f;
  tod.fog_height_fade_amount = 0.8f;
  tod.fog_height_fade_start = 100.0f;
  tod.fog_height_fade_end = 2000.0f;

  world::PostZoneBlender zb{};
  zb.fog.color[0] = 0.5f;
  zb.fog.color[1] = 1.0f;
  zb.fog.color[2] = 1.25f;
  zb.fog.density = 1.5f;
  zb.fog.start_distance = 0.8f;
  zb.fog.sun_scatter_color[0] = 1.2f;
  zb.fog.sun_scatter_color[1] = 0.9f;
  zb.fog.sun_scatter_color[2] = 0.8f;
  zb.fog.sun_scatter_power = 1.25f;
  zb.fog.has_sun_scatter_start = true;
  zb.fog.sun_scatter_start_distance = 350.0f;
  zb.fog.has_sun_scatter_rampup = true;
  zb.fog.sun_scatter_rampup_distance = 1800.0f;
  zb.fog.height_fade_amount = 0.5f;
  zb.fog.height_fade_start = 1.5f;
  zb.fog.height_fade_end = 0.75f;

  carview::apply_zone_fog_to_tod(tod, zb);

  CHECK(near_f(tod.fog_color[0], 0.10f));
  CHECK(near_f(tod.fog_color[1], 0.30f));
  CHECK(near_f(tod.fog_color[2], 0.50f));
  CHECK(near_f(tod.fog_density, 0.06f));
  CHECK(near_f(tod.fog_start, 400.0f));
  CHECK(near_f(tod.fog_sun_scatter_color[0], 0.60f));
  CHECK(near_f(tod.fog_sun_scatter_power, 5.0f));
  CHECK(near_f(tod.fog_sun_scatter_start, 350.0f));
  CHECK(near_f(tod.fog_sun_scatter_rampup, 1800.0f));
  CHECK(near_f(tod.fog_height_fade_amount, 0.40f));
  CHECK(near_f(tod.fog_height_fade_start, 150.0f));
  CHECK(near_f(tod.fog_height_fade_end, 1500.0f));

  world::TrackPostConfig cfg{};
  cfg.sun_size_min = 10.0f;
  cfg.sun_size_max = 18.0f;
  cfg.wind_dir[0] = 3.0f;
  cfg.wind_dir[2] = 4.0f;
  tod.sun_object_size = 30.0f;
  tod.sun_color = {1.0f, 1.0f, 1.0f};
  tod.car_hl_top = {1.0f, 1.0f, 1.0f};
  tod.shadow_intensity = 1.0f;
  carview::apply_tunnel_and_sun_bounds_to_tod(tod, cfg, 1.0f);
  CHECK(near_f(tod.sun_object_size, 18.0f));
  CHECK(near_f(tod.sun_color[0], 0.14f));
  CHECK(near_f(tod.car_hl_top[0], 0.42f));
  CHECK(near_f(tod.shadow_intensity, 0.30f));
  CHECK(near_f(carview::active_tunnel_blend(), 1.0f));
  carview::apply_tunnel_and_sun_bounds_to_tod(tod, cfg, 0.0f);
  CHECK(near_f(carview::active_tunnel_blend(), 0.0f));

  float wx = 0.0f, wz = 0.0f;
  carview::normalize_wind_direction_xz(cfg, wx, wz);
  CHECK(near_f(wx, 0.6f));
  CHECK(near_f(wz, 0.8f));
}

void test_ocean_horizon_fade_and_vfs_carlights() {
  carview::WorldPropsOverlay overlay;
  overlay.set_ocean_plane(true, -1.0f, {0.04f, 0.24f, 0.42f});
  std::vector<carview::WorldVertex> verts;
  overlay.build_overlay(0.0, 0.0, {0.0f, 5.0f, 0.0f}, 0.0f, false, verts);
  CHECK(!verts.empty());
  for (const auto& v : verts) {
    const float dist = std::hypot(v.position[0], v.position[2]);
    if (dist >= 2350.0f) {
      CHECK(v.colour[3] == 0u);
    }
    if (v.colour[3] > 0u) {
      // Never raw dark {10, 61, 107} that turns black under pow(c, 2.2).
      CHECK(v.colour[0] >= 60u);
      CHECK(v.colour[2] >= 170u);
    }
  }

  // Test VFS carlight XDS resolution from an in-memory mount.
  shift::vfs::VirtualFileSystem vfs;
  auto mem = std::make_shared<shift::vfs::MemoryMount>();
  const std::vector<uint8_t> dummy_xds = {'X', 'D', 'S', '1', 0x01, 0x02, 0x03, 0x04};
  mem->add_file("media/carlights/headlight_beam_dip.xds", dummy_xds);
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  std::vector<uint8_t> resolved;
  CHECK(carview::resolve_carlight_xds_from_vfs(vfs, "headlight_beam_dip.xds", resolved));
  CHECK(resolved == dummy_xds);
  CHECK(!carview::resolve_carlight_xds_from_vfs(vfs, "nonexistent_cookie.xds", resolved));
}

}  // namespace

int main() {
  test_world_lod_coverage_between_recenters();
  test_pgeo_crowd_preserves_authored_spectators();
  test_pgeo_billboard_z_negation_and_filters();
  test_placed_lod_deduplicator_keeps_trunk_and_canopy();
  test_indexed_world_matches_expanded_corners();
  test_render_source_foliage_flag_and_bark();
  test_render_source_road_emissive_and_far_materials();
  test_session_post_vignette_and_desaturate_guard();
  test_shadow_direction_uses_vehicle_rotation_and_falls_back_to_sun();
  test_vfs_factory_finish_uses_stock_selection_and_xml();
  test_contact_shadow_receiver();
  test_authored_night_lights_and_live_reflection_gain();
  test_tod_post_sync_zone_fog_and_helpers();
  test_ocean_horizon_fade_and_vfs_carlights();
  StubWorldBackend pvs_backend;
  test_pvs_lod_order0::run_checks(pvs_backend, [](bool ok, const char* msg) { check(ok, msg, __LINE__); });
  if (g_failures > 0) return std::fprintf(stderr, "graphics_shared_core_tests: %d failure(s)\n", g_failures), 1;
  return std::printf("graphics_shared_core_tests: ALL PASSED\n"), 0;
}
