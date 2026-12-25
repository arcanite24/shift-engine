#include "render_modern.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "shift/core/string_utils.h"

namespace carview::modern {

namespace {
const char* aa_name(AaMode m) {
  return m == AaMode::kFxaaWorld ? "fxaa"
         : m == AaMode::kFxaaAll ? "fxaa-hud"
         : m == AaMode::kSmaa    ? "smaa"
         : m == AaMode::kTaa     ? "taa"
                                 : "off";
}
const char* ssao_name(SsaoQuality q) {
  return q == SsaoQuality::kLow      ? "low"
         : q == SsaoQuality::kMedium ? "medium"
         : q == SsaoQuality::kHigh   ? "high"
         : q == SsaoQuality::kUltra  ? "ultra"
                                     : "off";
}
const char* vsync_name(VSync v) {
  return v == VSync::kMailbox ? "mailbox" : v == VSync::kImmediate ? "immediate" : "fifo";
}
const char* output_name(Upscaler u) {
  return u == Upscaler::kCas               ? "cas"
         : u == Upscaler::kFsr1            ? "fsr1"
         : u == Upscaler::kFsr2            ? "fsr2"
         : u == Upscaler::kFsr3            ? "fsr3"
         : u == Upscaler::kDlss            ? "dlss"
         : u == Upscaler::kMetalFxSpatial  ? "metalfx-spatial"
         : u == Upscaler::kMetalFxTemporal ? "metalfx-temporal"
                                           : "bilinear";
}
std::string num(float v) {
  char b[32];
  std::snprintf(b, sizeof b, "%g", double(v));
  return b;
}
}  // namespace

const char* aa_setting_value(AaMode m) {
  return m == AaMode::kOff ? "" : aa_name(m);
}

std::array<float, 4> aa_post_push(AaMode m, uint32_t w, uint32_t h) {
  const bool smaa = (m == AaMode::kSmaa);
  return {1.0f / float(w > 0u ? w : 1u), 1.0f / float(h > 0u ? h : 1u), smaa ? -1.0f : 0.75f, smaa ? 0.08f : 0.125f};
}

const char* lod_quality_name(LodQuality q) {
  return q == LodQuality::kLow      ? "low"
         : q == LodQuality::kMedium ? "medium"
         : q == LodQuality::kUltra  ? "ultra"
                                    : "high";
}

LodQuality parse_lod_quality(std::string_view name, LodQuality fallback) {
  const std::string s = shift::core::lower_ascii(name);
  if (s == "low") return LodQuality::kLow;
  if (s == "medium" || s == "med") return LodQuality::kMedium;
  if (s == "high") return LodQuality::kHigh;
  if (s == "ultra") return LodQuality::kUltra;
  return fallback;
}

uint32_t clamp_msaa(uint32_t msaa) {
  if (msaa <= 1u) return 1u;
  if (msaa <= 2u) return 2u;
  return 4u;
}

float clamp_anisotropy(float aniso) {
  if (aniso <= 1.5f) return 1.0f;
  if (aniso <= 3.0f) return 2.0f;
  if (aniso <= 6.0f) return 4.0f;
  if (aniso <= 12.0f) return 8.0f;
  return 16.0f;
}

const std::vector<std::string>& graphics_option_names() {
  static const std::vector<std::string> names = {"--render-scale",
                                                 "--scene-540p",
                                                 "--no-scene-540p",
                                                 "--retina",
                                                 "--msaa",
                                                 "--aa",
                                                 "--ssao",
                                                 "--contact-shadows",
                                                 "--tonemapper",
                                                 "--hex-tiling",
                                                 "--no-hex-tiling",
                                                 "--velocity-blur",
                                                 "--shadow-pcss",
                                                 "--ssr",
                                                 "--volumetric-fog",
                                                 "--car-detail",
                                                 "--no-car-detail",
                                                 "--lut",
                                                 "--lut-strength",
                                                 "--vrs",
                                                 "--no-vrs",
                                                 "--drs",
                                                 "--no-drs",
                                                 "--texture-cap",
                                                 "--anisotropy",
                                                 "--mip-bias",
                                                 "--model-lod",
                                                 "--draw-distance",
                                                 "--max-lod",
                                                 "--no-max-lod",
                                                 "--vsync",
                                                 "--fps-cap",
                                                 "--output",
                                                 "--sharpening",
                                                 "--frame-gen",
                                                 "--hdr",
                                                 "--no-hdr",
                                                 "--auto-hdr",
                                                 "--no-auto-hdr",
                                                 "--hdr-paper-white",
                                                 "--hdr-highlights",
                                                 "--hdr-peak",
                                                 "--hdr-compare",
                                                 "--no-hdr-compare",
                                                 "--hud-scale",
                                                 "--safe-zone",
                                                 "--hud-16-9",
                                                 "--no-hud-16-9",
                                                 "--rt",
                                                 "--rt-bounces",
                                                 "--rt-spp",
                                                 "--rt-denoise",
                                                 "--no-rt-denoise"};
  return names;
}

std::vector<std::string> graphics_tokens(const GraphicsSettings& s) {
  const GraphicsSettings d;
  std::vector<std::string> t;
  auto add = [&](const char* k, const std::string& v) {
    t.push_back(k);
    t.push_back(v);
  };
  if (s.scale != d.scale) add("--render-scale", std::to_string(s.scale));
  if (s.base_540p) t.push_back("--scene-540p");
  if (s.retina_mode != d.retina_mode) add("--retina", retina_mode_name(s.retina_mode));
  if (s.aa != d.aa) add("--aa", aa_name(s.aa));
  if (s.ssao != d.ssao) add("--ssao", ssao_name(s.ssao));
  if (s.contact_shadows != d.contact_shadows) add("--contact-shadows", contact_shadows_name(s.contact_shadows));
  if (s.tonemapper != d.tonemapper) add("--tonemapper", tonemapper_name(s.tonemapper));
  if (s.hex_tiling) t.push_back("--hex-tiling");
  if (s.velocity_blur != d.velocity_blur) add("--velocity-blur", velocity_blur_name(s.velocity_blur));
  if (s.shadow_pcss != d.shadow_pcss) add("--shadow-pcss", shadow_pcss_name(s.shadow_pcss));
  if (s.shadow_distance != d.shadow_distance) add("--shadow-distance", shadow_distance_name(s.shadow_distance));
  if (s.ssr != d.ssr) add("--ssr", ssr_name(s.ssr));
  if (s.volumetric_fog != d.volumetric_fog) add("--volumetric-fog", volumetric_fog_name(s.volumetric_fog));
  if (s.car_detail != d.car_detail) t.push_back(s.car_detail ? "--car-detail" : "--no-car-detail");
  if (!s.lut.empty()) add("--lut", s.lut);
  if (s.lut_strength != d.lut_strength) add("--lut-strength", num(s.lut_strength));
  if (s.vrs) t.push_back("--vrs");
  if (s.dynamic_resolution != d.dynamic_resolution) t.push_back(s.dynamic_resolution ? "--drs" : "--no-drs");
  if (s.msaa != d.msaa) add("--msaa", std::to_string(clamp_msaa(s.msaa)));
  if (s.texture_cap != d.texture_cap) add("--texture-cap", std::to_string(int(s.texture_cap)));
  if (std::fabs(s.anisotropy - d.anisotropy) > 0.1f) add("--anisotropy", num(clamp_anisotropy(s.anisotropy)));
  if (std::fabs(s.mip_bias - d.mip_bias) > 1e-3f) add("--mip-bias", num(s.mip_bias));
  if (s.model_lod != d.model_lod) add("--model-lod", lod_quality_name(s.model_lod));
  if (s.draw_distance != d.draw_distance) add("--draw-distance", lod_quality_name(s.draw_distance));
  if (s.max_lod != d.max_lod) t.push_back(s.max_lod ? "--max-lod" : "--no-max-lod");
  if (s.vsync != d.vsync) add("--vsync", vsync_name(s.vsync));
  if (s.fps_cap != d.fps_cap) add("--fps-cap", s.fps_cap == 0 ? std::string("display") : std::to_string(s.fps_cap));
  if (s.upscaler != d.upscaler) add("--output", output_name(s.upscaler));
  if (s.sharpening != d.sharpening) add("--sharpening", num(s.sharpening));
  if (s.frame_gen != d.frame_gen) {
    add("--frame-gen", s.frame_gen == FrameGen::kFsr3      ? "fsr3"
                       : s.frame_gen == FrameGen::kDlss    ? "dlss"
                       : s.frame_gen == FrameGen::kMetalFx ? "metalfx"
                                                           : "off");
  }
  if (s.hdr) t.push_back("--hdr");
  if (s.auto_hdr) t.push_back("--auto-hdr");
  if (s.paper_white != d.paper_white) add("--hdr-paper-white", num(s.paper_white));
  if (s.hdr_highlights != d.hdr_highlights) add("--hdr-highlights", num(s.hdr_highlights));
  if (s.peak_nits != d.peak_nits) add("--hdr-peak", num(s.peak_nits));
  if (s.hdr_compare) t.push_back("--hdr-compare");
  if (s.hud_scale != d.hud_scale) add("--hud-scale", num(s.hud_scale));
  if (s.safe_zone != d.safe_zone) add("--safe-zone", num(s.safe_zone));
  if (!s.hud_lock_16_9) t.push_back("--no-hud-16-9");
  if (s.rt_mode != d.rt_mode) add("--rt", rt::rt_mode_name(s.rt_mode));
  if (s.rt_bounces != d.rt_bounces) add("--rt-bounces", std::to_string(rt::clamp_rt_bounces(s.rt_bounces)));
  if (s.rt_spp != d.rt_spp) add("--rt-spp", std::to_string(rt::clamp_rt_spp(s.rt_spp)));
  if (!s.rt_denoise) t.push_back("--no-rt-denoise");
  return t;
}

bool parse_floats(const char* p, float* out, int count) {
  char* end = nullptr;
  for (int i = 0; i < count; ++i) {
    out[i] = std::strtof(p, &end);
    if (end == p) return false;
    p = end;
  }
  while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
  return *p == 0;
}

bool apply_graphics_quality_option(GraphicsSettings& s, const std::vector<std::string>& args, size_t& i) {
  const std::string& a = args[i];
  auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string(); };
  auto number = [&](float fallback) {
    const std::string v = value();
    return v.empty() ? fallback : float(std::atof(v.c_str()));
  };
  if (a == "--render-scale")
    s.scale = clamp_scale(int(number(1)));
  else if (a == "--scene-540p")
    s.base_540p = true;
  else if (a == "--no-scene-540p")
    s.base_540p = false;
  else if (a == "--retina")
    s.retina_mode = parse_retina_mode(value());
  else if (a == "--aa") {
    const std::string v = shift::core::lower_ascii(value());
    s.aa = v == "fxaa"       ? AaMode::kFxaaWorld
           : v == "fxaa-hud" ? AaMode::kFxaaAll
           : v == "smaa"     ? AaMode::kSmaa
           : v == "taa"      ? AaMode::kTaa
                             : AaMode::kOff;
  } else if (a == "--ssao") {
    const std::string v = value();
    s.ssao = v == "low"      ? SsaoQuality::kLow
             : v == "medium" ? SsaoQuality::kMedium
             : v == "high"   ? SsaoQuality::kHigh
             : v == "ultra"  ? SsaoQuality::kUltra
                             : SsaoQuality::kOff;
  } else if (a == "--contact-shadows")
    s.contact_shadows = parse_contact_shadows(value());
  else if (a == "--tonemapper")
    s.tonemapper = parse_tonemapper(value());
  else if (a == "--hex-tiling")
    s.hex_tiling = true;
  else if (a == "--no-hex-tiling")
    s.hex_tiling = false;
  else if (a == "--velocity-blur")
    s.velocity_blur = parse_velocity_blur(value());
  else if (a == "--shadow-pcss")
    s.shadow_pcss = parse_shadow_pcss(value());
  else if (a == "--shadow-distance")
    s.shadow_distance = parse_shadow_distance(value(), ShadowDistance::kDefault);
  else if (a == "--ssr")
    s.ssr = parse_ssr(value());
  else if (a == "--volumetric-fog")
    s.volumetric_fog = parse_volumetric_fog(value());
  else if (a == "--car-detail")
    s.car_detail = true;
  else if (a == "--no-car-detail")
    s.car_detail = false;
  else if (a == "--lut")
    s.lut = value();
  else if (a == "--lut-strength")
    s.lut_strength = std::clamp(number(100), 0.0f, 100.0f);
  else if (a == "--vrs")
    s.vrs = true;
  else if (a == "--no-vrs")
    s.vrs = false;
  else if (a == "--drs")
    s.dynamic_resolution = true;
  else if (a == "--no-drs")
    s.dynamic_resolution = false;
  else if (a == "--msaa") {
    const std::string v = value();
    s.msaa = (v == "off" || v == "1" || v == "1x") ? 1u
             : (v == "2" || v == "2x")             ? 2u
                                                   : clamp_msaa(uint32_t(std::atoi(v.c_str())));
  } else if (a == "--texture-cap") {
    const int v = std::atoi(value().c_str());
    s.texture_cap = v == 1024  ? TextureCap::k1024
                    : v == 512 ? TextureCap::k512
                    : v == 256 ? TextureCap::k256
                               : TextureCap::kFull;
  } else if (a == "--anisotropy")
    s.anisotropy = clamp_anisotropy(number(4.0f));
  else if (a == "--mip-bias")
    s.mip_bias = std::clamp(number(0.0f), -1.5f, 1.5f);
  else if (a == "--model-lod")
    s.model_lod = parse_lod_quality(value(), LodQuality::kHigh);
  else if (a == "--draw-distance")
    s.draw_distance = parse_lod_quality(value(), LodQuality::kHigh);
  else if (a == "--max-lod")
    s.max_lod = true;
  else if (a == "--no-max-lod")
    s.max_lod = false;
  else
    return false;
  return true;
}

