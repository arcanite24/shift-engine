// Wave 2 M2 Engine Tests: FM4 guest-authoritative lighting, exponential-2 fog,
// discrete Multi-TOD TrackSettings%d.xml / staticCarCubemap%d.xpr selection,
// L1 SH irradiance probes, and Homespace HDRI LogLuv sky + PS b0 encoding.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "forzatech_auth_lighting.h"
#include "forzatech_auth_lighting_fm4.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

class MemoryVfsMount final : public shift::vfs::IMountSource {
 public:
  std::unordered_map<std::string, std::vector<uint8_t>> files;

  void add_text(std::string vpath, std::string_view text) { files[std::move(vpath)].assign(text.begin(), text.end()); }

  std::string describe() const override { return "mem_fm4_tod"; }
  bool exists(std::string_view vp) const override { return files.find(std::string(vp)) != files.end(); }
  bool read_file(std::string_view vp, std::vector<uint8_t>& out, std::string* /*err*/) const override {
    auto it = files.find(std::string(vp));
    if (it == files.end()) return false;
    out = it->second;
    return true;
  }
  std::vector<std::string> list_files(std::string_view prefix) const override {
    std::vector<std::string> out;
    for (const auto& [k, _v] : files) {
      if (prefix.empty() || k.rfind(prefix, 0) == 0) out.push_back(k);
    }
    return out;
  }
};

ShiftAuthLightingState make_valid_fm4_lighting() {
  ShiftAuthLightingState s{};
  s.valid = 1u;
  s.sun_dir[0] = 0.3f;
  s.sun_dir[1] = 0.9f;
  s.sun_dir[2] = -0.31622776f;
  s.sun_color[0] = 1.4f;
  s.sun_color[1] = 1.25f;
  s.sun_color[2] = 1.05f;
  s.sun_color[3] = 24.0f;
  s.amb_color[0] = 0.28f;
  s.amb_color[1] = 0.30f;
  s.amb_color[2] = 0.36f;
  s.sky_color[0] = 0.45f;
  s.sky_color[1] = 0.58f;
  s.sky_color[2] = 0.78f;
  s.ground_color[0] = 0.14f;
  s.ground_color[1] = 0.13f;
  s.ground_color[2] = 0.11f;
  // FM4 VS c241: x = FogStartDistance (50 m), w = FogDensity * log2(e) (0.0025).
  // Deliberately set c241.y/z to non-FM3-linear values to prove FM4 never falls back to FM3 linear validation.
  s.fog_consts[0] = 50.0f;
  s.fog_consts[1] = -1.0f;
  s.fog_consts[2] = -2.0f;
  s.fog_consts[3] = 0.0025f;
  s.fog_color[0] = 0.68f;
  s.fog_color[1] = 0.76f;
  s.fog_color[2] = 0.88f;
  s.fog_color[3] = 0.0f;
  s.emissive_switch[0] = -1.0f;
  s.emissive_switch[1] = 1.0f;
  s.emissive_switch[2] = 1.0f;
  s.v2_lightmap_col1[0] = 0.16f;
  s.v2_lightmap_col1[1] = 0.18f;
  s.v2_lightmap_col1[2] = 0.22f;
  s.v2_lightmap_col1[3] = 1.0f;
  s.v2_lightmap_col2[0] = 1.05f;
  s.v2_lightmap_col2[1] = 1.00f;
  s.v2_lightmap_col2[2] = 0.92f;
  s.v2_lightmap_col2[3] = 1.0f;
  s.road_spec_params1[0] = 0.85f;
  s.road_spec_params1[1] = 0.45f;
  s.road_spec_params1[2] = 0.12f;
  s.road_spec_params1[3] = 0.08f;
  s.road_spec_params2[0] = 32.0f;
  s.road_spec_params2[1] = 14.0f;
  s.road_spec_params2[2] = 0.15f;
  s.road_spec_params2[3] = 0.85f;
  s.sky_scale[0] = 1.35f;
  s.sky_scale[1] = 1.15f;
  s.sky_scale[2] = 1.0f;
  s.sky_scale[3] = 1.0f;
  s.time_gain[0] = 12.5f;
  s.time_gain[1] = 0.9f;
  s.time_gain[3] = 6.5f;
  s.has_sh_l1 = 1u;
  s.sh_l1_r[0] = 0.55f;
  s.sh_l1_g[0] = 0.52f;
  s.sh_l1_b[0] = 0.48f;
  return s;
}

