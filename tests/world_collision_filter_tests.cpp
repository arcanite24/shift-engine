// Unit tests for FH1/FH2 .fiz collision triangle filtering, 8m tile-apron
// deduplication, VFS surfaceTypes.xml grip/SurfaceTyre loading, and far-from-origin
// MeshGround::sphere_contacts precision.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unordered_set>
#include <vector>

#include "drive/mesh_ground.h"
#include "world/collision_trace.h"
#include "world/mesh_collision_world.h"
#include "world/world_anim.h"
#include "world_collision_filter.h"

namespace {

int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL world_collision_filter_tests.cpp:%d: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_impl((expr), #expr, __LINE__)

void add_quad_tri(fh1::FizTile& tile, float cx, float y, float cz, float half_sz, uint8_t surface, uint8_t flags,
                  uint16_t word) {
  const uint32_t base = static_cast<uint32_t>(tile.vertices.size());
  tile.vertices.push_back({cx - half_sz, y, cz - half_sz});
  tile.vertices.push_back({cx + half_sz, y, cz - half_sz});
  tile.vertices.push_back({cx, y, cz + half_sz});
  fh1::FizTriangle tri{};
  tri.flags = flags;
  tri.surface = surface;
  tri.word = word;
  tri.v = {base, base + 2u, base + 1u};
  tri.normal = {0.0f, 1.0f, 0.0f};
  tile.triangles.push_back(tri);
}

void test_collision_provenance() {
  namespace trace = world::collision_trace;
  const auto ground = [](uint32_t tile_id, bool local) {
    fh1::FizTile tile{};
    add_quad_tri(tile, 0.f, 0.f, 0.f, 20.f, 0, 8, 0x8000);
    const std::array<world::FilteredFizTile, 1> inputs{{{&tile, 4, true, tile_id}}};
    const std::array<fh1::ColRecord, 1> records{{{0, tile_id, 4, 0}}};
    const auto id = trace::select_tiles(records, 11, 1, 0, 0, local ? 50 : 0);
    return world::build_filtered_fiz_mesh_ground(inputs, 11, nullptr, nullptr, nullptr, nullptr, false, id);
  };
  world::MeshCollisionWorld world;
  trace::begin_route(11);
  world.set_route_ground(ground(20, false));
  world.set_ground(ground(30, true));
  drive::CarParams params;
  params.wheel_centres = {drive::Vec3{-0.78, 0.32, 1.3}, drive::Vec3{0.78, 0.32, 1.3}, drive::Vec3{-0.79, 0.32, -1.25},
                          drive::Vec3{0.79, 0.32, -1.25}};
  params.tyre_radius.fill(0.32);
  drive::Vehicle car(params);
  for (int i = 1; i <= 3; ++i) {
    if (i == 2) world.set_ground(nullptr);
    if (i == 3) car.reset({100, 0, 100});
    car.step({}, *world.ground());
    for (const auto& wheel : car.wheels()) CHECK(wheel.contact == (i != 3));
    trace::observe_car(1, i * drive::Vehicle::kStep, trace::qpc_ns(), 1, 0, 1, car);
    trace::clear_probes();
  }
  trace::cache_evict(20);
  trace::recovery(1, 3 * drive::Vehicle::kStep, "test", car.position(), {0, 0, 0});
  world.set_route_ground(nullptr);
}

void test_camera_collision_and_flags_exclusion() {
  fh1::FizTile tile{};
  // Car-collidable asphalt road (kept).
  add_quad_tri(tile, 10.0f, 5.0f, 10.0f, 3.0f, /*surface=*/0u, /*flags=*/0x08u, /*word=*/0x8000u);
  // CameraCollision surface 49 with car flag and always-active word (dropped).
  add_quad_tri(tile, 20.0f, 5.0f, 10.0f, 3.0f, /*surface=*/49u, /*flags=*/0x08u, /*word=*/0x8000u);
  // Non-car flags (0x00, 0x01, 0x04, 0x07, 0xF7) with asphalt surface (dropped).
  add_quad_tri(tile, 30.0f, 5.0f, 10.0f, 3.0f, /*surface=*/0u, /*flags=*/0x00u, /*word=*/0x8000u);
  add_quad_tri(tile, 40.0f, 5.0f, 10.0f, 3.0f, /*surface=*/0u, /*flags=*/0x07u, /*word=*/0x8000u);
  add_quad_tri(tile, 50.0f, 5.0f, 10.0f, 3.0f, /*surface=*/0u, /*flags=*/0xF7u, /*word=*/0x8000u);
  // Car flag plus extra bits (0x1F) on dirt surface (kept).
  add_quad_tri(tile, 60.0f, 5.0f, 10.0f, 3.0f, /*surface=*/4u, /*flags=*/0x1Fu, /*word=*/0x8000u);

  const std::array<world::FilteredFizTile, 1> inputs{{{&tile, 0u, false}}};
  world::CollisionFilterStats stats{};
  auto mesh = world::build_filtered_fiz_mesh_ground(inputs, /*active_route=*/0, nullptr, nullptr, nullptr, &stats);
  CHECK(mesh != nullptr);
  CHECK(stats.input_triangles == 6u);
  CHECK(stats.dropped_camera_collision == 1u);
  CHECK(stats.dropped_non_car_flags == 3u);
  CHECK(stats.dropped_route_mask == 0u);
  CHECK(stats.kept_triangles == 2u);
  CHECK(mesh && mesh->triangle_count() == 2u);

  drive::Hit hit{};
  CHECK(mesh && mesh->raycast({10.0, 20.0, 10.0}, {0.0, -1.0, 0.0}, 50.0, hit));
  CHECK(mesh && !mesh->raycast({20.0, 20.0, 10.0}, {0.0, -1.0, 0.0}, 50.0, hit));
  CHECK(mesh && !mesh->raycast({30.0, 20.0, 10.0}, {0.0, -1.0, 0.0}, 50.0, hit));
  CHECK(mesh && !mesh->raycast({40.0, 20.0, 10.0}, {0.0, -1.0, 0.0}, 50.0, hit));
  CHECK(mesh && !mesh->raycast({50.0, 20.0, 10.0}, {0.0, -1.0, 0.0}, 50.0, hit));
  CHECK(mesh && mesh->raycast({60.0, 20.0, 10.0}, {0.0, -1.0, 0.0}, 50.0, hit));
}

void test_event_route_word_filtering() {
  fh1::FizTile tile{};
  tile.routes = {0u, 3333u, 9012u};

  // Always-active road (0x8000).
  add_quad_tri(tile, 10.0f, 2.0f, 10.0f, 3.0f, 0u, 0x08u, 0x8000u);
  // Route 0 (freeroam) barrier (bit 0 = 0x0001).
  add_quad_tri(tile, 20.0f, 2.0f, 10.0f, 3.0f, 1u, 0x08u, 0x0001u);
  // Route 3333 championship barrier (bit 1 = 0x0002).
  add_quad_tri(tile, 30.0f, 2.0f, 10.0f, 3.0f, 1u, 0x08u, 0x0002u);
  // Route 9012 championship barrier (bit 2 = 0x0004).
  add_quad_tri(tile, 40.0f, 2.0f, 10.0f, 3.0f, 1u, 0x08u, 0x0004u);

  const std::array<world::FilteredFizTile, 1> inputs{{{&tile, 0u, false}}};
  drive::Hit hit{};

  // Route 0 (freeroam): road + route-0 barrier collide; route 3333 & 9012 hidden.
  CHECK(world::compute_fiz_route_mask(tile, 0) == uint16_t(0x8001u));
  world::CollisionFilterStats st0{};
  auto m0 = world::build_filtered_fiz_mesh_ground(inputs, /*active_route=*/0, nullptr, nullptr, nullptr, &st0);
  CHECK(m0 && m0->triangle_count() == 2u && st0.dropped_route_mask == 2u);
  CHECK(m0->raycast({10.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(m0->raycast({20.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(!m0->raycast({30.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(!m0->raycast({40.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));

  // Route 3333: road + route-3333 barrier collide; route 0 & 9012 hidden.
  CHECK(world::compute_fiz_route_mask(tile, 3333) == uint16_t(0x8002u));
  world::CollisionFilterStats st3333{};
  auto m3333 = world::build_filtered_fiz_mesh_ground(inputs, /*active_route=*/3333, nullptr, nullptr, nullptr, &st3333);
  CHECK(m3333 && m3333->triangle_count() == 2u && st3333.dropped_route_mask == 2u);
  CHECK(m3333->raycast({10.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(!m3333->raycast({20.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(m3333->raycast({30.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(!m3333->raycast({40.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));

  // Route 9012: road + route-9012 barrier collide; route 0 & 3333 hidden.
  CHECK(world::compute_fiz_route_mask(tile, 9012) == uint16_t(0x8004u));
  auto m9012 = world::build_filtered_fiz_mesh_ground(inputs, /*active_route=*/9012);
  CHECK(m9012 && m9012->triangle_count() == 2u);
  CHECK(m9012->raycast({40.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(!m9012->raycast({30.0, 10.0, 10.0}, {0.0, -1.0, 0.0}, 20.0, hit));
}

void test_apron_centroid_deduplication() {
  fh1::ColIndex col{};
  col.width = 4u;
  col.height = 4u;
  col.x0 = 0.0f;
  col.z0 = 0.0f;
  col.cell_size = 100.0f;
  col.records = {
      {0u, 100u, 0u, 0u},  // Tile A: [0, 100) x [0, 100)
      {0u, 101u, 1u, 0u},  // Tile B: [100, 200) x [0, 100)
  };
  const std::unordered_set<uint32_t> occupied{0u, 1u};

  fh1::FizTile tile_a{};
  fh1::FizTile tile_b{};
  // Both tiles include all 3 triangles in their 8m overlap apron near x = 100:
  //   - centroid x=96  -> owned by Tile A
  //   - centroid x=100 -> half-open [0, 100) vs [100, 200) -> owned by Tile B
  //   - centroid x=104 -> owned by Tile B
  for (fh1::FizTile* t : {&tile_a, &tile_b}) {
    add_quad_tri(*t, 96.0f, 4.0f, 50.0f, 1.5f, 0u, 0x08u, 0x8000u);
    add_quad_tri(*t, 100.0f, 4.0f, 50.0f, 1.5f, 0u, 0x08u, 0x8000u);
    add_quad_tri(*t, 104.0f, 4.0f, 50.0f, 1.5f, 0u, 0x08u, 0x8000u);
  }

  const std::array<world::FilteredFizTile, 2> inputs{{
      {&tile_a, 0u, true},
      {&tile_b, 1u, true},
  }};
  world::CollisionFilterStats stats{};
  auto mesh = world::build_filtered_fiz_mesh_ground(inputs, 0, &col, &occupied, nullptr, &stats);
  CHECK(mesh != nullptr);
  CHECK(stats.input_triangles == 6u);
  CHECK(stats.dropped_apron_overlap == 3u);
  CHECK(stats.kept_triangles == 3u);
  CHECK(mesh && mesh->triangle_count() == 3u);

  // Strict single-tile cell check without occupied_cells also drops apron triangles.
  const world::TileCellRect rect_a = world::col_record_cell_rect(col, 0u);
  CHECK(rect_a.valid && rect_a.x0 == 0.0 && rect_a.x1 == 100.0);
  CHECK(world::fiz_triangle_in_core_cell({95.0f, 0.0f, 50.0f}, {97.0f, 0.0f, 50.0f}, {96.0f, 0.0f, 51.0f}, rect_a));
  CHECK(!world::fiz_triangle_in_core_cell({103.0f, 0.0f, 50.0f}, {105.0f, 0.0f, 50.0f}, {104.0f, 0.0f, 51.0f}, rect_a));
  CHECK(!world::fiz_triangle_in_core_cell({99.0f, 0.0f, 50.0f}, {101.0f, 0.0f, 50.0f}, {100.0f, 0.0f, 51.0f}, rect_a));
}

void test_surface_table_and_far_origin_sphere_contacts() {
  static constexpr const char* kSurfaceXml =
      "<Root>"
      "<SurfaceTypesList><SurfaceType value=\"Asphalt\"/><SurfaceType value=\"Grass\"/></SurfaceTypesList>"
      "<SurfaceTypes>"
      "<Asphalt Category=\"HardWorld\"><Friction><FrictionScale value=\"1.05\"/></Friction></Asphalt>"
      "<Grass Category=\"SoftWorld\"><Friction><FrictionScale value=\"0.62\"/>"
      "<OffRoadness value=\"0.75\"/></Friction></Grass>"
      "</SurfaceTypes>"
      "</Root>";

  world::CollisionSurfaceTable table;
  CHECK(table.parse_xml(kSurfaceXml));
  CHECK(table.size() == 2u);
  CHECK(std::fabs(table.grip(0) - 1.05f) < 1e-4f);
  CHECK(std::fabs(table.grip(1) - 0.62f) < 1e-4f);

  // Place a Grass triangle far from the origin (|x| > 9500m, Castelletto scale)
  // to verify both SurfaceTyre/grip propagation and dynamic float32 kBoxPad.
  fh1::FizTile tile{};
  add_quad_tri(tile, 9544.5f, 3.8f, -7944.3f, 5.0f, /*surface=*/1u, /*flags=*/0x08u, /*word=*/0x8000u);
  const std::array<world::FilteredFizTile, 1> inputs{{{&tile, 0u, false}}};
  auto mesh = world::build_filtered_fiz_mesh_ground(inputs, 0, nullptr, nullptr, &table);
  CHECK(mesh != nullptr);

  drive::Hit hit{};
  CHECK(mesh && mesh->raycast({9544.5, 10.0, -7944.3}, {0.0, -1.0, 0.0}, 20.0, hit));
  CHECK(hit.surface == 1);
  CHECK(std::fabs(hit.grip - 0.62) < 1e-4);
  CHECK(std::fabs(hit.tyre.off_roadness - 0.75) < 1e-4);

  const drive::SphereQuery sq{{9544.5, 4.10, -7944.3}, 0.40};
  drive::SphereHit sh{};
  mesh->sphere_contacts({9544.5, 4.50, -7944.3}, &sq, 1, &sh);
  CHECK(sh.depth > 0.05 && sh.surface == 1 && std::fabs(sh.grip - 0.62) < 1e-4);
}

void test_destination_anchor_does_not_spawn_spectators() {
  const auto media = std::filesystem::current_path() / "crowd_anchor_fixture";
  const auto world_dir = media / "Tracks" / "Anthem";
  const auto ribbon = world_dir / "Ribbon_00";
  const auto game_objects = ribbon / "GameObjs.xml";
  std::filesystem::create_directories(ribbon);
  std::ofstream(game_objects) << R"(<Obj1 GameplayID="town_destination_hub"><Pos x="100" y="0" z="100"/></Obj1>
<Obj2 GameplayID="outpost_roadsafe"><Pos x="300" y="0" z="300"/></Obj2>)";
  world::AnimatedWorldSystem animation;
  animation.set_world(media, world_dir, {});
  CHECK(animation.crowds().size() == 2);
  for (const auto& crowd : animation.crowds()) CHECK(crowd.origin[0] > 300.f);
  for (const auto& entry : {game_objects, ribbon, world_dir, world_dir.parent_path(), media}) {
    std::filesystem::remove(entry);
  }
}

}  // namespace

int main() {
  test_collision_provenance();
  test_camera_collision_and_flags_exclusion();
  test_event_route_word_filtering();
  test_apron_centroid_deduplication();
  test_surface_table_and_far_origin_sphere_contacts();
  test_destination_anchor_does_not_spawn_spectators();
  if (g_failures != 0) {
    std::fprintf(stderr, "world_collision_filter_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("world_collision_filter_tests: all checks passed\n");
  return 0;
}
