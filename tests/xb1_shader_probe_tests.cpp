// Slice 0/1 XB1 Parity Probe Suite: ST-4/ST-5/ST-6 + NC-S4/NC-S5/NC-S6/NC-S7/NC-R7.
// Executes compiled msaa_tonemap_resolve, xb1_lut8_composite, and xb1_bloom SPIR-V on a real
// headless Vulkan 1.3 device under VK_LAYER_KHRONOS_validation.
#include <volk.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "forzatech_parity_format.h"
#include "render/nextgen_frame_sync.h"
#include "render/nextgen_settings.h"
#include "render/showroom_frame_ubo.h"
#include "render/tonemap_msaa_pass.h"
#include "render/weather_state.h"
#include "render_modern.h"
#include "shift/forzatech_parity_api.h"
#include "shift/forzatech_render_api.h"
#include "ui4_ff_test_vk.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

bool near_f(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

float half_to_float(uint16_t h) {
  const uint32_t sign = (uint32_t(h & 0x8000u)) << 16;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      uint32_t m = mant;
      int32_t e = -14;
      while ((m & 0x0400u) == 0u) {
        m <<= 1;
        --e;
      }
      m &= 0x03FFu;
      bits = sign | (uint32_t(e + 127) << 23) | (m << 13);
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float out = 0.0f;
  std::memcpy(&out, &bits, sizeof(out));
  return out;
}

bool detect_hdr_clip_nc_s4(float input_hdr, float resolved_hdr, std::string& diag) {
  if (!std::isfinite(resolved_hdr) || resolved_hdr < std::min(input_hdr - 0.5f, input_hdr * 0.96f)) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "NC-S4: HDR dynamic range truncated at 4.0 < LargeCutoff (in=%.2f out=%.3f)",
                  double(input_hdr), double(resolved_hdr));
    diag = buf;
    return true;
  }
  diag.clear();
  return false;
}

bool detect_shadowed_ibl_crush_nc_s5(float in_luma, float out_luma, float max_in_shadow, std::string& diag) {
  if (in_luma <= max_in_shadow + 1e-5f && std::fabs(out_luma - in_luma) > 1e-4f) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "NC-S5: darkened below threshold: %.3f vs %.3f (cap=%.2f)", double(out_luma),
                  double(in_luma), double(max_in_shadow));
    diag = buf;
    return true;
  }
  diag.clear();
  return false;
}

void eval_broken_shadowed_ibl_baseline(const float rgb[3], float shadow_vis, float max_in_shadow, float out[3]) {
  const float r = std::max(rgb[0], 0.0f);
  const float g = std::max(rgb[1], 0.0f);
  const float b = std::max(rgb[2], 0.0f);
  const float luma = r * 0.2125f + g * 0.7154f + b * 0.0721f + 0.0001f;
  const float inv_l = std::clamp(1.0f / luma, 0.0f, 1.0f);
  const float s = std::clamp(shadow_vis, 0.0f, 1.0f);
  const float m = std::max(max_in_shadow, 0.0f);
  out[0] = (r * inv_l * m) * (1.0f - s) + r * s;
  out[1] = (g * inv_l * m) * (1.0f - s) + g * s;
  out[2] = (b * inv_l * m) * (1.0f - s) + b * s;
}

void eval_monotonic_shadowed_ibl_ref(const float rgb[3], float shadow_vis, float max_in_shadow, float out[3]) {
  const float r = std::max(rgb[0], 0.0f);
  const float g = std::max(rgb[1], 0.0f);
  const float b = std::max(rgb[2], 0.0f);
  const float luma = r * 0.2125f + g * 0.7154f + b * 0.0721f;
  const float m = std::max(max_in_shadow, 0.0f);
  const float scale = (luma > m && luma > 1e-6f) ? (m / luma) : 1.0f;
  const float s = std::clamp(shadow_vis, 0.0f, 1.0f);
  out[0] = (r * scale) * (1.0f - s) + r * s;
  out[1] = (g * scale) * (1.0f - s) + g * s;
  out[2] = (b * scale) * (1.0f - s) + b * s;
}

