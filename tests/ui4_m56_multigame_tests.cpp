// M5.6 Multi-Game UI4 Convergence (FH1, FH2, FM3, FM4), GPU RTT Gauge Compilation & Frame-Safe Atlas Retirement Tests.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "shift/ui/anark_runtime.h"
#include "shift/vfs/vfs.h"
#include "ui.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_draw_compiler.h"
#include "ui/ui4_gpu_bridge.h"
#include "ui/ui4_map_hud_widgets.h"

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

void test_multigame_director_host_convergence() {
  const std::array<const char*, 4> titles = {"fh1", "fh2", "fm3", "fm4"};
  for (const char* title : titles) {
    auto mem = std::make_shared<shift::vfs::MemoryMount>(std::string("m56_") + title);
    mem->add_text("media/ui/respack.xml",
                  R"(<resource>
                       <package name="Global" useHeap="fixed"/>
                       <package name="TitlePkg" useHeap="compressed"><package name="Global"/></package>
                     </resource>)");
    mem->add_text("media/audio/ui/ui4audio.xml",
                  R"(<ui4audio>
                       <defaults>
                         <event play="INTRO" group="UI/Nav" cue="Shared_Intro"/>
                         <event play="NAVIGATION" group="UI/Nav" cue="Shared_Move"/>
                       </defaults>
                     </ui4audio>)");
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

    carview::Ui4DirectorHost host;
    host.init_from_vfs(vfs, title);
    CHECK(host.initialized());
    CHECK(host.director().respack().is_package_loaded("Global"));

    std::vector<std::string> fired;
    host.set_audio_sink([&](const shift::ui::v4::Ui4AudioEvent& ev) { fired.push_back(ev.fmod_cue); });

    carview::ui::List list;
    const std::string slot = std::string(title) + ":shell";
    host.prepare_scene_overlay(list, 2560.0f, 1080.0f, slot, "ShellScene", shift::ui::BackdropOverlayKind::kPause, 0,
                               0.80f, 0.25f);
    CHECK(!list.items().empty());
    CHECK(std::fabs(list.items().front().rect[2] - 2560.0f) < 1e-3f);
    CHECK(std::fabs(list.items().front().rect[3] - 1080.0f) < 1e-3f);
    CHECK(fired.size() == 1u && fired[0] == "Shared_Intro");

    host.prepare_scene_overlay(list, 2560.0f, 1080.0f, slot, "ShellScene", shift::ui::BackdropOverlayKind::kPause, 2,
                               0.80f, 0.05f);
    CHECK(fired.size() == 2u && fired[1] == "Shared_Move");
  }
}

void test_digital_gauge_gpu_rtt_draw_list_compilation() {
  std::vector<shift::ui::UiDrawCommand> cmds;
  {
    shift::ui::UiDrawCommand push{};
    push.kind = shift::ui::UiDrawKind::kClipPush;
    push.bounds = {4.0f, 4.0f, 252.0f, 124.0f};
    cmds.push_back(push);
  }
  {
    shift::ui::UiDrawCommand bg{};
    bg.kind = shift::ui::UiDrawKind::kQuad;
    bg.bounds = {0.0f, 0.0f, 256.0f, 128.0f};
    bg.color = {0.05f, 0.08f, 0.12f, 0.95f};
    cmds.push_back(bg);
  }
  {
    shift::ui::UiDrawCommand glow{};
    glow.kind = shift::ui::UiDrawKind::kQuad;
    glow.bounds = {16.0f, 24.0f, 220.0f, 44.0f};
    glow.color = {0.95f, 0.25f, 0.12f, 0.90f};
    glow.blend = shift::ui::UiBlendMode::kAdditive;
    cmds.push_back(glow);
  }
  {
    shift::ui::UiDrawCommand pop{};
    pop.kind = shift::ui::UiDrawKind::kClipPop;
    cmds.push_back(pop);
  }

  shift::ui::v4::Ui4DrawList dl;
  carview::Ui4DirectorHost::build_draw_list_from_commands(cmds, carview::DigitalGaugeRttHost::kRttWidth,
                                                          carview::DigitalGaugeRttHost::kRttHeight, dl);
  CHECK(dl.commands.size() == 4u);
  CHECK(dl.vertices.size() == 8u);
  CHECK(dl.indices.size() == 12u);

  carview::CompiledUi4Frame compiled;
  carview::compile_ui4_draw_list(dl, carview::DigitalGaugeRttHost::kRttWidth, carview::DigitalGaugeRttHost::kRttHeight,
                                 nullptr, 1u, compiled);
  CHECK(compiled.batches.size() == 2u);
  CHECK(compiled.batches[0].blend_mode == shift::ui::v4::BlendMode::kAlpha);
  CHECK(compiled.batches[1].blend_mode == shift::ui::v4::BlendMode::kAdditive);
  CHECK(compiled.batches[0].scissor.width == 248u);
  CHECK(compiled.batches[0].scissor.height == 120u);
}

void test_frame_safe_atlas_deferred_retirement() {
  carview::Ui4GpuBridge bridge;
  const std::vector<uint8_t> tile(512u * 512u * 4u, 200u);

  // Fill old slots on frame 0.
  for (int i = 0; i < 8; ++i) {
    const auto s = bridge.upload_rgba(nullptr, "old_" + std::to_string(i), 512u, 512u, tile);
    CHECK(s.valid && s.last_used_frame == 0u);
  }
  for (int f = 0; f < 4; ++f) bridge.advance_frame();
  CHECK(bridge.atlas_frame() == 4u);

  // Touch one active slot on frame 4 so it is NOT retired, then trigger overflow.
  const auto active = bridge.upload_rgba(nullptr, "old_0", 512u, 512u, tile);
  CHECK(active.valid && active.last_used_frame == 4u);

  for (int i = 0; i < 12; ++i) {
    const auto s = bridge.upload_rgba(nullptr, "new_" + std::to_string(i), 512u, 512u, tile);
    CHECK(s.valid);
    CHECK(s.x >= carview::Ui4GpuBridge::kRegionX0);
    CHECK(s.y >= carview::Ui4GpuBridge::kRegionY0);
    CHECK(s.x + s.w <= carview::Ui4GpuBridge::kRegionX0 + carview::Ui4GpuBridge::kRegionSize);
    CHECK(s.y + s.h <= carview::Ui4GpuBridge::kRegionY0 + carview::Ui4GpuBridge::kRegionSize);
  }
}

void test_bucket_list_token_substitution() {
  const std::string spd_imp = carview::ui4hud::format_bucket_list_target(0u, 140.0, 120.0, false);
  CHECK(spd_imp == "140 MPH");
  const std::string spd_met = carview::ui4hud::format_bucket_list_target(0u, 100.0, 120.0, true);
  CHECK(spd_met == "161 KM/H");
  const std::string dual =
      carview::ui4hud::substitute_activity_car_token("GET CAUGHT DOING {0} IN THE {1}", "LOTUS EXIGE S", spd_imp);
  CHECK(dual == "GET CAUGHT DOING 140 MPH IN THE LOTUS EXIGE S");
  const std::string single = carview::ui4hud::substitute_activity_car_token("WIN IN THE {0}", "TOYOTA SUPRA RZ");
  CHECK(single == "WIN IN THE TOYOTA SUPRA RZ");
}

}  // namespace

int main() {
  test_multigame_director_host_convergence();
  test_digital_gauge_gpu_rtt_draw_list_compilation();
  test_frame_safe_atlas_deferred_retirement();
  test_bucket_list_token_substitution();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_m56_multigame_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_m56_multigame_tests: OK\n");
  return 0;
}
