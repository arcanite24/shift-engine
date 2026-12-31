// Wave 2 regression tests + mandatory negative controls for Items #1-#10:
// #1 ToD night/moon solar elevation, #2 incoming car interior culling,
// #3 Adreno 830 / 8 Gen Elite GPU fixes, #4 minimap flicker / RTT ring,
// #6 checkpoint daytime beam, #7 cutscene skinning + bone NLERP + hash,
// #8 vignette continuous blend & default 0.0f, #9 Android frame-spike elimination,
// #10 slow SD card I/O arbiter + 256 KiB block cache + RAM-scaled streaming.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "forzatech_bone_interp.h"
#include "forzatech_pgeo_reconcile.h"
#include "forzatech_world_life_cache.h"
#include "render/showroom_autovista_bones.h"
#include "shift/vfs/io_arbiter.h"
#include "shift/vfs/positioned_reader.h"
#include "world/streaming_policy.h"
#include "world/tod.h"

namespace {

int g_fails = 0;

void check(bool cond, const char* name) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++g_fails;
  }
}

std::string read_repo_file(const char* rel) {
  const std::filesystem::path p = std::filesystem::path(SHIFT_SOURCE_DIR) / rel;
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

world::PgeoBone32 make_rot_y_bone(float angle_rad, float tx, float ty, float tz) {
  world::PgeoBone32 b{};
  b.trans[0] = tx;
  b.trans[1] = ty;
  b.trans[2] = tz;
  const float c = std::cos(angle_rad);
  const float s = std::sin(angle_rad);
  const float r[9] = {c, 0.0f, -s, 0.0f, 1.0f, 0.0f, s, 0.0f, c};
  for (int k = 0; k < 9; ++k) b.rot_f16[k] = shift::forzatech_render::detail::float_to_pgeo_half(r[k]);
  return b;
}

void test_item1_tod_night_moon_and_item8_vignette() {
  // Item #8: default VignetteTemplate::min_intensity must be 0.0f (zero pop-in floor).
  world::VignetteTemplate vt{};
  check(vt.min_intensity == 0.0f, "item8_vignette_default_min_intensity_zero");

  const std::string post_sync = read_repo_file("libs/forzatech_render/src/forzatech_post_sync.h");
  const std::string sess_post = read_repo_file("apps/carview/runtime/session_post.cpp");
  check(post_sync.find("vt_fb") == std::string::npos && post_sync.find("vb_fb") == std::string::npos,
        "item8_post_sync_no_step_fallback");
  check(sess_post.find("vt_fb") == std::string::npos && sess_post.find("vb_fb") == std::string::npos,
        "item8_session_post_no_step_fallback");
  check(post_sync.find("ps.vig_top_opacity = std::clamp(vt.min_intensity * cam_vig_scale") != std::string::npos,
        "item8_post_sync_continuous_min_intensity");

  // Item #1: ToD moon/night solar elevation override + retail day_night_post polarity + dark night radiance.
  const std::string sky_pass_h = read_repo_file("apps/carview/render/xb1_sky_pass.h");
  const std::string sky_pass = read_repo_file("apps/carview/render/xb1_sky_pass.cpp");
  const std::string sky_draw = read_repo_file("apps/carview/render/showroom_sky_draw.cpp");
  const std::string ng_sync = read_repo_file("apps/carview/render/nextgen_frame_sync.cpp");
  check(sky_pass_h.find("float day_night_post = 0.0f;") != std::string::npos,
        "item1_xb1_sky_default_day_night_post_daytime_zero");
  check(sky_pass.find("p.is_moon ? 1.0f : std::clamp(p.day_night_post, 0.0f, 1.0f)") != std::string::npos &&
            sky_pass.find("p.is_moon ? 0.0f : (1.0f - std::clamp(p.day_night_post, 0.0f, 1.0f))") != std::string::npos,
        "item1_xb1_sky_day_night_post_polarity_retail");
  check(sky_pass.find("p.has_retail_night_atmo") != std::string::npos &&
            sky_pass.find("0.08f * day_w") != std::string::npos && sky_pass.find("0.35f * day_w") != std::string::npos,
        "item1_xb1_sky_retail_night_radiance_and_day_gated_tweak");
  check(sky_draw.find("900.0f") != std::string::npos && sky_draw.find("compute_xb1_solar_dir") != std::string::npos &&
            sky_draw.find("pending_sky_lut_reset") != std::string::npos,
        "item1_sky_draw_solar_dir_sync_and_lut_reset");
  check(ng_sync.find("solar_elev_override") != std::string::npos, "item1_nextgen_weather_uses_solar_elev_override");
}

void test_item2_incoming_car_interior_retention() {
  // Incoming guest car at 20 m (d2 = 400) must retain kInterior through windshield.
  const auto lod_near = carview::select_guest_car_lod_tier(true, false, false, true, 1.0f, 20.0f * 20.0f);
  check(!lod_near.skip_interior, "item2_incoming_car_20m_retains_interior");
  // Negative control: very distant car (150 m) still skips interior for perf.
  const auto lod_far = carview::select_guest_car_lod_tier(true, false, false, true, 1.0f, 150.0f * 150.0f);
  check(lod_far.skip_interior, "item2_nc_distant_car_150m_skips_interior");

  const std::string car_state = read_repo_file("apps/carview/showroom_car_state.cpp");
  check(car_state.find("klass != MaterialClass::kInterior") == std::string::npos, "item2_far_draws_keeps_kInterior");
  const std::string draw_src = read_repo_file("apps/carview/showroom_draw.cpp");
  check(draw_src.find("(lod_far || skip_guest_interior) && kl == 4u") != std::string::npos,
        "item2_instanced_car_keeps_interior_at_lod_mid");
}

void test_item4_minimap_flicker_and_item6_checkpoint_beam() {
  const std::string ui_exec = read_repo_file("apps/carview/render/ui4_ff_executor.cpp");
  const std::string rtt_h = read_repo_file("apps/carview/render/ui4_rtt_pass.h");
  const std::string bridge = read_repo_file("libs/forzatech_render/src/forzatech_ui4_custom_bridge.cpp");
  check(ui_exec.find("const uint32_t pw = ps.canvas_w ? ps.canvas_w : target_w;") != std::string::npos,
        "item4_custom_cmd_uses_logical_canvas");
  check(rtt_h.find("kRingSlots = 4u") != std::string::npos, "item4_rtt_pass_4slot_ring");
  check(bridge.find("cached_map_view_ = VK_NULL_HANDLE;") != std::string::npos,
        "item4_custom_bridge_invalidates_stale_view");

  const std::string vfx_src = read_repo_file("apps/carview/showroom_vfx.cpp");
  check(vfx_src.find("ad.mesh->is_daytime_beam") != std::string::npos &&
            vfx_src.find("? 1.0f\n              : (is_beam ?") != std::string::npos,
        "item6_checkpoint_daytime_beam_full_uv1_w");
  check(vfx_src.find("ad.mesh->is_daytime_beam ? 1.0f : (is_beam ? 0.18f : 0.32f)") != std::string::npos,
        "item6_checkpoint_daytime_beam_no_018_dim");
}

void test_item7_cutscene_bone_interp_and_skinning() {
  using namespace shift::forzatech_render;

  // 1. Cutscene bypasses 60 Hz cadence throttle; non-cutscene keeps 60 Hz throttle (negative control).
  float accum = 0.0f;
  check(should_refresh_runtime_pgeos(false, false, false, 4u, 4u, true, false, accum, 1.0f / 144.0f, 1.0f / 60.0f,
                                     /*is_cutscene=*/true),
        "item7_cutscene_bypasses_60hz_throttle");
  accum = 0.0f;
  check(!should_refresh_runtime_pgeos(false, false, false, 4u, 4u, true, false, accum, 1.0f / 144.0f, 1.0f / 60.0f,
                                      /*is_cutscene=*/false),
        "item7_nc_non_cutscene_respects_60hz_throttle");

  // 2. Full bone hash catches single-bone mutation at index 299 of 320 bones (negative control vs step=count/64).
  std::vector<ShiftAnimBone32> pal_a(320u);
  for (uint32_t i = 0u; i < 320u; ++i) {
    const auto b = make_rot_y_bone(0.0f, float(i) * 0.01f, 0.0f, 0.0f);
    std::memcpy(&pal_a[i], &b, sizeof(b));
  }
  auto pal_b = pal_a;
  pal_b[299].trans[1] = 0.42f;
  ShiftFrameDesc fa{};
  fa.anim_bones = pal_a.data();
  fa.anim_bone_count = uint32_t(pal_a.size());
  ShiftFrameDesc fb = fa;
  fb.anim_bones = pal_b.data();
  check(hash_runtime_pgeo_state(fa) != hash_runtime_pgeo_state(fb), "item7_bone_hash_covers_all_bones");

  // 3. AnimBoneInterpolator: 3x3 rotation NLERP + translation lerp + camera-cut snap + negative control.
  world::AnimatedPgeoObject dummy_obj{};
  world::PgeoBone32 b0[1] = {make_rot_y_bone(0.0f, 0.0f, 0.0f, 0.0f)};
  world::PgeoBone32 b1[1] = {make_rot_y_bone(1.5707963f, 2.0f, 0.0f, 0.0f)};  // 90 deg Y, tx=2.0

  AnimBoneInterpolator interp;
  std::vector<world::AnimatedPgeoInstance> insts(1u);
  insts[0].obj = &dummy_obj;
  insts[0].instance_id = 0xCAFEu;
  insts[0].skin_bones = b0;
  insts[0].skin_bone_count = 1u;

  // First frame snaps to keyframe 0.
  interp.apply(insts, 1.0f / 120.0f, false);
  const auto* p_init = static_cast<const world::PgeoBone32*>(insts[0].skin_bones);
  check(std::fabs(p_init[0].trans[0] - 0.0f) < 1e-4f, "item7_interp_initial_snap");

  // Keyframe 1 arrives; advance by half a 30 Hz cadence (1/60 s = 2 frames at 120 Hz) -> alpha ~ 0.5.
  insts[0].skin_bones = b1;
  interp.apply(insts, 1.0f / 60.0f, false);
  check(interp.has_active_blend(), "item7_interp_active_blend_midpoint");
  const auto* p_mid = static_cast<const world::PgeoBone32*>(insts[0].skin_bones);
  check(std::fabs(p_mid[0].trans[0] - 1.0f) < 0.05f, "item7_interp_midpoint_translation");
  const float r00 = world::pgeo_half_to_float(p_mid[0].rot_f16[0]);
  const float r20 = world::pgeo_half_to_float(p_mid[0].rot_f16[6]);
  // cos(45 deg) ~ 0.7071, sin(45 deg) ~ 0.7071; negative control: uninterpolated b0 has r20=0, b1 has r20=1.
  check(std::fabs(r00 - 0.7071f) < 0.03f && std::fabs(r20 - 0.7071f) < 0.03f, "item7_interp_midpoint_rot_nlerp");

  // Camera cut snaps immediately to b0 without residual blend.
  insts[0].skin_bones = b0;
  interp.apply(insts, 1.0f / 120.0f, /*snap_cut=*/true);
  const auto* p_cut = static_cast<const world::PgeoBone32*>(insts[0].skin_bones);
  check(std::fabs(p_cut[0].trans[0]) < 1e-4f && !interp.has_active_blend(), "item7_interp_camera_cut_snaps");

  // Contract checks: 512-bone cap + never binding static T-pose fallback.
  const std::string skin_h = read_repo_file("apps/carview/render/showroom_skinned_pgeo.h");
  const std::string vfx_src = read_repo_file("apps/carview/showroom_vfx.cpp");
  check(skin_h.find("kMaxSkinnedPgeoBones = 512u") != std::string::npos, "item7_512_bone_cap");
  check(vfx_src.find("if (inst.obj->submeshes[inst.submesh_index].is_skinned)") != std::string::npos,
        "item7_no_static_tpose_fallback");
}

void test_item3_adreno830_and_item9_frame_spikes() {
  const std::string world_common = read_repo_file("apps/carview/shaders/world_families/world_common.glsl");
  const std::string world_gpu = read_repo_file("apps/carview/world_gpu.cpp");
  const std::string borrowed = read_repo_file("libs/forzatech_render/src/borrowed_renderer.cpp");
  const std::string env_src = read_repo_file("apps/carview/showroom_env.cpp");
  const std::string sh_src = read_repo_file("apps/carview/showroom_shadows.cpp");
  const std::string up_src = read_repo_file("apps/carview/showroom_upload.cpp");
  const std::string rctx = read_repo_file("libs/forzatech_render/src/forzatech_render_context.cpp");
  const std::string dgauge = read_repo_file("apps/carview/render/showroom_digital_gauge.cpp");

  check(world_common.find("highp float safe_pow_hp(") != std::string::npos, "item3_world_common_safe_pow_hp");
  check(world_gpu.find("b == gpuworld::kCutout || b == gpuworld::kCutoutDecal))") == std::string::npos,
        "item3_world_gpu_no_vrs_on_cutouts");
  check(borrowed.find("VK_DRIVER_ID_MESA_TURNIP") != std::string::npos, "item3_turnip_driver_id_detection");
  check(env_src.find("slot8 == 3ull") != std::string::npos &&
            sh_src.find("(world_frame_ & 7ull) == 2ull") != std::string::npos &&
            up_src.find("(world_frame_ & 3ull) == 1ull") != std::string::npos,
        "item9_mod8_staggered_phases");
  check(rctx.find("ctx->renderer.wait_idle();") == std::string::npos, "item9_trim_caches_no_wait_idle");
  check(dgauge.find("wait_idle()") == std::string::npos, "item9_digital_gauge_no_wait_idle");
  // Astra 8 Gen Elite follow-up: FH1 PS#343 flat linear cockpit_headliner + lean kCarPassMode==7 cockpit pipeline.
  const std::string cp_fam = read_repo_file("apps/carview/shaders/car_families/car_cockpit_family.glsl");
  const std::string sr_frag = read_repo_file("apps/carview/shaders/showroom_frag.glsl");
  const std::string sr_draw = read_repo_file("apps/carview/showroom_draw.cpp");
  const std::string sr_pipe = read_repo_file("apps/carview/showroom_pipelines.cpp");
  check(
      cp_fam.find("bool is_v16_headliner = (frame.fog_params.w >= -0.5 && submat == 23u && draw.params.w > 0.001);") !=
              std::string::npos &&
          cp_fam.find("bool is_fm4_headliner") == std::string::npos,
      "astra_r34_headliner_uses_v16_flat_linear_color");
  check(sr_frag.find("const bool kIsCockpitInt = (kCarPassMode == 7);") != std::string::npos &&
            sr_pipe.find("opaque_cockpit_[0]") != std::string::npos &&
            sr_draw.find("lean_cp_int") != std::string::npos &&
            sr_draw.find("matte_cockpit_interior") == std::string::npos,
        "astra_adreno830_lean_cockpit_pipeline_no_vrs_thrash");
  check(
      read_repo_file("libs/forzatech_render/src/borrowed_renderer.cpp")
              .find("g.contact_shadows = is_nextgen ? modern::ContactShadows::kLow : modern::ContactShadows::kOff;") !=
          std::string::npos,
      "astra_turnip_q3_mobile_budget_defers_sscs_volumetric_to_nextgen");
  check(borrowed.find("const bool created = r.create_targets(width, height, error);") != std::string::npos &&
            borrowed.find("r.options_.post.motion_blur = true;") != std::string::npos,
        "astra_sgsr2_ensure_target_preallocates_motion_vec_no_wait_idle_loop");
  const std::string minimap_src = read_repo_file("apps/carview/screens/map/driving_minimap.cpp");
  check(minimap_src.find("clip_edge(w0_row, a0, inv_a0, t0, t1);") != std::string::npos &&
            minimap_src.find("const double rgt_scale = w_clip / kMinimapCotHalfFov;") != std::string::npos,
        "astra_minimap_scanline_clip_and_hoisted_ellipse_unproject");
}

void test_item10_slow_storage_arbiter_and_block_cache() {
  using namespace shift::vfs;
  auto& arb = StorageIoArbiter::instance();
  arb.set_slow_storage_override_for_test(-1);

  // Feed slow 20 MB/s samples (1 MiB in 50 ms) -> must detect slow storage (< 60 MB/s).
  for (int i = 0; i < 8; ++i) arb.record_read_sample(1024u * 1024u, 50'000'000ull);
  check(arb.is_slow_storage(), "item10_arbiter_detects_slow_sd_card");
  {
    StorageIoArbiter::ScopedReadSlot slot(IoPriority::kHigh);
    check(slot.serialized(), "item10_arbiter_serializes_slow_storage");
  }

  // Negative control: fast NVMe 800 MB/s (1 MiB in 1.25 ms) -> must NOT serialize.
  for (int i = 0; i < 16; ++i) arb.record_read_sample(1024u * 1024u, 1'250'000ull);
  check(!arb.is_slow_storage(), "item10_nc_arbiter_fast_nvme_not_slow");
  {
    StorageIoArbiter::ScopedReadSlot slot(IoPriority::kHigh);
    check(!slot.serialized(), "item10_nc_arbiter_fast_nvme_lockfree");
  }
  arb.set_slow_storage_override_for_test(-1);

  // Verify 256 KiB PositionedFileReader block cache across block boundaries.
  const auto tmp = std::filesystem::temp_directory_path() / "shift_wave2_block_cache_test.bin";
  std::vector<uint8_t> payload(600u * 1024u);
  for (size_t i = 0u; i < payload.size(); ++i) payload[i] = static_cast<uint8_t>((i * 37u + 11u) & 0xFFu);
  {
    std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(payload.data()), std::streamsize(payload.size()));
  }
  PositionedFileReader reader;
  check(reader.open(tmp), "item10_block_cache_open");
  std::vector<uint8_t> got(16384u);
  // Cross 256 KiB boundary (offset 254 KiB, len 16 KiB).
  const uint64_t off = (254u << 10);
  check(reader.read_at(off, got.data(), got.size()), "item10_block_cache_cross_boundary_read");
  check(std::memcmp(got.data(), payload.data() + off, got.size()) == 0, "item10_block_cache_exact_bytes");
  // Repeat read hits block cache identically.
  std::vector<uint8_t> got2(16384u);
  check(reader.read_at(off, got2.data(), got2.size()) && got == got2, "item10_block_cache_repeat_hit");
  reader.close();
  std::error_code ec;
  std::filesystem::remove(tmp, ec);
}

}  // namespace

int main() {
  test_item1_tod_night_moon_and_item8_vignette();
  test_item2_incoming_car_interior_retention();
  test_item4_minimap_flicker_and_item6_checkpoint_beam();
  test_item7_cutscene_bone_interp_and_skinning();
  test_item3_adreno830_and_item9_frame_spikes();
  test_item10_slow_storage_arbiter_and_block_cache();
  if (g_fails > 0) {
    std::fprintf(stderr, "wave2_parity_perf_tests FAILED (%d failures)\n", g_fails);
    return 1;
  }
  std::printf("wave2_parity_perf_tests PASSED\n");
  return 0;
}
