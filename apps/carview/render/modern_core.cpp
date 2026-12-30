#include "render_modern.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "shift/core/string_utils.h"

namespace carview::modern {

const char* retina_mode_name(RetinaMode m) {
  return m == RetinaMode::kFull ? "full" : "ui-only";
}

RetinaMode parse_retina_mode(std::string_view name) {
  const std::string s = shift::core::lower_ascii(name);
  if (s == "full" || s == "on" || s == "all" || s == "native" || s == "3d+ui") return RetinaMode::kFull;
  return RetinaMode::kUiOnly;
}

int clamp_scale(int scale) {
  return std::clamp(scale, kMinScale, kMaxScale);
}

uint32_t parse_resolution_height(std::string_view size_str) {
  if (size_str.empty()) return 0u;
  const size_t x = size_str.find_first_of("xX");
  if (x == std::string_view::npos || x == 0 || x + 1 >= size_str.size()) return 0u;
  unsigned w = 0, h = 0;
  std::string tmp(size_str);
  if (std::sscanf(tmp.c_str(), "%u%*1[xX]%u", &w, &h) != 2) return 0u;
  if (w < 320u || h < 240u || w > 16384u || h > 8192u) return 0u;
  return h;
}

Extent logical_window_size_for_resolution(uint32_t target_w, uint32_t target_h, float pixel_density) {
  if (target_w == 0 || target_h == 0) return {0, 0};
  const float pd =
      (std::isfinite(pixel_density) && pixel_density > 1.0f) ? std::clamp(pixel_density, 1.0f, 4.0f) : 1.0f;
  const uint32_t lw = std::max<uint32_t>(320u, uint32_t(std::lround(double(target_w) / double(pd))));
  const uint32_t lh = std::max<uint32_t>(240u, uint32_t(std::lround(double(target_h) / double(pd))));
  return {lw, lh};
}

Extent scene_extent(Extent window, int scale, bool base_540p, float pixel_density, uint32_t target_height,
                    RetinaMode retina_mode) {
  scale = clamp_scale(scale);
  if (window.w == 0 || window.h == 0) return {0, 0};
  const double aspect = double(window.w) / double(window.h);
  if (target_height == kNativePhysicalHeight) return window;
  if (target_height > 0u) {
    uint32_t h = std::clamp(target_height, 240u, 4320u);
    uint32_t w = uint32_t(std::lround(double(h) * aspect));
    w = (w + 1u) & ~1u;
    return {std::clamp(w, 64u, 16384u), h};
  }
  if (scale == 0) {
    if (retina_mode == RetinaMode::kFull) return window;
    const float pd =
        (std::isfinite(pixel_density) && pixel_density > 1.0f) ? std::clamp(pixel_density, 1.0f, 4.0f) : 1.0f;
    if (pd <= 1.001f) return window;
    uint32_t lw = uint32_t(std::lround(double(window.w) / double(pd)));
    uint32_t lh = uint32_t(std::lround(double(window.h) / double(pd)));
    return {std::clamp((lw + 1u) & ~1u, 64u, 16384u), std::clamp((lh + 1u) & ~1u, 64u, 8192u)};
  }
  const uint32_t base_h = base_540p ? 540u : 720u;
  uint32_t h = std::max(std::min(base_h * uint32_t(scale), 8192u), 64u);
  uint32_t w = (uint32_t(std::lround(double(h) * aspect)) + 1u) & ~1u;
  return {std::clamp(w, 64u, 16384u), h};
}

std::string scale_label(int scale, bool base_540p, Extent window) {
  scale = clamp_scale(scale);
  if (scale == 0) return "NATIVE";
  const Extent e = scene_extent(window.w ? window : Extent{16, 9}, scale, base_540p);
  const Extent ref = base_540p ? Extent{960, 540} : Extent{1280, 720};
  std::string s = (base_540p ? "540P " : "") + std::to_string(scale) + "X";
  const Extent shown = window.w ? e : Extent{ref.w * uint32_t(scale), ref.h * uint32_t(scale)};
  s += " (" + std::to_string(shown.w) + "x" + std::to_string(shown.h) + ")";
  return s;
}

float hfov_from_vfov(float vfov_deg, float aspect) {
  const float v = vfov_deg * 3.14159265f / 180.0f;
  return 2.0f * std::atan(std::tan(v * 0.5f) * aspect) * 180.0f / 3.14159265f;
}

float effective_vfov(float vfov_deg, float aspect, float max_hfov_deg) {
  if (aspect <= 0.0f || hfov_from_vfov(vfov_deg, aspect) <= max_hfov_deg) return vfov_deg;
  const float h = max_hfov_deg * 3.14159265f / 180.0f;
  return 2.0f * std::atan(std::tan(h * 0.5f) / aspect) * 180.0f / 3.14159265f;
}

HudLayout hud_layout(float window_w, float window_h, bool lock_16_9, float hud_scale_percent, float safe_zone_percent) {
  HudLayout l;
  if (window_w <= 0 || window_h <= 0) return l;
  const float hs = std::clamp(hud_scale_percent, kMinHudScale, kMaxHudScale) / 100.0f;
  const float safe = std::clamp(safe_zone_percent, 0.0f, kMaxSafeZone) / 100.0f;
  float vw = window_w, vh = window_h;
  if (lock_16_9 && window_w / window_h > kHudAspect) vw = window_h * kHudAspect;
  l.virtual_w = vw;
  l.virtual_h = vh;
  l.scale = hs * (1.0f - 2.0f * safe);
  l.origin_x = window_w * 0.5f - vw * 0.5f * l.scale;
  l.origin_y = window_h * 0.5f - vh * 0.5f * l.scale;
  return l;
}

int ssao_taps(SsaoQuality q) {
  switch (q) {
    case SsaoQuality::kLow:
      return 6;
    case SsaoQuality::kMedium:
      return 10;
    case SsaoQuality::kHigh:
      return 16;
    case SsaoQuality::kUltra:
      return 24;
    default:
      return 0;
  }
}

float ssao_radius_m(SsaoQuality q) {
  switch (q) {
    case SsaoQuality::kLow:
      return 0.65f;
    case SsaoQuality::kMedium:
      return 0.95f;
    case SsaoQuality::kHigh:
      return 1.25f;
    case SsaoQuality::kUltra:
      return 1.50f;
    default:
      return 0.0f;
  }
}

int gtao_slices(SsaoQuality q) {
  switch (q) {
    case SsaoQuality::kLow:
    case SsaoQuality::kMedium:
      return 2;
    case SsaoQuality::kHigh:
    case SsaoQuality::kUltra:
      return 3;
    default:
      return 0;
  }
}

int gtao_steps(SsaoQuality q) {
  switch (q) {
    case SsaoQuality::kLow:
      return 2;
    case SsaoQuality::kMedium:
    case SsaoQuality::kHigh:
      return 3;
    case SsaoQuality::kUltra:
      return 4;
    default:
      return 0;
  }
}

bool gtao_full_res(SsaoQuality q) {
  return q == SsaoQuality::kUltra;
}

int contact_shadow_steps(ContactShadows q) {
  switch (q) {
    case ContactShadows::kLow:
      return 8;
    case ContactShadows::kHigh:
      return 10;
    case ContactShadows::kUltra:
      return 12;
    default:
      return 0;
  }
}

bool contact_shadow_full_res(ContactShadows q) {
  return q == ContactShadows::kUltra;
}

const char* contact_shadows_name(ContactShadows q) {
  switch (q) {
    case ContactShadows::kLow:
      return "low";
    case ContactShadows::kHigh:
      return "high";
    case ContactShadows::kUltra:
      return "ultra";
    default:
      return "off";
  }
}

ContactShadows parse_contact_shadows(std::string_view name) {
  if (name == "low") return ContactShadows::kLow;
  if (name == "high" || name == "on") return ContactShadows::kHigh;
  if (name == "ultra") return ContactShadows::kUltra;
  return ContactShadows::kOff;
}

const char* tonemapper_name(Tonemapper t) {
  switch (t) {
    case Tonemapper::kAgX:
      return "agx";
    case Tonemapper::kGtFilmic:
      return "gt";
    case Tonemapper::kPbrNeutral:
      return "pbr-neutral";
    default:
      return "hable";
  }
}

Tonemapper parse_tonemapper(std::string_view name) {
  if (name == "agx") return Tonemapper::kAgX;
  if (name == "gt" || name == "gt-filmic" || name == "uchimura") return Tonemapper::kGtFilmic;
  if (name == "pbr-neutral" || name == "pbr" || name == "neutral") return Tonemapper::kPbrNeutral;
  return Tonemapper::kHable;
}

std::array<float, 3> tonemap_agx(const std::array<float, 3>& rgb) {
  const float r0 = std::max(rgb[0], 0.0f), g0 = std::max(rgb[1], 0.0f), b0 = std::max(rgb[2], 0.0f);
  float v[3] = {
      0.842479062253094f * r0 + 0.0784335999999992f * g0 + 0.0792237451477643f * b0,
      0.0423282422610123f * r0 + 0.878468636469772f * g0 + 0.0791661274605434f * b0,
      0.0423756549057051f * r0 + 0.0784336f * g0 + 0.879142973793104f * b0,
  };
  constexpr float kMinEv = -12.47393f;
  constexpr float kMaxEv = 4.026069f;
  for (int i = 0; i < 3; ++i) {
    float x = (std::clamp(std::log2(std::max(v[i], 1e-10f)), kMinEv, kMaxEv) - kMinEv) / (kMaxEv - kMinEv);
    const float x2 = x * x, x4 = x2 * x2;
    v[i] = +15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x + 0.4298f * x2 + 0.1191f * x - 0.00232f;
  }
  const float out[3] = {
      1.19687900512017f * v[0] - 0.0980208811401368f * v[1] - 0.0990297440797205f * v[2],
      -0.0528968517574562f * v[0] + 1.15190312990417f * v[1] - 0.0989611768448433f * v[2],
      -0.0529716355144438f * v[0] - 0.0980434501171241f * v[1] + 1.15107367264116f * v[2],
  };
  return {std::pow(std::clamp(out[0], 0.0f, 1.0f), 2.2f), std::pow(std::clamp(out[1], 0.0f, 1.0f), 2.2f),
          std::pow(std::clamp(out[2], 0.0f, 1.0f), 2.2f)};
}

std::array<float, 3> tonemap_gt_filmic(const std::array<float, 3>& rgb) {
  constexpr float P = 1.0f, a = 1.0f, m = 0.22f, l = 0.4f, c = 1.33f, b = 0.0f;
  constexpr float l0 = ((P - m) * l) / a;
  constexpr float S0 = m + l0, S1 = m + a * l0, C2 = (a * P) / (P - S1), CP = -C2 / P;
  auto smoothstep = [](float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
  };
  auto curve = [&](float x) {
    x = std::max(x, 0.0f);
    const float w0 = 1.0f - smoothstep(0.0f, m, x);
    const float w2 = (x >= m + l0) ? 1.0f : 0.0f;
    const float w1 = 1.0f - w0 - w2;
    const float T = m * std::pow(x / m, c) + b;
    const float S = P - (P - S1) * std::exp(CP * (x - S0));
    const float L = m + a * (x - m);
    return std::clamp(T * w0 + L * w1 + S * w2, 0.0f, 1.0f);
  };
  return {curve(rgb[0]), curve(rgb[1]), curve(rgb[2])};
}

std::array<float, 3> tonemap_pbr_neutral(const std::array<float, 3>& rgb) {
  constexpr float startCompression = 0.8f - 0.04f;
  constexpr float desaturation = 0.15f;
  float r = std::max(rgb[0], 0.0f), g = std::max(rgb[1], 0.0f), b = std::max(rgb[2], 0.0f);
  const float x = std::min(r, std::min(g, b));
  const float offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
  r -= offset;
  g -= offset;
  b -= offset;
  const float peak = std::max(r, std::max(g, b));
  if (peak < startCompression) {
    return {std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f), std::clamp(b, 0.0f, 1.0f)};
  }
  const float d = 1.0f - startCompression;
  const float newPeak = 1.0f - d * d / (peak + d - startCompression);
  const float scale = newPeak / std::max(peak, 1e-6f);
  r *= scale;
  g *= scale;
  b *= scale;
  const float mix_g = 1.0f - 1.0f / (desaturation * (peak - newPeak) + 1.0f);
  return {std::clamp(r + (newPeak - r) * mix_g, 0.0f, 1.0f), std::clamp(g + (newPeak - g) * mix_g, 0.0f, 1.0f),
          std::clamp(b + (newPeak - b) * mix_g, 0.0f, 1.0f)};
}