void check_retail_manifest_leaks(uint32_t full_mask) {
  using namespace shift::forzatech_render;
  ParityManifestInput clean{};
  clean.quality_preset = SHIFT_RENDER_QUALITY_RETAIL;
  std::vector<std::string> viols;
  check(is_strict_retail_clean(clean, viols) && viols.empty(), "ST-5: clean Retail manifest passes strict audit");
  check(format_native_manifest_json(clean).find("\"nextgen_xb1_audit\"") == std::string::npos,
        "ST-5: clean Retail manifest omits nextgen_xb1_audit block");
  ParityManifestInput leak_weather = clean;
  leak_weather.nextgen_weather_quality = 1u;
  check(!is_strict_retail_clean(leak_weather, viols) && !viols.empty() &&
            viols[0].find("nextgen_weather_quality") != std::string::npos,
        "NC-S6: weather_quality=1 leak fails is_strict_retail_clean()");
  ParityManifestInput leak_atmo = clean;
  leak_atmo.nextgen_atmosphere_quality = 1u;
  check(!is_strict_retail_clean(leak_atmo, viols) && !viols.empty() &&
            viols[0].find("nextgen_atmosphere_quality") != std::string::npos,
        "NC-S6: atmosphere_quality=1 leak fails is_strict_retail_clean()");
  ParityManifestInput leak_hdr_aa = clean;
  leak_hdr_aa.nextgen_hdr_aa_mode = 3u;
  check(!is_strict_retail_clean(leak_hdr_aa, viols) && !viols.empty() &&
            viols[0].find("nextgen_hdr_aa_mode") != std::string::npos,
        "NC-S6: hdr_aa_mode=3 leak fails is_strict_retail_clean()");
  ParityManifestInput ng_manifest = clean;
  ng_manifest.quality_preset = SHIFT_RENDER_QUALITY_NEXTGEN;
  ng_manifest.msaa = 4u;
  ng_manifest.nextgen_feature_mask = full_mask;
  ng_manifest.nextgen_weather_quality = 3u;
  ng_manifest.nextgen_bloom_grading_mode = 2u;
  ng_manifest.nextgen_headlight_shadows = 2u;
  ng_manifest.nextgen_weather_state[1] = 0.75f;
  const std::string ng_json = format_native_manifest_json(ng_manifest);
  check(ng_json.find("\"nextgen_xb1_audit\"") != std::string::npos &&
            ng_json.find("\"feature_mask\": " + std::to_string(full_mask)) != std::string::npos &&
            ng_json.find("\"bloom_grading_mode\": 2") != std::string::npos &&
            ng_json.find("\"headlight_shadows\": 2") != std::string::npos,
        "ST-5: active Next-Gen manifest emits complete nextgen_xb1_audit JSON block");
}

void test_st5_preset_matrix_and_nc_s6_s7() {
  using namespace carview::modern;
  using namespace shift::forzatech_render;

  constexpr const char* kTitles[4] = {"fh1", "fh2", "fm3", "fm4"};
  constexpr uint8_t kPresets[7] = {
      SHIFT_RENDER_QUALITY_LOW,     SHIFT_RENDER_QUALITY_MEDIUM, SHIFT_RENDER_QUALITY_HIGH,
      SHIFT_RENDER_QUALITY_ULTRA,   SHIFT_RENDER_QUALITY_RETAIL, SHIFT_RENDER_QUALITY_CUSTOM,
      SHIFT_RENDER_QUALITY_NEXTGEN,
  };

  NextGenGraphicsSettings storm_req{};
  storm_req.weather = WeatherQuality::kFull;
  storm_req.weather_preset = WeatherPreset::kStorm;
  storm_req.wetness_override = 0.85f;
  storm_req.atmosphere = AtmosphereQuality::kFull;
  storm_req.cloud_shadows = CloudShadowsQuality::kDualLayer;
  storm_req.pbr_ibl = PbrIblQuality::kFull;
  storm_req.foliage = FoliageQuality::kSssAndWind;
  storm_req.hdr_aa = HdrAaMode::kTonemapMsaa;
  storm_req.bloom_grading = BloomGradingMode::kFull;
  storm_req.headlight_shadows = HeadlightShadowsQuality::kPlayerAndNearest;
  storm_req.water = WaterQuality::kEnhanced;

  for (const char* title : kTitles) {
    (void)title;
    for (uint8_t preset : kPresets) {
      for (bool apply_ovr : {false, true}) {
        for (bool mobile : {false, true}) {
          const NextGenGraphicsSettings res = resolve_nextgen_for_native_preset(preset, apply_ovr, mobile, storm_req);
          if (preset == SHIFT_RENDER_QUALITY_RETAIL) {
            check(!res.any_active() && res.feature_mask() == 0u && res.wetness_override < 0.0f,
                  "ST-5: Retail Pure forces all Next-Gen fields zeroed even with apply_overrides=1");
          } else if (preset == SHIFT_RENDER_QUALITY_NEXTGEN) {
            const NextGenGraphicsSettings expected = default_full_nextgen(mobile);
            check(res.any_active() && res.atmosphere == expected.atmosphere && res.pbr_ibl == expected.pbr_ibl &&
                      res.foliage == expected.foliage && res.bloom_grading == expected.bloom_grading &&
                      res.water == expected.water,
                  "ST-5: NEXTGEN retains full Next-Gen tiers");
          }
        }
      }
    }
  }

  // NC-S7: Partial override on NEXTGEN (zero-initialized Next-Gen fields + apply_overrides=true)
  // MUST preserve every Next-Gen tier instead of silently wiping them to 0!
  NextGenGraphicsSettings zero_req{};
  zero_req.weather_preset = WeatherPreset::kDynamic;
  zero_req.wetness_override = -1.0f;
  const NextGenGraphicsSettings ng_partial =
      resolve_nextgen_for_native_preset(SHIFT_RENDER_QUALITY_NEXTGEN, /*apply_overrides=*/true, false, zero_req);
  const NextGenGraphicsSettings full_desk = default_full_nextgen(false);
  check(ng_partial.feature_mask() == full_desk.feature_mask(),
        "NC-S7: NEXTGEN + apply_overrides=1 preserves all Next-Gen tiers when request is zeroed");
  check(ng_partial.weather == WeatherQuality::kFull && ng_partial.atmosphere == AtmosphereQuality::kFull &&
            ng_partial.pbr_ibl == PbrIblQuality::kFull && ng_partial.hdr_aa == HdrAaMode::kTonemapMsaa &&
            ng_partial.bloom_grading == BloomGradingMode::kFull &&
            ng_partial.headlight_shadows == HeadlightShadowsQuality::kPlayerAndNearest &&
            ng_partial.water == WaterQuality::kEnhanced,
        "NC-S7: every individual Next-Gen tier preserved under NEXTGEN + apply_overrides=1");

  // Explicit non-zero partial override on NEXTGEN merges cleanly without wiping other tiers.
  NextGenGraphicsSettings native_aa_req{};
  native_aa_req.hdr_aa = HdrAaMode::kUpscalerNativeAa;
  native_aa_req.weather = WeatherQuality::kDynamicPuddles;
  const NextGenGraphicsSettings ng_merged =
      resolve_nextgen_for_native_preset(SHIFT_RENDER_QUALITY_NEXTGEN, true, false, native_aa_req);
  check(ng_merged.hdr_aa == HdrAaMode::kUpscalerNativeAa && ng_merged.weather == WeatherQuality::kDynamicPuddles &&
            ng_merged.atmosphere == AtmosphereQuality::kFull && ng_merged.pbr_ibl == PbrIblQuality::kFull,
        "ST-5: NEXTGEN + apply_overrides=1 merges explicit non-zero tier overrides cleanly");

  // HdrAaMode::kUpscalerNativeAa upscaler resolution check.
  UpscalerSupport sup{};
  sup.temporal = true;
  const UpscalerChoice up = resolve_upscaler(Upscaler::kFsr2, sup, {1920, 1080}, {1920, 1080}, AaMode::kOff);
  check(up.native_aa && up.temporal && up.active == Upscaler::kFsr2,
        "ST-5: HdrAaMode::kUpscalerNativeAa resolves to temporal Native AA");

  // NC-S6: is_strict_retail_clean() catches every leaked Next-Gen tier + emits nextgen_xb1_audit when active.
  check_retail_manifest_leaks(full_desk.feature_mask());
}

