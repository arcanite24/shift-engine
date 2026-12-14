// M5.4 Shared Ui4DirectorHost, Layer 3 Stenciled Radial Tach Sweep,
// Non-16:9 Calibrated Backdrop & FMOD UI4 Audio Sink Tests.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "shift/vfs/vfs.h"
#include "ui.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_draw_compiler.h"

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

void test_director_host_vfs_and_audio_sink() {
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m54_test");
  mem->add_text("media/ui/respack.xml",
                R"(<resource>
                     <package name="Global" useHeap="fixed"/>
                     <package name="HudScene" useHeap="compressed"><package name="Global"/></package>
                   </resource>)");
  mem->add_text("media/gamemodes/ui_show_screens.xml",
                R"(<StateGroup id="UIShowScreens">
                     <State id="Pause"><Attribute id="resource_package" value="HudScene"/></State>
                   </StateGroup>)");
  mem->add_text("media/audio/ui/ui4audio.xml",
                R"(<ui4audio>
                     <defaults>
                       <event play="Select" group="UI/Nav" cue="Menu_Select"/>
                       <event play="Focus" group="UI/Nav" cue="Menu_Move"/>
                     </defaults>
                   </ui4audio>)");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  carview::Ui4DirectorHost host;
  host.init_from_vfs(vfs, "fh2");
  CHECK(host.initialized());
  CHECK(host.director().respack().is_package_loaded("Global"));
  CHECK(host.director().show_screens().find_state("Pause") != nullptr);

  std::vector<shift::ui::v4::Ui4AudioEvent> received;
  host.set_audio_sink([&](const shift::ui::v4::Ui4AudioEvent& ev) { received.push_back(ev); });
  CHECK(host.emit_ui_cue("925_PAUSE_MENU", "Select"));
  CHECK(host.emit_ui_cue("925_PAUSE_MENU", "Focus"));
  CHECK(received.size() == 2u);
  CHECK(received[0].fmod_cue == "Menu_Select");
  CHECK(received[1].fmod_cue == "Menu_Move");
  CHECK(carview::Ui4DirectorHost::classify_audio_cue_kind("Select") == 1);
  CHECK(carview::Ui4DirectorHost::classify_audio_cue_kind("Back") == 2);
  CHECK(carview::Ui4DirectorHost::classify_audio_cue_kind("Tab") == 3);
  CHECK(carview::Ui4DirectorHost::classify_audio_cue_kind("Focus") == 0);
}

void test_stenciled_radial_tach_sweep_compilation() {
  carview::RadialTachSweepSpec spec{};
  spec.center_x_px = 1080.0f;
  spec.center_y_px = 580.0f;
  spec.inner_radius_px = 73.6f;
  spec.outer_radius_px = 86.4f;
  spec.start_angle_rad = -2.20f;
  spec.rpm_angle_rad = 0.85f;
  spec.redline_angle_rad = 1.65f;
  spec.end_angle_rad = 2.20f;
  spec.viewport_w = 1280.0f;
  spec.viewport_h = 720.0f;

  shift::ui::v4::Ui4DrawList dl;
  carview::Ui4DirectorHost::build_radial_tach_sweep_draw_list(spec, dl);
  CHECK(dl.commands.size() == 4u);  // StencilPush, RPM fill, Redline, StencilPop
  CHECK(!dl.vertices.empty() && !dl.indices.empty());

  carview::CompiledUi4Frame compiled;
  carview::compile_ui4_draw_list(dl, 1280u, 720u, nullptr, 1u, compiled);
  CHECK(compiled.max_stencil_depth == 1u);
  CHECK(compiled.batches.size() == 4u);
  CHECK(compiled.batches[0].pass_kind == carview::Ui4BatchPassKind::kStencilPush);
  CHECK(compiled.batches[1].pass_kind == carview::Ui4BatchPassKind::kColorMesh && compiled.batches[1].stencil_test);
  CHECK(compiled.batches[2].pass_kind == carview::Ui4BatchPassKind::kColorMesh && compiled.batches[2].stencil_test);
  CHECK(compiled.batches[3].pass_kind == carview::Ui4BatchPassKind::kStencilPop);
}

void test_non16x9_aspect_backdrop_edge_to_edge() {
  const std::array<std::pair<float, float>, 3> viewports = {
      {{1280.0f, 720.0f}, {1920.0f, 1035.0f}, {2560.0f, 1080.0f}}};
  for (const auto& [vw, vh] : viewports) {
    carview::ui::List list;
    carview::Ui4DirectorHost::draw_aspect_backdrop(list, vw, vh, "fh2", shift::ui::BackdropOverlayKind::kPause, 0.5f,
                                                   true, 1.0f);
    CHECK(!list.items().empty());
    const auto& r = list.items().front().rect;
    CHECK(std::fabs(r[0] - 0.0f) < 1e-3f && std::fabs(r[1] - 0.0f) < 1e-3f);
    CHECK(std::fabs(r[2] - vw) < 1e-3f && std::fabs(r[3] - vh) < 1e-3f);
  }
}

}  // namespace

int main() {
  test_director_host_vfs_and_audio_sink();
  test_stenciled_radial_tach_sweep_compilation();
  test_non16x9_aspect_backdrop_edge_to_edge();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_m54_flow_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_m54_flow_tests: OK\n");
  return 0;
}
