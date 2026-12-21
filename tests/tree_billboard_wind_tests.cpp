#include "fh1data/placements.h"
#include "fh2_pgeo_billboards.h"
#include "world/world.h"
#include "world/world_material_constants.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_billboard_collector_modes_and_instances() {
  fh1::PvsObjectTable tbl{};
  fh1::PvsTexture ptex{};
  ptex.id = 0x12345678u;
  ptex.type = fh1::kPvsTextureBix;
  tbl.textures.push_back(ptex);

  fh1::PgeoTile tile{};
  tile.kind = 7u;
  tile.box_min = {100.0f, 10.0f, 200.0f};
  tile.box_max = {200.0f, 60.0f, 300.0f};
  tile.references.push_back({0u, 0u});

  fh1::PgeoGroup grp{};
  grp.key = 0u;
  grp.mode = 1u;  // NONFACING
  grp.distances = {150.0f, 900.0f, 0.0f, 0.0f};
  grp.atlas_rect = {0.0f, 0.5f, 1.0f, 0.5f};
  grp.sprite_size = {8.0f, 12.0f};
  fh1::PgeoInstance inst{};
  inst.rows = {{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
  inst.translation = {120.0f, 12.0f, 210.0f};
  inst.colour = {0.5f, 0.5f, 0.5f, 1.0f};
  inst.normal = {0.0f, 0.0f, 1.0f};
  grp.instances.push_back(inst);
  tile.groups.push_back(grp);

  fh1::PgeoBillboard bb{};
  bb.group = 0u;
  bb.base = {10.0f, 2.0f, 20.0f};
  bb.axis = {0.0f, 1.0f, 0.0f};
  bb.axis2 = {1.0f, 0.0f, 0.0f};
  bb.normal = {0.0f, 1.0f, 0.0f};
  bb.u0 = 0.0f;
  bb.v0 = 0.0f;
  bb.u1 = 0.5f;
  bb.v1 = 0.5f;
  bb.half_width = 4.0f;
  bb.height = 10.0f;
  bb.near = 50.0f;
  bb.far = 800.0f;
  bb.tint = {128u, 128u, 128u, 255u};
  tile.billboards.push_back(bb);

  world::PgeoBillboardCollector col;
  col.append_tile(tile, tbl, 120.0, 210.0, 2600.0);
  std::vector<world::WorldVisualBatch> out;
  col.flush_into(out);
  check(out.size() == 1u, "emits one atlas batch for static billboards");
  check(out[0].vertices.size() == 4u, "1 static billboard quad without double-emitting over tile.billboards");
  check(std::fabs(out[0].vertices[0].uv2[0] - 50.0f) < 1e-3f && std::fabs(out[0].vertices[0].uv2[1] - 800.0f) < 1e-3f,
        "preserves static billboard [near, far] in uv2");
  check(std::fabs(out[0].vertices[1].uv2[0] - 1.0f) < 1e-3f, "preserves NONFACING mode==1 on vertex 1");

  tile.billboards.clear();
  world::PgeoBillboardCollector col2;
  col2.append_tile(tile, tbl, 120.0, 210.0, 2600.0);
  std::vector<world::WorldVisualBatch> out2;
  col2.flush_into(out2);
  check(out2.size() == 1u && out2[0].vertices.size() == 4u,
        "emits runtime instance billboard when tile.billboards is empty");
  check(
      std::fabs(out2[0].vertices[0].uv2[0] - 380.0f) < 1e-3f && std::fabs(out2[0].vertices[0].uv2[1] - 900.0f) < 1e-3f,
      "clamps runtime instance billboard near distance past 3D handoff [380, 900]");
}

void test_tree_wind_material_flags() {
  std::array<uint32_t, 8> slots{};
  slots.fill(world::kNoTexture);
  slots[0] = 1u;
  std::vector<std::array<float, 4>> pc;
  std::array<std::array<float, 4>, 9> vc{};
  vc[3] = {0.2f, 0.4f, 0.1f, 1.0f};
  vc[7] = {0.3f, 0.5f, 0.2f, 1.0f};
  vc[8] = {0.1f, 0.2f, 0.3f, 1.0f};
  const world::TrackMaterialSettings ts{};

  const auto trunk = world::resolve_effect_material("DIFF_TREEBEND_1", slots, slots, pc, ts, 0u, vc);
  check(trunk.material.anim_flag == world::kAnimTreeSway, "DIFF_TREEBEND_1 enables tree sway");
  check((trunk.material.mat_consts.shader_flags & world::kWmfTreeTrunkBend) != 0u,
        "DIFF_TREEBEND_1 sets kWmfTreeTrunkBend");
  check((trunk.material.mat_consts.shader_flags & world::kWmfTreeLeafFlutter) == 0u,
        "DIFF_TREEBEND_1 does not set leaf flutter");

  const auto canopy = world::resolve_effect_material("TREE_DIFF_OPAC_DIRLIGHT_2_2SD", slots, slots, pc, ts, 0u, vc);
  check(canopy.material.anim_flag == world::kAnimTreeSway, "TREE_* enables tree sway");
  check((canopy.material.mat_consts.shader_flags & world::kWmfTreeLeafFlutter) != 0u,
        "TREE_* sets kWmfTreeLeafFlutter");
}

}  // namespace

int main() {
  test_billboard_collector_modes_and_instances();
  test_tree_wind_material_flags();
  if (g_fail != 0) {
    std::fprintf(stderr, "tree_billboard_wind_tests: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("tree_billboard_wind_tests: PASS\n");
  return 0;
}