int velocity_blur_taps(VelocityBlur q) {
  return q == VelocityBlur::kRetail ? 5 : (q == VelocityBlur::kLow ? 9 : (q == VelocityBlur::kHigh ? 13 : 0));
}

const char* velocity_blur_name(VelocityBlur q) {
  if (q == VelocityBlur::kRetail) return "retail";
  return q == VelocityBlur::kLow ? "low" : (q == VelocityBlur::kHigh ? "high" : "off");
}

VelocityBlur parse_velocity_blur(std::string_view name) {
  if (name == "retail" || name == "classic" || name == "5tap") return VelocityBlur::kRetail;
  if (name == "low" || name == "on" || name == "medium") return VelocityBlur::kLow;
  if (name == "high" || name == "ultra" || name == "sota") return VelocityBlur::kHigh;
  return VelocityBlur::kOff;
}

int shadow_cascade_count(ShadowPcss q) {
  return (q == ShadowPcss::kHigh || q == ShadowPcss::kUltra) ? 3 : 2;
}
bool shadow_pcss_enabled(ShadowPcss q) {
  return q == ShadowPcss::kHigh || q == ShadowPcss::kUltra;
}

int shadow_pcss_taps(ShadowPcss q) {
  return q == ShadowPcss::kHigh ? 12 : (q == ShadowPcss::kUltra ? 16 : 4);
}