void test_fm4_exp2_fog_and_constants() {
  const auto src = make_valid_fm4_lighting();
  world::SkyLightingSample sky{};
  world::CircuitTrackLighting tl{};
  tl.parsed = true;
  tl.shadow_color_rgb = {0.25f, 0.28f, 0.33f};
  tl.cubemap_far_distance = 620.0f;

  world::TodState tod{};
  check(shift::forzatech_render::apply_fm4_guest_auth_lighting(src, sky, &tl, tod),
        "M2: valid FM4 AUTH_LIGHTING applies cleanly");
  check(tod.auth_lighting_active && !tod.fog_linear_mode,
        "M2: FM4 AUTH_LIGHTING enforces exp2 fog mode (never FM3 linear fog)");
  check(std::fabs(tod.fog_start - 50.0f) < 1e-4f && std::fabs(tod.fog_density - 0.25f) < 1e-4f,
        "M2: FM4 c241.x/c241.w map cleanly to fog_start and fog_density");
  check(tod.has_auth_sh_l1 && std::fabs(tod.auth_sh_l1[0][0] - 0.55f) < 1e-5f,
        "M2: FM4 per-ribbon L1 SH probe ingested");
  check(std::fabs(tod.v2_lightmap_col1[0] - 0.16f) < 1e-5f && std::fabs(tod.v2_lightmap_col2[0] - 1.05f) < 1e-5f,
        "M2: FM4 c247/c248 V2Lightmap endpoints ingested");
  check(std::fabs(tod.fm3_road_spec1[0] - 0.85f) < 1e-5f && std::fabs(tod.fm3_road_spec2[0] - 32.0f) < 1e-5f,
        "M2: FM4 c223/c224 RoadSpecularParams1/2 ingested");

  // Verify exact exp2 fog equation: fog = 1 - exp2(-0.0025 * (450 - 50)) = 1 - exp2(-1) = 0.5.
  const std::array<float, 3> lit{0.20f, 0.40f, 0.60f};
  const auto res = shift::forzatech_render::eval_fm4_track_exp2_fog(tod, 450.0f, lit);
  check(std::fabs(res.fog_factor - 0.5f) < 1e-4f, "M2: FM4 exp2 fog at dist=450m equals 0.5");
  const float expected_r = 0.20f * 0.5f + 0.68f * 0.5f;
  check(
      std::fabs(res.final_linear[0] - expected_r) < 1e-4f && std::fabs(res.hdr_sqrt[0] - std::sqrt(expected_r)) < 1e-4f,
      "M2: FM4 lerp(lit, c242, fog) + sqrt(abs(finalLinear)) exact");

  // Shared eval_retail_world_fog must agree with FM4 exp2 fog (zero height fade, zero sun scatter).
  const auto shared_fog = shift::forzatech_render::eval_retail_world_fog(tod, 450.0f, 120.0f, 1.0f);
  check(std::fabs((1.0f - shared_fog.transmittance) - res.fog_factor) < 1e-4f &&
            std::fabs(shared_fog.fog_rgb[0] - 0.68f) < 1e-4f,
        "M2: shared eval_retail_world_fog matches FM4 exp2 fog exactly");

  // Negative Control 1: FM3 linear fog rejects FM4's c241.y < 0, proving FM4 uses its own exp2 path.
  world::TodState fm3_tod{};
  check(!shift::forzatech_render::apply_circuit_guest_auth_lighting(src, sky, &tl, fm3_tod),
        "M2 NC1: FM3 linear path rejects FM4 exp2 fog_consts (proves zero silent FM3 fallback)");

  // Negative Control 2: high exp2 density (> 1.0, e.g. dense tunnel fog) still accepted on FM4,
  // whereas negative density or NaN fails loudly.
  auto dense = src;
  dense.fog_consts[3] = 1.25f;
  check(shift::forzatech_render::apply_fm4_guest_auth_lighting(dense, sky, &tl, tod) && !tod.fog_linear_mode,
        "M2: FM4 exp2 density > 1.0 accepted cleanly");

  auto bad_nan = src;
  bad_nan.sun_color[1] = std::nanf("");
  check(!shift::forzatech_render::apply_fm4_guest_auth_lighting(bad_nan, sky, &tl, tod) && !tod.auth_lighting_active,
        "M2 NC2: NaN sun_color fails loudly and clears auth_lighting_active");

  auto bad_dens = src;
  bad_dens.fog_consts[3] = -0.01f;
  check(!shift::forzatech_render::apply_fm4_guest_auth_lighting(bad_dens, sky, &tl, tod) && !tod.auth_lighting_active,
        "M2 NC3: negative c241.w fog density fails loudly");
}