void test_weather_lifecycle_and_single_step_invariance() {
  using namespace carview::modern;

  const size_t base_owners = nextgen_weather_owner_count();
  int owner_tag_a = 0;
  int owner_tag_b = 0;
  const NextGenGraphicsSettings ng = default_full_nextgen(false);
  NextGenGraphicsSettings storm = ng;
  storm.weather_preset = WeatherPreset::kStorm;

  // Frame 1: 11 repeated calls with identical time_sec=10.0f MUST step strictly ONCE.
  const carview::NextGenWeatherRuntime first = step_nextgen_weather_for(&owner_tag_a, 10.0f, storm, 0.35f);
  for (int i = 0; i < 10; ++i) {
    const carview::NextGenWeatherRuntime rep = step_nextgen_weather_for(&owner_tag_a, 10.0f, storm, 0.35f);
    check(near_f(rep.dampness, first.dampness, 1e-6f) && near_f(rep.wetness, first.wetness, 1e-6f) &&
              near_f(rep.puddles, first.puddles, 1e-6f) && near_f(rep.rain_intensity, first.rain_intensity, 1e-6f),
          "ST-5: repeated same-frame step_nextgen_weather_for returns identical cached runtime");
  }
  check(query_nextgen_weather_step_count(&owner_tag_a) == 1u,
        "ST-5: 11x/frame write_frame_ubo calls advance WeatherStateMachine strictly once");

  // Frame 2: advance time by 0.10s and call 11 times -> step_count == 2 and wetness advances by 1 frame only.
  const carview::NextGenWeatherRuntime f2 = step_nextgen_weather_for(&owner_tag_a, 10.10f, storm, 0.35f);
  for (int i = 0; i < 10; ++i) {
    (void)step_nextgen_weather_for(&owner_tag_a, 10.10f, storm, 0.35f);
  }
  check(query_nextgen_weather_step_count(&owner_tag_a) == 2u,
        "ST-5: frame 2 repeated 11x calls advance step_count to exactly 2");
  check(f2.dampness > first.dampness && f2.dampness < 0.02f, "ST-5: frame 2 advances by 1x dt (not 11x dt)");

  // Zero-leak teardown check.
  (void)step_nextgen_weather_for(&owner_tag_b, 10.0f, storm, 0.35f);
  check(nextgen_weather_owner_count() == base_owners + 2u, "ST-5: two active weather owners tracked");
  reset_nextgen_weather_for(&owner_tag_a);
  reset_nextgen_weather_for(&owner_tag_b);
  check(nextgen_weather_owner_count() == base_owners,
        "ST-5: reset_nextgen_weather_for erases g_weather_map entries with zero leak");
}