const char* shadow_pcss_name(ShadowPcss q) {
  switch (q) {
    case ShadowPcss::kLow:
      return "low";
    case ShadowPcss::kHigh:
      return "high";
    case ShadowPcss::kUltra:
      return "ultra";
    default:
      return "off";
  }
}

ShadowPcss parse_shadow_pcss(std::string_view name) {
  if (name == "low") return ShadowPcss::kLow;
  if (name == "high" || name == "on") return ShadowPcss::kHigh;
  if (name == "ultra") return ShadowPcss::kUltra;
  return ShadowPcss::kOff;
}

float shadow_distance_scale(ShadowDistance d) {
  switch (d) {
    case ShadowDistance::kNear:
      return 0.75f;
    case ShadowDistance::kFar:
      return 1.60f;
    case ShadowDistance::kVeryFar:
      return 2.40f;
    case ShadowDistance::kUltra:
      return 3.50f;
    default:
      return 1.0f;
  }
}

const char* shadow_distance_name(ShadowDistance d) {
  switch (d) {
    case ShadowDistance::kNear:
      return "near";
    case ShadowDistance::kFar:
      return "far";
    case ShadowDistance::kVeryFar:
      return "very-far";
    case ShadowDistance::kUltra:
      return "ultra";
    default:
      return "default";
  }
}