void test_fm4_homespace_logluv_and_b0() {
  const std::array<float, 3> hdr_in{1.85f, 1.10f, 0.62f};
  const auto encoded_b0_on = shift::forzatech_render::encode_fm4_dynamic_cube_b0(hdr_in, true);
  const auto decoded = shift::forzatech_render::decode_fm4_homespace_logluv_sky(encoded_b0_on, 1.0f);
  check(std::fabs(decoded[0] - hdr_in[0]) < 0.05f && std::fabs(decoded[1] - hdr_in[1]) < 0.05f &&
            std::fabs(decoded[2] - hdr_in[2]) < 0.05f,
        "M2: Homespace LogLuv encode(b0=true) -> HS_SKY_DIFF_HDRI_1 decode round-trips HDR RGB");

  // Retail HS_SKY_DIFF_HDRI_1 PS[1] Christer Ericson white check (rejects legacy green-crushed CIE XYZ matrix).
  const std::array<float, 4> white_ll{0.23836f, 0.78079f, 127.0f / 255.0f, 0.3517f};
  const auto white_rgb = shift::forzatech_render::decode_fm4_homespace_logluv_sky(white_ll, 1.0f);
  check(std::fabs(white_rgb[0] - 1.0f) < 0.02f && std::fabs(white_rgb[1] - 1.0f) < 0.02f &&
            std::fabs(white_rgb[2] - 1.0f) < 0.02f,
        "M2: HS_SKY_DIFF_HDRI_1 Christer Ericson M^-1 decodes neutral white without green shift");

  const auto scaled = shift::forzatech_render::decode_fm4_homespace_logluv_sky(encoded_b0_on, 2.0f);
  check(std::fabs(scaled[0] - decoded[0] * 2.0f) < 1e-4f, "M2: HS_SKY_DIFF_HDRI_1 applies SkyScale.x linearly");

  // Negative Control 4: b0=false passes linear RGB through without LogLuv encoding.
  const auto passthrough = shift::forzatech_render::encode_fm4_dynamic_cube_b0(hdr_in, false);
  check(std::fabs(passthrough[0] - hdr_in[0]) < 1e-5f && std::fabs(passthrough[3] - 1.0f) < 1e-5f,
        "M2 NC4: b0=false bypasses LogLuv encoding cleanly");
}

void test_fm4_discrete_multi_tod_selection() {
  auto mem = std::make_unique<MemoryVfsMount>();
  mem->add_text("media/tracks/alps/ribbon_00/tracksettings.xml",
                "<TrackSettings><LightAmbient r=\"0.20\" g=\"0.22\" b=\"0.25\"/>"
                "<LightColor r=\"1.00\" g=\"0.98\" b=\"0.94\"/></TrackSettings>");
  mem->add_text("media/tracks/alps/ribbon_00/tracksettings1.xml",
                "<TrackSettings><LightAmbient r=\"0.42\" g=\"0.26\" b=\"0.18\"/>"
                "<LightColor r=\"1.20\" g=\"0.72\" b=\"0.45\"/></TrackSettings>");
  mem->add_text("media/tracks/alps/staticcarcubemap.xpr", "XPR_DAY");
  mem->add_text("media/tracks/alps/staticcarcubemap1.xpr", "XPR_SUNSET");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(std::move(mem), shift::vfs::MountLayer::kBaseDisc);

  shift::forzatech_render::Fm4DiscreteTodSelection day{}, sunset{}, fallback{};
  check(shift::forzatech_render::resolve_fm4_discrete_tod_assets(vfs, "alps", "ribbon_00", 0u, day),
        "M2: TOD index 0 resolves base TrackSettings.xml + staticcarcubemap.xpr");
  check(day.track_settings_vpath == "media/tracks/alps/ribbon_00/tracksettings.xml" &&
            day.cubemap_vpath == "media/tracks/alps/staticcarcubemap.xpr" &&
            std::fabs(day.lighting.ambient_rgb[0] - 0.20f) < 1e-4f,
        "M2: TOD 0 selects exact daytime lighting & cubemap");

  check(shift::forzatech_render::resolve_fm4_discrete_tod_assets(vfs, "alps", "ribbon_00", 1u, sunset),
        "M2: TOD index 1 resolves TrackSettings1.xml + staticcarcubemap1.xpr");
  check(sunset.track_settings_vpath == "media/tracks/alps/ribbon_00/tracksettings1.xml" &&
            sunset.cubemap_vpath == "media/tracks/alps/staticcarcubemap1.xpr" &&
            std::fabs(sunset.lighting.ambient_rgb[0] - 0.42f) < 1e-4f,
        "M2: TOD 1 switches discretely to sunset lighting & cubemap without blending");

  // Negative Control 5: TOD index with no numbered override falls back deterministically to base TrackSettings.xml.
  check(shift::forzatech_render::resolve_fm4_discrete_tod_assets(vfs, "alps", "ribbon_00", 7u, fallback),
        "M2 NC5: unauthored TOD index falls back cleanly to base track settings");
  check(fallback.track_settings_vpath == "media/tracks/alps/ribbon_00/tracksettings.xml" &&
            fallback.cubemap_vpath == "media/tracks/alps/staticcarcubemap.xpr",
        "M2 NC5: fallback paths resolve to base TrackSettings.xml + staticcarcubemap.xpr");
}