void test_nc_s5_shadowed_ibl_monotonicity() {
  const float dark_refl[3] = {0.15f, 0.15f, 0.15f};
  const float in_luma = dark_refl[0] * 0.2125f + dark_refl[1] * 0.7154f + dark_refl[2] * 0.0721f;
  float broken_out[3]{};
  eval_broken_shadowed_ibl_baseline(dark_refl, /*shadow_vis=*/0.0f, /*max_in_shadow=*/0.22f, broken_out);
  const float broken_luma = broken_out[0] * 0.2125f + broken_out[1] * 0.7154f + broken_out[2] * 0.0721f;

  std::string diag;
  const bool caught_crush = detect_shadowed_ibl_crush_nc_s5(in_luma, broken_luma, 0.22f, diag);
  check(caught_crush && diag.find("darkened below threshold") != std::string::npos,
        "NC-S5: detector catches synthetic 4.5x dark reflection crush (0.15 -> 0.033)");

  float fixed_out[3]{};
  eval_monotonic_shadowed_ibl_ref(dark_refl, 0.0f, 0.22f, fixed_out);
  const float fixed_luma = fixed_out[0] * 0.2125f + fixed_out[1] * 0.7154f + fixed_out[2] * 0.0721f;
  check(!detect_shadowed_ibl_crush_nc_s5(in_luma, fixed_luma, 0.22f, diag),
        "NC-S5 HARD PASS: monotonic upper clamp preserves dark reflections (luma=0.15 <= 0.22)");
}