ShadowDistance parse_shadow_distance(std::string_view name, ShadowDistance fallback) {
  if (name == "near" || name == "low") return ShadowDistance::kNear;
  if (name == "default" || name == "medium" || name == "normal" || name == "1x") return ShadowDistance::kDefault;
  if (name == "far" || name == "high" || name == "1.6x") return ShadowDistance::kFar;
  if (name == "very-far" || name == "very_far" || name == "very far" || name == "2.4x") return ShadowDistance::kVeryFar;
  if (name == "ultra" || name == "extreme" || name == "max" || name == "3.5x") return ShadowDistance::kUltra;
  return fallback;
}

int ssr_steps(SsrQuality q) {
  return q == SsrQuality::kHalf ? 24 : (q == SsrQuality::kFull ? 36 : 0);
}
bool ssr_full_res(SsrQuality q) {
  return q == SsrQuality::kFull;
}

const char* ssr_name(SsrQuality q) {
  return q == SsrQuality::kHalf ? "half" : (q == SsrQuality::kFull ? "full" : "off");
}

SsrQuality parse_ssr(std::string_view name) {
  if (name == "half" || name == "high" || name == "on") return SsrQuality::kHalf;
  if (name == "full" || name == "ultra") return SsrQuality::kFull;
  return SsrQuality::kOff;
}

