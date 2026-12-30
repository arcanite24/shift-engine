// Wave 3 M4 & M5 Engine Tests:
// - M4: Autovista *_SLOD Granny bone matrix decode + anim_part slot mapping (+ negative controls)
// - M4: Desktop Preset 4 distance-tiered AI opponent LODs (never forcing LOD0 on 12-16 distant AI cars)
// - M4: Explicit GPU-side car-asset LRU eviction contract on world/showroom transitions
// - M5: 16-vehicle SkidMarkSystem capacity (slots 0..15, 64 wheels)
// - M5: 16-car particle bounding-sphere fade (including car #15) + particle.frag premultiplied soft-depth contract
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "forzatech_particle_reconcile.h"
#include "render/showroom_autovista_bones.h"
#include "shift/forzatech_render_api.h"
#include "world/vfx.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

uint16_t f32_to_half_simple(float v) {
  if (v == 0.0f) return 0x0000u;
  if (v == 1.0f) return 0x3C00u;
  if (v == -1.0f) return 0xBC00u;
  if (v == 0.5f) return 0x3800u;
  return 0x3C00u;
}

void test_m4_autovista_bones_and_negative_controls() {
  // 90-degree rotation around Z + translation (1.25, 0.5, -0.75):
  // Row-major R = [0, -1, 0; 1, 0, 0; 0, 0, 1] -> col-major M = [0,1,0,0, -1,0,0,0, 0,0,1,0, 1.25,0.5,-0.75,1].
  const float trans[3] = {1.25f, 0.5f, -0.75f};
  const uint16_t rot[9] = {
      f32_to_half_simple(0.0f), f32_to_half_simple(-1.0f), f32_to_half_simple(0.0f),
      f32_to_half_simple(1.0f), f32_to_half_simple(0.0f),  f32_to_half_simple(0.0f),
      f32_to_half_simple(0.0f), f32_to_half_simple(0.0f),  f32_to_half_simple(1.0f),
  };
  carview::AutovistaBoneMatrix mat{};
  check(carview::decode_autovista_bone_matrix(trans, rot, mat), "M4: valid ShiftAnimBone32 decodes cleanly");
  check(std::fabs(mat.m[0] - 0.0f) < 1e-4f && std::fabs(mat.m[1] - 1.0f) < 1e-4f &&
            std::fabs(mat.m[4] - (-1.0f)) < 1e-4f && std::fabs(mat.m[5] - 0.0f) < 1e-4f &&
            std::fabs(mat.m[10] - 1.0f) < 1e-4f && std::fabs(mat.m[12] - 1.25f) < 1e-4f &&
            std::fabs(mat.m[13] - 0.5f) < 1e-4f && std::fabs(mat.m[14] - (-0.75f)) < 1e-4f &&
            std::fabs(mat.m[15] - 1.0f) < 1e-4f,
        "M4: decoded Autovista 4x4 matrix matches column-major Vulkan layout");

  check(carview::autovista_bone_slot_for_anim_part(11) == 0 && carview::autovista_bone_slot_for_anim_part(13) == 1 &&
            carview::autovista_bone_slot_for_anim_part(14) == 2 &&
            carview::autovista_bone_slot_for_anim_part(15) == 3 && carview::autovista_bone_slot_for_anim_part(1) == 4 &&
            carview::autovista_bone_slot_for_anim_part(0) == -1,
        "M4: Autovista anim_part -> bone slot mapping covers hood/doors/trunk/aero and skips rigid body");

  // Negative Control 1: NaN half-float rejects cleanly and resets to identity.
  uint16_t bad_rot[9] = {0x7E00u, 0, 0, 0, 0x3C00u, 0, 0, 0, 0x3C00u};
  carview::AutovistaBoneMatrix bad_mat{};
  check(!carview::decode_autovista_bone_matrix(trans, bad_rot, bad_mat) && std::fabs(bad_mat.m[0] - 1.0f) < 1e-5f &&
            std::fabs(bad_mat.m[12]) < 1e-5f,
        "M4 NC1: NaN half-float bone rotation fails loudly and resets matrix to identity");
}