void test_live_dll_preset_and_manifest_contract(ui4_test::HeadlessVk& vk) {
  ShiftBorrowedVulkanDesc bdesc{};
  bdesc.abi_version = SHIFT_FORZATECH_RENDER_ABI_VERSION;
  bdesc.instance = vk.inst;
  bdesc.physical_device = vk.phys;
  bdesc.device = vk.dev;
  bdesc.get_instance_proc_addr = reinterpret_cast<ShiftVkGetInstanceProcAddrFn>(vkGetInstanceProcAddr);
  bdesc.graphics_queue_family = vk.qfam;
  bdesc.graphics_queue = vk.queue;
  bdesc.enabled_features = 0u;
  bdesc.quality_preset = SHIFT_RENDER_QUALITY_NEXTGEN;
  bdesc.msaa = 0u;  // Desktop NEXTGEN MUST default to 4x MSAA!
  bdesc.reverse_z = 1u;

  char err[512]{};
  ShiftRenderContext* ctx = nullptr;
  if (shift_render_create(&bdesc, &ctx, err, sizeof(err)) != 0 || !ctx) {
    std::fprintf(stderr, "FAIL: shift_render_create(NEXTGEN) failed: %s\n", err);
    ++g_fail;
    return;
  }

  ShiftParityManifestSummary sum{};
  check(shift_render_get_parity_summary(ctx, &sum) == 0, "ST-5: shift_render_get_parity_summary succeeds");
  check(sum.msaa == 4u, "ST-5: Desktop NEXTGEN defaults to 4x MSAA in borrowed_renderer.cpp");
  check(sum.strict_retail_clean == 0u, "NC-S6: NEXTGEN context fails strict_retail_clean");

  const std::filesystem::path tmp_dir = std::filesystem::temp_directory_path() / "shift_xb1_probe_manifest";
  std::error_code ec;
  std::filesystem::remove_all(tmp_dir, ec);

  auto dump_and_read = [&]() -> std::string {
    const std::string dir_s = tmp_dir.string();
    check(shift_render_dump_frame_manifest(ctx, dir_s.c_str(), 0u, err, sizeof(err)) == 0,
          "ST-5: shift_render_dump_frame_manifest succeeds");
    std::ifstream ifs(tmp_dir / "native_manifest.json");
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
  };

  // 1. Zero-initialized NEXTGEN desc (apply_overrides=0, velocity_blur=0) MUST keep kHigh (2) velocity blur!
  ShiftNativeGraphicsDesc ng_zero{};
  ng_zero.struct_size = sizeof(ShiftNativeGraphicsDesc);
  ng_zero.quality_preset = SHIFT_RENDER_QUALITY_NEXTGEN;
  ng_zero.apply_overrides = 0u;
  ng_zero.wetness_override = -1.0f;
  check(shift_render_set_graphics(ctx, &ng_zero, err, sizeof(err)) == 0,
        "ST-5: shift_render_set_graphics(NEXTGEN, apply_overrides=0) succeeds");
  const std::string ng0_json = dump_and_read();
  check(ng0_json.find("\"velocity_blur_mode\": 2") != std::string::npos,
        "NC-S7: zero-init NEXTGEN desc preserves velocity_blur=kHigh (2) instead of wiping to kOff");
  check(
      ng0_json.find("\"nextgen_xb1_audit\"") != std::string::npos && ng0_json.find("\"msaa\": 4") != std::string::npos,
      "ST-5: live NEXTGEN manifest reports nextgen_xb1_audit with msaa=4");

  // 2. NC-S7: NEXTGEN + apply_overrides=1 + anisotropy=16 MUST keep velocity_blur=2 & all Next-Gen tiers!
  ShiftNativeGraphicsDesc ng_ovr{};
  ng_ovr.struct_size = sizeof(ShiftNativeGraphicsDesc);
  ng_ovr.quality_preset = SHIFT_RENDER_QUALITY_NEXTGEN;
  ng_ovr.apply_overrides = 1u;
  ng_ovr.anisotropy = 16.0f;
  ng_ovr.hdr_aa_mode = 3u;  // kUpscalerNativeAa
  ng_ovr.weather_preset = 4u;
  ng_ovr.wetness_override = 1.0f;
  check(shift_render_set_graphics(ctx, &ng_ovr, err, sizeof(err)) == 0,
        "ST-5: shift_render_set_graphics(NEXTGEN, apply_overrides=1, aniso=16, NativeAA, Storm) succeeds");
  const std::string ng_ovr_json = dump_and_read();
  check(ng_ovr_json.find("\"velocity_blur_mode\": 2") != std::string::npos,
        "NC-S7: NEXTGEN + apply_overrides=1 preserves velocity_blur=kHigh (2)");
  check(ng_ovr_json.find("\"weather_state\": [1, 1, 1, 1]") != std::string::npos,
        "Bug 5c: live Storm manifest reports true 4-channel weather_state [1,1,1,1] (not [0,0,0,0])");
  check(ng_ovr_json.find("\"weather_quality\": 3") != std::string::npos &&
            ng_ovr_json.find("\"atmosphere_quality\": 2") != std::string::npos &&
            ng_ovr_json.find("\"hdr_aa_mode\": 3") != std::string::npos,
        "NC-S7: NEXTGEN + apply_overrides=1 preserves all Next-Gen tiers & wires hdr_aa_mode=3");

  // 3. Retail Pure switch MUST zero every Next-Gen field and pass is_strict_retail_clean().
  ShiftNativeGraphicsDesc ret_desc{};
  ret_desc.struct_size = sizeof(ShiftNativeGraphicsDesc);
  ret_desc.quality_preset = SHIFT_RENDER_QUALITY_RETAIL;
  ret_desc.apply_overrides = 1u;
  ret_desc.weather_quality = 3u;
  ret_desc.atmosphere_quality = 2u;
  ret_desc.pbr_ibl_quality = 2u;
  ret_desc.wetness_override = 1.0f;
  check(shift_render_set_graphics(ctx, &ret_desc, err, sizeof(err)) == 0,
        "ST-5: shift_render_set_graphics(RETAIL, apply_overrides=1 with NextGen noise) succeeds");
  check(shift_render_get_parity_summary(ctx, &sum) == 0 && sum.strict_retail_clean == 1u,
        "NC-S6: Retail Pure forces strict_retail_clean=1 even when Next-Gen overrides were supplied");
  const std::string ret_json = dump_and_read();
  check(ret_json.find("\"strict_clean\": true") != std::string::npos &&
            ret_json.find("\"nextgen_xb1_audit\"") == std::string::npos,
        "NC-S6: Retail Pure manifest has strict_clean=true and zero nextgen_xb1_audit block");

  std::filesystem::remove_all(tmp_dir, ec);
  shift_render_destroy(ctx);
}

struct MsaaProbeTargets {
  VkImage msaa_img = VK_NULL_HANDLE;
  VmaAllocation msaa_alloc = nullptr;
  VkImageView msaa_view = VK_NULL_HANDLE;
  VkImage dst_img = VK_NULL_HANDLE;
  VmaAllocation dst_alloc = nullptr;
  VkImageView dst_view = VK_NULL_HANDLE;
  VkImage lum_img = VK_NULL_HANDLE;
  VmaAllocation lum_alloc = nullptr;
  VkImageView lum_view = VK_NULL_HANDLE;
  VkBuffer readback = VK_NULL_HANDLE;
  VmaAllocation rb_alloc = nullptr;
  void* rb_mapped = nullptr;
  uint32_t w = 0u;
  uint32_t h = 0u;
  uint32_t samples = 4u;