bool apply_graphics_option(GraphicsSettings& s, const std::vector<std::string>& args, size_t& i) {
  if (apply_graphics_quality_option(s, args, i)) return true;
  const std::string& a = args[i];
  auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string(); };
  auto number = [&](float fallback) {
    const std::string v = value();
    return v.empty() ? fallback : float(std::atof(v.c_str()));
  };
  if (a == "--vsync") {
    const std::string v = value();
    s.vsync = v == "mailbox" ? VSync::kMailbox : v == "immediate" ? VSync::kImmediate : VSync::kFifo;
  } else if (a == "--fps-cap") {
    const std::string v = value();
    s.fps_cap = v == "display" ? 0 : std::atoi(v.c_str());
    if (v != "display" && std::find(kFpsCaps.begin(), kFpsCaps.end(), s.fps_cap) == kFpsCaps.end()) s.fps_cap = 60;
  } else if (a == "--output") {
    const std::string v = value();
    s.upscaler = v == "cas"                ? Upscaler::kCas
                 : v == "fsr1"             ? Upscaler::kFsr1
                 : v == "fsr2"             ? Upscaler::kFsr2
                 : v == "fsr3"             ? Upscaler::kFsr3
                 : v == "dlss"             ? Upscaler::kDlss
                 : v == "metalfx-spatial"  ? Upscaler::kMetalFxSpatial
                 : v == "metalfx-temporal" ? Upscaler::kMetalFxTemporal
                                           : Upscaler::kBilinear;
  } else if (a == "--sharpening")
    s.sharpening = std::clamp(number(50), 0.0f, 100.0f);
  else if (a == "--frame-gen") {
    const std::string v = value();
    s.frame_gen = v == "fsr3"      ? FrameGen::kFsr3
                  : v == "dlss"    ? FrameGen::kDlss
                  : v == "metalfx" ? FrameGen::kMetalFx
                                   : FrameGen::kOff;
  } else if (a == "--hdr")
    s.hdr = true;
  else if (a == "--no-hdr")
    s.hdr = false;
  else if (a == "--auto-hdr")
    s.auto_hdr = true;
  else if (a == "--no-auto-hdr")
    s.auto_hdr = false;
  else if (a == "--hdr-paper-white")
    s.paper_white = clamp_paper_white(number(203));
  else if (a == "--hdr-highlights")
    s.hdr_highlights = std::clamp(number(50), 0.0f, 100.0f);
  else if (a == "--hdr-peak")
    s.peak_nits = std::clamp(number(1000), 200.0f, 10000.0f);
  else if (a == "--hdr-compare")
    s.hdr_compare = true;
  else if (a == "--no-hdr-compare")
    s.hdr_compare = false;
  else if (a == "--hud-scale")
    s.hud_scale = std::clamp(number(100), kMinHudScale, kMaxHudScale);
  else if (a == "--safe-zone")
    s.safe_zone = std::clamp(number(0), 0.0f, kMaxSafeZone);
  else if (a == "--hud-16-9")
    s.hud_lock_16_9 = true;
  else if (a == "--no-hud-16-9")
    s.hud_lock_16_9 = false;
  else if (a == "--rt")
    s.rt_mode = rt::parse_rt_mode(value());
  else if (a == "--rt-bounces")
    s.rt_bounces = rt::clamp_rt_bounces(int(number(2)));
  else if (a == "--rt-spp")
    s.rt_spp = rt::clamp_rt_spp(int(number(1)));
  else if (a == "--rt-denoise")
    s.rt_denoise = true;
  else if (a == "--no-rt-denoise")
    s.rt_denoise = false;
  else
    return false;
  return true;
}