int volumetric_steps(VolumetricFog q) {
  return q == VolumetricFog::kQuarter ? 16 : (q == VolumetricFog::kHalf ? 24 : 0);
}

uint32_t volumetric_scale_div(VolumetricFog q) {
  return q == VolumetricFog::kQuarter ? 4u : (q == VolumetricFog::kHalf ? 2u : 0u);
}

const char* volumetric_fog_name(VolumetricFog q) {
  return q == VolumetricFog::kQuarter ? "quarter" : (q == VolumetricFog::kHalf ? "half" : "off");
}

VolumetricFog parse_volumetric_fog(std::string_view name) {
  if (name == "quarter" || name == "high" || name == "on") return VolumetricFog::kQuarter;
  if (name == "half" || name == "ultra") return VolumetricFog::kHalf;
  return VolumetricFog::kOff;
}

std::array<float, 3> blackbody_rotor_rgb(float heat_0_1) {
  const float h = std::clamp(heat_0_1, 0.0f, 1.0f);
  if (h <= 0.02f) return {0.0f, 0.0f, 0.0f};
  const float t = (h - 0.02f) / 0.98f;
  const float radiance = t * t * 11.5f;
  const float r = std::clamp(0.85f + 0.15f * t, 0.0f, 1.0f);
  const float g = std::clamp(0.06f + 0.54f * t * t, 0.0f, 1.0f);
  const float b = std::clamp(0.01f + 0.22f * t * t * t, 0.0f, 1.0f);
  return {r * radiance, g * radiance, b * radiance};
}

uint32_t texture_levels_to_skip(uint32_t width, uint32_t height, uint32_t level_count, TextureCap cap) {
  if (cap == TextureCap::kFull || level_count <= 1) return 0;
  uint32_t skip = 0;
  uint32_t side = std::max(width, height);
  while (side > uint32_t(cap) && skip + 1 < level_count) {
    side = std::max(side / 2, 1u);
    ++skip;
  }
  return skip;
}

VSync resolve_vsync(VSync requested, uint32_t available_mask) {
  auto has = [&](VSync v) { return (available_mask & vsync_bit(v)) != 0; };
  if (requested == VSync::kImmediate && has(VSync::kImmediate)) return VSync::kImmediate;
  if (requested == VSync::kMailbox && has(VSync::kMailbox)) return VSync::kMailbox;
  if (requested == VSync::kImmediate && has(VSync::kMailbox)) return VSync::kMailbox;
  return VSync::kFifo;
}

double fps_cap_interval(int cap, double display_hz) {
  if (cap > 0) return 1.0 / double(cap);
  return display_hz > 1.0 ? 1.0 / display_hz : 1.0 / 60.0;
}

double FramePacer::wait_for(double now) {
  if (interval_ <= 0) {
    next_ = -1;
    return 0;
  }
  if (next_ < 0) next_ = now;
  const double wait = next_ - now;
  if (wait > 0) {
    next_ += interval_;
    return wait;
  }
  next_ = now + interval_;
  return 0;
}

HdrMode resolve_hdr(bool wanted, bool has_hdr10, bool has_scrgb) {
  if (!wanted) return HdrMode::kOff;
  if (has_scrgb) return HdrMode::kScRgb;
  if (has_hdr10) return HdrMode::kHdr10;
  return HdrMode::kOff;
}

float clamp_paper_white(float nits) {
  return std::clamp(nits, 80.0f, 400.0f);
}