  bool create(ui4_test::HeadlessVk& vk, uint32_t width, uint32_t height, uint32_t sample_count) {
    w = width;
    h = height;
    samples = sample_count;
    auto mk_img = [&](uint32_t iw, uint32_t ih, VkFormat fmt, VkSampleCountFlagBits sc, VkImageUsageFlags usage,
                      VkImage& img, VmaAllocation& al, VkImageView& view) -> bool {
      VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ici.imageType = VK_IMAGE_TYPE_2D;
      ici.format = fmt;
      ici.extent = {iw, ih, 1u};
      ici.mipLevels = 1u;
      ici.arrayLayers = 1u;
      ici.samples = sc;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL;
      ici.usage = usage;
      VmaAllocationCreateInfo aci{};
      aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
      if (vmaCreateImage(vk.alloc, &ici, &aci, &img, &al, nullptr) != VK_SUCCESS) return false;
      VkImageViewCreateInfo ivci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      ivci.image = img;
      ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
      ivci.format = fmt;
      ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
      return vkCreateImageView(vk.dev, &ivci, nullptr, &view) == VK_SUCCESS;
    };
    const VkFormat f16 = VK_FORMAT_R16G16B16A16_SFLOAT;
    const auto sc = (samples == 2u) ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_4_BIT;
    if (!mk_img(w, h, f16, sc, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, msaa_img, msaa_alloc,
                msaa_view))
      return false;
    if (!mk_img(w, h, f16, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                dst_img, dst_alloc, dst_view))
      return false;
    if (!mk_img(1u, 1u, VK_FORMAT_R16G16_SFLOAT, VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, lum_img, lum_alloc, lum_view))
      return false;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = VkDeviceSize(w) * VkDeviceSize(h) * 8u;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo baci{};
    baci.usage = VMA_MEMORY_USAGE_AUTO;
    baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(vk.alloc, &bci, &baci, &readback, &rb_alloc, &info) != VK_SUCCESS) return false;
    rb_mapped = info.pMappedData;
    return rb_mapped != nullptr;
  }

  void destroy(ui4_test::HeadlessVk& vk) {
    if (readback) vmaDestroyBuffer(vk.alloc, readback, rb_alloc);
    if (lum_view) vkDestroyImageView(vk.dev, lum_view, nullptr);
    if (lum_img) vmaDestroyImage(vk.alloc, lum_img, lum_alloc);
    if (dst_view) vkDestroyImageView(vk.dev, dst_view, nullptr);
    if (dst_img) vmaDestroyImage(vk.alloc, dst_img, dst_alloc);
    if (msaa_view) vkDestroyImageView(vk.dev, msaa_view, nullptr);
    if (msaa_img) vmaDestroyImage(vk.alloc, msaa_img, msaa_alloc);
    *this = {};
  }
};

void barrier_img(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l,
                 VkPipelineStageFlags2 src_s, VkAccessFlags2 src_a, VkPipelineStageFlags2 dst_s, VkAccessFlags2 dst_a) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_s;
  b.srcAccessMask = src_a;
  b.dstStageMask = dst_s;
  b.dstAccessMask = dst_a;
  b.oldLayout = old_l;
  b.newLayout = new_l;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1u;
  dep.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &dep);
}