GraphicsSettings clamp_graphics(GraphicsSettings s) {
  s.scale = clamp_scale(s.scale);
  if (s.render_height > 0u && s.render_height != kNativePhysicalHeight)
    s.render_height = std::clamp(s.render_height, 240u, 4320u);
  s.msaa = clamp_msaa(s.msaa);
  s.anisotropy = clamp_anisotropy(s.anisotropy);
  s.mip_bias = std::clamp(s.mip_bias, -2.0f, 1.5f);
  s.lut_strength = std::clamp(s.lut_strength, 0.0f, 100.0f);
  s.sharpening = std::clamp(s.sharpening, 0.0f, 100.0f);
  s.paper_white = clamp_paper_white(s.paper_white);
  s.hdr_highlights = std::clamp(s.hdr_highlights, 0.0f, 100.0f);
  s.peak_nits = std::clamp(s.peak_nits, 200.0f, 10000.0f);
  s.hud_scale = std::clamp(s.hud_scale, kMinHudScale, kMaxHudScale);
  s.safe_zone = std::clamp(s.safe_zone, 0.0f, kMaxSafeZone);
  if (s.fps_cap != 0 && std::find(kFpsCaps.begin(), kFpsCaps.end(), s.fps_cap) == kFpsCaps.end()) s.fps_cap = 60;
  s.rt_bounces = rt::clamp_rt_bounces(s.rt_bounces);
  s.rt_spp = rt::clamp_rt_spp(s.rt_spp);
  return s;
}

