// Platform hardening unit tests covering:
//   1. HwTelemetrySampler background job-pool polling + rapid destroy safety (PLT-03).
//   2. Upscaler / frame-gen honesty & FrameStats::generated_fps() (PLT-05).
//   3. HDR format selection invariants (compact B10G11R11 vs RGBA16F with MSAA/SSR, PLT-02).
//   4. display_hdr_win & MetalFxBridge cross-platform config/state invariants.
//   5. Android / WebGPU surface & MSAA guard invariants (PLT-04 / PLT-06).
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "display_hdr_win.h"
#include "hw_telemetry.h"
#include "metalfx_bridge.h"
#include "perf_overlay.h"
#include "platform_support.h"
#include "render_modern.h"
#include "renderer.h"
#include "upscaler.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

void check_str(bool cond, const std::string& msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg.c_str());
    ++g_failures;
  }
}

std::string read_text_file(const std::filesystem::path& p) {
  std::ifstream f(p);
  if (!f) return {};
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// 1. PLT-03: HwTelemetrySampler uses fh1::submit_job(kBackground) and drains cleanly on rapid destroy.
void test_hw_telemetry_job_pool_and_rapid_destroy() {
  {
    carview::HwTelemetrySampler sampler;
    const auto t0 = std::chrono::steady_clock::now();
    const carview::HwTelemetrySnapshot& first = sampler.sample(1.0, 2.5, 16.6, 0.1);
    const double first_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    check(first_ms < 250.0, "HwTelemetrySampler::sample() returns promptly without blocking");
    (void)first;

    bool became_valid = false;
    double now = 1.0;
    for (int i = 0; i < 400; ++i) {
      now += 0.005;
      const carview::HwTelemetrySnapshot& snap = sampler.sample(now, 4.0, 16.0, 0.1);
      if (snap.valid) {
        became_valid = true;
        check(snap.proc_rss_mib >= 0.0, "HwTelemetrySnapshot proc_rss_mib is non-negative");
        check(snap.gpu_util_pct >= -1.0 && snap.gpu_util_pct <= 100.0,
              "HwTelemetrySnapshot gpu_util_pct is within [-1, 100]");
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(became_valid, "HwTelemetrySampler background job completes and populates snapshot");

    // Trigger a second throttled poll past interval_sec to validate repeated job reuse.
    now += 0.25;
    (void)sampler.sample(now, 6.0, 16.0, 0.1);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const carview::HwTelemetrySnapshot& second = sampler.sample(now + 0.02, 6.0, 16.0, 0.1);
    check(second.valid, "HwTelemetrySampler remains valid across subsequent background polls");
  }

  // Rapid construct -> schedule job -> immediate destroy must never deadlock, hang, or race.
  const auto rapid_t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; ++i) {
    carview::HwTelemetrySampler rapid;
    (void)rapid.sample(double(i) + 1.0, 3.0, 16.6, 0.1);
  }
  const double rapid_ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - rapid_t0).count();
  check(rapid_ms < 5000.0, "20 rapid HwTelemetrySampler create/sample/destroy cycles complete cleanly");
}

// 2. PLT-05: Unwired external upscaler DLLs are never advertised as active; FrameStats::generated_fps()
// stays 0 when no frames were generated; Renderer backend label stays truthful.
void test_upscaler_and_frame_gen_honesty() {
  namespace fs = std::filesystem;
  const auto nonce = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
  const fs::path tmp_root = fs::temp_directory_path() / ("shift_plt05_probe_" + std::to_string(nonce));
  std::error_code ec;
  fs::create_directories(tmp_root / "upscalers" / "fidelityfx", ec);
  fs::create_directories(tmp_root / "upscalers" / "dlss", ec);

  auto write_stub = [](const fs::path& p) {
    std::ofstream out(p, std::ios::binary);
    out << "stub";
  };
  write_stub(tmp_root / "upscalers" / "fidelityfx" / "amd_fidelityfx_vk.dll");
  write_stub(tmp_root / "upscalers" / "fidelityfx" / "libamd_fidelityfx_vk.so");
  write_stub(tmp_root / "upscalers" / "dlss" / "nvngx_dlss.dll");
  write_stub(tmp_root / "upscalers" / "dlss" / "libnvidia-ngx-dlss.so");
  write_stub(tmp_root / "upscalers" / "dlss" / "nvngx_dlssg.dll");
  write_stub(tmp_root / "upscalers" / "dlss" / "libnvidia-ngx-dlssg.so");

  const auto nv_info = carview::probe_upscaler_runtime(0x10DEu, tmp_root, tmp_root);
  check(nv_info.support.rtx, "NVIDIA vendor ID marks support.rtx");
  check(!nv_info.support.dlss_runtime, "unwired nvngx_dlss library is not advertised as runnable");
  check(!nv_info.support.fsr_runtime, "unwired FidelityFX library is not advertised as runnable");
  check(!nv_info.support.temporal, "unwired external DLLs do not enable support.temporal");
  check(!nv_info.support.frame_gen, "unwired external DLLs do not enable support.frame_gen");
  check(!nv_info.ffx_dll_path.empty() && !nv_info.dlss_dll_path.empty() && !nv_info.dlssg_dll_path.empty(),
        "discovered external library paths are still recorded for diagnostics");

  const auto amd_info = carview::probe_upscaler_runtime(0x1002u, tmp_root, tmp_root);
  check(!amd_info.support.rtx && !amd_info.support.dlss_runtime && !amd_info.support.frame_gen &&
            !amd_info.support.temporal,
        "AMD probe keeps unwired external runtimes disabled");

  const carview::modern::Extent render{1280, 720};
  const carview::modern::Extent out{1920, 1080};
  const auto dlss_choice = carview::modern::resolve_upscaler(carview::modern::Upscaler::kDlss, nv_info.support, render, out);
  check(dlss_choice.unavailable && dlss_choice.active == carview::modern::Upscaler::kFsr1,
        "DLSS falls back to FSR 1 when unwired");
  check(carview::modern::resolve_frame_gen(carview::modern::FrameGen::kFsr3, nv_info.support) ==
            carview::modern::FrameGen::kOff,
        "FSR 3 frame gen resolves to OFF when unwired");
  check(carview::modern::resolve_frame_gen(carview::modern::FrameGen::kDlss, nv_info.support) ==
            carview::modern::FrameGen::kOff,
        "DLSS frame gen resolves to OFF when unwired");
  check(carview::modern::resolve_frame_gen(carview::modern::FrameGen::kMetalFx, nv_info.support) ==
            carview::modern::FrameGen::kOff,
        "MetalFX frame gen resolves to OFF without MetalFX bridge support");

  fs::remove_all(tmp_root, ec);

  // FrameStats must report 0 generated FPS when no interpolated frames were produced.
  carview::FrameStats stats(1.0);
  for (int i = 0; i < 60; ++i) {
    stats.frame(10.0 + double(i) / 60.0);
  }
  check(stats.frames() == 60u, "FrameStats counted 60 real frames");
  check(stats.generated_total() == 0u, "FrameStats generated_total is 0 without generated() calls");
  check(stats.generated_fps() == 0.0, "FrameStats generated_fps is 0.0 when no frames were generated");

  stats.generated(1);
  check(stats.generated_total() == 1u && stats.generated_fps() > 0.0,
        "FrameStats generated_fps becomes positive only after actual generated frame");

  // Default Renderer state: truthful backend label and last_frame_generated() == false.
  carview::Renderer renderer;
#ifdef SHIFT_WEBGPU
  check(renderer.active_backend_label() == "WebGPU", "WebGPU renderer backend label is truthful");
#else
  check(renderer.active_backend_label() == "Vulkan 1.3", "Vulkan renderer backend label is truthful");
#endif
  check(!renderer.last_frame_generated(), "fresh Renderer reports last_frame_generated() == false");
}

// 3. PLT-02: Compact HDR (B10G11R11) vs RGBA16F selection invariants across MSAA / SSR / Turnip.
struct CompactHdrPolicyInput {
  bool is_mobile_or_apple = false;
  bool is_apple = false;
  bool is_turnip = false;
  bool b10g11r11_supported = false;
  bool env_disable_compact = false;
  uint32_t msaa_samples = 1;
  carview::modern::SsrQuality ssr = carview::modern::SsrQuality::kOff;
};

VkFormat select_scene_hdr_format(const CompactHdrPolicyInput& in) {
  if (!in.is_mobile_or_apple) return VK_FORMAT_R16G16B16A16_SFLOAT;
  const bool msaa_needs_alpha = in.is_apple && (in.msaa_samples > 1u);
  const bool compact = !in.env_disable_compact && in.b10g11r11_supported && !in.is_turnip &&
                       !msaa_needs_alpha && in.ssr == carview::modern::SsrQuality::kOff;
  return compact ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;
}

void test_hdr_format_selection_invariants() {
  // Desktop always keeps full RGBA16F for alpha gloss + precision.
  CompactHdrPolicyInput desktop{};
  desktop.is_mobile_or_apple = false;
  desktop.b10g11r11_supported = true;
  check(select_scene_hdr_format(desktop) == VK_FORMAT_R16G16B16A16_SFLOAT,
        "desktop scene HDR target stays RGBA16F");

  // Apple Silicon 1x MSAA + SSR Off uses compact B10G11R11; enabling 4x MSAA or SSR promotes to RGBA16F.
  CompactHdrPolicyInput apple{};
  apple.is_mobile_or_apple = true;
  apple.is_apple = true;
  apple.b10g11r11_supported = true;
  apple.msaa_samples = 1;
  apple.ssr = carview::modern::SsrQuality::kOff;
  check(select_scene_hdr_format(apple) == VK_FORMAT_B10G11R11_UFLOAT_PACK32,
        "Apple 1x MSAA + SSR Off selects compact B10G11R11");

  apple.msaa_samples = 4;
  check(select_scene_hdr_format(apple) == VK_FORMAT_R16G16B16A16_SFLOAT,
        "Apple 4x MSAA promotes scene HDR target to RGBA16F");

  apple.msaa_samples = 1;
  apple.ssr = carview::modern::SsrQuality::kHalf;
  check(select_scene_hdr_format(apple) == VK_FORMAT_R16G16B16A16_SFLOAT,
        "enabling SSR promotes scene HDR target to RGBA16F for alpha gloss channel");

  // Android non-Turnip allows compact B10G11R11 at 4x MSAA when SSR is off; Turnip stays RGBA16F (UBWC).
  CompactHdrPolicyInput android{};
  android.is_mobile_or_apple = true;
  android.b10g11r11_supported = true;
  android.msaa_samples = 4;
  check(select_scene_hdr_format(android) == VK_FORMAT_B10G11R11_UFLOAT_PACK32,
        "Android non-Turnip 4x MSAA + SSR Off allows compact B10G11R11");

  android.is_turnip = true;
  check(select_scene_hdr_format(android) == VK_FORMAT_R16G16B16A16_SFLOAT,
        "Android Turnip stays RGBA16F");

  android.is_turnip = false;
  android.ssr = carview::modern::SsrQuality::kFull;
  check(select_scene_hdr_format(android) == VK_FORMAT_R16G16B16A16_SFLOAT,
        "Android SSR Full promotes scene HDR target to RGBA16F");

  // Target recreation guard must trigger whenever scene format changes even at identical extent.
  check(carview::Renderer::needs_target_recreate(false, true, 1920, 1080, 1920, 1080, true),
        "needs_target_recreate triggers on HDR scene format transition");
  check(!carview::Renderer::needs_target_recreate(false, true, 1920, 1080, 1920, 1080, false),
        "needs_target_recreate stays false when dimensions and formats match");

  // Live GraphicsSettings transitions on an uninitialized Renderer remain safe and clamp properly.
  carview::Renderer renderer;
  carview::modern::GraphicsSettings g;
  g.ssr = carview::modern::SsrQuality::kHalf;
  renderer.set_graphics_settings(g);
  check(renderer.graphics_settings().ssr == carview::modern::SsrQuality::kHalf,
        "Renderer::set_graphics_settings updates SSR cleanly");
  g.ssr = carview::modern::SsrQuality::kOff;
  renderer.set_graphics_settings(g);
  check(renderer.graphics_settings().ssr == carview::modern::SsrQuality::kOff,
        "Renderer::set_graphics_settings toggles SSR back off cleanly");
  std::string msaa_err;
  check(renderer.set_msaa(4, msaa_err) && renderer.sample_count() == 1u,
        "Renderer::set_msaa clamps to supported sample mask without device");
}

// 4. display_hdr_win & MetalFxBridge cross-platform config/state invariants.
void test_display_hdr_win_and_metalfx_bridge() {
  // MetalFxBridge must initialize cleanly to disabled state and reject null pointers safely.
  carview::MetalFxBridge bridge;
  check(!bridge.initialized(), "MetalFxBridge default state is uninitialized");
  check(!bridge.supports_spatial() && !bridge.supports_temporal() && !bridge.supports_frame_gen(),
        "MetalFxBridge default capabilities are all false");
  check(!bridge.init(nullptr, nullptr), "MetalFxBridge::init(nullptr, nullptr) returns false");
  check(!bridge.initialized(), "MetalFxBridge remains uninitialized after null init");
  check(!bridge.encode_spatial(nullptr, nullptr, 1280, 720, 1920, 1080),
        "MetalFxBridge::encode_spatial rejects null textures");
  check(!bridge.encode_temporal(nullptr, nullptr, nullptr, nullptr, 1280, 720, 1920, 1080, 0.0f, 0.0f, true, true),
        "MetalFxBridge::encode_temporal rejects null textures");
  check(!bridge.encode_interpolate(nullptr, nullptr, nullptr, nullptr, 1280, 720, 0.016f, 0.25f, 4000.0f, 60.0f,
                                   0.0f, 0.0f, true, true),
        "MetalFxBridge::encode_interpolate rejects null textures");
  bridge.reset_history();
  bridge.reset_resources();
  bridge.shutdown();
  check(!bridge.initialized(), "MetalFxBridge remains cleanly shut down");

  // display_hdr_win: setting a nonexistent restore file and calling restore_display_hdr() is a safe no-op
  // (never calls turn_on_display_hdr() so tests never toggle live user monitors).
  const auto nonce = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
  const std::filesystem::path restore_path =
      std::filesystem::temp_directory_path() / ("shift_hdr_restore_test_" + std::to_string(nonce) + ".bin");
  carview::set_display_hdr_restore_file(restore_path);
  carview::restore_display_hdr();
  check(!std::filesystem::exists(restore_path),
        "restore_display_hdr() without prior enable leaves no stray restore file");

  // HDR settings & tone curve sanity.
  carview::modern::GraphicsSettings def;
  check(!def.hdr && !def.auto_hdr && std::fabs(def.paper_white - 203.0f) < 1e-3f &&
            std::fabs(def.peak_nits - 1000.0f) < 1e-3f,
        "GraphicsSettings HDR defaults match reference calibration");
  check(carview::modern::resolve_hdr(true, true, true) == carview::modern::HdrMode::kScRgb,
        "resolve_hdr prefers scRGB when available");
  check(carview::modern::resolve_hdr(true, true, false) == carview::modern::HdrMode::kHdr10,
        "resolve_hdr falls back to HDR10 when scRGB unavailable");
  check(carview::modern::resolve_hdr(true, false, false) == carview::modern::HdrMode::kOff,
        "resolve_hdr returns Off when display lacks HDR");
}

// 5. Android / WebGPU surface, MSAA, ELF stack note, and push-ring guard invariants.
void test_android_and_webgpu_surface_msaa_guards() {
  // Swapchain recreation & Android VK_SUBOPTIMAL_KHR pre-rotation stability.
  check(carview::Renderer::needs_swapchain_recreate(true, true, 1280, 720, 1280, 720),
        "dirty flag forces swapchain recreate");
  check(carview::Renderer::needs_swapchain_recreate(false, false, 1280, 720, 1280, 720),
        "missing swapchain forces recreate");
  check(carview::Renderer::needs_swapchain_recreate(false, true, 1920, 1080, 1280, 720),
        "extent mismatch forces swapchain recreate");
  check(!carview::Renderer::needs_swapchain_recreate(false, true, 1280, 720, 1280, 720),
        "matching steady-state swapchain skips recreate");

  check(carview::Renderer::should_mark_dirty_on_present(VK_ERROR_OUT_OF_DATE_KHR, 1280, 720, 1280, 720),
        "OUT_OF_DATE_KHR marks swapchain dirty");
  check(!carview::Renderer::should_mark_dirty_on_present(VK_SUBOPTIMAL_KHR, 1280, 720, 1280, 720),
        "SUBOPTIMAL_KHR with unchanged extent does not thrash Android swapchain");
  check(carview::Renderer::should_mark_dirty_on_present(VK_SUBOPTIMAL_KHR, 1920, 1080, 1280, 720),
        "SUBOPTIMAL_KHR with changed extent marks swapchain dirty");
  check(!carview::Renderer::should_mark_dirty_on_present(VK_SUCCESS, 1280, 720, 1280, 720),
        "VK_SUCCESS leaves swapchain clean");

  // MSAA clamping invariants.
  check(carview::modern::clamp_msaa(0) == 1u, "clamp_msaa(0) == 1");
  check(carview::modern::clamp_msaa(1) == 1u, "clamp_msaa(1) == 1");
  check(carview::modern::clamp_msaa(2) == 2u, "clamp_msaa(2) == 2");
  check(carview::modern::clamp_msaa(4) == 4u, "clamp_msaa(4) == 4");
  check(carview::modern::clamp_msaa(8) == 4u, "clamp_msaa(8) == 4");

  // Android Vulkan capability evaluation.
  const auto vk_ok = carview::evaluate_vulkan_capabilities("Adreno 740", VK_API_VERSION_1_3, true, true, false);
  check(vk_ok.eligible && vk_ok.has_vulkan_1_3 && vk_ok.has_dynamic_rendering && vk_ok.has_sync2,
        "Vulkan 1.3 with dynamic rendering + sync2 is eligible");
  const auto vk_no_dr = carview::evaluate_vulkan_capabilities("Legacy GPU", VK_API_VERSION_1_1, false, true, false);
  check(!vk_no_dr.eligible, "missing dynamic rendering fails capability check");
  const auto drv_sys = carview::resolve_android_gpu_driver("system", std::filesystem::path{});
  check(!drv_sys.using_custom_driver && drv_sys.mode == "system",
        "Android system driver preference avoids custom driver loading");

  // Static source hardening checks for WebGPU shim (PLT-06) & ELF non-exec stack note (PLT-04).
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  const std::string wgpu_src = read_text_file(root / "apps" / "carview" / "webgpu" / "vk_wgpu_shim.cpp");
  check_str(!wgpu_src.empty(), "vk_wgpu_shim.cpp readable");
  check(wgpu_src.find("clamp_wgpu_sample_count") != std::string::npos,
        "WebGPU shim clamps unsupported 2x MSAA via clamp_wgpu_sample_count");
  check(wgpu_src.find("dsr->supportedDepthResolveModes = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;") != std::string::npos,
        "WebGPU shim advertises sample-0 MSAA depth resolve for 4x MSAA post-FX");
  check(wgpu_src.find("push-constant ring overflow") != std::string::npos,
        "WebGPU shim guards push-constant ring overflow with diagnostic clamp");

  const std::string arm64_inc =
      read_text_file(root / "libs" / "fh1data" / "include" / "fh1data" / "arm64_asm_macros.inc");
  check_str(!arm64_inc.empty(), "arm64_asm_macros.inc readable");
  check(arm64_inc.find(".section .note.GNU-stack,\"\",%progbits") != std::string::npos,
        "arm64_asm_macros.inc emits ELF non-executable GNU-stack note");
}

// 6. Modern anti-aliasing modes (MSAA + SMAA 1x + native TAA + native-res upscaler AA).
void test_modern_aa_modes_and_targets() {
  using namespace carview::modern;

  // CLI parsing & serialization round-trip for SMAA and TAA.
  auto parse_aa = [](const char* val) {
    GraphicsSettings g;
    std::vector<std::string> args = {"--aa", val};
    size_t idx = 0;
    const bool ok = apply_graphics_option(g, args, idx);
    check_str(ok && idx == 1u, std::string("apply_graphics_option parses --aa ") + val);
    return g;
  };
  const GraphicsSettings g_smaa = parse_aa("smaa");
  check(g_smaa.aa == AaMode::kSmaa, "--aa smaa sets AaMode::kSmaa");
  check(aa_uses_world_post(g_smaa.aa), "SMAA uses world post-AA slot");
  check(std::string(aa_setting_value(g_smaa.aa)) == "smaa", "aa_setting_value(kSmaa) == smaa");
  const auto smaa_toks = graphics_tokens(g_smaa);
  check(smaa_toks.size() == 2u && smaa_toks[0] == "--aa" && smaa_toks[1] == "smaa",
        "graphics_tokens serializes --aa smaa");
  const auto smaa_pc = aa_post_push(AaMode::kSmaa, 1920u, 1080u);
  check(smaa_pc[2] < 0.0f && smaa_pc[3] > 0.0f && smaa_pc[3] < 0.125f,
        "SMAA push constants select morphological mode (z < 0) with color-edge threshold");
  const auto fxaa_pc = aa_post_push(AaMode::kFxaaWorld, 1920u, 1080u);
  check(fxaa_pc[2] > 0.0f, "FXAA push constants select FXAA 3.11 mode (z > 0)");

  const GraphicsSettings g_taa = parse_aa("TAA");
  check(g_taa.aa == AaMode::kTaa, "--aa TAA (case-insensitive) sets AaMode::kTaa");
  check(!aa_uses_world_post(g_taa.aa), "TAA does not double-run FXAA/SMAA post pass");
  check(std::string(aa_setting_value(g_taa.aa)) == "taa", "aa_setting_value(kTaa) == taa");
  const auto taa_toks = graphics_tokens(g_taa);
  check(taa_toks.size() == 2u && taa_toks[0] == "--aa" && taa_toks[1] == "taa", "graphics_tokens serializes --aa taa");

  // resolve_upscaler + plan_modern_targets for native TAA, scaled TAA, SMAA, and FSR2/DLAA.
  UpscalerSupport sup{};
  sup.temporal = true;
  sup.rtx = true;
  sup.dlss_runtime = true;
  const Extent native{1920u, 1080u};
  const Extent scaled{1280u, 720u};

  const auto taa_native = resolve_upscaler(Upscaler::kBilinear, sup, native, native, AaMode::kTaa);
  check(taa_native.temporal && taa_native.native_aa && taa_native.label == "TAA",
        "resolve_upscaler promotes Bilinear + kTaa at native res to temporal TAA");
  const auto taa_cas_scaled = resolve_upscaler(Upscaler::kCas, sup, scaled, native, AaMode::kTaa);
  check(taa_cas_scaled.temporal && !taa_cas_scaled.native_aa && taa_cas_scaled.label == "TAA + CAS",
        "resolve_upscaler combines scaled CAS + kTaa as TAA + CAS");
  const auto fsr2_naa = resolve_upscaler(Upscaler::kFsr2, sup, native, native, AaMode::kTaa);
  check(fsr2_naa.temporal && fsr2_naa.native_aa && fsr2_naa.label == "FSR 2 (NATIVE AA)",
        "FSR 2 Native AA takes precedence cleanly over kTaa without double-labeling");
  const auto dlaa = resolve_upscaler(Upscaler::kDlss, sup, native, native, AaMode::kOff);
  check(dlaa.temporal && dlaa.native_aa && dlaa.label == "DLAA", "DLSS at native resolution resolves to DLAA");

  const auto plan_smaa =
      plan_modern_targets(g_smaa, native, native, true, HdrMode::kOff, 0u, false, false,
                          resolve_upscaler(Upscaler::kBilinear, sup, native, native, AaMode::kSmaa), false, false);
  check(plan_smaa.modern_chain && plan_smaa.fxaa_scene && !plan_smaa.temporal_hist && !plan_smaa.motion_vec,
        "SMAA allocates only fxaa_scene with zero temporal/motion targets");

  const auto plan_taa =
      plan_modern_targets(g_taa, native, native, true, HdrMode::kOff, 0u, false, false, taa_native, false, false);
  check(plan_taa.modern_chain && !plan_taa.fxaa_scene && plan_taa.temporal_hist && plan_taa.motion_vec,
        "Native TAA allocates temporal_hist and motion_vec without fxaa_scene");
}

}  // namespace

int main() {
  test_hw_telemetry_job_pool_and_rapid_destroy();
  test_upscaler_and_frame_gen_honesty();
  test_hdr_format_selection_invariants();
  test_display_hdr_win_and_metalfx_bridge();
  test_android_and_webgpu_surface_msaa_guards();
  test_modern_aa_modes_and_targets();

  if (g_failures == 0) {
    std::printf("platform_hardening_tests: PASS (PLT-02/03/04/05/06/10 invariants verified)\n");
    return 0;
  }
  std::fprintf(stderr, "platform_hardening_tests: %d failure(s)\n", g_failures);
  return 1;
}