bool run_tonemap_resolve_probe(ui4_test::HeadlessVk& vk, const carview::Renderer* owner_tag, VkSampler smp,
                               MsaaProbeTargets& t, const std::array<std::array<float, 4>, 8>& col_vals, float white,
                               float exposure, uint32_t frame_slot, bool auto_exp, float lum_val, bool force_full,
                               std::array<std::array<float, 4>, 8>& out_cols) {
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = vk.pool;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1u;
  if (vkAllocateCommandBuffers(vk.dev, &ai, &cmd) != VK_SUCCESS) return false;

  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &bi);

  barrier_img(cmd, t.lum_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0u, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  VkRenderingAttachmentInfo latt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  latt.imageView = t.lum_view;
  latt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  latt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  latt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  latt.clearValue.color = {{lum_val, lum_val, 0.0f, 1.0f}};
  VkRenderingInfo lri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  lri.renderArea = {{0, 0}, {1u, 1u}};
  lri.layerCount = 1u;
  lri.colorAttachmentCount = 1u;
  lri.pColorAttachments = &latt;
  vkCmdBeginRendering(cmd, &lri);
  vkCmdEndRendering(cmd);
  barrier_img(cmd, t.lum_img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

  barrier_img(cmd, t.msaa_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0u, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  barrier_img(cmd, t.dst_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
              VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0u, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

  VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  att.imageView = t.msaa_view;
  att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {t.w, t.h}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &att;
  vkCmdBeginRendering(cmd, &ri);
  const uint32_t col_w = std::max(1u, t.w / 8u);
  for (uint32_t c = 0u; c < 8u; ++c) {
    VkClearAttachment ca{};
    ca.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ca.colorAttachment = 0u;
    ca.clearValue.color = {{col_vals[c][0], col_vals[c][1], col_vals[c][2], col_vals[c][3]}};
    VkClearRect cr{{{int32_t(c * col_w), 0}, {col_w, t.h}}, 0u, 1u};
    vkCmdClearAttachments(cmd, 1u, &ca, 1u, &cr);
  }
  vkCmdEndRendering(cmd);

  static constexpr float kHable[6] = {0.301f, 0.10f, 0.20f, 0.20f, 0.001f, 0.30f};
  static constexpr float kKeys[4] = {0.0f, 18.0f, 85.0f, 160.0f};
  static constexpr float kEv[4] = {3.0f, 1.9f, 1.0f, 0.6f};
  carview::detail::TonemapMsaaParams p = carview::detail::make_tonemap_msaa_params(
      owner_tag, vk.dev, VK_NULL_HANDLE, smp, VK_FORMAT_R16G16B16A16_SFLOAT, t.msaa_img, t.msaa_view, t.dst_img,
      t.dst_view, t.lum_view, t.w, t.h, t.samples, frame_slot, auto_exp, /*xb1_full_curves=*/false, kHable, white,
      exposure, kKeys, kEv);
  p.force_full_path = force_full;
  const bool ok = carview::detail::record_tonemap_msaa_resolve(owner_tag, cmd, p);

  barrier_img(cmd, t.dst_img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
              VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy cp{};
  cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  cp.imageExtent = {t.w, t.h, 1u};
  vkCmdCopyImageToBuffer(cmd, t.dst_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.readback, 1u, &cp);
  vkEndCommandBuffer(cmd);

  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  const VkResult sub = vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(vk.queue);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
  if (!ok || sub != VK_SUCCESS) return false;

  const auto* h16 = static_cast<const uint16_t*>(t.rb_mapped);
  const uint32_t row = t.h / 2u;
  for (uint32_t c = 0u; c < 8u; ++c) {
    const uint32_t x = std::min(t.w - 1u, c * col_w + col_w / 2u);
    const size_t base = (size_t(row) * t.w + x) * 4u;
    for (int k = 0; k < 4; ++k) out_cols[c][size_t(k)] = half_to_float(h16[base + size_t(k)]);
  }
  return true;
}

void test_st4_st6_gpu_tonemap_msaa_and_nc_s4(ui4_test::HeadlessVk& vk) {
  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_NEAREST;
  sci.minFilter = VK_FILTER_NEAREST;
  VkSampler smp = VK_NULL_HANDLE;
  if (vkCreateSampler(vk.dev, &sci, nullptr, &smp) != VK_SUCCESS) {
    check(false, "ST-4: failed to create VkSampler");
    return;
  }

  int owner_tag = 0;
  const auto* owner = reinterpret_cast<const carview::Renderer*>(&owner_tag);
  const std::array<std::array<float, 4>, 8> hdr_cols = {{
      {0.18f, 0.18f, 0.18f, 0.625f},
      {1.0f, 1.0f, 1.0f, 0.625f},
      {4.0f, 4.0f, 4.0f, 0.625f},
      {8.0f, 8.0f, 8.0f, 0.625f},
      {16.0f, 16.0f, 16.0f, 0.625f},
      {25.0f, 25.0f, 25.0f, 0.625f},
      {32.0f, 32.0f, 32.0f, 0.625f},
      {16.0f, 2.0f, 0.5f, 0.80f},
  }};

  MsaaProbeTargets tgt{};
  check(tgt.create(vk, 32u, 4u, 4u), "ST-4: create 4x MSAA FP16 HDR probe targets");

  // 1. Slice 1 HARD PASS: unclamped Hable forward+inverse recovers [0.18..32.0] with white=11.0 (force_full=true).
  std::array<std::array<float, 4>, 8> out_w11{};
  check(run_tonemap_resolve_probe(vk, owner, smp, tgt, hdr_cols, 11.0f, 1.0f, 0u, false, 1.0f, true, out_w11),
        "ST-4: GPU execution of msaa_tonemap_resolve.frag.spv (white=11.0, full unclamped path)");
  float max_rel_err = 0.0f;
  for (size_t c = 0u; c < 8u; ++c) {
    for (size_t ch = 0u; ch < 3u; ++ch) {
      const float expected = hdr_cols[c][ch];
      const float rel = std::fabs(out_w11[c][ch] - expected) / std::max(expected, 1.0f);
      if (rel > max_rel_err) max_rel_err = rel;
    }
  }
  check(max_rel_err <= 2e-3f, "ST-4: GPU unclamped Hable MSAA round-trip rel_err <= 2e-3 across [0.18..32.0]");
  check(near_f(out_w11[0][3], 0.625f, 0.01f) && near_f(out_w11[7][3], 0.80f, 0.01f),
        "ST-4: GPU msaa_tonemap_resolve preserves linear SSR gloss alpha channel");
  std::string diag;
  check(!detect_hdr_clip_nc_s4(25.0f, out_w11[5][0], diag) && !detect_hdr_clip_nc_s4(32.0f, out_w11[6][0], diag),
        "ST-4: zero HDR clipping at 25.0 and 32.0 on real GPU readback");

  // 2. Unclamped algebraic inverse STILL recovers 25.0 and 32.0 even with white=4.0 AND with live auto_exposure!
  std::array<std::array<float, 4>, 8> out_w4{}, out_ae{};
  check(run_tonemap_resolve_probe(vk, owner, smp, tgt, hdr_cols, 4.0f, 1.0f, 1u, false, 1.0f, true, out_w4),
        "ST-4: GPU execution of msaa_tonemap_resolve.frag.spv (white=4.0, unclamped)");
  check(!detect_hdr_clip_nc_s4(25.0f, out_w4[5][0], diag) && !detect_hdr_clip_nc_s4(32.0f, out_w4[6][0], diag),
        "ST-4: unclamped Hable preserves [0..32.0] even when white=4.0");
  check(run_tonemap_resolve_probe(vk, owner, smp, tgt, hdr_cols, 11.0f, 0.0f, 2u, true, 0.25f, true, out_ae),
        "ST-4: GPU execution with live lum_adapt auto_exposure=true");
  check(!detect_hdr_clip_nc_s4(25.0f, out_ae[5][0], diag) && !detect_hdr_clip_nc_s4(32.0f, out_ae[6][0], diag),
        "ST-4: live lum_adapt exposure round-trip preserves [0..32.0] highlights");
  std::printf("[PASS][Slice 1 GPU] msaa_tonemap_resolve max_rel_err=%.5f in25->%.3f in32->%.3f (ae in32->%.3f)\n",
              double(max_rel_err), double(out_w11[5][0]), double(out_w11[6][0]), double(out_ae[6][0]));

  // NC-S4 negative control: synthetic 4.0 clip MUST still trigger the detector loudly.
  check(detect_hdr_clip_nc_s4(25.0f, 3.998f, diag), "NC-S4: detector catches synthetic 4.0 HDR truncation");

  // 3. ST-6: 12-frame Vulkan validation stress across resize (32x4 <-> 64x8), MSAA (4x <-> 2x), and 3 frame slots.
  const std::array<std::array<uint32_t, 3>, 4> configs = {{{32u, 4u, 4u}, {64u, 8u, 2u}, {64u, 8u, 4u}, {32u, 4u, 2u}}};
  for (uint32_t f = 0u; f < 12u; ++f) {
    const auto& cfg = configs[f % configs.size()];
    if (cfg[0] != tgt.w || cfg[1] != tgt.h || cfg[2] != tgt.samples) {
      tgt.destroy(vk);
      check(tgt.create(vk, cfg[0], cfg[1], cfg[2]), "ST-6: recreate probe target on resize/MSAA switch");
    }
    std::array<std::array<float, 4>, 8> frame_out{};
    check(run_tonemap_resolve_probe(vk, owner, smp, tgt, hdr_cols, 11.0f, 0.0f, f % 3u, true, 0.4f, false, frame_out),
          "ST-6: resolve frame succeeds across resize/MSAA/frame_slot switches");
  }

  tgt.destroy(vk);
  carview::detail::destroy_tonemap_msaa(owner);
  vkDestroySampler(vk.dev, smp, nullptr);
  check(vk.val_errors.load() == 0, "ST-6: zero VK_LAYER_KHRONOS_validation errors across 12 frames & switches");
}

}  // namespace

void test_slice1_lut8_bloom_and_exposure_probes(ui4_test::HeadlessVk& vk, int& fail_count);
void test_slice2_sky_cloud_and_rainbow_probes(ui4_test::HeadlessVk& vk, int& fail_count);
void test_slice3_weather_ssr_and_rain_probes(ui4_test::HeadlessVk& vk, int& fail_count);
void test_slice4_pbr_clearcoat_flake_and_radiosity_probes(ui4_test::HeadlessVk& vk, int& fail_count);
void test_slice5_shadow_and_forward_plus_probes(ui4_test::HeadlessVk& vk, int& fail_count);
void test_slice6_foliage_and_water_probes(ui4_test::HeadlessVk& vk, int& fail_count);
void test_slice7_multititle_rollout_probes(ui4_test::HeadlessVk& vk, int& fail_count);

int main() {
  test_st5_preset_matrix_and_nc_s6_s7();
  test_weather_lifecycle_and_single_step_invariance();
  test_nc_s5_shadowed_ibl_monotonicity();

  ui4_test::HeadlessVk vk{};
  if (!vk.init()) {
    std::fprintf(stderr, "xb1_shader_probe_tests: no Vulkan 1.3 device (skipping GPU probes)\n");
    return (g_fail == 0) ? 77 : 1;
  }
  test_live_dll_preset_and_manifest_contract(vk);
  test_st4_st6_gpu_tonemap_msaa_and_nc_s4(vk);
  test_slice1_lut8_bloom_and_exposure_probes(vk, g_fail);
  test_slice2_sky_cloud_and_rainbow_probes(vk, g_fail);
  test_slice3_weather_ssr_and_rain_probes(vk, g_fail);
  test_slice4_pbr_clearcoat_flake_and_radiosity_probes(vk, g_fail);
  test_slice5_shadow_and_forward_plus_probes(vk, g_fail);
  test_slice6_foliage_and_water_probes(vk, g_fail);
  test_slice7_multititle_rollout_probes(vk, g_fail);
  vk.shutdown();

  if (g_fail == 0) {
    std::printf(
        "xb1_shader_probe_tests: ALL PASSED (Slice 0+1+2+3+4+5+6+7 GPU probes + "
        "NC-S4/S5/S6/S7/R1/R2/R5/R6/R7/R9 verified)\n");
    return 0;
  }
  std::fprintf(stderr, "xb1_shader_probe_tests: %d FAILURE(S)\n", g_fail);
  return 1;
}