void test_fm4_autovista_zero_c196_and_ibl_scale() {
  auto mem = std::make_unique<MemoryVfsMount>();
  mem->add_text("media/tracks/homespace03/tracksettings.xml",
                "<TrackSettings><LightAmbient r=\"0.30\" g=\"0.30\" b=\"0.30\"/>"
                "<SHLighting SHTopRed=\"0.30\" SHTopGreen=\"0.30\" SHTopBlue=\"0.30\" "
                "SHBottomRed=\"0.10\" SHBottomGreen=\"0.10\" SHBottomBlue=\"0.10\"/>"
                "<imageBasedLighting Version=\"3\" Enable=\"1\" LogLuvEncode=\"1\" "
                "iblAmbientScale=\"2.000000\" iblDirectScale=\"0.650000\"/></TrackSettings>");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(std::move(mem), shift::vfs::MountLayer::kBaseDisc);

  shift::forzatech_render::Fm4DiscreteTodSelection hs{};
  check(shift::forzatech_render::resolve_fm4_discrete_tod_assets(vfs, "HomeSpace03", "ribbon_00", 0u, hs) &&
            hs.lighting.has_ibl_settings && std::fabs(hs.lighting.ibl_ambient_scale - 2.0f) < 1e-4f &&
            std::fabs(hs.lighting.ibl_direct_scale - 0.65f) < 1e-4f,
        "W3-AV: HomeSpace03 TrackSettings.xml parses imageBasedLighting iblAmbientScale=2.0 and iblDirectScale=0.65");

  ShiftAuthLightingState src{};
  src.valid = 1u;
  src.sun_dir[1] = 1.0f;
  src.sun_color[0] = src.sun_color[1] = src.sun_color[2] = 0.65f;
  src.amb_color[0] = src.amb_color[1] = src.amb_color[2] = 0.30f;
  // Retail FM4 leaves FH1 c196/c197 sky_color & ground_color at zero.
  src.emissive_switch[2] = 1.0f;

  world::SkyLightingSample sky{};
  sky.sh_top_rgb = {0.30f, 0.30f, 0.30f};
  sky.sh_bottom_rgb = {0.10f, 0.10f, 0.10f};
  world::TodState tod{};
  check(shift::forzatech_render::apply_fm4_guest_auth_lighting(src, sky, &hs.lighting, tod) && tod.fm4_car_lighting &&
            std::fabs(tod.ibl_ambient_scale - 2.0f) < 1e-4f && std::fabs(tod.car_hl_top[0] - 0.30f) < 1e-4f &&
            std::fabs(tod.car_hl_bottom[0] - 0.10f) < 1e-4f,
        "W3-AV: zero FM4 c196/c197 preserves TrackSettings SHTop/SHBottom and iblAmbientScale=2.0");

  // Negative control: explicit non-zero c196/c197 overrides seeded SHTop/SHBottom.
  src.sky_color[0] = 0.50f;
  src.sky_color[1] = 0.60f;
  src.sky_color[2] = 0.70f;
  check(shift::forzatech_render::apply_fm4_guest_auth_lighting(src, sky, &hs.lighting, tod) &&
            std::fabs(tod.car_hl_top[0] - 0.50f) < 1e-4f && std::fabs(tod.car_hl_top[2] - 0.70f) < 1e-4f,
        "W3-AV NC: explicit non-zero sky_color overrides seeded car_hl_top");
}

}  // namespace

int main() {
  test_fm4_exp2_fog_and_constants();
  test_fm4_homespace_logluv_and_b0();
  test_fm4_discrete_multi_tod_selection();
  test_fm4_autovista_zero_c196_and_ibl_scale();
  if (g_fail == 0) {
    std::printf("fm4_auth_lighting_engine_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_auth_lighting_engine_tests: %d FAILED\n", g_fail);
  return 1;
}
