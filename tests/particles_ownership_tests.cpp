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
#include <optional>
#include <string>
#include <vector>

#include "forzatech_particle_reconcile.h"
#include "render/particle_native_textures.h"
#include "shift/core/io_utils.h"
#include "shift/vfs/vfs.h"
#include "world/vfx.h"
#include "world/vfx_vfs_loader.h"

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
    fail_msg("reconcile_counts", "expected alpha=2 additive=1");
    return;
  }
  if (diag.rejected_particle_count != 1u || diag.unresolved_effect_count != 1u || diag.unresolved_effects.empty() ||
      diag.unresolved_effects[0] != "nonexistent_effect") {
    fail_msg("loud_unresolved_and_rejected", "expected rejected=1 unresolved=1 ('nonexistent_effect')");
  }
  if (alpha[0].pos[2] < alpha[1].pos[2]) {
    fail_msg("alpha_back_to_front_sort", "expected farther particle (z=20) before closer particle (z=0)");
  }
  if (!alpha[0].use_gradient || alpha[0].texture2_slot == 0u) {
    fail_msg("gradient_binding", "expected Car_Tyre_Smoke to bind Texture2 gradient slot");
  }
  const float gv = alpha[0].gradient_row_v;
  if (std::fabs(gv - 0.5f / 3.0f) >= 1e-3f && std::fabs(gv - 1.5f / 3.0f) >= 1e-3f &&
      std::fabs(gv - 2.5f / 3.0f) >= 1e-3f) {
    fail_msg("gradient_3row_v", "unexpected 3-row gradient_row_v=" + std::to_string(gv));
  }
  if (std::fabs(additive[0].pos[0] - 11.0f) > 1e-3f || std::fabs(additive[0].pos[1] - 2.0f) > 1e-3f ||
      std::fabs(additive[0].pos[2] - 7.0f) > 1e-3f || !additive[0].additive || !additive[0].velocity_aligned) {
    fail_msg("local_space_spark_transform", "expected spark at (11,2,7) additive velocity_aligned");
  }
  // 2.0x half-extent diameter scaling (retail CParticle+32/+34 & SParticleNew+60 are half-extents) + negative control.
  if (std::fabs(alpha[0].size_x - 4.0f) > 1e-3f || std::fabs(alpha[1].size_x - 2.8f) > 1e-3f ||
      std::fabs(alpha[1].size_y - 3.0f) > 1e-3f || std::fabs(alpha[0].size_x - 2.0f) < 0.1f) {
    fail_msg("half_extent_2x_scale", "expected 2.0x full diameters (4.0, 2.8x3.0)");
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

void test_round3_playground_shader_and_backfire_contract() {
  // 1. Retail Backfire.xml: additive + light_influence.x=2.5 + max_screen_size=1.0 + Backfire0..21 normalization.
  world::ParticleEffectDef bf{};
  const std::string bf_xml =
      R"(<Effect Version="14"><EmitterProperties type="SuperSpray">)"
      R"(<ParticleShaderType value="_animated"/><Animation rate="1.0" numFramesX="4" numFramesY="1"/>)"
      R"(</EmitterProperties><Render><ParticleType value="Quad" dynamic_lighting="1" forceEdgeOnFadeOff="1" max_screen_size="1.0">)"
      R"(<light_influence v.x="2.5" v.y="1.5" v.z="2.0" v.w="1.0"/>)"
      R"(<specular_light_influence v.x="15.0" v.y="20.0" v.z="0.5" v.w="0.0"/>)"
      R"(<Texture value="GR_Backfire_DIFF.xds"/><Material><BlendType value="additive"/>)"
      R"(<RGBStart r="1.0" g="0.85" b="0.4" a="1.0"/><RGBMid r="1.0" g="0.6" b="0.2" a="0.9"/>)"
      R"(<RGBEnd r="0.3" g="0.1" b="0.0" a="0.0"/><FadeInTo fadeInTo="0.1"/><FadeOutFrom fadeOutFrom="0.6"/>)"
      R"(</Material></ParticleType></Render></Effect>)";
  if (!world::parse_particle_effect_xml(bf_xml, "backfire", bf)) {
    fail_msg("parse_backfire_xml", "failed to parse Backfire XML");
    return;
  }
  if (!bf.additive || std::fabs(bf.light_influence[0] - 2.5f) > 1e-4f ||
      std::fabs(bf.ext.specular_light_influence - 15.0f) > 1e-4f ||
      std::fabs(bf.ext.spec_light_power - 20.0f) > 1e-4f || std::fabs(bf.ext.spec_light_min_dif - 0.5f) > 1e-4f ||
      !bf.ext.force_edge_on_fade_off || std::fabs(bf.max_screen_size - 1.0f) > 1e-4f) {
    fail_msg("backfire_ext_fields", "Backfire XML ext fields / light_influence.x / spec / forceEdgeOnFadeOff mismatch");
  }

  // 2. FacingMatchesVelocity on BillboardedQuad MUST NOT flip velocity_quad=true (sets UV-flip flag instead).
  world::ParticleEffectDef fmv_def{};
  const std::string fmv_xml =
      R"(<Effect Version="14"><EmitterProperties><ParticleShaderType value="_soft"/></EmitterProperties>)"
      R"(<Render><ParticleType value="BillboardedQuad" facingMatchesVelocity="1" max_screen_size="18.01">)"
      R"(<Texture value="GR_Smoke_DIFF.xds"/><Material><BlendType value="alpha"/>)"
      R"(<RGBStart r="1" g="1" b="1" a="1"/><RGBMid r="1" g="1" b="1" a="1"/><RGBEnd r="1" g="1" b="1" a="0"/>)"
      R"(</Material></ParticleType></Render></Effect>)";
  if (!world::parse_particle_effect_xml(fmv_xml, "gravelbits", fmv_def) || fmv_def.velocity_quad ||
      !fmv_def.ext.facing_matches_velocity || std::fabs(fmv_def.max_screen_size - 18.01f) > 1e-3f) {
    fail_msg("facing_matches_vel_and_max_scr",
             "facingMatchesVelocity must keep velocity_quad=false and preserve uncapped max_screen_size=18.01");
  }

  // 3. Reconcile Backfire0 & Backfire21 -> "backfire", while Backfire_Bogus stays loudly unresolved.
  world::ParticleLibrary lib;
  lib.add_effect(bf);
  lib.add_effect(fmv_def);
  ShiftParticleEmitterState em[3]{};
  std::snprintf(em[0].effect_name, sizeof(em[0].effect_name), "Backfire0");
  em[0].first_particle = 0u;
  em[0].particle_count = 1u;
  std::snprintf(em[1].effect_name, sizeof(em[1].effect_name), "Backfire21");
  em[1].first_particle = 1u;
  em[1].particle_count = 1u;
  std::snprintf(em[2].effect_name, sizeof(em[2].effect_name), "Backfire_Bogus");
  em[2].first_particle = 2u;
  em[2].particle_count = 1u;
  ShiftParticleState pts[3]{};
  pts[0] = {{0.0f, 0.5f, 0.0f}, {0.0f, 0.0f, -5.0f}, 0.15f, 0.35f, 0.03f, 0.10f, 0.0f, 0.0f};
  pts[1] = {{1.0f, 0.5f, 0.0f}, {0.0f, 0.0f, -5.0f}, 0.20f, 0.40f, 0.03f, 0.10f, 0.0f, 0.0f};
  pts[2] = {{2.0f, 0.5f, 0.0f}, {0.0f, 0.0f, -5.0f}, 0.20f, 0.40f, 0.03f, 0.10f, 0.0f, 0.0f};
  ShiftFrameDesc fr{};
  fr.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  fr.particle_emitter_count = 3u;
  fr.particle_emitters = em;
  fr.particle_count = 3u;
  fr.particles = pts;
  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> tex;
  ParticleReconcileDiag diag{};
  reconcile_guest_particles(lib, fr, {0.0f, 2.0f, -10.0f}, alpha, add, tex, &diag);
  if (add.size() != 2u || diag.unresolved_effect_count != 1u || diag.unresolved_effects.empty() ||
      diag.unresolved_effects[0] != "backfire_bogus") {
    fail_msg("backfire_numbered_reconcile",
             "expected 2 Backfire sprites + 1 unresolved 'backfire_bogus', got add=" + std::to_string(add.size()) +
                 " unresolved=" + std::to_string(diag.unresolved_effect_count));
    return;
  }
  if (std::fabs(add[0].size_x - 0.30f) > 1e-3f || std::fabs(add[0].size_y - 0.70f) > 1e-3f ||
      std::fabs(add[0].max_screen_size - 1.0f) > 1e-3f || !add[0].ext.force_edge_on_fade_off ||
      std::fabs(add[0].light_influence[0] - 2.5f) > 1e-3f) {
    fail_msg("backfire_sprite_fields",
             "Backfire sprite missing 2x scale, max_screen_size=1.0, light_influence.x=2.5, or edge fade");
  }

  // 4. Dual-frame flipbook crossfade: rate=1.0, 4 frames -> span = 3.0.
  // u=0.25 -> frame_f=0.75 (f0=0, f1=1, blend=0.0); u=0.30 -> frame_f=0.90 (f0=0, f1=1, blend=0.5);
  // u=1.00 -> frame_f=3.00 (f0=3, f1=3, blend=0.0 — NO wrap to frame 0!).
  int f0 = -1, f1 = -1;
  float bl = -1.0f;
  world::eval_retail_flipbook_frame(0.25f, 1.0f, 4, 1, 0, true, f0, f1, bl);
  if (f0 != 0 || f1 != 1 || std::fabs(bl) > 1e-4f) {
    fail_msg("flipbook_hold_80pct", "expected f0=0 f1=1 blend=0 at u=0.25");
  }
  world::eval_retail_flipbook_frame(0.30f, 1.0f, 4, 1, 0, true, f0, f1, bl);
  if (f0 != 0 || f1 != 1 || std::fabs(bl - 0.5f) > 1e-3f) {
    fail_msg("flipbook_crossfade_20pct", "expected f0=0 f1=1 blend=0.5 at u=0.30, got blend=" + std::to_string(bl));
  }
  world::eval_retail_flipbook_frame(1.0f, 1.0f, 4, 1, 0, true, f0, f1, bl);
  if (f0 != 3 || f1 != 3) {
    fail_msg("flipbook_no_wrap_end", "expected f0=3 f1=3 at u=1.0 without wrapping to 0");
  }
  const uint32_t packed =
      carview::pack_particle_gpu_flags(true, true, true, false, true, false, true, false, 0.5f, 0.3f);
  if ((packed & 1u) == 0u || (packed & 16u) == 0u || (packed & 64u) == 0u || ((packed >> 8u) & 0xFFu) < 126u ||
      ((packed >> 8u) & 0xFFu) > 129u) {
    fail_msg("pack_gpu_flags_roundtrip", "pack_particle_gpu_flags failed bit/blend roundtrip");
  }
}

void test_round3_fm3_xml_and_classic_particles() {
  // 1. FM3 TireSmoke.xml: NO <RGBMid>, scalar light_influence="0.35" attr, RGBStart.a=0.196 -> RGBEnd.a=0.0.
  const std::string ts_xml =
      R"(<Effect budget="200"><EmitterProperties type="SuperSpray"><Size value="0.74"/></EmitterProperties>)"
      R"(<Render><ParticleType value="BillboardedQuad" dynamic_lighting="1" light_influence="0.350000" max_screen_size="0.85">)"
      R"(<Texture value="Particle_Smoke.tga"/><Material><BlendType value="alpha"/>)"
      R"(<RGBStart r="0.7137" g="0.7216" b="0.7294" a="0.196078"/>)"
      R"(<RGBEnd r="0.8824" g="0.8824" b="0.8824" a="0.000000"/>)"
      R"(</Material></ParticleType></Render></Effect>)";
  world::ParticleEffectDef ts{};
  if (!world::parse_particle_effect_xml(ts_xml, "tiresmoke", ts)) {
    fail_msg("fm3_tiresmoke_parse", "failed to parse FM3 TireSmoke XML");
    return;
  }
  // Must NOT default rgb_mid.a to 1.0 (which blew alpha 5x to 1.0!). At u=0.5, alpha must be ~0.098 <= 0.25.
  if (ts.rgb_mid[3] > 0.11f || ts.rgb_mid[3] < 0.09f || std::fabs(ts.light_influence[3] - 0.35f) > 1e-4f ||
      ts.shader_kind != world::ParticleShaderKind::kDefault) {
    fail_msg("fm3_tiresmoke_2stop_and_scalar_li",
             "expected 2-stop rgb_mid.a~0.098 and scalar light_influence=0.35, got mid.a=" +
                 std::to_string(ts.rgb_mid[3]) + " li.w=" + std::to_string(ts.light_influence[3]));
  }

  // 2. FM3 Sparks1.xml: <ParticleType value="Line"> + <MaxLength value="0.10"> -> untextured velocity streak.
  const std::string sp_xml = R"(<Effect budget="500"><Render><ParticleType value="Line"><MaxLength value="0.100000"/>)"
                             R"(<Material><BlendType value="additive"/><RGBStart r="1" g="0.59" b="0.04" a="1"/>)"
                             R"(<RGBEnd r="1" g="0.39" b="0.20" a="0"/></Material></ParticleType></Render></Effect>)";
  world::ParticleEffectDef sp_def{};
  if (!world::parse_particle_effect_xml(sp_xml, "sparks1", sp_def) || !sp_def.ext.is_line_particle ||
      !sp_def.additive || !sp_def.velocity_quad || std::fabs(sp_def.ext.line_max_length - 0.10f) > 1e-4f ||
      sp_def.light_influence[3] > 1e-4f) {
    fail_msg("fm3_sparks1_line", "FM3 Sparks1 Line/MaxLength/unlit parsing mismatch");
  }

  // 3. FM3 Glass1.xml: <ParticleType value="Quad" dynamic_lighting="0"> + <SpinAxis type="Random"/>.
  const std::string gl_xml =
      R"(<Effect budget="275"><EmitterProperties><SpinAxis type="Random"/></EmitterProperties>)"
      R"(<Render><ParticleType value="Quad" dynamic_lighting="0" max_screen_size="0.10"><Texture value="Particle_Glass.tga"/>)"
      R"(<Material><BlendType value="alpha"/><RGBStart r="0.8" g="0.8" b="0.9" a="1"/>)"
      R"(<RGBEnd r="0.8" g="0.8" b="0.9" a="0"/></Material></ParticleType></Render></Effect>)";
  world::ParticleEffectDef gl_def{};
  if (!world::parse_particle_effect_xml(gl_xml, "glass1", gl_def) || gl_def.velocity_quad ||
      gl_def.light_influence[3] > 1e-4f) {
    fail_msg("fm3_glass1_quad_random", "FM3 Glass1 Quad+SpinAxis=Random must keep velocity_quad=false & unlit");
  }

  // Reconcile FM3 TireSmoke (alpha <= 0.25 at u=0.5) & Sparks1 Line (untextured, length clamped to MaxLength=0.10).
  world::ParticleLibrary lib;
  lib.add_effect(ts);
  lib.add_effect(sp_def);
  ShiftParticleEmitterState em[2]{};
  std::snprintf(em[0].effect_name, sizeof(em[0].effect_name), "TireSmoke");
  em[0].first_particle = 0u;
  em[0].particle_count = 1u;
  std::snprintf(em[1].effect_name, sizeof(em[1].effect_name), "Sparks1");
  em[1].first_particle = 1u;
  em[1].particle_count = 1u;
  ShiftParticleState pts[2]{};
  pts[0] = {{0.0f, 0.5f, 0.0f}, {0.0f, 0.5f, 0.0f}, 0.5f, 0.5f, 0.6f, 1.2f, 0.0f, 0.0f};
  pts[1] = {{1.0f, 0.5f, 0.0f}, {10.0f, 0.0f, 0.0f}, 0.07f, 0.07f, 0.1f, 0.65f, 0.0f, 0.0f};
  ShiftFrameDesc fr{};
  fr.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  fr.particle_emitter_count = 2u;
  fr.particle_emitters = em;
  fr.particle_count = 2u;
  fr.particles = pts;
  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> tex;
  reconcile_guest_particles(lib, fr, {0.0f, 2.0f, -10.0f}, alpha, add, tex, nullptr);
  if (alpha.size() != 1u || alpha[0].rgba[3] > 0.25f || add.size() != 1u || !add[0].ext.untextured ||
      add[0].size_y > 0.101f || add[0].size_y < 0.09f) {
    fail_msg("fm3_reconcile_smoke_and_line", "FM3 TireSmoke alpha or Sparks1 Line streak clamp mismatch");
  }

  // 4. FM3 classic particles.xml parser (<smoke> 2x2 quadrants, <spark>, <glass>).
  const std::string classic_xml =
      R"(<particles><glass><shatter_glass><alphamax value="0.75"/><specularscale value="2.0"/></shatter_glass></glass>)"
      R"(<smoke><tire_smoke><maxalpha value="90"/><color1><red value="255"/><green value="255"/><blue value="255"/><alpha value="90"/></color1>)"
      R"(<textureustart value="0.0"/><textureuwidth value="0.5"/><texturevstart value="0.0"/><texturevwidth value="0.5"/></tire_smoke>)"
      R"(<tire_dirt><maxalpha value="200"/><textureustart value="0.5"/><textureuwidth value="0.5"/><texturevstart value="0.5"/><texturevwidth value="0.5"/></tire_dirt></smoke>)"
      R"(<spark><collision><maxlength value="0.2"/></collision></spark></particles>)";
  world::ParticleLibrary clib;
  if (!world::parse_fm3_classic_particles_xml(classic_xml, clib)) {
    fail_msg("fm3_classic_xml_parse", "parse_fm3_classic_particles_xml returned false");
    return;
  }
  const auto* c_ts = clib.find_effect("fm3_tire_smoke");
  const auto* c_td = clib.find_effect("fm3_tire_dirt");
  const auto* c_sp = clib.find_effect("fm3_sparks");
  const auto* c_gl = clib.find_effect("fm3_glass");
  if (!c_ts || !c_td || !c_sp || !c_gl || !c_td->ext.has_custom_uv_rect ||
      std::fabs(c_td->ext.custom_uv_rect[0] - 0.5f) > 1e-4f || std::fabs(c_td->ext.custom_uv_rect[1] - 0.5f) > 1e-4f ||
      !c_sp->ext.is_line_particle || std::fabs(c_gl->ext.specular_light_influence - 2.0f) > 1e-4f) {
    fail_msg("fm3_classic_xml_defs", "FM3 classic particles.xml definitions/quadrants mismatch");
  }
}

void test_fm3_car_sphere_smoke_fade() {
  const std::string ts_xml =
      R"(<Effect budget="200"><EmitterProperties type="SuperSpray"><Size value="0.74"/></EmitterProperties>)"
      R"(<Render><ParticleType value="BillboardedQuad" dynamic_lighting="1" light_influence="0.35" max_screen_size="0.85">)"
      R"(<Texture value="Particle_Smoke.tga"/><Material><BlendType value="alpha"/>)"
      R"(<RGBStart r="0.71" g="0.72" b="0.73" a="0.196"/><RGBEnd r="0.88" g="0.88" b="0.88" a="0.0"/>)"
      R"(</Material></ParticleType></Render></Effect>)";
  world::ParticleEffectDef ts{};
  if (!world::parse_particle_effect_xml(ts_xml, "tiresmoke", ts)) {
    fail_msg("fm3_cs_parse", "failed to parse TireSmoke XML");
    return;
  }
  world::ParticleLibrary lib;
  lib.add_effect(ts);
  ShiftCarState car0{};
  car0.position[0] = 0.0;
  car0.position[1] = 0.5;
  car0.position[2] = 0.0;
  ShiftParticleEmitterState em{};
  std::snprintf(em.effect_name, sizeof(em.effect_name), "TireSmoke");
  em.first_particle = 0u;
  em.particle_count = 3u;
  ShiftParticleState pts[3]{};
  pts[0] = {{1.5f, 0.5f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 0.5f, 0.6f, 1.2f, 0.0f, 0.0f};
  pts[1] = {{2.0f, 0.5f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 0.5f, 0.6f, 1.2f, 0.0f, 0.0f};
  pts[2] = {{3.5f, 0.5f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 0.5f, 0.6f, 1.2f, 0.0f, 0.0f};
  ShiftFrameDesc fr{};
  fr.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  fr.car_count = 1u;
  fr.cars = &car0;
  fr.particle_emitter_count = 1u;
  fr.particle_emitters = &em;
  fr.particle_count = 3u;
  fr.particles = pts;
  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> tex;
  reconcile_guest_particles(lib, fr, {0.0f, 2.0f, -10.0f}, alpha, add, tex, nullptr);
  if (alpha.size() != 2u) {
    fail_msg("fm3_car_sphere_fade_cull",
             "expected 1.5m smoke faded to 0 leaving 2 sprites, got " + std::to_string(alpha.size()));
    return;
  }
  const float a_mid = (alpha[0].pos[0] < 2.5f) ? alpha[0].rgba[3] : alpha[1].rgba[3];
  const float a_far = (alpha[0].pos[0] > 2.5f) ? alpha[0].rgba[3] : alpha[1].rgba[3];
  const float ratio = a_mid / std::max(a_far, 1e-5f);
  if (ratio < 0.34f || ratio > 0.44f || std::fabs(ratio - 1.0f) < 0.1f) {
    fail_msg("fm3_car_sphere_fade_ratio", "expected 2.0m/3.5m alpha ratio ~0.39, got " + std::to_string(ratio));
  }
}

void test_mounted_fm3_and_fh2_vfs_particles() {
  const std::filesystem::path fm3_disc = R"(C:\Users\neri\code\cobalt-shift\.local\game\disc)";
  if (std::filesystem::exists(fm3_disc / "Media" / "Effects" / "TireSmoke.xml")) {
    shift::vfs::VirtualFileSystem vfs;
    if (auto dm = shift::vfs::DirectoryMount::open(fm3_disc)) {
      vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc);
      world::ParticleLibrary lib;
      if (!world::load_particle_library_from_vfs(lib, vfs, "crownjewel", "crownjewel")) {
        fail_msg("fm3_vfs_load", "failed to load FM3 particle library from VFS");
      } else {
        const auto* ts = lib.find_effect("tiresmoke");
        const auto* sp = lib.find_effect("sparks1");
        const auto* c_ts = lib.find_effect("fm3_tire_smoke");
        if (!ts || ts->rgb_mid[3] > 0.25f || !sp || !sp->ext.is_line_particle || !c_ts) {
          fail_msg("fm3_vfs_effects", "FM3 mounted VFS effects missing tiresmoke/sparks1/fm3_tire_smoke");
        }
        fh1::RgbaImage smoke_tga{}, glass_tga{}, smoke_dds{};
        if (!lib.decode_texture("Particle_Smoke.tga", smoke_tga) || smoke_tga.width != 64u ||
            !lib.decode_texture("Particle_Glass.tga", glass_tga) || glass_tga.width != 64u ||
            !lib.decode_texture("smoke.dds", smoke_dds) || smoke_dds.width != 256u) {
          fail_msg("fm3_vfs_tga_dds_decode",
                   "failed to decode FM3 Particle_Smoke.tga / Particle_Glass.tga / smoke.dds");
        }
      }
    }
  }
  const char* fh2_env = std::getenv("SHIFT_FH2_ISO");
  const std::filesystem::path fh2_iso =
      (fh2_env && *fh2_env)
          ? std::filesystem::path(fh2_env)
          : std::filesystem::path(R"(E:\roms\xbox360\Forza Horizon 2 (USA) (En,Ja,Fr,De,Es,It,Pt,Zh,Pl,Ru).iso)");
  if (std::filesystem::exists(fh2_iso)) {
    if (auto xm = shift::vfs::XisoMount::open(fh2_iso)) {
      shift::vfs::VirtualFileSystem vfs;
      vfs.mount(std::move(xm), shift::vfs::MountLayer::kBaseDisc);
      world::ParticleLibrary lib;
      if (!world::load_particle_library_from_vfs(lib, vfs, "france", "france")) {
        fail_msg("fh2_vfs_load", "failed to load FH2 particle library from XISO");
      } else {
        const auto* bf = lib.find_effect("backfire");
        const auto* sp = lib.find_effect("sparks1");
        const auto* du = lib.find_effect("dust1");
        if (!bf || std::fabs(bf->light_influence[0] - 2.5f) > 0.1f || !sp || !sp->ext.force_edge_on_fade_off || !du ||
            du->ext.spec_light_min_dif < 0.5f) {
          fail_msg("fh2_vfs_effects", "FH2 mounted XISO effects missing Backfire/Sparks1/Dust1 retail fields");
        }
        fh1::RgbaImage bf_tex{};
        if (!lib.decode_texture("GR_Backfire_DIFF.xds", bf_tex) || bf_tex.width == 0u) {
          fail_msg("fh2_vfs_backfire_xds", "failed to decode FH2 GR_Backfire_DIFF.xds");
        }
      }
    }
  }
}

void test_pass_d_auth_particles_collision_and_debris_contract() {
  const std::filesystem::path root = std::filesystem::path(__FILE__).parent_path().parent_path();
  std::string smash_src, life_src;
  if (!shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_guest_smashables.cpp", smash_src) ||
      !shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_world_life.cpp", life_src)) {
    fail_msg("pass_d_read_sources", "failed to read forzatech_guest_smashables.cpp / forzatech_world_life.cpp");
    return;
  }
  auto audit = [](const std::string& sm, const std::string& wl, std::string& err) -> bool {
    if (sm.find("SHIFT_FRAME_FLAG_AUTH_PARTICLES") == std::string::npos ||
        sm.find("if (auth_particles) continue;") == std::string::npos) {
      err = "smashable_burst_unbounded: step_guest_smashables spawns synthetic burst under AUTH_PARTICLES";
      return false;
    }
    if (sm.find("if (showroom_mode_ || auth_particles_active_ || !pos || !normal || !vel) return;") ==
            std::string::npos ||
        wl.find("if (!vfx_atlas_ready_ || showroom_mode_ || auth_particles_active_) return;") == std::string::npos) {
      err =
          "collision_vfx_unbounded: trigger_collision_vfx[_ex] spawns smokecollision cotton-ball under AUTH_PARTICLES";
      return false;
    }
    if (sm.find("smash_world_.read_texture(raw_rec, wt, nullptr)") == std::string::npos ||
        sm.find("v.rgba[0] = 72u;") == std::string::npos || wl.find("185u") != std::string::npos) {
      err = "white_debris_placeholder: smashable debris still flashes untextured white placeholder slabs";
      return false;
    }
    return true;
  };
  std::string err;
  if (!audit(smash_src, life_src, err)) fail_msg("pass_d3_contract", err);
  // Negative control: dropping auth_particles_active_ guard must fail naming collision_vfx_unbounded.
  std::string nc_err;
  const std::string bad_wl = "if (!vfx_atlas_ready_ || showroom_mode_) return;";
  if (audit(smash_src, bad_wl, nc_err) || nc_err.find("collision_vfx_unbounded") == std::string::npos) {
    fail_msg("pass_d3_nc", "negative control failed to catch ungated trigger_collision_vfx");
  }
}

void test_particle_library_reload_invalidates_def_cache() {
  auto make_smoke_frame = [](const ShiftParticleEmitterState& em, const ShiftParticleState& pt) -> ShiftFrameDesc {
    ShiftFrameDesc f{};
    f.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
    f.particle_emitters = &em;
    f.particle_emitter_count = 1u;
    f.particles = &pt;
    f.particle_count = 1u;
    return f;
  };
  ShiftParticleEmitterState em{};
  std::snprintf(em.effect_name, sizeof(em.effect_name), "smoke");
  em.first_particle = 0u;
  em.particle_count = 1u;
  const ShiftParticleState pt{{0.0f, 1.0f, 0.0f}, {0.0f, 0.5f, 0.0f}, 1.0f, 1.0f, 0.25f, 1.0f, 0.0f, 0.0f};
  const ShiftFrameDesc frame = make_smoke_frame(em, pt);
  const std::array<float, 3> eye{0.0f, 1.0f, -5.0f};
  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> tex;
  ParticleReconcileDiag diag{};

  // 1. In-place VFS reload (colorado -> uiworkshop -> colorado crash repro).
  world::ParticleLibrary lib;
  const uint64_t gen0 = lib.generation();
  if (gen0 == 0u) fail_msg("reload_gen_nonzero", "ParticleLibrary generation must be non-zero on construction");

  world::ParticleEffectDef old_def{};
  old_def.name = "smoke";
  old_def.texture_name = "old_smoke.xds";
  lib.add_effect(old_def);
  const uint64_t gen1 = lib.generation();
  if (gen1 == gen0) fail_msg("reload_gen_add_effect", "add_effect did not bump ParticleLibrary generation");

  reconcile_guest_particles(lib, frame, eye, alpha, add, tex, &diag);
  if (diag.unresolved_effect_count != 0u || std::find(tex.begin(), tex.end(), "old_smoke.xds") == tex.end()) {
    fail_msg("reload_initial_smoke", "expected initial old_smoke.xds texture");
  }

  shift::vfs::VirtualFileSystem empty_vfs;
  (void)world::load_particle_library_from_vfs(lib, empty_vfs, "uiworkshop", "colorado", nullptr);
  const uint64_t gen2 = lib.generation();
  if (gen2 == gen1) fail_msg("reload_gen_vfs_reset", "load_particle_library_from_vfs did not bump generation");

  reconcile_guest_particles(lib, frame, eye, alpha, add, tex, &diag);
  if (!alpha.empty() || !add.empty() || diag.unresolved_effect_count != 1u) {
    fail_msg("reload_empty_miss", "expected unresolved smoke after empty VFS reload");
  }

  (void)world::load_particle_library_from_vfs(lib, empty_vfs, "colorado", "colorado", nullptr);
  world::ParticleEffectDef new_def{};
  new_def.name = "smoke";
  new_def.texture_name = "reloaded_smoke.xds";
  lib.add_effect(new_def);
  if (lib.generation() == gen2) fail_msg("reload_gen_second", "second reload did not bump generation");

  reconcile_guest_particles(lib, frame, eye, alpha, add, tex, &diag);
  if (diag.unresolved_effect_count != 0u || std::find(tex.begin(), tex.end(), "reloaded_smoke.xds") == tex.end()) {
    fail_msg("reload_after_vfs", "expected reloaded_smoke.xds without stale pointer or negative-cache hit");
  }

  // 2. Same-address destroy & reconstruct via std::optional in-place reuse.
  std::optional<world::ParticleLibrary> slot;
  slot.emplace();
  const uint64_t gen_a = slot->generation();
  world::ParticleEffectDef addr_a{};
  addr_a.name = "smoke";
  addr_a.texture_name = "addr_a.xds";
  slot->add_effect(addr_a);
  reconcile_guest_particles(*slot, frame, eye, alpha, add, tex, &diag);
  if (std::find(tex.begin(), tex.end(), "addr_a.xds") == tex.end()) {
    fail_msg("reload_addr_a", "expected addr_a.xds before destroy");
  }
  const world::ParticleLibrary* prev_addr = &*slot;
  slot.reset();
  slot.emplace();
  if (&*slot != prev_addr) fail_msg("reload_addr_same", "std::optional did not reuse storage address");
  if (slot->generation() == gen_a) fail_msg("reload_addr_gen", "reconstructed ParticleLibrary reused generation");
  world::ParticleEffectDef addr_b{};
  addr_b.name = "smoke";
  addr_b.texture_name = "addr_b.xds";
  slot->add_effect(addr_b);
  reconcile_guest_particles(*slot, frame, eye, alpha, add, tex, &diag);
  if (diag.unresolved_effect_count != 0u || std::find(tex.begin(), tex.end(), "addr_b.xds") == tex.end()) {
    fail_msg("reload_addr_b", "expected addr_b.xds after same-address reconstruct");
  }
}

void test_checkpoint_flare_unique_emitters() {
  world::ParticleLibrary lib;
  const char* const fx[][3] = {
      {"amb_ground_flare", "gr_smokeflare_diff.xds", "AMB_Ground_Flare23"},
      {"amb_ground_flare_1", "gr_smokeflare_1_diff.xds", "AMB_Ground_Flare_128"},
      {"amb_ground_flare_sparks", "gr_flare_sparks.xds", "AMB_Ground_Flare_Sparks26"},
      {"amb_ground_flare_linger", "gr_flare_linger.xds", "AMB_Ground_Flare_Linger24"},
  };
  ShiftParticleEmitterState ems[5]{};
  ShiftParticleState ps[5]{};
  for (uint32_t i = 0u; i < 5u; ++i) {
    if (i < 4u) {
      world::ParticleEffectDef d{};
      d.name = fx[i][0];
      d.texture_name = fx[i][1];
      d.additive = (i == 2u);
      lib.add_effect(d);
    }
    std::snprintf(ems[i].effect_name, sizeof(ems[i].effect_name), "%s", i < 4u ? fx[i][2] : "NonExistent_Flare99");
    ems[i].first_particle = i;
    ems[i].particle_count = 1u;
    ps[i] = {{float(i) * 3.0f, 2.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, 0.25f, 1.0f, 0.0f, 0.0f};
  }
  ShiftFrameDesc f{};
  f.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  f.particle_emitters = ems;
  f.particle_emitter_count = 5u;
  f.particles = ps;
  f.particle_count = 5u;
  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> tex;
  ParticleReconcileDiag diag{};
  reconcile_guest_particles(lib, f, {0.0f, 1.0f, -5.0f}, alpha, add, tex, &diag);
  if (alpha.size() != 3u || add.size() != 1u) fail_msg("cp_flare_route", "expected 3 alpha + 1 additive");
  for (const char* need : {"gr_smokeflare_diff.xds", "gr_smokeflare_1_diff.xds", "gr_flare_sparks.xds"})
    if (std::find(tex.begin(), tex.end(), need) == tex.end()) fail_msg("cp_flare_tex", need);
  if (diag.unresolved_effect_count != 1u || diag.unresolved_effects != std::vector<std::string>{"nonexistent_flare99"})
    fail_msg("NC_cp_flare_unknown", "unknown suffixed flare must fail loudly");
}

}  // namespace

int main() {
  test_guest_authority_and_reconciliation();
  test_native_aspect_xds_contract();
  test_retail_effects_zip_native_dimensions();
  test_round3_playground_shader_and_backfire_contract();
  test_round3_fm3_xml_and_classic_particles();
  test_fm3_car_sphere_smoke_fade();
  test_mounted_fm3_and_fh2_vfs_particles();
  test_pass_d_auth_particles_collision_and_debris_contract();
  test_particle_library_reload_invalidates_def_cache();
  test_checkpoint_flare_unique_emitters();
  if (g_fails > 0) {
    std::fprintf(stderr, "particles_ownership_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("particles_ownership_tests PASS\n");
  return 0;
}
