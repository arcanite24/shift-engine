// Focused M6.3 unit tests covering title-agnostic VfsWorkshopContext, SharedWorkshopHost,
// SharedPaintLiveryHost (7-region CarPaintSpec + vinyl undo/mirror + .liv), AsyncTaskSlot,
// and promoted OpenWorldFX / GpsCheckpoints utilities.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "runtime/async_task_slot.h"
#include "runtime/gps_checkpoints.h"
#include "runtime/open_world_fx.h"
#include "runtime/vfs_livery_assets.h"
#include "runtime/vfs_workshop_context.h"
#include "screens/shared_paint_livery_host.h"
#include "screens/shared_workshop_host.h"
#include "shift/vfs/vfs.h"

namespace {

int g_failed = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failed;                                                          \
    }                                                                      \
  } while (0)

class EmptyMount final : public shift::vfs::IMountSource {
 public:
  std::string describe() const override { return "empty"; }
  bool exists(std::string_view) const override { return false; }
  bool read_file(std::string_view, std::vector<uint8_t>&, std::string* error) const override {
    if (error) *error = "not found";
    return false;
  }
  std::vector<std::string> list_files(std::string_view) const override { return {}; }
};

void test_async_task_slot_coalesces() {
  std::atomic<int> last_seen{0};
  std::atomic<int> run_count{0};
  {
    carview::AsyncTaskSlot<int> slot([&](int&& v) {
      last_seen.store(v, std::memory_order_release);
      run_count.fetch_add(1, std::memory_order_relaxed);
    });
    for (int i = 1; i <= 50; ++i) slot.enqueue(i);
    slot.flush_and_stop();
    CHECK(!slot.is_busy());
  }
  CHECK(last_seen.load() == 50);
  CHECK(run_count.load() >= 1);
}

void test_paint_livery_host_regions_and_undo() {
  carview::SharedPaintLiveryHost host;
  host.bind(nullptr, nullptr, nullptr, 1234, "TEST_Car_15", nullptr);

  host.set_region_color(carview::SharedPaintRegion::kBody, {1.0f, 0.0f, 0.0f}, cars::PaintFinish::kMetallic);
  host.set_region_color(carview::SharedPaintRegion::kHood, {0.1f, 0.1f, 0.1f}, cars::PaintFinish::kCarbon);
  host.set_region_color(carview::SharedPaintRegion::kRims, {0.9f, 0.8f, 0.1f}, cars::PaintFinish::kNormal);
  host.set_region_color(carview::SharedPaintRegion::kCalipers, {0.0f, 0.5f, 1.0f}, cars::PaintFinish::kNormal);
  host.set_window_tint(0.75f);

  const auto& ps = host.paint_spec();
  CHECK(ps.body.active && ps.body.finish == cars::PaintFinish::kMetallic);
  CHECK(ps.hood.active && ps.hood.finish == cars::PaintFinish::kCarbon);
  CHECK(ps.rims.active && ps.calipers.active);
  CHECK(std::fabs(ps.window_tint - 0.75f) < 1e-4f);

  cars::VinylLayer layer{};
  layer.shape_path = "@stripe";
  layer.plane = cars::LiveryPlaneKind::kLeft;
  layer.x = 0.35f;
  layer.y = 0.50f;
  layer.rgb = 0xFFFFFFu;
  const size_t idx = host.add_vinyl_layer(layer);
  CHECK(idx == 0u && host.document().layers.size() == 1u);
  CHECK(host.mirror_layer_to_opposite_side(0u));
  CHECK(host.document().layers.size() == 2u);
  CHECK(host.document().layers[1].plane == cars::LiveryPlaneKind::kRight);
  CHECK(std::fabs(host.document().layers[1].x - 0.65f) < 1e-4f);

  CHECK(host.can_undo());
  CHECK(host.undo());
  CHECK(host.document().layers.size() == 1u);

  shift::vfs::VirtualFileSystem empty_vfs;
  empty_vfs.mount(std::make_shared<EmptyMount>(), shift::vfs::MountLayer::kBaseDisc);
  std::vector<uint8_t> rgba;
  CHECK(host.composite_rgba(empty_vfs, nullptr, rgba, 128u));
  CHECK(rgba.size() == 128u * 128u * 4u);

  const auto tmp = std::filesystem::temp_directory_path() / "shift_m63_test.liv";
  std::error_code ec;
  std::filesystem::remove(tmp, ec);
  std::string err;
  CHECK(host.save_livery(tmp, &err));
  carview::SharedPaintLiveryHost loaded;
  CHECK(loaded.load_livery(tmp, &err));
  CHECK(loaded.document().layers.size() == 1u);
  CHECK(std::fabs(loaded.paint_spec().window_tint - 0.75f) < 1e-3f);
  std::filesystem::remove(tmp, ec);
}

void test_workshop_categories_and_slots() {
  carview::SharedWorkshopHost ws;
  CHECK(!ws.ready());
  const auto engine_slots = ws.slots_for_category(carview::WorkshopCategory::kEngine);
  const auto tire_slots = ws.slots_for_category(carview::WorkshopCategory::kTiresAndRims);
  const auto conv_slots = ws.slots_for_category(carview::WorkshopCategory::kConversions);
  CHECK(!engine_slots.empty());
  CHECK(!tire_slots.empty());
  CHECK(!conv_slots.empty());
  bool has_wheels = false;
  for (const auto& s : tire_slots) {
    if (s.part_enum == carview::SharedWorkshopHost::kWheelPartEnum) has_wheels = true;
  }
  CHECK(has_wheels);
}

void test_promoted_open_world_fx_and_gps() {
  CHECK(carview::pi_class_badge_color("S2", 255) != carview::pi_class_badge_color("A", 255));

  std::vector<carview::BoardDebrisParticle> debris;
  uint64_t rng = 0x12345678ULL;
  carview::spawn_board_splinter_burst(debris, rng, {0.0f, 1.0f, 0.0f}, {5.0f, 1.0f, 0.0f}, 0.0f);
  CHECK(debris.size() == 32u);
  carview::advance_board_debris(debris, 0.1f);
  CHECK(debris.size() == 32u);

  std::vector<carview::GpsPathSample> path;
  double phase = 0.0;
  bool used_roads = false;
  carview::sample_nav_forward_chain(nullptr, {0.0, 0.0, 0.0}, 0.0, 1.0, false, 0.0, 0.0, 100.0, 10.0, path, phase,
                                    used_roads);
  CHECK(!used_roads);
  CHECK(path.size() >= 10u);
  carview::GpsPathSample mid{};
  CHECK(carview::eval_gps_path_at_s(path, 50.0, mid));
  CHECK(std::fabs(mid.z - 50.0) < 1e-3);
}

}  // namespace

int main() {
  test_async_task_slot_coalesces();
  test_paint_livery_host_regions_and_undo();
  test_workshop_categories_and_slots();
  test_promoted_open_world_fx_and_gps();
  if (g_failed == 0) {
    std::printf("shared_workshop_livery_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "shared_workshop_livery_tests: %d FAILED\n", g_failed);
  return 1;
}
