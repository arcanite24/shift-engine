// P6 structural verification tests for guest-authoritative particles:
// 1. Guest authority & zero phantom heuristic particles (braking_skid 0-smoke / rewind / reset clearing).
// 2. Live emitter/particle reconciliation (world + local-space transform, age/life fade, flipbook/gradient row,
//    alpha vs additive routing, dead/NaN rejection, loud unresolved-effect diagnostics).
// 3. Native-aspect retail .xds flipbook UV/mip integrity (no 8x1 squashing, no authored alpha mutation,
//    exact 3-row gradient V packing).
// 4. Mandatory negative controls proving defect detection names the offending object/defect.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "forzatech_particle_reconcile.h"
#include "render/particle_native_textures.h"
#include "world/vfx.h"

namespace {

using shift::forzatech_render::ParticleReconcileDiag;
using shift::forzatech_render::reconcile_guest_particles;

int g_fails = 0;

void fail_msg(const char* name, const std::string& detail) {
  std::fprintf(stderr, "FAIL [%s]: %s\n", name, detail.c_str());
  ++g_fails;
}

void build_test_library(world::ParticleLibrary& lib) {
  world::ParticleEffectDef smoke{};
  smoke.name = "car_tyre_smoke";
  smoke.texture_name = "gr_puffy_smoke_diff.xds";
  smoke.texture2_name = "gr_smoke_grad.xds";
  smoke.shader_kind = world::ParticleShaderKind::kAnimatedRowOnlyGradient;
  smoke.num_frames_x = 4;
  smoke.num_frames_y = 2;
  smoke.anim_rate = 1.0f;
  smoke.num_gradient_rows = 3;
  smoke.additive = false;
  smoke.velocity_quad = false;
  smoke.dynamic_lighting = true;
  smoke.density = 1.25f;
  smoke.rgb_start = {0.9f, 0.9f, 0.9f, 0.0f};
  smoke.rgb_mid = {0.8f, 0.8f, 0.8f, 0.7f};
  smoke.rgb_end = {0.7f, 0.7f, 0.7f, 0.0f};
  smoke.fade_in_to = 0.2f;
  smoke.fade_out_from = 0.7f;
  lib.add_effect(smoke);

  world::ParticleEffectDef sparks{};
  sparks.name = "vehicle_sparks";
  sparks.texture_name = "vehicle_sparks_diff.xds";
  sparks.shader_kind = world::ParticleShaderKind::kDefault;
  sparks.additive = true;
  sparks.velocity_quad = true;
  sparks.dynamic_lighting = false;
  sparks.rgb_start = {1.0f, 0.9f, 0.4f, 1.0f};
  sparks.rgb_mid = {1.0f, 0.7f, 0.2f, 1.0f};
  sparks.rgb_end = {0.8f, 0.2f, 0.0f, 0.0f};
  sparks.fade_in_to = 0.05f;
  sparks.fade_out_from = 0.6f;
  lib.add_effect(sparks);

  world::ParticleEffectDef dirt{};
  dirt.name = "gr_dirt_kickup";
  dirt.texture_name = "gr_dirt_8x1_diff.xds";
  dirt.shader_kind = world::ParticleShaderKind::kAnimatedSoft;
  dirt.num_frames_x = 8;
  dirt.num_frames_y = 1;
  dirt.density = 0.8f;
  dirt.additive = false;
  dirt.rgb_start = {0.6f, 0.5f, 0.4f, 0.8f};
  dirt.rgb_mid = {0.6f, 0.5f, 0.4f, 0.8f};
  dirt.rgb_end = {0.6f, 0.5f, 0.4f, 0.0f};
  dirt.fade_in_to = 0.1f;
  dirt.fade_out_from = 0.75f;
  lib.add_effect(dirt);
}

bool verify_no_phantom_particles(const std::vector<world::ParticleSprite>& alpha,
                                 const std::vector<world::ParticleSprite>& additive, uint32_t expected_alpha,
                                 uint32_t expected_add, std::string& out_err) {
  if (alpha.size() != expected_alpha || additive.size() != expected_add) {
    out_err = "phantom/missing particle batch mismatch: alpha=" + std::to_string(alpha.size()) + " (expected " +
              std::to_string(expected_alpha) + "), additive=" + std::to_string(additive.size()) + " (expected " +
              std::to_string(expected_add) + ")";
    return false;
  }
  return true;
}

bool verify_native_flipbook_aspect(uint32_t tex_w, uint32_t tex_h, int fx, int fy, const carview::ParticleSubUv& uv,
                                   const char* tex_name, std::string& out_err) {
  const float cell_px_w = uv.su * float(tex_w);
  const float cell_px_h = uv.sv * float(tex_h);
  const float expected_w = float(tex_w) / float(fx) - 1.0f;
  const float expected_h = float(tex_h) / float(fy) - 1.0f;
  if (std::fabs(cell_px_w - expected_w) > 0.25f || std::fabs(cell_px_h - expected_h) > 0.25f) {
    out_err = std::string("squashed/misaligned flipbook cell on ") + tex_name + ": got " + std::to_string(cell_px_w) +
              "x" + std::to_string(cell_px_h) + " px, expected ~" + std::to_string(expected_w) + "x" +
              std::to_string(expected_h) + " px";
    return false;
  }
  return true;
}

void test_guest_authority_and_reconciliation() {
  world::ParticleLibrary lib;
  build_test_library(lib);
  const std::array<float, 3> eye{0.0f, 2.0f, -10.0f};

  // Pre-seed stale heuristic phantom smoke puff (e.g. braking_skid regression).
  world::ParticleSprite phantom{};
  phantom.pos = {1.0f, 0.5f, 2.0f};
  phantom.rgba = {0.8f, 0.8f, 0.8f, 0.6f};
  std::vector<world::ParticleSprite> alpha(1, phantom);
  std::vector<world::ParticleSprite> additive(1, phantom);
  std::vector<std::string> used_tex{"stale.xds"};

  // 1. Empty guest particle list under SHIFT_FRAME_FLAG_AUTH_PARTICLES (braking_skid / rewind / reset) MUST clear all.
  ShiftFrameDesc empty_frame{};
  empty_frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  ParticleReconcileDiag d0{};
  reconcile_guest_particles(lib, empty_frame, eye, alpha, additive, used_tex, &d0);
  std::string err;
  if (!verify_no_phantom_particles(alpha, additive, 0u, 0u, err)) {
    fail_msg("auth_empty_clears_phantom", err);
  }
  if (!used_tex.empty()) {
    fail_msg("auth_empty_clears_textures", "expected 0 used_textures on empty auth frame");
  }

  // 2. Live guest emitters:
  //    - Emitter 0: Car_Tyre_Smoke (world-space, 2 live particles + 1 expired/NaN rejected particle)
  //    - Emitter 1: Vehicle_Sparks (local-space transformed by translation (+10, +2, +5), 1 additive particle)
  //    - Emitter 2: NonExistent_Effect (must be reported loudly in diag.unresolved_effects, never silently swapped)
  ShiftParticleEmitterState emitters[3]{};
  std::snprintf(emitters[0].effect_name, sizeof(emitters[0].effect_name), "Car_Tyre_Smoke");
  emitters[0].first_particle = 0u;
  emitters[0].particle_count = 3u;
  emitters[0].flags = 0u;

  std::snprintf(emitters[1].effect_name, sizeof(emitters[1].effect_name), "Vehicle_Sparks");
  emitters[1].first_particle = 3u;
  emitters[1].particle_count = 1u;
  emitters[1].flags = SHIFT_PARTICLE_EMITTER_LOCAL_SPACE;
  emitters[1].world_mat[0] = 1.0f;
  emitters[1].world_mat[5] = 1.0f;
  emitters[1].world_mat[10] = 1.0f;
  emitters[1].world_mat[15] = 1.0f;
  emitters[1].world_mat[12] = 10.0f;
  emitters[1].world_mat[13] = 2.0f;
  emitters[1].world_mat[14] = 5.0f;

  std::snprintf(emitters[2].effect_name, sizeof(emitters[2].effect_name), "NonExistent_Effect");
  emitters[2].first_particle = 4u;
  emitters[2].particle_count = 1u;

  ShiftParticleState pts[5]{};
  // Closer smoke particle (z=0 -> dist=10)
  pts[0] = {{0.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 0.0f}, 1.4f, 1.5f, 0.5f, 1.0f, 0.75f, 128.0f};
  // Farther smoke particle (z=20 -> dist=30, must sort BEFORE pts[0] in back-to-front alpha list)
  pts[1] = {{0.0f, 1.0f, 20.0f}, {0.0f, 0.5f, 0.0f}, 2.0f, 2.0f, 0.4f, 1.0f, 0.25f, 40.0f};
  // Dead/invalid particle (lifetime == 0) -> must be rejected
  pts[2] = {{0.0f, 1.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, 0.5f, 0.0f, 0.0f, 0.0f};
  // Local-space spark at (1, 0, 2) -> world (11, 2, 7)
  pts[3] = {{1.0f, 0.0f, 2.0f}, {3.0f, 2.0f, -1.0f}, 0.2f, 0.6f, 0.2f, 0.8f, 0.0f, 0.0f};
  // Particle under unresolved emitter
  pts[4] = {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 1.0f, 1.0f, 0.1f, 1.0f, 0.0f, 0.0f};

  ShiftFrameDesc f{};
  f.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  f.particle_emitter_count = 3u;
  f.particle_emitters = emitters;
  f.particle_count = 5u;
  f.particles = pts;

  ParticleReconcileDiag diag{};
  reconcile_guest_particles(lib, f, eye, alpha, additive, used_tex, &diag);

  if (alpha.size() != 2u || additive.size() != 1u) {
    fail_msg("reconcile_counts", "expected alpha=2 additive=1, got alpha=" + std::to_string(alpha.size()) +
                                     " additive=" + std::to_string(additive.size()));
    return;
  }
  if (diag.rejected_particle_count != 1u || diag.unresolved_effect_count != 1u || diag.unresolved_effects.empty() ||
      diag.unresolved_effects[0] != "nonexistent_effect") {
    fail_msg("loud_unresolved_and_rejected", "expected rejected=1 unresolved=1 ('nonexistent_effect'), got rejected=" +
                                                 std::to_string(diag.rejected_particle_count) +
                                                 " unresolved=" + std::to_string(diag.unresolved_effect_count));
  }
  // Verify back-to-front alpha sort (farther z=20 must come first).
  if (alpha[0].pos[2] < alpha[1].pos[2]) {
    fail_msg("alpha_back_to_front_sort", "expected farther particle (z=20) before closer particle (z=0)");
  }
  // Verify gradient wiring & exact 3-row gradient V = (row + 0.5) / 3.0.
  if (!alpha[0].use_gradient || alpha[0].texture2_slot == 0u) {
    fail_msg("gradient_binding", "expected Car_Tyre_Smoke to bind Texture2 gradient slot");
  }
  const float gv = alpha[0].gradient_row_v;
  const bool valid_3row = (std::fabs(gv - 0.5f / 3.0f) < 1e-3f) || (std::fabs(gv - 1.5f / 3.0f) < 1e-3f) ||
                          (std::fabs(gv - 2.5f / 3.0f) < 1e-3f);
  if (!valid_3row) {
    fail_msg("gradient_3row_v", "unexpected 3-row gradient_row_v=" + std::to_string(gv));
  }
  // Verify local-space transform applied to additive spark.
  if (std::fabs(additive[0].pos[0] - 11.0f) > 1e-3f || std::fabs(additive[0].pos[1] - 2.0f) > 1e-3f ||
      std::fabs(additive[0].pos[2] - 7.0f) > 1e-3f || !additive[0].additive || !additive[0].velocity_aligned) {
    fail_msg("local_space_spark_transform",
             "expected spark at (11,2,7) additive velocity_aligned, got (" + std::to_string(additive[0].pos[0]) + "," +
                 std::to_string(additive[0].pos[1]) + "," + std::to_string(additive[0].pos[2]) + ")");
  }

  // NEGATIVE CONTROL 1: inject a phantom heuristic smoke sprite -> verifier MUST FAIL naming the batch mismatch.
  auto poisoned_alpha = alpha;
  poisoned_alpha.push_back(phantom);
  std::string neg1_err;
  if (verify_no_phantom_particles(poisoned_alpha, additive, 2u, 1u, neg1_err)) {
    fail_msg("neg_control_phantom_smoke", "negative control failed to detect injected phantom smoke sprite");
  } else if (neg1_err.find("alpha=3") == std::string::npos) {
    fail_msg("neg_control_phantom_smoke_msg", "unexpected negative control message: " + neg1_err);
  }
}

void test_native_aspect_xds_contract() {
  // 512x64 8x1 flipbook (gr_dirt_8x1_diff.xds): each frame is 64x64 natively.
  const auto uv = carview::compute_native_particle_uv(512u, 64u, 8, 1, 3);
  std::string err;
  if (!verify_native_flipbook_aspect(512u, 64u, 8, 1, uv, "gr_dirt_8x1_diff.xds", err)) {
    fail_msg("native_8x1_aspect", err);
  }
  const float expected_u0 = 3.0f / 8.0f + 0.5f / 512.0f;
  if (std::fabs(uv.u0 - expected_u0) > 1e-4f) {
    fail_msg("native_8x1_frame3_u0", "expected u0=" + std::to_string(expected_u0) + ", got " + std::to_string(uv.u0));
  }
  const uint32_t mips = carview::compute_native_particle_mips(512u, 64u);
  if (mips < 6u || mips > 7u) {
    fail_msg("native_8x1_mips", "expected 6..7 mip levels for 512x64, got " + std::to_string(mips));
  }

  // Verify authored alpha is NEVER mutated by prepare_native_particle_image.
  fh1::RgbaImage authored{};
  authored.width = 4u;
  authored.height = 4u;
  authored.rgba.assign(4u * 4u * 4u, 200u);
  authored.rgba[3] = 17u;  // Authored alpha pixel
  authored.rgba[7] = 240u;
  if (!carview::prepare_native_particle_image(authored.rgba.data(), authored.rgba.size(), authored.width,
                                              authored.height, false) ||
      authored.rgba[3] != 17u || authored.rgba[7] != 240u) {
    fail_msg("preserve_authored_alpha", "prepare_native_particle_image mutated authored alpha bytes");
  }

  // Verify exact 3-row gradient V packing preserves both soft_depth_m and grad_v = 2.5/3.0.
  const float packed = carview::pack_particle_soft_and_grad(1.25f, true, 2.5f / 3.0f);
  const float decoded_q = std::max(std::floor(packed * 0.25f) - 1.0f, 0.0f);
  const float decoded_soft = (packed * 0.25f - std::floor(packed * 0.25f)) * 4.0f;
  const float decoded_gv = decoded_q / 255.0f;
  if (std::fabs(decoded_soft - 1.25f) > 0.01f || std::fabs(decoded_gv - (2.5f / 3.0f)) > 0.005f) {
    fail_msg("pack_soft_and_grad",
             "roundtrip mismatch: soft=" + std::to_string(decoded_soft) + " grad_v=" + std::to_string(decoded_gv));
  }

  // NEGATIVE CONTROL 2: squashed 256x256 cell UV (su = 0.0125 instead of 0.123) -> verifier MUST FAIL naming file.
  carview::ParticleSubUv squashed = uv;
  squashed.su *= 0.5f;
  std::string neg2_err;
  if (verify_native_flipbook_aspect(512u, 64u, 8, 1, squashed, "gr_dirt_8x1_diff.xds", neg2_err)) {
    fail_msg("neg_control_squashed_8x1", "negative control failed to detect squashed 8x1 flipbook");
  } else if (neg2_err.find("gr_dirt_8x1_diff.xds") == std::string::npos) {
    fail_msg("neg_control_squashed_8x1_msg", "negative control did not name gr_dirt_8x1_diff.xds: " + neg2_err);
  }
}

void test_retail_effects_zip_native_dimensions() {
  const std::filesystem::path media_dir = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base\media)";
  if (!std::filesystem::exists(media_dir / "effects.zip")) {
    std::printf("SKIP retail effects.zip native dimension check (not present)\n");
    return;
  }
  world::ParticleLibrary lib;
  if (!lib.load(media_dir, {})) {
    fail_msg("load_retail_effects_zip", "failed to load retail effects.zip");
    return;
  }
  fh1::RgbaImage dirt{};
  if (!lib.decode_texture("gr_dirt_8x1_diff.xds", dirt)) {
    fail_msg("decode_gr_dirt_8x1", "failed to decode retail gr_dirt_8x1_diff.xds");
    return;
  }
  std::printf("RETAIL_XDS gr_dirt_8x1_diff.xds: %ux%u (total effects=%zu, xds=%zu)\n", dirt.width, dirt.height,
              lib.effects().size(), lib.xds_names().size());
  const uint32_t long_side = std::max(dirt.width, dirt.height);
  const uint32_t short_side = std::max(1u, std::min(dirt.width, dirt.height));
  if (long_side < short_side * 4u) {
    fail_msg("retail_8x1_nonsquare", "expected non-square strip for gr_dirt_8x1_diff.xds");
  }
  const int fx = (dirt.width >= dirt.height) ? 8 : 1;
  const int fy = (dirt.width >= dirt.height) ? 1 : 8;
  const auto uv = carview::compute_native_particle_uv(dirt.width, dirt.height, fx, fy, 0);
  std::string err;
  if (!verify_native_flipbook_aspect(dirt.width, dirt.height, fx, fy, uv, "gr_dirt_8x1_diff.xds", err)) {
    fail_msg("retail_8x1_native_uv", err);
  }
}

}  // namespace

int main() {
  test_guest_authority_and_reconciliation();
  test_native_aspect_xds_contract();
  test_retail_effects_zip_native_dimensions();
  if (g_fails > 0) {
    std::fprintf(stderr, "particles_ownership_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("particles_ownership_tests PASS\n");
  return 0;
}