namespace {
constexpr float kM1 = 2610.0f / 16384.0f;
constexpr float kM2 = 2523.0f / 4096.0f * 128.0f;
constexpr float kC1 = 3424.0f / 4096.0f;
constexpr float kC2 = 2413.0f / 4096.0f * 32.0f;
constexpr float kC3 = 2392.0f / 4096.0f * 32.0f;

float halton(uint32_t index, uint32_t base) {
  float f = 1.0f, r = 0.0f;
  while (index > 0) {
    f /= float(base);
    r += f * float(index % base);
    index /= base;
  }
  return r;
}
}  // namespace

float pq_encode(float nits) {
  const float y = std::clamp(nits / 10000.0f, 0.0f, 1.0f);
  const float yp = std::pow(y, kM1);
  return std::pow((kC1 + kC2 * yp) / (1.0f + kC3 * yp), kM2);
}

float pq_decode(float code) {
  const float c = std::clamp(code, 0.0f, 1.0f);
  const float p = std::pow(c, 1.0f / kM2);
  const float num = std::max(p - kC1, 0.0f);
  const float den = kC2 - kC3 * p;
  return 10000.0f * std::pow(num / den, 1.0f / kM1);
}

std::array<float, 3> rec709_to_rec2020(const std::array<float, 3>& c) {
  return {0.6274040f * c[0] + 0.3292820f * c[1] + 0.0433136f * c[2],
          0.0690970f * c[0] + 0.9195400f * c[1] + 0.0113612f * c[2],
          0.0163916f * c[0] + 0.0880132f * c[1] + 0.8955950f * c[2]};
}

float expand_highlight(float t, float highlights_percent, float paper_white_nits, float peak_nits) {
  const float h = std::clamp(highlights_percent, 0.0f, 100.0f) / 100.0f;
  const float ratio = std::max(peak_nits, paper_white_nits) / std::max(paper_white_nits, 1.0f);
  const float max_out = 1.0f + (ratio - 1.0f) * h;
  const float u = std::max(t - 0.5f, 0.0f) / 0.5f;
  return t + (max_out - 1.0f) * u * u;
}

const char* upscaler_name(Upscaler u) {
  switch (u) {
    case Upscaler::kBilinear:
      return "BILINEAR";
    case Upscaler::kCas:
      return "CAS";
    case Upscaler::kFsr1:
      return "FSR 1";
    case Upscaler::kFsr2:
      return "FSR 2";
    case Upscaler::kFsr3:
      return "FSR 3";
    case Upscaler::kDlss:
      return "DLSS";
    case Upscaler::kMetalFxSpatial:
      return "METALFX SPATIAL";
    case Upscaler::kMetalFxTemporal:
      return "METALFX TEMPORAL";
  }
  return "?";
}

const char* frame_gen_name(FrameGen f) {
  switch (f) {
    case FrameGen::kOff:
      return "OFF";
    case FrameGen::kFsr3:
      return "FSR 3";
    case FrameGen::kDlss:
      return "DLSS";
    case FrameGen::kMetalFx:
      return "METALFX";
  }
  return "?";
}

UpscalerChoice resolve_upscaler(Upscaler requested, const UpscalerSupport& s, Extent render, Extent output, AaMode aa) {
  UpscalerChoice c;
  c.requested = c.active = requested;
  c.native_aa = render.w == output.w && render.h == output.h;
  c.label = upscaler_name(requested);
  auto mark_unavailable = [&]() {
    c.unavailable = true;
    c.active = Upscaler::kFsr1;
    c.label += " (UNAVAILABLE)";
  };
  switch (requested) {
    case Upscaler::kBilinear:
    case Upscaler::kCas:
    case Upscaler::kFsr1:
      break;
    case Upscaler::kFsr2:
    case Upscaler::kFsr3:
      if (s.temporal) {
        c.temporal = true;
        if (c.native_aa) c.label += " (NATIVE AA)";
      } else {
        mark_unavailable();
      }
      break;
    case Upscaler::kDlss:
      if (s.rtx && s.dlss_runtime && s.temporal) {
        c.temporal = true;
        c.label = c.native_aa ? "DLAA" : "DLSS";
      } else {
        mark_unavailable();
      }
      break;
    case Upscaler::kMetalFxSpatial:
      if (s.metalfx_spatial) {
        if (c.native_aa) c.active = Upscaler::kBilinear;
        c.label = c.native_aa ? "METALFX SPATIAL (NATIVE)" : "METALFX SPATIAL";
      } else {
        mark_unavailable();
      }
      break;
    case Upscaler::kMetalFxTemporal:
      if (s.metalfx_temporal && s.temporal) {
        c.temporal = true;
        c.label = c.native_aa ? "METALFX AA" : "METALFX TEMPORAL";
      } else {
        mark_unavailable();
      }
      break;
  }
  if (aa == AaMode::kTaa && !c.temporal && s.temporal) {
    c.temporal = true;
    c.label =
        (c.native_aa && (c.active == Upscaler::kBilinear || c.active == Upscaler::kCas)) ? "TAA" : ("TAA + " + c.label);
  }
  return c;
}