ModernTargetPlan plan_modern_targets(const GraphicsSettings& g, Extent render, Extent output, bool post_bloom,
                                     HdrMode hdr_mode, uint32_t hdr_pattern, bool inspector_active,
                                     bool inspector_needs_motion, const UpscalerChoice& up_choice,
                                     bool post_motion_blur, bool need_brightness) {
  ModernTargetPlan p{};
  p.bloom = post_bloom;
  p.ssao = (g.ssao != SsaoQuality::kOff);
  p.sscs = (g.contact_shadows != ContactShadows::kOff);
  p.ssr = (g.ssr != SsrQuality::kOff);
  p.volumetric = (g.volumetric_fog != VolumetricFog::kOff);
  p.mblur_tiles = post_motion_blur && (g.velocity_blur != VelocityBlur::kOff);
  const bool need_scale = (render.w != output.w || render.h != output.h);
  const bool need_upscaler =
      need_scale || g.upscaler != Upscaler::kBilinear || g.dynamic_resolution || up_choice.temporal;
  const bool need_hdr_stage = (hdr_mode != HdrMode::kOff) || g.hdr_compare || (hdr_pattern != 0) || need_brightness;
  p.fxaa_scene = aa_uses_world_post(g.aa);
  p.fxaa_standin = (g.aa == AaMode::kFxaaAll);
  const bool is_metalfx_up =
      (up_choice.active == Upscaler::kMetalFxSpatial || up_choice.active == Upscaler::kMetalFxTemporal);
  const bool need_fg_metalfx = (g.frame_gen == FrameGen::kMetalFx);
  p.modern_chain =
      need_upscaler || need_hdr_stage || p.fxaa_scene || p.fxaa_standin || inspector_active || need_fg_metalfx;
  p.upscale_tmp = p.modern_chain &&
                  ((!up_choice.temporal && up_choice.active == Upscaler::kFsr1) || is_metalfx_up || need_fg_metalfx);
  p.temporal_hist = p.modern_chain && up_choice.temporal && up_choice.active != Upscaler::kMetalFxTemporal;
  p.rt_active = (g.rt_mode != rt::RtMode::kOff);
  p.motion_vec = p.temporal_hist || (p.modern_chain && up_choice.active == Upscaler::kMetalFxTemporal) ||
                 need_fg_metalfx || p.mblur_tiles || p.rt_active || (inspector_active && inspector_needs_motion);
  p.inspector = inspector_active;
  return p;
}

