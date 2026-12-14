// M5.5 Career, Hub, Shop, Starter Picker, Post-Race & Non-16:9 Aspect Framing Tests.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "shift/ui/anark_contracts.h"
#include "shift/ui/aspect_layout.h"
#include "shift/vfs/vfs.h"
#include "ui.h"
#include "ui/ui4_director_host.h"

namespace {

int g_failures = 0;

void check_cond(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_cond(static_cast<bool>(expr), #expr, __LINE__)

void test_career_overlay_backdrops_and_audio_cues() {
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m55_test");
  mem->add_text("media/audio/ui/ui4audio.xml",
                R"(<ui4audio>
                     <defaults>
                       <event play="INTRO" group="UI/Trans" cue="Screen_Intro"/>
                       <event play="NAVIGATION" group="UI/Nav" cue="Menu_Move"/>
                     </defaults>
                     <overrides>
                       <override name="PostRace">
                         <event play="INTRO" group="UI/PostRace" cue="PostRace_Intro"/>
                       </override>
                     </overrides>
                     <scene_overrides>
                       <scene name="H_POST_RACE_RESULTS" override="PostRace"/>
                     </scene_overrides>
                   </ui4audio>)");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  carview::Ui4DirectorHost host;
  host.init_from_vfs(vfs, "fh2");
  std::vector<shift::ui::v4::Ui4AudioEvent> cues;
  host.set_audio_sink([&](const shift::ui::v4::Ui4AudioEvent& ev) { cues.push_back(ev); });

  const std::array<std::pair<float, float>, 3> viewports = {
      {{1280.0f, 720.0f}, {1920.0f, 1035.0f}, {2560.0f, 1080.0f}}};
  const std::array<const char*, 9> scenes = {
      "108_C_BUY_CARSELECT", "114_C_BUY_BUYCAR_COLOR", "Anth_EventHub",      "Anth_EventHub_HorizonFinal",
      "Anth_Skill_Tree",     "568_C_UPG_WIZ_SEARCH",   "527_C_UPG_UPGRADES", "300_C_OPT_ASSISTS_DIFFICULTY",
      "H_POST_RACE_RESULTS",
  };

  for (const auto& [vw, vh] : viewports) {
    for (const char* sc_name : scenes) {
      carview::ui::List list;
      const std::string slot = std::string("fh2:") + sc_name;
      host.prepare_scene_overlay(list, vw, vh, slot, sc_name, shift::ui::BackdropOverlayKind::kOptions, 0, 0.72f,
                                 0.15f);
      CHECK(!list.items().empty());
      const auto& r = list.items().front().rect;
      CHECK(std::fabs(r[0] - 0.0f) < 1e-3f && std::fabs(r[1] - 0.0f) < 1e-3f);
      CHECK(std::fabs(r[2] - vw) < 1e-3f && std::fabs(r[3] - vh) < 1e-3f);
    }
  }

  cues.clear();
  host.reset_overlay_slot("fh2:H_POST_RACE_RESULTS");
  carview::ui::List post_list;
  // First entry fires scene-overridden INTRO cue.
  host.prepare_scene_overlay(post_list, 1920.0f, 1035.0f, "fh2:H_POST_RACE_RESULTS", "H_POST_RACE_RESULTS",
                             shift::ui::BackdropOverlayKind::kOptions, 0, 0.74f, 0.05f);
  CHECK(cues.size() == 1u);
  CHECK(cues[0].fmod_cue == "PostRace_Intro");
  // Same focus does not spam audio.
  host.prepare_scene_overlay(post_list, 1920.0f, 1035.0f, "fh2:H_POST_RACE_RESULTS", "H_POST_RACE_RESULTS",
                             shift::ui::BackdropOverlayKind::kOptions, 0, 0.74f, 0.05f);
  CHECK(cues.size() == 1u);
  // Moving focus fires NAVIGATION cue.
  host.prepare_scene_overlay(post_list, 1920.0f, 1035.0f, "fh2:H_POST_RACE_RESULTS", "H_POST_RACE_RESULTS",
                             shift::ui::BackdropOverlayKind::kOptions, 1, 0.74f, 0.05f);
  CHECK(cues.size() == 2u);
  CHECK(cues[1].fmod_cue == "Menu_Move");
  CHECK(host.overlay_focus_for("fh2:H_POST_RACE_RESULTS") == 1);
  CHECK(host.active_overlay_slot() == "fh2:H_POST_RACE_RESULTS");
}

void test_aspect_layout_and_super_stacker_invariants() {
  const auto l169 = shift::ui::AspectLayout::compute(1280.0f, 720.0f);
  const auto l185 = shift::ui::AspectLayout::compute(1920.0f, 1035.0f);
  const auto l219 = shift::ui::AspectLayout::compute(2560.0f, 1080.0f);

  CHECK(std::fabs(l169.base_scale - 1.0f) < 1e-4f);
  CHECK(l185.viewport_w > l185.base_scale * 1280.0f);
  CHECK(l219.viewport_w > l219.base_scale * 1280.0f);
  CHECK(l219.canvas_rect.x0 > 0.0f);
  CHECK(std::fabs(l219.canvas_rect.y0) < 1e-3f);

  using shift::ui::v4::AnarkContractEngine;
  using shift::ui::v4::ContractKind;
  CHECK(AnarkContractEngine::classify_contract("SUPER_STACKER") == ContractKind::kSuperStacker);
  CHECK(AnarkContractEngine::classify_contract("SUPER_STACKER_LINKAGE") == ContractKind::kSuperStackerLinkage);
  CHECK(AnarkContractEngine::classify_contract("PROGRESS_BAR") == ContractKind::kProgressBar);
  CHECK(AnarkContractEngine::classify_contract("PAUSE_MENU_BUTTON") == ContractKind::kPauseMenuButton);
  CHECK(AnarkContractEngine::classify_contract("HUD_COMBINED_NOTIFICATION") == ContractKind::kHudCombinedNotification);

  AnarkContractEngine eng;
  eng.push_notification({"EVENT COMPLETE", "+12,500 CR", {}, 2.0f, 0.0f});
  CHECK(eng.queued_notification_count() == 1u);
  CHECK(eng.active_notification() != nullptr && eng.active_notification()->title == "EVENT COMPLETE");
}

}  // namespace

int main() {
  test_career_overlay_backdrops_and_audio_cues();
  test_aspect_layout_and_super_stacker_invariants();
  if (g_failures != 0) {
    std::fprintf(stderr, "ui4_m55_career_screens_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("ui4_m55_career_screens_tests: OK\n");
  return 0;
}