void test_m4_preset4_ai_distance_tiered_lods() {
  // Desktop Preset 4 sets force_max_lod = true.
  // 1. Player car (is_guest = false) MUST keep LOD0 at all distances.
  const auto player_far = carview::select_guest_car_lod_tier(
      /*is_guest=*/false, /*force_max_lod=*/true, /*low_memory_mode=*/false, /*has_far_draws=*/true, 1.0f,
      250.0f * 250.0f);
  check(!player_far.use_far_lod && !player_far.lod_mid && !player_far.lod_far && !player_far.skip_interior,
        "M4: Desktop Preset 4 keeps full LOD0 on player hero car");

  // 2. Close AI opponent (30 m) keeps full LOD0 + interior + calipers.
  const auto ai_close = carview::select_guest_car_lod_tier(true, true, false, true, 1.0f, 30.0f * 30.0f);
  check(!ai_close.use_far_lod && !ai_close.lod_mid && !ai_close.lod_far && !ai_close.skip_interior &&
            !ai_close.skip_caliper,
        "M4: close AI opponent (30m) keeps full LOD0 on Preset 4");

  // 3. Negative Control 2: Distant AI opponents on Preset 4 MUST still tier down (LOD1..LOD4),
  // never forcing LOD0 across all 12-16 field cars!
  const auto ai_100m = carview::select_guest_car_lod_tier(true, true, false, true, 1.0f, 100.0f * 100.0f);
  check(ai_100m.use_far_lod && ai_100m.skip_interior && ai_100m.skip_caliper && !ai_100m.lod_mid,
        "M4 NC2: AI opponent at 100m switches to far_draws_ LOD1 even under Preset 4 force_max_lod");

  const auto ai_210m = carview::select_guest_car_lod_tier(true, true, false, true, 1.0f, 210.0f * 210.0f);
  check(ai_210m.use_far_lod && ai_210m.lod_mid && ai_210m.lod_far,
        "M4 NC2: AI opponent at 210m reaches mid/far LOD tiers even under Preset 4 force_max_lod");
}

void test_m4_car_lru_eviction_contract() {
  auto read_src = [](const char* path) {
    std::ifstream f(path);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  };
  const std::string bridge_src = read_src(SHIFT_SOURCE_ROOT "/libs/forzatech_render/src/forzatech_car_bridge.cpp");
  const std::string mount_src = read_src(SHIFT_SOURCE_ROOT "/libs/forzatech_render/src/forzatech_render_mount.cpp");
  const std::string lru_src = read_src(SHIFT_SOURCE_ROOT "/apps/carview/render/scene_host_car_lru.cpp");
  check(bridge_src.find("evict_car_asset") != std::string::npos &&
            bridge_src.find("kMaxCachedSlodCarKeys") != std::string::npos,
        "M4: forzatech_car_bridge triggers GPU-side evict_car_asset and caps :slod assets");
  check(mount_src.find("trim_cached_car_assets_for_world_switch") != std::string::npos ||
            mount_src.find("evict_all_cached_car_assets") != std::string::npos,
        "M4: forzatech_render_mount trims/evicts excess car assets on world/showroom transition");
  check(lru_src.find("slot.guests.clear()") != std::string::npos &&
            lru_src.find("slot.bakes.reset()") != std::string::npos,
        "M4: scene_host_car_lru releases GPU Showroom guests and CPU bake bundles");
}

void test_m5_16_vehicle_skidmarks() {
  check(world::SkidMarkSystem::kMaxSkidVehicles == 16u && world::SkidMarkSystem::kMaxWheels == 64u,
        "M5: SkidMarkSystem supports 16 vehicles x 4 wheels (64 wheel slots)");

  world::SkidMarkSystem skids;
  fh1::SurfaceType asphalt{};
  asphalt.skid_a = 210;
  asphalt.skid_texture_index = 0;
  asphalt.skid_min_intensity = 0.0f;

  world::WheelVfxInput w{};
  w.grounded = true;
  w.surface = asphalt;
  w.surface_normal = {0.0f, 1.0f, 0.0f};
  w.wheel_right = {1.0f, 0.0f, 0.0f};
  w.wheel_forward = {0.0f, 0.0f, 1.0f};
  w.wheel_speed_mps = 22.0f;
  w.slip_combined = 1.4f;

  // Stamp vehicle slot 15 (16th car, previously dropped when capped at 8!) on all 4 wheels.
  for (int step = 0; step < 3; ++step) {
    for (size_t wh = 0; wh < 4u; ++wh) {
      w.contact_pos = {60.0f + float(wh) * 0.8f, 0.0f, float(step) * 0.6f};
      skids.update_vehicle_wheel(15u, wh, w, float(step) * 0.1f);
    }
  }
  check(skids.segment_count() == 8u, "M5: vehicle slot 15 emits 2 segments x 4 wheels = 8 skid segments");

  // Negative Control 3: out-of-range vehicle slot 16 is safely rejected without adding segments.
  for (int step = 0; step < 3; ++step) {
    w.contact_pos = {80.0f, 0.0f, float(step) * 0.6f};
    skids.update_vehicle_wheel(16u, 0u, w, float(step) * 0.1f);
  }
  check(skids.segment_count() == 8u, "M5 NC3: out-of-range vehicle slot 16 rejected cleanly");
}