bool parse_cube(std::string_view text, CubeLut& out, std::string& error) {
  out = CubeLut{};
  uint32_t declared = 0;
  size_t line_no = 0, pos = 0;
  bool saw_data = false;
  while (pos <= text.size()) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string_view::npos) eol = text.size();
    std::string line(shift::core::trim_ascii(text.substr(pos, eol - pos)));
    pos = eol + 1;
    ++line_no;
    if (line.empty() || line[0] == '#') continue;
    auto fail = [&](const std::string& why) {
      error = "line " + std::to_string(line_no) + ": " + why;
      return false;
    };
    if (std::isalpha(static_cast<unsigned char>(line[0]))) {
      if (saw_data) return fail("keyword after table data");
      auto starts = [&](const char* k) { return line.rfind(k, 0) == 0; };
      if (starts("TITLE")) {
        const size_t q1 = line.find('"'), q2 = line.rfind('"');
        out.title = q1 != std::string::npos && q2 > q1 ? line.substr(q1 + 1, q2 - q1 - 1) : line.substr(5);
      } else if (starts("LUT_3D_SIZE")) {
        const long n = std::strtol(line.c_str() + 11, nullptr, 10);
        if (n < 2 || n > 65) return fail("LUT_3D_SIZE must be 2..65");
        declared = uint32_t(n);
      } else if (starts("LUT_1D_SIZE")) {
        return fail("1D LUTs are not supported (use a 3D .cube)");
      } else if (starts("DOMAIN_MIN")) {
        float v[3];
        if (!parse_floats(line.c_str() + 10, v, 3)) return fail("bad DOMAIN_MIN");
        out.domain_min = {v[0], v[1], v[2]};
      } else if (starts("DOMAIN_MAX")) {
        float v[3];
        if (!parse_floats(line.c_str() + 10, v, 3)) return fail("bad DOMAIN_MAX");
        out.domain_max = {v[0], v[1], v[2]};
      } else if (!starts("LUT_1D_INPUT_RANGE") && !starts("LUT_3D_INPUT_RANGE")) {
        return fail("unknown keyword");
      }
      continue;
    }
    if (declared == 0) return fail("table data before LUT_3D_SIZE");
    float v[3];
    if (!parse_floats(line.c_str(), v, 3)) return fail("expected three numbers");
    saw_data = true;
    out.rgb.insert(out.rgb.end(), {v[0], v[1], v[2]});
  }
  if (declared == 0) {
    error = "no LUT_3D_SIZE";
    return false;
  }
  out.size = declared;
  const size_t want = size_t(declared) * declared * declared * 3;
  if (out.rgb.size() != want) {
    error = "expected " + std::to_string(want / 3) + " entries, found " + std::to_string(out.rgb.size() / 3);
    out = CubeLut{};
    return false;
  }
  for (int k = 0; k < 3; ++k) {
    if (!(out.domain_max[size_t(k)] > out.domain_min[size_t(k)])) {
      error = "DOMAIN_MAX must exceed DOMAIN_MIN";
      out = CubeLut{};
      return false;
    }
  }
  return true;
}