FrameGen resolve_frame_gen(FrameGen requested, const UpscalerSupport& s, bool hdr_ok) {
  if (!hdr_ok) return FrameGen::kOff;
  if (requested == FrameGen::kMetalFx) {
    return (s.metalfx_frame_gen && s.temporal) ? FrameGen::kMetalFx : FrameGen::kOff;
  }
  if (!s.frame_gen || !s.temporal) return FrameGen::kOff;
  if (requested == FrameGen::kDlss && !(s.rtx && s.dlss_runtime)) return FrameGen::kOff;
  return requested;
}

std::array<float, 2> halton_jitter(uint32_t index, uint32_t phase_count) {
  const uint32_t i = index % std::max(phase_count, 1u) + 1;
  return {halton(i, 2) - 0.5f, halton(i, 3) - 0.5f};
}

uint32_t jitter_phase_count(Extent render, Extent output) {
  if (render.w == 0 || output.w == 0) return 8;
  const double ratio = double(output.w) / double(render.w);
  return std::max(8u, uint32_t(std::ceil(8.0 * ratio * ratio)));
}

namespace {
struct PipelineCacheHeader {
  char magic[4];
  uint32_t version;
  uint32_t vendor_id;
  uint32_t device_id;
  uint8_t uuid[16];
  uint64_t payload_size;
};
static_assert(sizeof(PipelineCacheHeader) == 40);
}  // namespace

std::vector<uint8_t> encode_pipeline_cache_file(const PipelineCacheKey& key, const uint8_t* payload, size_t size) {
  PipelineCacheHeader hdr{};
  hdr.magic[0] = 'S', hdr.magic[1] = 'H', hdr.magic[2] = 'P', hdr.magic[3] = 'C';
  hdr.version = 1u;
  hdr.vendor_id = key.vendor_id;
  hdr.device_id = key.device_id;
  std::memcpy(hdr.uuid, key.uuid.data(), sizeof(hdr.uuid));
  hdr.payload_size = uint64_t(size);
  std::vector<uint8_t> out(sizeof(hdr) + size);
  std::memcpy(out.data(), &hdr, sizeof(hdr));
  if (size > 0 && payload) std::memcpy(out.data() + sizeof(hdr), payload, size);
  return out;
}

bool decode_pipeline_cache_file(const uint8_t* file_data, size_t file_size, const PipelineCacheKey& expected,
                                std::vector<uint8_t>& payload_out) {
  payload_out.clear();
  if (!file_data || file_size < sizeof(PipelineCacheHeader)) return false;
  PipelineCacheHeader hdr{};
  std::memcpy(&hdr, file_data, sizeof(hdr));
  if (hdr.magic[0] != 'S' || hdr.magic[1] != 'H' || hdr.magic[2] != 'P' || hdr.magic[3] != 'C') return false;
  if (hdr.version != 1u || hdr.vendor_id != expected.vendor_id || hdr.device_id != expected.device_id) return false;
  if (std::memcmp(hdr.uuid, expected.uuid.data(), sizeof(hdr.uuid)) != 0) return false;
  if (hdr.payload_size == 0 || hdr.payload_size != uint64_t(file_size - sizeof(hdr))) return false;
  payload_out.resize(size_t(hdr.payload_size));
  std::memcpy(payload_out.data(), file_data + sizeof(hdr), size_t(hdr.payload_size));
  return true;
}

