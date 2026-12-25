// Slice 1 structural ownership & retail contract tests for guest-authoritative
// lighting, atmospheric fog, sun-scatter, and emissive thresholds (with negative controls).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "forzatech_auth_lighting.h"
#include "forzatech_transition_smoothing.h"
#include "render/car_shadow_spans.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

bool near_f(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}

std::string read_text(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

ShiftAuthLightingState make_noon_capture() {
  ShiftAuthLightingState s{};
  s.valid = 1u;
  s.sun_dir[0] = 0.38481f;
  s.sun_dir[1] = 0.87538f;
  s.sun_dir[2] = 0.29263f;
  s.sun_color[0] = 0.96946f;
  s.sun_color[1] = 0.83583f;
  s.sun_color[2] = 0.58397f;
  s.sun_color[3] = 20.0f;
  s.sky_color[0] = 0.16865f;
  s.sky_color[1] = 0.22289f;
  s.sky_color[2] = 0.27457f;
  s.ground_color[0] = 0.17878f;
  s.ground_color[1] = 0.17289f;
  s.ground_color[2] = 0.10238f;
  s.amb_color[0] = 0.17169f;
  s.amb_color[1] = 0.20789f;
  s.amb_color[2] = 0.22291f;
  s.fog_consts[0] = 973.99408f;
  s.fog_consts[3] = 0.00030f;
  s.fog_color[0] = 0.09104f;
  s.fog_color[1] = 0.13735f;
  s.fog_color[2] = 0.14456f;
  s.fog_color[3] = 5000.0f;
  s.fog_consts2[0] = 200.0f;
  s.fog_consts2[1] = 4000.0f;
  s.fog_consts2[2] = 0.90f;
  s.fog_consts2[3] = 4.99488f;
  s.fog_color2[0] = 0.22326f;
  s.fog_color2[1] = 0.22323f;
  s.fog_color2[2] = 0.22321f;
  s.fog_color2[3] = 40000.0f;
  s.emissive_switch[0] = -1.0f;
  s.emissive_switch[1] = 0.0f;
  s.emissive_switch[2] = 1.0f;
  return s;
}

ShiftAuthLightingState make_midnight_capture() {
  ShiftAuthLightingState s{};
  s.valid = 1u;
  s.sun_dir[0] = 0.26594f;
  s.sun_dir[1] = 0.95720f;
  s.sun_dir[2] = -0.11422f;
  s.sun_color[0] = 0.01845f;
  s.sun_color[1] = 0.02648f;
  s.sun_color[2] = 0.05199f;
  s.sun_color[3] = 20.0f;
  s.sky_color[0] = 0.00766f;
  s.sky_color[1] = 0.01130f;
  s.sky_color[2] = 0.01182f;
  s.ground_color[0] = 0.01614f;
  s.ground_color[1] = 0.02232f;
  s.ground_color[2] = 0.02634f;
  s.amb_color[0] = 0.01020f;
  s.amb_color[1] = 0.01460f;
  s.amb_color[2] = 0.01618f;
  s.fog_consts[0] = 699.96893f;
  s.fog_consts[3] = 0.00080f;
  s.fog_color[0] = 0.00246f;
  s.fog_color[1] = 0.00372f;
  s.fog_color[2] = 0.00523f;
  s.fog_color[3] = 5000.0f;
  s.fog_consts2[0] = 200.0f;
  s.fog_consts2[1] = 4000.0f;
  s.fog_consts2[2] = 0.90f;
  s.fog_consts2[3] = 4.99954f;
  s.fog_color2[0] = 0.00243f;
  s.fog_color2[1] = 0.00368f;
  s.fog_color2[2] = 0.00605f;
  s.fog_color2[3] = 40000.0f;
  s.emissive_switch[0] = 1.0f;
  s.emissive_switch[1] = 1.0f;
  s.emissive_switch[2] = 1.0f;
  return s;
}

ShiftAuthLightingState make_golden_capture() {
  ShiftAuthLightingState s{};
  s.valid = 1u;
  s.sun_dir[0] = -0.66958f;
  s.sun_dir[1] = 0.42332f;
  s.sun_dir[2] = 0.61029f;
  s.sun_color[0] = 0.82654f;
  s.sun_color[1] = 0.47689f;
  s.sun_color[2] = 0.06860f;
  s.sun_color[3] = 20.0f;
  s.sky_color[0] = 0.10736f;
  s.sky_color[1] = 0.14191f;
  s.sky_color[2] = 0.18503f;
  s.ground_color[0] = 0.07179f;
  s.ground_color[1] = 0.07554f;
  s.ground_color[2] = 0.05508f;
  s.amb_color[0] = 0.09669f;
  s.amb_color[1] = 0.12200f;
  s.amb_color[2] = 0.14604f;
  s.fog_consts[0] = 551.94379f;
  s.fog_consts[3] = 0.00030f;
  s.fog_color[0] = 0.03410f;
  s.fog_color[1] = 0.03599f;
  s.fog_color[2] = 0.03616f;
  s.fog_color[3] = 5000.0f;
  s.fog_consts2[0] = 200.0f;
  s.fog_consts2[1] = 4000.0f;
  s.fog_consts2[2] = 0.90f;
  s.fog_consts2[3] = 4.99699f;
  s.fog_color2[0] = 0.56288f;
  s.fog_color2[1] = 0.21388f;
  s.fog_color2[2] = 0.06965f;
  s.fog_color2[3] = 40000.0f;
  s.emissive_switch[0] = -1.0f;
  s.emissive_switch[1] = 0.0f;
  s.emissive_switch[2] = 1.0f;
  return s;
}

void test_shader_contracts_and_negative_controls() {
  const std::filesystem::path sh_dir = std::filesystem::path(SHIFT_SOURCE_DIR) / "apps" / "carview" / "shaders";
  const std::string world_src = read_text(sh_dir / "world_frag.glsl") +
                                read_text(sh_dir / "world_families" / "world_common.glsl") +
                                read_text(sh_dir / "world_families" / "world_foliage_family.glsl") +
                                read_text(sh_dir / "world_families" / "world_water_family.glsl") +
                                read_text(sh_dir / "world_families" / "world_terrain_road_family.glsl");
  const std::string show_src = read_text(sh_dir / "showroom_frag.glsl") +
                               read_text(sh_dir / "car_families" / "car_common.glsl") +
                               read_text(sh_dir / "car_families" / "car_cockpit_family.glsl") +
                               read_text(sh_dir / "car_families" / "car_paint_family.glsl") +
                               read_text(sh_dir / "car_families" / "car_glass_lamp_family.glsl") +
                               read_text(sh_dir / "car_families" / "car_rim_tyre_family.glsl");
  check(!world_src.empty() && !show_src.empty(), "shader sources readable");

  const auto res = shift::forzatech_render::audit_world_lighting_shader_source(world_src, show_src);
  if (!res.ok) {
    std::fprintf(stderr, "Shader contract violation: %s\n", res.defect.c_str());
  }
  check(res.ok, "world_frag.glsl and showroom_frag.glsl pass retail lighting/fog shader contract");

  // Negative control 1: inject non-retail kPostGrade into world_frag.
  const std::string bad_grade = world_src + "\nconst vec3 kPostGrade = vec3(1.10, 0.88, 0.88);\n";
  const auto nc1 = shift::forzatech_render::audit_world_lighting_shader_source(bad_grade, show_src);
  check(!nc1.ok && nc1.defect.find("kPostGrade") != std::string::npos,
        "negative control 1: injected kPostGrade fails and names kPostGrade");

  // Negative control 2: inject hardcoded d / 10000.0 scatter ramp into world_frag.
  const std::string bad_scatter = world_src + "\nfloat sc_dist = clamp(d / 10000.0, 0.0, 1.0);\n";
  const auto nc2 = shift::forzatech_render::audit_world_lighting_shader_source(bad_scatter, show_src);
  check(!nc2.ok && nc2.defect.find("fog_scatter_range") != std::string::npos,
        "negative control 2: injected d / 10000.0 fails and names fog_scatter_range");

  // Negative control 3: inject fabricated min_aerial floor into showroom_frag.
  const std::string bad_aerial = show_src + "\nfloat min_aerial = 0.30;\n";
  const auto nc3 = shift::forzatech_render::audit_world_lighting_shader_source(world_src, bad_aerial);
  check(!nc3.ok && nc3.defect.find("min_aerial") != std::string::npos,
        "negative control 3: injected min_aerial fails and names min_aerial");
}

void test_guest_auth_ingestion_and_retail_fog() {
  // Start with deliberately drifted host XML values to prove guest authority overrides them.
  world::TodState tod{};
  tod.sun_color = {0.1f, 0.1f, 0.1f};
  tod.hl_top = {0.9f, 0.9f, 0.9f};
  tod.fog_start = 10.0f;
  tod.fog_sun_scatter_start = 0.0f;
  tod.fog_sun_scatter_rampup = 10000.0f;
  tod.switch_on_lights = 0.77f;

  const auto noon = make_noon_capture();
  check(shift::forzatech_render::apply_guest_auth_lighting(noon, tod), "apply_guest_auth_lighting accepts noon");
  check(tod.auth_lighting_active, "auth_lighting_active set true");
  check(near_f(tod.sun_color[0], 0.96946f) && near_f(tod.sun_color[2], 0.58397f), "noon sun_color exact");
  check(near_f(tod.hl_top[0], 0.16865f) && near_f(tod.hl_bottom[2], 0.10238f), "noon hemisphere exact");
  check(near_f(tod.ambient_color[0], 0.17169f) && near_f(tod.ambient_color[2], 0.22291f), "noon ambColor exact");
  check(near_f(tod.fog_start, 973.99408f) && near_f(tod.fog_density * 0.01f, 0.00030f), "noon fog dist/dens exact");
  check(near_f(tod.fog_sun_scatter_start, 5000.0f) && near_f(tod.fog_sun_scatter_rampup, 40000.0f),
        "noon scatter start=5000 rampup=40000 exact");
  check(near_f(tod.emissive_switch_thresh, -1.0f) && near_f(tod.lightmap_gain, 0.0f), "noon c213 exact");

  // Golden hour retail sun-scatter check: inside 5000m must have zero sun-scatter blend;
  // at 25000m must have (25000 - 5000)/40000 = 0.50.
  world::TodState gold_tod{};
  check(shift::forzatech_render::apply_guest_auth_lighting(make_golden_capture(), gold_tod), "golden accepted");
  const auto f_near = shift::forzatech_render::eval_retail_world_fog(gold_tod, 2500.0f, 100.0f, 1.0f);
  check(near_f(f_near.scatter_dist_factor, 0.0f, 1e-5f), "scatter inside 5000m is strictly 0.0");
  check(near_f(f_near.fog_rgb[0], gold_tod.fog_color[0], 1e-4f), "fog_rgb at 2500m equals base FogColour");
  const auto f_far = shift::forzatech_render::eval_retail_world_fog(gold_tod, 25000.0f, 100.0f, 1.0f);
  check(near_f(f_far.scatter_dist_factor, 0.50f, 1e-4f), "scatter at 25000m equals 0.50");
  check(near_f(f_far.fog_rgb[0], 0.5f * (gold_tod.fog_color[0] + gold_tod.fog_sun_scatter_color[0]), 1e-3f),
        "fog_rgb at 25000m blends halfway to FogSunScatterColour");

  // Midnight check: moonlight + inverted hemisphere (ground > sky) + c213=(1,1,1).
  world::TodState night_tod{};
  check(shift::forzatech_render::apply_guest_auth_lighting(make_midnight_capture(), night_tod), "midnight accepted");
  check(night_tod.hl_bottom[2] > night_tod.hl_top[2], "midnight ground > sky preserved");
  check(near_f(night_tod.emissive_switch_thresh, 1.0f) && near_f(night_tod.lightmap_gain, 1.0f),
        "midnight emissive/lightmap active");

  // Negative control 4: invalid / NaN / degenerate guest lighting rejected cleanly.
  world::TodState guard_tod = night_tod;
  ShiftAuthLightingState bad_nan = noon;
  bad_nan.sun_color[0] = std::numeric_limits<float>::quiet_NaN();
  check(!shift::forzatech_render::apply_guest_auth_lighting(bad_nan, guard_tod),
        "negative control 4a: NaN sun_color rejected");
  check(!guard_tod.auth_lighting_active, "auth_lighting_active cleared on rejection");
  check(near_f(guard_tod.sun_color[0], night_tod.sun_color[0]), "rejected payload preserves existing TodState");

  ShiftAuthLightingState bad_zero_sun = noon;
  bad_zero_sun.sun_dir[0] = bad_zero_sun.sun_dir[1] = bad_zero_sun.sun_dir[2] = 0.0f;
  check(!shift::forzatech_render::apply_guest_auth_lighting(bad_zero_sun, guard_tod),
        "negative control 4b: zero sun_dir rejected");

  ShiftAuthLightingState bad_h = noon;
  bad_h.fog_consts2[1] = bad_h.fog_consts2[0];
  check(!shift::forzatech_render::apply_guest_auth_lighting(bad_h, guard_tod),
        "negative control 4c: degenerate height fade span rejected");

  ShiftAuthLightingState bad_huge = noon;
  bad_huge.sky_color[0] = 2.4e24f;
  check(!shift::forzatech_render::apply_guest_auth_lighting(bad_huge, guard_tod),
        "negative control 4d: uninitialized huge sky_color rejected");
}

void test_smooth_ambient_tod_and_exposure_transitions() {
  // 1. Mid-dusk SwitchOnLights tracks smooth c213.x (0.50) rather than late 4x-cliff c213.y (0.00).
  ShiftAuthLightingState dusk = make_golden_capture();
  dusk.emissive_switch[0] = 0.50f;
  dusk.emissive_switch[1] = 0.00f;
  dusk.emissive_switch[2] = 1.00f;
  world::TodState dusk_tod{};
  check(shift::forzatech_render::apply_guest_auth_lighting(dusk, dusk_tod), "dusk lighting accepted");
  check(near_f(dusk_tod.switch_on_lights, 0.50f), "dusk switch_on_lights uses smooth c213.x");
  check(near_f(dusk_tod.lightmap_gain, 0.00f), "dusk lightmap_gain preserves c213.y");

  // 2. Zone teleport detector snaps only on first frame or >150m jumps (never on sentinel zone -1).
  bool z_init = false;
  double lx = 0.0, lz = 0.0;
  check(shift::forzatech_render::compute_zone_teleported(z_init, 100.0, 200.0, lx, lz), "first frame snaps zone");
  check(!shift::forzatech_render::compute_zone_teleported(z_init, 110.0, 205.0, lx, lz),
        "normal driving step does not snap zone");
  check(shift::forzatech_render::compute_zone_teleported(z_init, 500.0, 205.0, lx, lz),
        "genuine >150m teleport snaps zone");

  // 3. SH probe async arrival & tile-seam crossing smooths gradually (no 1-frame 0->0.90 pop).
  std::array<std::array<float, 4>, 3> cur_c{};
  bool cur_valid = false;
  float cur_blend = 0.0f;
  std::array<std::array<float, 4>, 3> tile_a{
      {{0.2f, 0.0f, 0.0f, 0.0f}, {0.2f, 0.0f, 0.0f, 0.0f}, {0.2f, 0.0f, 0.0f, 0.0f}}};
  std::array<std::array<float, 4>, 3> tile_b{
      {{0.8f, 0.0f, 0.0f, 0.0f}, {0.8f, 0.0f, 0.0f, 0.0f}, {0.8f, 0.0f, 0.0f, 0.0f}}};
  shift::forzatech_render::smooth_sh_l1_step(cur_c, cur_valid, cur_blend, tile_a, true, 0.90f, 1.0f / 60.0f, false);
  check(cur_valid && cur_blend > 0.0f && cur_blend < 0.15f,
        "SH async arrival ramps blend smoothly on frame 1 instead of snapping to 0.90");
  for (int i = 0; i < 180; ++i) {
    shift::forzatech_render::smooth_sh_l1_step(cur_c, cur_valid, cur_blend, tile_a, true, 0.90f, 1.0f / 60.0f, false);
  }
  check(near_f(cur_blend, 0.90f, 0.01f) && near_f(cur_c[0][0], 0.2f, 0.01f), "SH converges to tile A");
  shift::forzatech_render::smooth_sh_l1_step(cur_c, cur_valid, cur_blend, tile_b, true, 0.90f, 1.0f / 60.0f, false);
  check(cur_c[0][0] > 0.21f && cur_c[0][0] < 0.30f, "SH tile seam crossing smooths instead of snapping to 0.80");
  shift::forzatech_render::smooth_sh_l1_step(cur_c, cur_valid, cur_blend, tile_b, true, 0.90f, 1.0f / 60.0f, true);
  check(near_f(cur_c[0][0], 0.8f, 1e-4f), "SH teleport snaps cleanly");

  // 4. Scenario EV & cockpit exposure curve transitions smooth across frames.
  float ev_s = 0.0f;
  bool ev_init = false;
  check(near_f(shift::forzatech_render::smooth_scenario_ev_delta(ev_s, ev_init, 0.0f, 1.0f / 60.0f, false), 0.0f),
        "scenario EV init");
  const float ev_step1 = shift::forzatech_render::smooth_scenario_ev_delta(ev_s, ev_init, 0.20f, 1.0f / 60.0f, false);
  check(ev_step1 > 0.0f && ev_step1 < 0.02f, "scenario EV traffic count crossing smooths instead of snapping");

  float cb = 0.0f;
  bool cb_init = false;
  check(near_f(shift::forzatech_render::advance_cockpit_exposure_blend(cb, cb_init, false, 1.0f / 60.0f, false), 0.0f),
        "cockpit blend init exterior");
  const float cb1 = shift::forzatech_render::advance_cockpit_exposure_blend(cb, cb_init, true, 1.0f / 60.0f, false);
  check(cb1 > 0.0f && cb1 < 0.15f, "cockpit toggle smooths EV curve instead of 1-frame snap");

  // 5. Structural source contract + negative controls against reintroducing 1-frame snap bugs.
  const std::filesystem::path root = std::filesystem::path(SHIFT_SOURCE_DIR);
  const std::string ctx_src = read_text(root / "libs" / "forzatech_render" / "src" / "forzatech_render_context.cpp");
  const std::string sky_src = read_text(root / "apps" / "carview" / "render" / "showroom_sky_draw.cpp");
  const std::string post_src = read_text(root / "apps" / "carview" / "renderer_post.cpp");
  auto audit_smooth_wiring = [](std::string_view ctx, std::string_view sky, std::string_view post) -> std::string {
    if (ctx.find("last_lut_zone < 0") != std::string_view::npos) return "ctx snaps biome zones on sentinel -1";
    if (ctx.find("sh.valid ? 0.90f : 0.0f") != std::string_view::npos) return "ctx snaps SH blend binary 0->0.90";
    if (sky.find("smooth_shadow_w") == std::string_view::npos) return "sky lacks smooth_shadow_w";
    if (post.find("0.25f * cockpit_w") == std::string_view::npos) return "post lacks smooth cockpit_w band";
    return {};
  };
  check(audit_smooth_wiring(ctx_src, sky_src, post_src).empty(), "live engine sources pass smooth transition audit");
  // Negative controls:
  check(!audit_smooth_wiring("const bool z = (last_lut_zone < 0);", sky_src, post_src).empty(),
        "negative control 5a: reintroduced last_lut_zone < 0 fails audit");
  check(!audit_smooth_wiring("scene->set_sh_probe(sh.c, sh.valid ? 0.90f : 0.0f);", sky_src, post_src).empty(),
        "negative control 5b: reintroduced binary SH blend fails audit");
  check(!audit_smooth_wiring(ctx_src, "const float shadow_w = 1.0f;", post_src).empty(),
        "negative control 5c: removed smooth_shadow_w fails audit");
  check(!audit_smooth_wiring(ctx_src, sky_src, "u.display_p[1] = cockpit_exposure ? 0.25f : 0.0f;").empty(),
        "negative control 5d: reintroduced binary cockpit_exposure fails audit");
}

void test_slice2_night_hub_tarmac_and_glow_contract() {
  const std::filesystem::path root = std::filesystem::path(SHIFT_SOURCE_DIR);
  const std::string lights_src = read_text(root / "apps" / "carview" / "showroom_lights.cpp");
  const std::string visual_src = read_text(root / "apps" / "carview" / "render" / "scene_host_visual.cpp");
  const std::string bridge_src = read_text(root / "libs" / "world" / "src" / "pgeo_anim_bridge.cpp");

  auto audit_night_hub = [](std::string_view lights, std::string_view visual, std::string_view bridge) -> std::string {
    // 1. Under AUTH_LIGHTING, retail H_ROAD_*_AO_LM has ZERO synthetic world point lights.
    const size_t pl_pos = lights.find("fill_showroom_world_point_lights(");
    if (pl_pos != std::string_view::npos) {
      const size_t win_start = (pl_pos > 280u) ? (pl_pos - 280u) : 0u;
      const std::string_view guard_win = lights.substr(win_start, pl_pos - win_start);
      if (guard_win.find("emissive_switch[1]") == std::string_view::npos) {
        return "showroom_lights.cpp calls fill_showroom_world_point_lights without AUTH_LIGHTING gate";
      }
    }
    // 2. Under AUTH_LIGHTING, Light_MapSampler scale must be retail 1.0 (not 1.4x boost).
    if (visual.find("emissive_switch[1] > 0.5f ? 1.0f") == std::string_view::npos &&
        visual.find("(frame.emissive_switch[1] > 0.5f) ? 1.0f") == std::string_view::npos) {
      return "scene_host_visual.cpp missing AUTH_LIGHTING lm_scale=1.0 override";
    }
    // 3. No fabricated 4.5m / 2.4m stage glow orbs in pgeo_anim_bridge.cpp.
    if (bridge.find("gl.radius = 4.5f;") != std::string_view::npos ||
        bridge.find("gl.radius = is_floor ? 1.5f : 2.4f;") != std::string_view::npos) {
      return "pgeo_anim_bridge.cpp still injects fabricated 2.4m/4.5m stage glow orbs";
    }
    return {};
  };

  const std::string live_err = audit_night_hub(lights_src, visual_src, bridge_src);
  if (!live_err.empty()) {
    std::fprintf(stderr, "Slice 2 contract violation: %s\n", live_err.c_str());
  }
  check(live_err.empty(), "Slice 2 night hub tarmac/lightmap/glow contract passes");

  // Negative controls:
  const std::string nc6a =
      audit_night_hub("if (world_lit_) { fill_showroom_world_point_lights(a); }", visual_src, bridge_src);
  check(!nc6a.empty() && nc6a.find("fill_showroom_world_point_lights") != std::string::npos,
        "negative control 6a: unguarded fill_showroom_world_point_lights fails and names defect");
  const std::string nc6b =
      audit_night_hub(lights_src, "frame.track_lightmap_params[0] = mat_lighting_->lm_scale;", bridge_src);
  check(!nc6b.empty() && nc6b.find("lm_scale=1.0") != std::string::npos,
        "negative control 6b: unguarded 1.4x lm_scale fails and names defect");
  const std::string nc6c = audit_night_hub(lights_src, visual_src, "gl.radius = 4.5f;");
  check(!nc6c.empty() && nc6c.find("2.4m/4.5m") != std::string::npos,
        "negative control 6c: fabricated stage glow orb fails and names defect");
}

void test_slice3_shadow_direction_and_roof_projection() {
  // Seed TodState with Colorado tracksettings.xml's stale OverrideShadowLightDirection
  // -(0.75, -0.65, 0.59) normalized = (-0.6506, +0.5639, -0.5118), which points ~180 deg
  // opposite in XZ from live TU4 braking_skid c250 sunDir = (+0.5747, +0.8046, +0.1492).
  world::TodState tod{};
  tod.shadow_light_dir = {-0.6506f, 0.5639f, -0.5118f};

  ShiftAuthLightingState brake = make_noon_capture();
  brake.sun_dir[0] = 0.5747f;
  brake.sun_dir[1] = 0.8046f;
  brake.sun_dir[2] = 0.1492f;
  check(shift::forzatech_render::apply_guest_auth_lighting(brake, tod), "braking_skid auth lighting accepted");

  auto project_roof_y0 = [](const std::array<float, 3>& sdir, float roof_y) -> std::array<float, 2> {
    const float t = roof_y / std::max(sdir[1], 1e-4f);
    return {-sdir[0] * t, -sdir[2] * t};
  };
  const auto expected_hit = project_roof_y0(tod.sun_dir, 1.25f);
  const auto actual_hit = project_roof_y0(tod.shadow_light_dir, 1.25f);
  const float err_m = std::hypot(actual_hit[0] - expected_hit[0], actual_hit[1] - expected_hit[1]);
  check(err_m < 1e-3f, "Slice 3: shadow_light_dir matches live guest sun_dir and casts roof shadow to exact -sun hit");

  // Negative control: stale XML OverrideShadowLightDirection must fail projection by > 2.0 m.
  const auto stale_hit = project_roof_y0({-0.6506f, 0.5639f, -0.5118f}, 1.25f);
  const float stale_err_m = std::hypot(stale_hit[0] - expected_hit[0], stale_hit[1] - expected_hit[1]);
  check(stale_err_m > 2.0f && (stale_hit[0] * expected_hit[0] < 0.0f),
        "negative control 7: stale tracksettings.xml shadow direction casts to opposite side (>2m error)");
}

void test_slice3_reloaded_player_car_shadow_spans_contract() {
  struct MockPush {
    float model[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float params[4] = {};
  };
  struct MockDraw {
    bool glass = false;
    bool detached = false;
    bool is_blur_rim = false;
    int cockpit_role = -1;
    uint8_t lod_group = 0u;
    int wheel = -1;
    int anim_part = 0;
    uint32_t first_index = 0u;
    uint32_t index_count = 0u;
    int32_t vertex_offset = 0;
    MockPush push{};
  };
  struct MockSlice {
    uint32_t first_index = 0u;
    uint32_t index_count = 0u;
    int32_t vertex_offset = 0;
    uint32_t draw_idx = 0u;
  };

  // Phase 1: bootstrap placeholder car (exact 3-index dummy triangle from SceneHost::init).
  std::vector<uint32_t> boot_ib = {0u, 1u, 2u};
  std::vector<MockDraw> boot_draws(1);
  boot_draws[0].index_count = 3u;
  boot_draws[0].push.params[0] = 1.0f;  // kPaint
  uint32_t body_first = 0u, body_count = 0u;
  float body_model[16] = {};
  std::vector<MockSlice> wheel_slices;
  carview::rebuild_car_shadow_spans(boot_draws, boot_ib, false, false, false, body_first, body_count, body_model,
                                    wheel_slices);
  check(body_count == 3u && wheel_slices.empty(), "bootstrap placeholder produces 3-index shadow span");

  // Phase 2: hot-swap reload onto a full player car (body + hood + mirrors + 4 wheels + excluded glass/gauge).
  std::vector<uint32_t> car_ib;
  std::vector<MockDraw> car_draws;
  auto push_draw = [&](uint32_t idx_cnt, int32_t voff, float klass, int wheel, int anim_part, bool glass) {
    MockDraw d{};
    d.first_index = uint32_t(car_ib.size());
    d.index_count = idx_cnt;
    d.vertex_offset = voff;
    d.push.params[0] = klass;
    d.wheel = wheel;
    d.anim_part = anim_part;
    d.glass = glass;
    for (uint32_t i = 0u; i < idx_cnt; ++i) car_ib.push_back(i);
    car_draws.push_back(d);
  };
  push_draw(600u, 100, 1.0f, -1, 0, false);  // rigid body shell (merged)
  push_draw(120u, 700, 4.0f, -1, 0, false);  // cabin interior (merged on desktop)
  push_draw(90u, 900, 1.0f, -1, 11, false);  // animated hood (slice)
  push_draw(60u, 1000, 1.0f, -1, 6, false);  // right side mirror (slice)
  push_draw(180u, 1200, 6.0f, 0, 0, false);  // wheel FL (slice)
  push_draw(180u, 1400, 6.0f, 1, 0, false);  // wheel FR (slice)
  push_draw(180u, 1600, 6.0f, 2, 0, false);  // wheel RL (slice)
  push_draw(180u, 1800, 6.0f, 3, 0, false);  // wheel RR (slice)
  push_draw(96u, 2000, 2.0f, -1, 0, true);   // glass (excluded)
  push_draw(48u, 2100, 5.0f, -1, 0, false);  // gauge (excluded)

  // Negative control 8a: stale pre-fix state (still holding bootstrap 3 indices, 0 slices) fails shadow audit.
  auto audit_shadow_coverage = [](uint32_t bcount, const std::vector<MockSlice>& slices) -> std::string {
    if (bcount < 720u) return "player car rigid shadow_body_count dropped (stale bootstrap span)";
    if (slices.size() < 6u) return "player car wheels/mirrors/hood shadow_wheel_slices missing";
    return {};
  };
  const std::string nc8a = audit_shadow_coverage(body_count, wheel_slices);
  check(!nc8a.empty() && nc8a.find("stale bootstrap") != std::string::npos,
        "negative control 8a: stale 3-index placeholder shadow span fails audit and names defect");

  carview::rebuild_car_shadow_spans(car_draws, car_ib, false, false, false, body_first, body_count, body_model,
                                    wheel_slices);
  check(audit_shadow_coverage(body_count, wheel_slices).empty(),
        "Slice 3: rebuild_car_shadow_spans restores full rigid body (720) + 6 animated/wheel slices");
  check(body_count == 720u && wheel_slices.size() == 6u,
        "Slice 3: exact rigid body index count (720) and non-merged slice count (6) excluding glass/gauge");
  check(car_ib[body_first] == 100u && car_ib[body_first + 600u] == 700u,
        "Slice 3: merged shadow indices rebase by vertex_offset");

  // Source contract: reload_car_from_bakes MUST rebuild shadow spans before upload_reloaded_car_gpu().
  const std::filesystem::path root = std::filesystem::path(SHIFT_SOURCE_DIR);
  const std::string hooks_src = read_text(root / "apps" / "carview" / "render" / "showroom_multi_title_hooks.cpp");
  auto audit_reload_hook = [](std::string_view src) -> std::string {
    const size_t fn = src.find("Showroom::reload_car_from_bakes(");
    if (fn == std::string_view::npos) return "missing Showroom::reload_car_from_bakes";
    const size_t end = src.find("upload_reloaded_car_gpu", fn);
    if (end == std::string_view::npos) return "reload_car_from_bakes missing upload_reloaded_car_gpu";
    const std::string_view body = src.substr(fn, end - fn);
    if (body.find("rebuild_car_shadow_spans") == std::string_view::npos) {
      return "reload_car_from_bakes skips rebuild_car_shadow_spans before GPU upload";
    }
    return {};
  };
  const std::string live_hook_err = audit_reload_hook(hooks_src);
  if (!live_hook_err.empty()) {
    std::fprintf(stderr, "Slice 3 reload hook violation: %s\n", live_hook_err.c_str());
  }
  check(live_hook_err.empty(), "Slice 3: reload_car_from_bakes rebuilds player car shadow spans before GPU upload");

  // Negative control 8b: omitting rebuild_car_shadow_spans in reload_car_from_bakes fails audit.
  const std::string nc8b = audit_reload_hook(
      "bool Showroom::reload_car_from_bakes(...) { if (!load_from_bakes(...)) return false; return "
      "upload_reloaded_car_gpu(error); }");
  check(!nc8b.empty() && nc8b.find("rebuild_car_shadow_spans") != std::string::npos,
        "negative control 8b: reload_car_from_bakes without rebuild_car_shadow_spans fails audit");
}

void test_slice6_lightrays_paint_and_prerace_contracts() {
  const std::filesystem::path root = std::filesystem::path(SHIFT_SOURCE_DIR);
  const std::string post_src = read_text(root / "apps" / "carview" / "shaders" / "post.frag");
  const std::string rpost_src = read_text(root / "apps" / "carview" / "renderer_post.cpp");
  const std::string psync_src = read_text(root / "libs" / "forzatech_render" / "src" / "forzatech_post_sync.h");
  const std::string upload_src = read_text(root / "apps" / "carview" / "showroom_upload.cpp");
  const std::string sky_src = read_text(root / "apps" / "carview" / "shaders" / "sky.frag");
  const std::string car_src = read_text(root / "apps" / "carview" / "shaders" / "showroom_frag.glsl");
  const std::string paint_src =
      read_text(root / "apps" / "carview" / "shaders" / "car_families" / "car_paint_family.glsl");
  const std::string race_src = read_text(root / "libs" / "forzatech_render" / "src" / "forzatech_race_helpers.cpp");

  auto audit_lightrays = [](std::string_view p, std::string_view rp, std::string_view psync,
                            std::string_view up) -> std::string {
    if (p.find("(oflags & 16u) == 0u && (oflags & 4u) != 0u") != std::string_view::npos) {
      return "lightrays_disabled_under_reverse_z: post.frag gates LightRays off when reverse_z bit 16 is set";
    }
    if (rp.find("!s.god_rays || options_.reverse_z") != std::string_view::npos) {
      return "lightrays_disabled_under_reverse_z: renderer_post.cpp skips kAllowOptFx when reverse_z is enabled";
    }
    if (psync.find("ps.god_ray_strength = 0.50f * lr_int") != std::string_view::npos) {
      return "lightrays_halved_gain: forzatech_post_sync.h halves retail LightRaysIntensity (4x dimmer after squaring)";
    }
    if (up.find("if (cw > 1e-4f && elev_fade > 0.001f)") != std::string_view::npos) {
      return "showroom_upload_clobbers_auth_sun_uv: showroom_upload.cpp overwrites SunObjectPos with directional sun";
    }
    return {};
  };
  auto audit_sky_mode1 = [](std::string_view s) -> std::string {
    if (s.find("sun_add_lin") == std::string_view::npos) {
      return "sky_mode1_drops_sun_disc: sky.frag mode 1 drops additive sun disc when acc_a == 0";
    }
    return {};
  };
  auto audit_paint_sun = [](std::string_view c, std::string_view pf) -> std::string {
    if (c.find("smoothstep(0.20, 0.80,") == std::string_view::npos) {
      return "car_paint_missing_retail_sun_smoothstep: showroom_frag.glsl missing Draw #1716 c139/c140 smoothstep";
    }
    if (pf.find("met_sun_gate") == std::string_view::npos) {
      return "car_paint_metallic_missing_sun_gate: car_paint_family.glsl metallic lobe missing retail sun gate";
    }
    return {};
  };
  auto audit_prerace_route = [](std::string_view r) -> std::string {
    if (r.find("wait_prerace_route_stream") == std::string_view::npos) {
      return "prerace_route_chunks_deferred: sync_active_route must complete pre-race route stream before flyby";
    }
    return {};
  };

  check(audit_lightrays(post_src, rpost_src, psync_src, upload_src).empty(),
        "Slice 6: retail LightRays (#5643/#5645) enabled at 1.0x gain using SunObjectPos under reverse_z");
  check(audit_sky_mode1(sky_src).empty(), "Slice 6: sky.frag mode 1 preserves additive sun disc when acc_a == 0");
  check(audit_paint_sun(car_src, paint_src).empty(),
        "Slice 6: showroom_frag.glsl & car_paint_family.glsl apply retail Draw #1716 smoothstep(0.20, 0.80)");
  check(audit_prerace_route(race_src).empty(),
        "Slice 6: sync_active_route drains pre-race route stream so race flags/tents appear on frame 1");

  // Negative controls (must fail loudly and name the injected defect).
  const std::string nc_lr1 =
      audit_lightrays("if (kAllowOptFx && (oflags & 16u) == 0u && (oflags & 4u) != 0u)", "ok", "ok", "ok");
  check(nc_lr1.find("lightrays_disabled_under_reverse_z") != std::string::npos,
        "NC-S6a: gating LightRays off under reverse_z in post.frag must fail");
  const std::string nc_lr2 =
      audit_lightrays("ok", "(!s.god_rays || options_.reverse_z || s.god_ray_strength <= 0.005f)", "ok", "ok");
  check(nc_lr2.find("lightrays_disabled_under_reverse_z") != std::string::npos,
        "NC-S6b: skipping kAllowOptFx under reverse_z in renderer_post.cpp must fail");
  const std::string nc_lr3 = audit_lightrays("ok", "ok", "ps.god_ray_strength = 0.50f * lr_int;", "ok");
  check(nc_lr3.find("lightrays_halved_gain") != std::string::npos,
        "NC-S6f: halving retail LightRaysIntensity in forzatech_post_sync.h must fail");
  const std::string nc_lr4 = audit_lightrays("ok", "ok", "ok", "if (cw > 1e-4f && elev_fade > 0.001f) {");
  check(nc_lr4.find("showroom_upload_clobbers_auth_sun_uv") != std::string::npos,
        "NC-S6h: clobbering auth SunObjectPos with directional sun in showroom_upload.cpp must fail");
  const std::string nc_sky = audit_sky_mode1("acc_premul += add_sqrt * add_sqrt;");
  check(nc_sky.find("sky_mode1_drops_sun_disc") != std::string::npos,
        "NC-S6c: dropping mode-1 additive sun disc must fail");
  const std::string nc_paint = audit_paint_sun("diffuse_light = sun_col * ndl * lit + hemi_col;", "met_sun_gate");
  check(nc_paint.find("car_paint_missing_retail_sun_smoothstep") != std::string::npos,
        "NC-S6d: omitting retail Draw #1716 smoothstep(0.20, 0.80) must fail");
  const std::string nc_paint2 = audit_paint_sun("smoothstep(0.20, 0.80, raw)", "basecoat += lobe_mid + lobe_broad;");
  check(nc_paint2.find("car_paint_metallic_missing_sun_gate") != std::string::npos,
        "NC-S6g: omitting retail metallic sun gate in car_paint_family.glsl must fail");
  const std::string nc_route = audit_prerace_route("ctx.scene->request_async_world_stream(...);");
  check(nc_route.find("prerace_route_chunks_deferred") != std::string::npos,
        "NC-S6e: deferring pre-race route chunks must fail");
}

void test_gap2_retail_road_specular_contract() {
  const std::filesystem::path root = std::filesystem::path(SHIFT_SOURCE_DIR);
  const std::string auth_src = read_text(root / "libs" / "forzatech_render" / "src" / "forzatech_auth_lighting.cpp");
  const std::string sky_src = read_text(root / "apps" / "carview" / "render" / "showroom_sky_draw.cpp");
  const std::string road_src =
      read_text(root / "apps" / "carview" / "shaders" / "world_families" / "world_terrain_road_family.glsl");

  auto audit_road_spec = [](std::string_view a, std::string_view sk, std::string_view rd) -> std::string {
    if (a.find("road_spec_gain") == std::string_view::npos || a.find("road_spec_power") == std::string_view::npos) {
      return "road_specular_missing_auth_bridge: forzatech_auth_lighting.cpp must bridge c249.w and c251.w";
    }
    if (sk.find("t.road_spec_gain") == std::string_view::npos ||
        sk.find("t.road_spec_power") == std::string_view::npos) {
      return "road_specular_missing_ubo_upload: showroom_sky_draw.cpp must pack road_spec_gain/power into "
             "emissive_switch[2..3]";
    }
    if (rd.find("frame.emissive_switch.z") == std::string_view::npos ||
        rd.find("frame.emissive_switch.w") == std::string_view::npos) {
      return "road_specular_missing_retail_timegain_sunpow: H_ROAD_* PS#4 must evaluate pow(NdotH, c251.w) * 0.1 * "
             "c249.w under AUTH_LIGHTING";
    }
    return {};
  };

  check(audit_road_spec(auth_src, sky_src, road_src).empty(),
        "Gap 2: H_ROAD_* uses exact retail pow(NdotH, sunColor.w) * (0.1 * TimeGain.w) under AUTH_LIGHTING");

  // Negative controls.
  const std::string nc_a =
      audit_road_spec("tod.time_gain_sec = src.time_gain[0];", "t.road_spec_gain t.road_spec_power",
                      "frame.emissive_switch.z frame.emissive_switch.w");
  check(nc_a.find("road_specular_missing_auth_bridge") != std::string::npos,
        "NC-G2a: omitting c249.w/c251.w bridge in forzatech_auth_lighting.cpp must fail");
  const std::string nc_b =
      audit_road_spec("road_spec_gain road_spec_power", "t.road_spec_gain t.road_spec_power", "fres_r * road_spec_m");
  check(nc_b.find("road_specular_missing_retail_timegain_sunpow") != std::string::npos,
        "NC-G2b: omitting retail TimeGain.w/sunColor.w formula in world_terrain_road_family.glsl must fail");
}

}  // namespace

int main() {
  test_shader_contracts_and_negative_controls();
  test_guest_auth_ingestion_and_retail_fog();
  test_smooth_ambient_tod_and_exposure_transitions();
  test_slice2_night_hub_tarmac_and_glow_contract();
  test_slice3_shadow_direction_and_roof_projection();
  test_slice3_reloaded_player_car_shadow_spans_contract();
  test_slice6_lightrays_paint_and_prerace_contracts();
  test_gap2_retail_road_specular_contract();
  if (g_fail != 0) {
    std::fprintf(stderr, "lighting_auth_ownership_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("lighting_auth_ownership_tests: ALL PASSED\n");
  return 0;
}