std::vector<uint8_t> cube_to_rgba8(const CubeLut& lut) {
  std::vector<uint8_t> px;
  if (!lut.valid()) return px;
  const size_t n = size_t(lut.size) * lut.size * lut.size;
  px.resize(n * 4);
  for (size_t i = 0; i < n; ++i) {
    for (int c = 0; c < 3; ++c) {
      const float lo = lut.domain_min[size_t(c)], hi = lut.domain_max[size_t(c)];
      const float v = (lut.rgb[i * 3 + size_t(c)] - lo) / (hi - lo);
      px[i * 4 + size_t(c)] = uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    }
    px[i * 4 + 3] = 255;
  }
  return px;
}

std::array<float, 3> sample_cube(const CubeLut& lut, const std::array<float, 3>& rgb) {
  if (!lut.valid()) return rgb;
  const uint32_t N = lut.size;
  float f[3];
  uint32_t i0[3], i1[3];
  for (int c = 0; c < 3; ++c) {
    const float x = std::clamp(rgb[size_t(c)], 0.0f, 1.0f) * float(N - 1);
    i0[c] = std::min(uint32_t(x), N - 1);
    i1[c] = std::min(i0[c] + 1, N - 1);
    f[c] = x - float(i0[c]);
  }
  auto at = [&](uint32_t r, uint32_t g, uint32_t b, int ch) {
    const float raw = lut.rgb[((size_t(b) * N + g) * N + r) * 3 + size_t(ch)];
    const float lo = lut.domain_min[size_t(ch)], hi = lut.domain_max[size_t(ch)];
    return std::clamp((raw - lo) / (hi - lo), 0.0f, 1.0f);
  };
  std::array<float, 3> out{};
  for (int ch = 0; ch < 3; ++ch) {
    float acc = 0;
    for (int dz = 0; dz < 2; ++dz)
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const float w = (dx ? f[0] : 1 - f[0]) * (dy ? f[1] : 1 - f[1]) * (dz ? f[2] : 1 - f[2]);
          acc += w * at(dx ? i1[0] : i0[0], dy ? i1[1] : i0[1], dz ? i1[2] : i0[2], ch);
        }
    out[size_t(ch)] = acc;
  }
  return out;
}

}  // namespace carview::modern