bool split_bindless_supported(const SplitBindlessLimits& limits, uint32_t texture_slots) {
  constexpr uint32_t kMinSamplers = 16u;
  constexpr uint32_t kHeadroom = 64u;
  const uint64_t need_images = uint64_t(texture_slots) + kHeadroom;
  return limits.max_per_stage_samplers >= kMinSamplers && limits.max_per_stage_sampled_images >= need_images &&
         limits.max_set_sampled_images >= need_images;
}

ReflectionStep schedule_reflections(uint64_t frame_index, float reflection_rate, bool cubemap_initialized,
                                    bool mirror_active, bool mirror_initialized) {
  ReflectionStep s{};
  const uint64_t f = frame_index > 0 ? frame_index - 1ull : 0ull;
  if (reflection_rate > 0.0f) {
    if (!cubemap_initialized) {
      s.render_cubemap = true, s.face_count = 6;
    } else if (reflection_rate > 1.01f) {
      const uint32_t faces = std::clamp(uint32_t(std::lround(reflection_rate)), 2u, 6u);
      s.render_cubemap = true, s.first_face = uint32_t((f * uint64_t(faces)) % 6ull), s.face_count = faces;
    } else {
      const uint64_t interval = reflection_rate >= 0.99f   ? 1ull
                                : reflection_rate >= 0.49f ? 2ull
                                : reflection_rate >= 0.24f ? 4ull
                                : reflection_rate >= 0.12f ? 8ull
                                                           : 16ull;
      if ((f % interval) == 0ull)
        s.render_cubemap = true, s.first_face = uint32_t((f / interval) % 6ull), s.face_count = 1;
    }
  }
  if (mirror_active) {
    s.render_mirror = true;
    if (!mirror_initialized)
      s.mirror_band_count = 3;
    else
      s.mirror_band_begin = uint32_t(f % 3ull), s.mirror_band_count = 1;
  }
  return s;
}

WorldMemoryBudget choose_world_memory_budget(uint64_t device_local_bytes, bool low_preset, float reflection_rate) {
  WorldMemoryBudget b{};
  if (low_preset) {
    b.vertex_arena_bytes = std::clamp<uint64_t>(device_local_bytes / 12, 192ULL << 20, 384ULL << 20);
    b.texture_lru_bytes = std::clamp<uint64_t>(device_local_bytes / 8, 128ULL << 20, 256ULL << 20);
    b.texture_lru_count = (device_local_bytes >= (4ULL << 30)) ? 1536u : 1024u;
  } else {
    // 11/15/22 GiB thresholds catch real heaps (~15.3 GiB on 16 GB GPUs); caps match showroom_upload.cpp (8064=8192-128).
    constexpr uint64_t k11G = 11ULL << 30, k15G = 15ULL << 30, k22G = 22ULL << 30;
    const uint64_t v = device_local_bytes;
    const uint64_t max_vb = (v >= k22G) ? 2048ULL : (v >= k15G) ? 1536ULL : (v >= k11G) ? 1024ULL : 512ULL;
    b.vertex_arena_bytes = std::clamp<uint64_t>(v / 10, 256ULL << 20, max_vb << 20);
    const uint64_t max_tex = (v >= k22G)           ? 6144ULL
                             : (v >= k15G)         ? 4096ULL
                             : (v >= k11G)         ? 2048ULL
                             : (v >= (8ULL << 30)) ? 512ULL
                                                   : 320ULL;
    b.texture_lru_bytes = std::clamp<uint64_t>(v / ((v >= k15G) ? 4ULL : 6ULL), 192ULL << 20, max_tex << 20);
    b.texture_lru_count = (v >= k15G) ? 8064u : (v >= k11G) ? 7168u : (v >= (8ULL << 30)) ? 6144u : 3584u;
  }
  const bool compact_env = low_preset || reflection_rate <= 0.25f;
  b.dyn_env_size = compact_env ? 128 : 256;
  b.dyn_env_mips = compact_env ? 8 : 9;
  return b;
}

}  // namespace carview::modern
