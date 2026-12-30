// Regression tests for retail FH1 emissive .fxobj flags/gains and desktop reflection cadence.
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "render_modern.h"
#include "shift/core/io_utils.h"
#include "world/world.h"
#include "world/world_material_constants.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_emissive_fxobj_contracts() {
  std::array<uint32_t, 8> slots{};
  slots.fill(world::kNoTexture);
  slots[0] = 10u;
  slots[2] = 12u;
  slots[4] = 14u;
  slots[5] = 15u;
  const world::TrackMaterialSettings ts{};
  std::vector<std::array<float, 4>> pc = {
      {1.0f, 1.0f, 2.25f, 1.0f},  // c360_0.z = 2.25 emissive gain
      {1.0f, 1.0f, 1.0f, 1.0f},
      {1.5f, 1.0f, 0.0f, 0.0f},
  };

  // Positive control 1: H_DIFF_SPEC_REFL_EMISSIVE_AO_4 (no slot-3 EmissiveMap) sets kWmfHiReflEmissive & preserves
  // c0.z.
  const auto refl_em = world::resolve_effect_material("H_DIFF_SPEC_REFL_EMISSIVE_AO_4", slots, slots, pc, ts, 0u);
  check((refl_em.material.mat_consts.shader_flags_hi & world::kWmfHiReflEmissive) != 0u,
        "H_DIFF_SPEC_REFL_EMISSIVE_AO_4 sets kWmfHiReflEmissive");
  check(std::fabs(refl_em.material.mat_consts.c0[2] - 2.25f) < 1e-5f,
        "H_DIFF_SPEC_REFL_EMISSIVE_AO_4 preserves pc[0][2] in c0.z");

  // Negative control: plain H_DIFF_SPEC_REFL_AO_4 must NOT set kWmfHiReflEmissive.
  const auto refl_only = world::resolve_effect_material("H_DIFF_SPEC_REFL_AO_4", slots, slots, pc, ts, 0u);
  check((refl_only.material.mat_consts.shader_flags_hi & world::kWmfHiReflEmissive) == 0u,
        "NC: plain H_DIFF_SPEC_REFL_AO_4 must NOT set kWmfHiReflEmissive");

  // Positive + negative control for retail Draw #1589 dummy 2x2 texture in slot 3.
  auto dummy_slots = slots;
  dummy_slots[3] = 99u;
  dummy_slots[7] = 77u;
  const auto refl_em_lm =
      world::resolve_effect_material("H_DIFF_SPEC_REFL_EMISSIVE_AO_4_LM", dummy_slots, dummy_slots, pc, ts, 0u);
  check((refl_em_lm.material.mat_consts.shader_flags_hi & world::kWmfHiReflEmissive) != 0u &&
            refl_em_lm.material.is_emissive_map == 0u,
        "H_DIFF_SPEC_REFL_EMISSIVE_AO_4_LM sets kWmfHiReflEmissive even with slot-3 2x2 dummy");
  const auto refl_lm_only =
      world::resolve_effect_material("H_DIFF_SPEC_REFL_AO_4_LM", dummy_slots, dummy_slots, pc, ts, 0u);
  check((refl_lm_only.material.mat_consts.shader_flags_hi & world::kWmfHiReflEmissive) == 0u,
        "NC: H_DIFF_SPEC_REFL_AO_4_LM with slot-3 dummy must NOT set kWmfHiReflEmissive");

  // Positive control 2: H_DIFF_SPEC_EMISSIVE_2 (slot-3 EmissiveMap) preserves pc[0][2] in c0.z.
  auto em_slots = slots;
  em_slots[3] = 13u;
  const auto em2 = world::resolve_effect_material("H_DIFF_SPEC_EMISSIVE_2", em_slots, em_slots, pc, ts, 0u);
  check(em2.material.is_emissive_map == world::kEmissiveOnly, "H_DIFF_SPEC_EMISSIVE_2 binds slot-3 emissive");
  check(std::fabs(em2.material.mat_consts.c0[2] - 2.25f) < 1e-5f, "H_DIFF_SPEC_EMISSIVE_2 preserves pc[0][2] in c0.z");
  check((em2.material.mat_consts.shader_flags_hi & world::kWmfHiReflEmissive) == 0u,
        "NC: H_DIFF_SPEC_EMISSIVE_2 uses EmissiveMap, not kWmfHiReflEmissive");

  // Verify retail H_DIFF_SPEC_REFL_EMISSIVE_AO_4[_LM] PS[4] window mask formula (no 2x spec_mask inflation).
  const auto root = std::filesystem::path(__FILE__).parent_path().parent_path();
  std::string terrain_glsl;
  check(shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl",
                                    terrain_glsl),
        "read world_terrain_road_family.glsl");
  check(terrain_glsl.find("float win_m = clamp(spec_mask - 0.25, 0.0, 1.0);") != std::string::npos,
        "refl emissive uses exact retail win_m = clamp(spec_mask - 0.25, 0.0, 1.0)");
  check(terrain_glsl.find("clamp(spec_mask * 2.0, 0.0, 1.0) - 0.25") == std::string::npos,
        "NC: refl emissive must NOT multiply spec_mask by 2.0 before -0.25");
}

void test_desktop_reflection_cadence() {
  // Desktop unclamped rate (1.0): 1 face every frame cycling 0..5 across frames 1..6 (24 Hz full cube at 144 fps).
  for (uint64_t f = 1; f <= 6; ++f) {
    const auto st = carview::modern::schedule_reflections(f, 1.0f, true, false, false);
    check(st.render_cubemap && st.face_count == 1 && st.first_face == uint32_t(f - 1),
          "desktop rate=1.0 schedules 1 cubemap face per frame cycling 0..5");
  }
  // High-Hz desktop multi-face cadence: rate=2.0 schedules 2 faces/frame (0, 2, 4 => 48 Hz full cube at 144 fps).
  for (uint64_t f = 1; f <= 3; ++f) {
    const auto st = carview::modern::schedule_reflections(f, 2.0f, true, false, false);
    check(st.render_cubemap && st.face_count == 2 && st.first_face == uint32_t((f - 1) * 2),
          "desktop rate=2.0 schedules 2 cubemap faces per frame cycling 0,2,4");
  }
  // Full 6-face-per-frame cadence: rate=6.0 updates all 6 faces every frame.
  const auto full6 = carview::modern::schedule_reflections(5, 6.0f, true, false, false);
  check(full6.render_cubemap && full6.face_count == 6 && full6.first_face == 0,
        "desktop rate=6.0 schedules all 6 cubemap faces per frame");
  // Negative control: clamped 0.5 rate skips alternating frames.
  const auto skip = carview::modern::schedule_reflections(2, 0.5f, true, false, false);
  check(!skip.render_cubemap, "NC: clamped rate=0.5 skips frame 2");
  // Negative control: showroom_env.cpp must not re-enable desktop 60 Hz phase-split on non-Apple desktop.
  const auto root = std::filesystem::path(__FILE__).parent_path().parent_path();
  std::string env_cpp;
  check(shift::core::read_text_file(root / "apps/carview/showroom_env.cpp", env_cpp), "read showroom_env.cpp");
  check(env_cpp.find("desktop_phase_split") == std::string::npos,
        "NC: showroom_env.cpp must not throttle Windows/Linux desktop cubemap to desktop_phase_split");
}

}  // namespace

int main() {
  test_emissive_fxobj_contracts();
  test_desktop_reflection_cadence();
  if (g_fail != 0) {
    std::fprintf(stderr, "emissive_reflection_parity_tests: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("emissive_reflection_parity_tests: ALL PASS\n");
  return 0;
}