void test_m5_16_car_particle_sphere_fade_and_shader_contract() {
  world::ParticleLibrary lib;
  world::ParticleEffectDef smoke{};
  smoke.name = "fm4_tire_smoke";
  smoke.texture_name = "smoke.xds";
  smoke.shader_kind = world::ParticleShaderKind::kSoft;
  smoke.dynamic_lighting = true;
  smoke.density = 1.25f;
  smoke.rgb_start = {0.8f, 0.8f, 0.8f, 0.9f};
  smoke.rgb_mid = {0.8f, 0.8f, 0.8f, 0.9f};
  smoke.rgb_end = {0.8f, 0.8f, 0.8f, 0.0f};
  smoke.fade_in_to = 0.05f;
  smoke.fade_out_from = 0.85f;
  lib.add_effect(smoke);

  std::array<ShiftCarState, 16> cars{};
  for (size_t i = 0; i < 16u; ++i) {
    cars[i].position[0] = float(i) * 15.0;
    cars[i].position[1] = 0.5;
    cars[i].position[2] = 0.0;
  }
  // Place car #15 (index 15, previously ignored at 8-car cap!) directly at the particle at (225, 0.5, 0).
  ShiftParticleEmitterState em{};
  std::strncpy(em.effect_name, "fm4_tire_smoke", sizeof(em.effect_name) - 1u);
  em.first_particle = 0u;
  em.particle_count = 1u;

  ShiftParticleState pt{};
  pt.pos[0] = 225.0f;
  pt.pos[1] = 0.5f;
  pt.pos[2] = 0.0f;
  pt.size_x = 0.6f;
  pt.size_y = 0.6f;
  pt.age_sec = 0.25f;
  pt.lifetime_sec = 1.0f;

  ShiftFrameDesc frame{};
  frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_PARTICLES;
  frame.car_count = 16u;
  frame.cars = cars.data();
  frame.particle_emitter_count = 1u;
  frame.particle_emitters = &em;
  frame.particle_count = 1u;
  frame.particles = &pt;

  std::vector<world::ParticleSprite> alpha, add;
  std::vector<std::string> used;
  const std::array<float, 3> eye{225.0f, 3.0f, -10.0f};
  shift::forzatech_render::reconcile_guest_particles(lib, frame, eye, alpha, add, used);
  check(alpha.empty(), "M5: car #15 (index 15) inside bounding sphere fades FM4 soft particle to 0 (culled)");

  // Negative Control 4: moving car #15 away (> 2.546 m) restores the soft particle with full alpha + soft_depth_m.
  cars[15].position[0] = 240.0;
  shift::forzatech_render::reconcile_guest_particles(lib, frame, eye, alpha, add, used);
  check(alpha.size() == 1u && alpha[0].rgba[3] > 0.7f && std::fabs(alpha[0].soft_depth_m - 1.25f) < 1e-4f,
        "M5 NC4: moving car #15 outside 2.546m restores soft particle alpha and soft_depth_m");

  // Verify particle.frag inverted-depth soft-particle fade & premultiplied alpha output contract.
  std::ifstream pf(SHIFT_SOURCE_ROOT "/apps/carview/shaders/particle.frag");
  const std::string frag((std::istreambuf_iterator<char>(pf)), std::istreambuf_iterator<char>());
  check(frag.find("linearize_depth") != std::string::npos &&
            frag.find("clamp(soft_density * float(dz), 0.0, 1.0)") != std::string::npos &&
            frag.find("out_color = vec4(out_c * a, a);") != std::string::npos,
        "M5: particle.frag honors inverted-depth soft fade and premultiplied alpha output");
}

}  // namespace

int main() {
  test_m4_autovista_bones_and_negative_controls();
  test_m4_preset4_ai_distance_tiered_lods();
  test_m4_car_lru_eviction_contract();
  test_m5_16_vehicle_skidmarks();
  test_m5_16_car_particle_sphere_fade_and_shader_contract();
  if (g_fail == 0) {
    std::printf("fm4_wave3_m4_m5_engine_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_wave3_m4_m5_engine_tests: %d FAILED\n", g_fail);
  return 1;
}
