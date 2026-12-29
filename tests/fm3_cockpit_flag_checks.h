#pragma once
// Regression & negative-control checks for FM3 AmalfiGP ANIM_FLAG_* s0/s1 sampler swap
// and FM3 FOR_Fiesta_09 cockpit dash material scale / submat classification (#776).

#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "cars/shader_settings.h"
#include "fm3_material_resolve.h"
#include "showroom_car_material.h"
#include "showroom_internal.h"

namespace fm3_cockpit_flag_checks {

template <typename CheckFn>
inline void run_all(CheckFn&& check) {
  auto near_f = [](float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; };
  world::TrackMaterialSettings ts{};

  // 1. FM3 AmalfiGP ANIM_FLAG_DIFF_SPEC_BUMP_2_NOLM & ANIM_FLAG_DIFF_SPEC_BUMP_SWING_2 swap s0/s1.
  {
    const std::array<uint32_t, 8> slots{
        100u, 200u, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture, world::kNoTexture,
        700u};
    const std::vector<std::array<float, 4>> pc{};

    world::MeshMaterial mm_nolm{};
    mm_nolm.albedo = 100u;
    mm_nolm.light_map = 700u;  // stale lightmap must be cleared on _NOLM
    world::WorldVisualBatch b_nolm{};
    world::refine_fm3_material_and_batch("ANIM_FLAG_DIFF_SPEC_BUMP_2_NOLM", "flag", slots, pc, ts, false, mm_nolm,
                                         b_nolm);
    check(mm_nolm.albedo == 200u && mm_nolm.normal_map == 100u && mm_nolm.light_map == world::kNoTexture,
          "FM3 AmalfiGP ANIM_FLAG_DIFF_SPEC_BUMP_2_NOLM swaps albedo=s1, normal_map=s0, clears light_map");

    world::MeshMaterial mm_sw{};
    mm_sw.albedo = 100u;
    world::WorldVisualBatch b_sw{};
    world::refine_fm3_material_and_batch("ANIM_FLAG_DIFF_SPEC_BUMP_SWING_2", "flag", slots, pc, ts, false, mm_sw, b_sw);
    check(mm_sw.albedo == 200u && mm_sw.normal_map == 100u && mm_sw.light_map == 700u,
          "FM3 AmalfiGP ANIM_FLAG_DIFF_SPEC_BUMP_SWING_2 swaps albedo=s1, normal_map=s0, keeps s7 light_map");

    // Negative control 1: ANIM_FLAGPOLE_* must NOT swap s0/s1.
    world::MeshMaterial mm_pole{};
    mm_pole.albedo = 100u;
    world::WorldVisualBatch b_pole{};
    world::refine_fm3_material_and_batch("ANIM_FLAGPOLE_DIFF_SPEC_SWING_1", "pole", slots, pc, ts, false, mm_pole,
                                         b_pole);
    check(mm_pole.albedo == 100u && mm_pole.normal_map == world::kNoTexture,
          "FM3 NC: ANIM_FLAGPOLE_DIFF_SPEC_SWING_1 keeps albedo=s0 unswapped");

    // Negative control 2: FH1/FH2 H_ANIM_FLAG_* must NOT be touched by FM3 material resolver.
    world::MeshMaterial mm_fh1{};
    mm_fh1.albedo = 100u;
    world::WorldVisualBatch b_fh1{};
    world::refine_fm3_material_and_batch("H_ANIM_FLAG_DIFF_SPEC_NORM_3_LM", "flag", slots, pc, ts, false, mm_fh1,
                                         b_fh1);
    check(mm_fh1.albedo == 100u && mm_fh1.normal_map == world::kNoTexture,
          "FH1/FH2 NC: H_ANIM_FLAG_* untouched by refine_fm3_material_and_batch");
  }

  // 2. FM3 FOR_Fiesta_09 cockpit dash material scale (1.0x for bump_plastic/leather/plastic, submat 33 for plastic)
  //    vs FH1/FH2 negative controls (0.30x bump_plastic, 0.50x leather/plastic, submat 0).
  {
    cars::CarShaderOverrides ov{};
    cars::ShaderSettingsSet fm3_s{};
    fm3_s.is_v11_shader_profile = true;
    cars::ShaderSettingsSet fh1_s{};
    fh1_s.is_v11_shader_profile = false;

    auto eval_mat = [&](std::string_view tech, const cars::ShaderSettingsSet& s, float& sub, float& k) {
      sub = 0.0f;
      carview::ShowroomPush push{};
      carview::configure_interior_draw(tech, ov, sub, push, &s);
      k = push.tint[0];
    };

    float sub = 0.0f, k = 0.0f;
    eval_mat("cockpit_bump_plastic", fm3_s, sub, k);
    check(near_f(k, 1.00f), "FM3 shaders_v11 cockpit_bump_plastic uses retail 1.0x albedo (not FH1 0.30x)");
    eval_mat("cockpit_leather", fm3_s, sub, k);
    check(near_f(k, 1.00f), "FM3 shaders_v11 cockpit_leather uses retail 1.0x albedo (not FH1 0.50x)");
    eval_mat("cockpit_plastic", fm3_s, sub, k);
    check(near_f(k, 1.00f) && near_f(sub, 33.0f),
          "FM3 shaders_v11 cockpit_plastic uses retail 1.0x albedo + submat 33 (MinShadowValue=1.50)");
    eval_mat("cockpit_mottled", fm3_s, sub, k);
    check(near_f(k, 0.35f), "FM3 shaders_v11 cockpit_mottled preserves Normal.xml CockpitPlasticPaintScale=0.35");

    // FH1/FH2 negative controls: exact v16 PaintScale defaults preserved bit-identical!
    eval_mat("cockpit_bump_plastic", fh1_s, sub, k);
    check(near_f(k, 0.30f) && near_f(sub, 0.0f), "FH1/FH2 NC: cockpit_bump_plastic keeps 0.30x scale");
    eval_mat("cockpit_leather", fh1_s, sub, k);
    check(near_f(k, 0.50f) && near_f(sub, 21.0f), "FH1/FH2 NC: cockpit_leather keeps 0.50x scale");
    eval_mat("cockpit_plastic", fh1_s, sub, k);
    check(near_f(k, 0.50f) && near_f(sub, 0.0f), "FH1/FH2 NC: cockpit_plastic keeps 0.50x scale & submat 0");
  }
}

}  // namespace fm3_cockpit_flag_checks