namespace carview {

namespace {
struct PresetDef {
  const char* canonical;
  const char* aliases[4];
  bool keep_input_name;
  uint32_t msaa;
  bool low_preset;
  const char* shadows;
  bool bloom;
  float anisotropy;
  int target_fps;
  float env_map_rate;
  modern::SsaoQuality gtao;
  modern::ContactShadows contact_shadows;
  bool hex_tiling;
  modern::VelocityBlur velocity_blur;
  modern::ShadowPcss shadow_pcss;
  modern::SsrQuality ssr;
  modern::VolumetricFog volumetric_fog;
  bool car_detail;
  modern::LodQuality model_lod;
  modern::LodQuality draw_distance;
  modern::TextureCap texture_cap;
  bool max_lod;
};

using SQ = modern::SsaoQuality;
using CS = modern::ContactShadows;
using VB = modern::VelocityBlur;
using SP = modern::ShadowPcss;
using SR = modern::SsrQuality;
using VF = modern::VolumetricFog;
using LQ = modern::LodQuality;
using TC = modern::TextureCap;
#ifdef __ANDROID__
constexpr float kRetailAniso = 4.0f;
constexpr bool kRetailCarDetail = false, kRetailMaxLod = false;
constexpr LQ kRetailLod = LQ::kHigh;
#else
constexpr float kRetailAniso = 16.0f;
constexpr bool kRetailCarDetail = true, kRetailMaxLod = true;
constexpr LQ kRetailLod = LQ::kUltra;
#endif

constexpr PresetDef kPresets[] = {
    {"retail",   {"retail", "original", "default", nullptr},
     false,      4,
     false,      "high",
     true,       kRetailAniso,
     60,         1.0f,
     SQ::kOff,   CS::kOff,
     false,      VB::kOff,
     SP::kOff,   SR::kOff,
     VF::kOff,   kRetailCarDetail,
     kRetailLod, kRetailLod,
     TC::kFull,  kRetailMaxLod},
    {"ultra",    {"ultra", "best-graphics", nullptr, nullptr},
     false,      4,
     false,      "high",
     true,       16.0f,
     120,        1.0f,
     SQ::kUltra, CS::kUltra,
     true,       VB::kHigh,
     SP::kUltra, SR::kFull,
     VF::kHalf,  true,
     LQ::kUltra, LQ::kUltra,
     TC::kFull,  true},
    {"high",       {"high", "quality-60", nullptr, nullptr},
     true,         4,
     false,        "high",
     true,         16.0f,
     60,           1.0f,
     SQ::kHigh,    CS::kHigh,
     true,         VB::kLow,
     SP::kHigh,    SR::kHalf,
     VF::kQuarter, true,
     LQ::kHigh,    LQ::kHigh,
     TC::kFull,    false},
    {"medium",    {"medium", nullptr, nullptr, nullptr},
     false,       2,
     false,       "high",
     true,        8.0f,
     60,          1.0f,
     SQ::kLow,    CS::kLow,
     false,       VB::kOff,
     SP::kLow,    SR::kOff,
     VF::kOff,    false,
     LQ::kMedium, LQ::kMedium,
     TC::kFull,   false},
    {"performance-120",
     {"performance-120", "performance_120", "odin-120", nullptr},
     false,
     2,
     true,
     "low",
     true,
     2.0f,
     120,
     0.25f,
     SQ::kOff,
     CS::kOff,
     false,
     VB::kOff,
     SP::kOff,
     SR::kOff,
     VF::kOff,
     false,
     LQ::kMedium,
     LQ::kMedium,
     TC::kFull,
     false},
    {"low",     {"low", "low-spec-60", "balanced-40", nullptr},
     true,      1,
     true,      "low",
     false,     2.0f,
     60,        0.5f,
     SQ::kLow,  CS::kLow,
     false,     VB::kOff,
     SP::kLow,  SR::kOff,
     VF::kOff,  false,
     LQ::kLow,  LQ::kLow,
     TC::kFull, false},
    {"smooth-60", {"smooth-60", "smooth_60", nullptr, nullptr},
     false,       2,
     true,        "low",
     true,        4.0f,
     60,          0.25f,
     SQ::kOff,    CS::kOff,
     false,       VB::kOff,
     SP::kOff,    SR::kOff,
     VF::kOff,    false,
     LQ::kMedium, LQ::kHigh,
     TC::kFull,   false},
    {"quality-30", {"quality-30", "quality_30", nullptr, nullptr},
     false,        4,
     false,        "low",
     true,         8.0f,
     30,           0.25f,
     SQ::kLow,     CS::kLow,
     false,        VB::kLow,
     SP::kLow,     SR::kOff,
     VF::kQuarter, false,
     LQ::kMedium,  LQ::kMedium,
     TC::kFull,    false},
    {"low-power", {"low-power", "low_power", "ultra-low-30", "ultra-low"},
     false,       1,
     true,        "off",
     false,       2.0f,
     30,          0.25f,
     SQ::kOff,    CS::kOff,
     false,       VB::kOff,
     SP::kOff,    SR::kOff,
     VF::kOff,    false,
     LQ::kLow,    LQ::kLow,
     TC::kFull,   false},
};
}  // namespace

bool resolve_graphics_preset(std::string_view name, GraphicsPresetSpec& out) {
  const std::string p = shift::core::lower_ascii(name);
  for (const auto& def : kPresets) {
    bool matched = false;
    for (const char* alias : def.aliases) {
      if (alias && p == alias) matched = true;
    }
    if (!matched) continue;
    const int fps = (p == "balanced-40") ? 40 : def.target_fps;
    out = {def.keep_input_name ? p : std::string(def.canonical),
           def.msaa,
           def.low_preset,
           def.shadows,
           def.bloom,
           def.anisotropy,
           fps,
           def.env_map_rate,
           def.gtao,
           def.contact_shadows,
           def.hex_tiling,
           def.velocity_blur,
           def.shadow_pcss,
           def.ssr,
           def.volumetric_fog,
           def.car_detail,
           def.model_lod,
           def.draw_distance,
           0.0f,
           modern::ShadowDistance::kDefault,
           def.texture_cap,
           def.max_lod};
    return true;
  }
  return false;
}

}  // namespace carview
