#include "screens/photo_mode_session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace carview {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kDegToRad = kPi / 180.0f;
constexpr int kPresetCount = 5;

constexpr float kMinExposureEv = -2.0f;
constexpr float kMaxExposureEv = 2.0f;
constexpr float kMinContrast = 0.6f;
constexpr float kMaxContrast = 1.6f;
constexpr float kMinSaturation = 0.0f;
constexpr float kMaxSaturation = 1.8f;
constexpr float kMinSepia = 0.0f;
constexpr float kMaxSepia = 1.0f;
constexpr float kMinVignette = 0.0f;
constexpr float kMaxVignette = 1.0f;
constexpr float kMinFovDeg = 22.0f;
constexpr float kMaxFovDeg = 85.0f;
constexpr float kMinRollDeg = -35.0f;
constexpr float kMaxRollDeg = 35.0f;
constexpr float kMinApertureFstop = 1.4f;
constexpr float kMaxApertureFstop = 16.0f;
constexpr float kDefaultFocusHeightM = 0.80f;

float sanitize(float v, float fallback = 0.0f) {
  return std::isfinite(v) ? v : fallback;
}

float wrap_pi(float angle) {
  if (!std::isfinite(angle)) return 0.0f;
  angle = std::fmod(angle + kPi, kTwoPi);
  if (angle < 0.0f) angle += kTwoPi;
  return angle - kPi;
}

std::array<float, 3> cross3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {
      a[1] * b[2] - a[2] * b[1],
      a[2] * b[0] - a[0] * b[2],
      a[0] * b[1] - a[1] * b[0],
  };
}

std::array<float, 3> normalize3(const std::array<float, 3>& v, const std::array<float, 3>& fallback) {
  const float len_sq = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  if (!std::isfinite(len_sq) || len_sq <= 1e-12f) return fallback;
  const float inv = 1.0f / std::sqrt(len_sq);
  return {v[0] * inv, v[1] * inv, v[2] * inv};
}

}  // namespace

const char* photo_filter_preset_name(PhotoFilterPreset p) {
  switch (p) {
    case PhotoFilterPreset::kNatural:
      return "NATURAL";
    case PhotoFilterPreset::kMotorsportEditorial:
      return "MOTORSPORT EDITORIAL";
    case PhotoFilterPreset::kGoldenWarm:
      return "GOLDEN WARM";
    case PhotoFilterPreset::kNoirSepia:
      return "NOIR SEPIA";
    case PhotoFilterPreset::kHighContrast:
      return "HIGH CONTRAST";
  }
  return "NATURAL";
}

void MultiGamePhotoMode::enter(const std::array<float, 3>& car_pos, float car_yaw_rad, float start_yaw_offset,
                               float start_dist, float start_height) {
  active_ = true;
  anchor_ = {
      sanitize(car_pos[0], 0.0f),
      sanitize(car_pos[1], 0.0f),
      sanitize(car_pos[2], 0.0f),
  };
  ground_floor_y_ = anchor_[1];
  focus_offset_ = {0.0f, kDefaultFocusHeightM, 0.0f};
  clamp_focus_offset();

  yaw_ = wrap_pi(sanitize(car_yaw_rad, 0.0f) + sanitize(start_yaw_offset, 0.55f));
  distance_ = std::clamp(sanitize(start_dist, 5.2f), kMinDistanceM, kMaxDistanceM);
  settings_.focus_distance_m = distance_;

  const float desired_eye_y = anchor_[1] + sanitize(start_height, 1.45f);
  const float target_y = anchor_[1] + focus_offset_[1];
  const float sin_pitch = std::clamp((desired_eye_y - target_y) / distance_, -0.95f, 0.95f);
  pitch_ = std::clamp(std::asin(sin_pitch), kMinPitchRad, kMaxPitchRad);
}

void MultiGamePhotoMode::exit() {
  active_ = false;
}

void MultiGamePhotoMode::apply_preset(PhotoFilterPreset preset) {
  switch (preset) {
    case PhotoFilterPreset::kNatural:
      settings_.exposure_ev = 0.0f;
      settings_.contrast = 1.0f;
      settings_.saturation = 1.0f;
      settings_.sepia = 0.0f;
      settings_.vignette = 0.20f;
      settings_.aperture_fstop = 4.0f;
      settings_.preset = PhotoFilterPreset::kNatural;
      break;

    case PhotoFilterPreset::kMotorsportEditorial:
      settings_.exposure_ev = 0.10f;
      settings_.contrast = 1.18f;
      settings_.saturation = 0.92f;
      settings_.sepia = 0.06f;
      settings_.vignette = 0.34f;
      settings_.aperture_fstop = 2.8f;
      settings_.preset = PhotoFilterPreset::kMotorsportEditorial;
      break;

    case PhotoFilterPreset::kGoldenWarm:
      settings_.exposure_ev = 0.25f;
      settings_.contrast = 1.08f;
      settings_.saturation = 1.28f;
      settings_.sepia = 0.24f;
      settings_.vignette = 0.28f;
      settings_.aperture_fstop = 2.2f;
      settings_.preset = PhotoFilterPreset::kGoldenWarm;
      break;

    case PhotoFilterPreset::kNoirSepia:
      settings_.exposure_ev = -0.15f;
      settings_.contrast = 1.28f;
      settings_.saturation = 0.15f;
      settings_.sepia = 0.85f;
      settings_.vignette = 0.58f;
      settings_.aperture_fstop = 2.0f;
      settings_.preset = PhotoFilterPreset::kNoirSepia;
      break;

    case PhotoFilterPreset::kHighContrast:
      settings_.exposure_ev = 0.05f;
      settings_.contrast = 1.48f;
      settings_.saturation = 1.32f;
      settings_.sepia = 0.0f;
      settings_.vignette = 0.45f;
      settings_.aperture_fstop = 5.6f;
      settings_.preset = PhotoFilterPreset::kHighContrast;
      break;

    default:
      apply_preset(PhotoFilterPreset::kNatural);
      break;
  }
}

void MultiGamePhotoMode::cycle_preset(int delta) {
  int idx = (static_cast<int>(settings_.preset) + delta) % kPresetCount;
  if (idx < 0) idx += kPresetCount;
  apply_preset(static_cast<PhotoFilterPreset>(idx));
}

void MultiGamePhotoMode::orbit(float dyaw_rad, float dpitch_rad) {
  if (std::isfinite(dyaw_rad)) {
    yaw_ = wrap_pi(yaw_ + dyaw_rad);
  }
  if (std::isfinite(dpitch_rad)) {
    pitch_ = std::clamp(pitch_ + dpitch_rad, kMinPitchRad, kMaxPitchRad);
  }
}

void MultiGamePhotoMode::dolly(float ddist_m) {
  if (std::isfinite(ddist_m)) {
    distance_ = std::clamp(distance_ + ddist_m, kMinDistanceM, kMaxDistanceM);
  }
}

void MultiGamePhotoMode::pan_local(float right_m, float forward_m, float up_m) {
  const float r = sanitize(right_m, 0.0f);
  const float f = sanitize(forward_m, 0.0f);
  const float u = sanitize(up_m, 0.0f);

  // Camera sits at +(sin(yaw), 0, cos(yaw)) from target, so horizontal look-forward
  // is (-sin(yaw), 0, -cos(yaw)) and screen-right (forward x world_up) is (cos(yaw), 0, -sin(yaw)).
  const float sy = std::sin(yaw_);
  const float cy = std::cos(yaw_);
  const float fwd_x = -sy;
  const float fwd_z = -cy;
  const float right_x = cy;
  const float right_z = -sy;

  focus_offset_[0] += right_x * r + fwd_x * f;
  focus_offset_[1] += u;
  focus_offset_[2] += right_z * r + fwd_z * f;
  clamp_focus_offset();
}

void MultiGamePhotoMode::adjust_fov(float delta_deg) {
  if (!std::isfinite(delta_deg)) return;
  settings_.fov_deg = std::clamp(sanitize(settings_.fov_deg, 42.0f) + delta_deg, kMinFovDeg, kMaxFovDeg);
}

void MultiGamePhotoMode::adjust_roll(float delta_deg) {
  if (!std::isfinite(delta_deg)) return;
  settings_.roll_deg = std::clamp(sanitize(settings_.roll_deg, 0.0f) + delta_deg, kMinRollDeg, kMaxRollDeg);
}

void MultiGamePhotoMode::adjust_exposure(float delta_ev) {
  if (!std::isfinite(delta_ev)) return;
  settings_.exposure_ev = std::clamp(sanitize(settings_.exposure_ev, 0.0f) + delta_ev, kMinExposureEv, kMaxExposureEv);
}

void MultiGamePhotoMode::adjust_vignette(float delta_v) {
  if (!std::isfinite(delta_v)) return;
  settings_.vignette = std::clamp(sanitize(settings_.vignette, 0.20f) + delta_v, kMinVignette, kMaxVignette);
}

void MultiGamePhotoMode::adjust_aperture(float delta_fstop) {
  if (!std::isfinite(delta_fstop)) return;
  settings_.aperture_fstop =
      std::clamp(sanitize(settings_.aperture_fstop, 4.0f) + delta_fstop, kMinApertureFstop, kMaxApertureFstop);
}

void MultiGamePhotoMode::adjust_shutter(float delta_shutter) {
  if (!std::isfinite(delta_shutter)) return;
  settings_.shutter_speed = std::clamp(sanitize(settings_.shutter_speed, 20.0f) + delta_shutter, 0.0f, 100.0f);
}

void MultiGamePhotoMode::adjust_focus(float delta_m) {
  if (!std::isfinite(delta_m)) return;
  settings_.focus_distance_m = std::clamp(sanitize(settings_.focus_distance_m, distance_) + delta_m, 1.0f, 120.0f);
}

void MultiGamePhotoMode::autofocus_to_anchor() {
  const auto pose = evaluate_pose();
  const float dx = anchor_[0] - pose.eye[0];
  const float dy = (anchor_[1] + kDefaultFocusHeightM) - pose.eye[1];
  const float dz = anchor_[2] - pose.eye[2];
  settings_.focus_distance_m = std::clamp(std::sqrt(dx * dx + dy * dy + dz * dz), 1.0f, 120.0f);
}

PhotoGpuOpticalPost MultiGamePhotoMode::evaluate_gpu_post() const {
  PhotoGpuOpticalPost out{};
  const float fstop = std::clamp(sanitize(settings_.aperture_fstop, 4.0f), kMinApertureFstop, kMaxApertureFstop);
  const float shallow = std::clamp((16.0f - fstop) / (16.0f - 1.4f), 0.0f, 1.0f);
  out.dof = shallow > 0.05f;
  out.dof_focal_distance = std::clamp(sanitize(settings_.focus_distance_m, distance_), 1.0f, 120.0f);
  out.dof_focal_range = std::clamp(3.0f + (1.0f - shallow) * 34.0f, 3.0f, 45.0f);
  out.dof_max_blur = std::clamp(shallow * 0.72f, 0.0f, 0.85f);
  const float shut = std::clamp(sanitize(settings_.shutter_speed, 20.0f), 0.0f, 100.0f) / 100.0f;
  out.motion_blur = shut > 0.05f;
  out.motion_blur_strength = shut * 0.65f;
  out.motion_blur_directional = settings_.tracking_panning;
  const float ev = std::clamp(sanitize(settings_.exposure_ev, 0.0f), kMinExposureEv, kMaxExposureEv);
  out.exposure_mult = std::pow(2.0f, ev);
  out.contrast = std::clamp(sanitize(settings_.contrast, 1.0f), kMinContrast, kMaxContrast);
  out.saturation = std::clamp(sanitize(settings_.saturation, 1.0f), kMinSaturation, kMaxSaturation);
  out.sepia = std::clamp(sanitize(settings_.sepia, 0.0f), kMinSepia, kMaxSepia);
  out.vignette_amount = std::clamp(sanitize(settings_.vignette, 0.20f), kMinVignette, kMaxVignette);
  return out;
}

void MultiGamePhotoMode::set_ground_floor_y(float y) {
  if (!std::isfinite(y)) return;
  ground_floor_y_ = y;
  clamp_focus_offset();
}

void MultiGamePhotoMode::clamp_focus_offset() {
  const float hx = sanitize(focus_offset_[0], 0.0f);
  const float hz = sanitize(focus_offset_[2], 0.0f);
  const float h_len = std::hypot(hx, hz);
  if (h_len > kMaxPanRadiusM) {
    const float scale = kMaxPanRadiusM / h_len;
    focus_offset_[0] = hx * scale;
    focus_offset_[2] = hz * scale;
  } else {
    focus_offset_[0] = hx;
    focus_offset_[2] = hz;
  }

  const float min_offset_y = (ground_floor_y_ + kGroundClearanceM) - anchor_[1];
  const float max_offset_y = std::max(min_offset_y, kMaxPanRadiusM);
  focus_offset_[1] = std::clamp(sanitize(focus_offset_[1], kDefaultFocusHeightM), min_offset_y, max_offset_y);
}

PhotoCameraPose MultiGamePhotoMode::evaluate_pose() const {
  const float min_y = ground_floor_y_ + kGroundClearanceM;

  PhotoCameraPose pose{};
  pose.target = {
      anchor_[0] + focus_offset_[0],
      std::max(min_y, anchor_[1] + focus_offset_[1]),
      anchor_[2] + focus_offset_[2],
  };

  const float dist = std::clamp(distance_, kMinDistanceM, kMaxDistanceM);
  const float pitch = std::clamp(pitch_, kMinPitchRad, kMaxPitchRad);
  const float horiz = dist * std::cos(pitch);
  const float vert = dist * std::sin(pitch);

  pose.eye = {
      pose.target[0] + std::sin(yaw_) * horiz,
      std::max(min_y, pose.target[1] + vert),
      pose.target[2] + std::cos(yaw_) * horiz,
  };

  const std::array<float, 3> forward = normalize3(
      {
          pose.target[0] - pose.eye[0],
          pose.target[1] - pose.eye[1],
          pose.target[2] - pose.eye[2],
      },
      {-std::sin(yaw_), 0.0f, -std::cos(yaw_)});

  const std::array<float, 3> fallback_right{std::cos(yaw_), 0.0f, -std::sin(yaw_)};
  const std::array<float, 3> base_right = normalize3(cross3(forward, {0.0f, 1.0f, 0.0f}), fallback_right);
  const std::array<float, 3> base_up = normalize3(cross3(base_right, forward), {0.0f, 1.0f, 0.0f});

  const float roll_deg = std::clamp(sanitize(settings_.roll_deg, 0.0f), kMinRollDeg, kMaxRollDeg);
  const float roll_rad = roll_deg * kDegToRad;
  const float cr = std::cos(roll_rad);
  const float sr = std::sin(roll_rad);

  pose.up = normalize3(
      {
          base_up[0] * cr + base_right[0] * sr,
          base_up[1] * cr + base_right[1] * sr,
          base_up[2] * cr + base_right[2] * sr,
      },
      {0.0f, 1.0f, 0.0f});

  pose.fovy_deg = std::clamp(sanitize(settings_.fov_deg, 42.0f), kMinFovDeg, kMaxFovDeg);
  pose.near_z = 0.2f;
  pose.far_z = 4500.0f;
  return pose;
}

std::string MultiGamePhotoMode::status_summary() const {
  const float fov_deg = std::clamp(sanitize(settings_.fov_deg, 42.0f), kMinFovDeg, kMaxFovDeg);
  const float fstop = std::clamp(sanitize(settings_.aperture_fstop, 4.0f), kMinApertureFstop, kMaxApertureFstop);
  float ev = std::clamp(sanitize(settings_.exposure_ev, 0.0f), kMinExposureEv, kMaxExposureEv);
  if (std::fabs(ev) < 0.05f) ev = 0.0f;
  const float roll_deg = std::clamp(sanitize(settings_.roll_deg, 0.0f), kMinRollDeg, kMaxRollDeg);
  const int roll_int = static_cast<int>(std::lround(roll_deg));

  // 35mm full-frame equivalent focal length from vertical FOV (24mm sensor height).
  const float half_fov_rad = 0.5f * fov_deg * kDegToRad;
  const int focal_mm = static_cast<int>(std::lround(12.0f / std::max(0.05f, std::tan(half_fov_rad))));

  char roll_buf[16];
  if (roll_int == 0) {
    std::snprintf(roll_buf, sizeof(roll_buf), "0");
  } else {
    std::snprintf(roll_buf, sizeof(roll_buf), "%+d", roll_int);
  }

  char buf[160];
  std::snprintf(buf, sizeof(buf), "PHOTO MODE | %s | %dmm f/%.1f EV%+.1f ROLL %s",
                photo_filter_preset_name(settings_.preset), focal_mm, fstop, ev, roll_buf);
  return std::string(buf);
}

void MultiGamePhotoMode::apply_photo_grade_rgba(uint8_t* rgba, uint32_t width, uint32_t height,
                                                const PhotoCameraSettings& settings) {
  if (rgba == nullptr || width == 0 || height == 0) return;

  const float ev = std::clamp(sanitize(settings.exposure_ev, 0.0f), kMinExposureEv, kMaxExposureEv);
  const float contrast = std::clamp(sanitize(settings.contrast, 1.0f), kMinContrast, kMaxContrast);
  const float saturation = std::clamp(sanitize(settings.saturation, 1.0f), kMinSaturation, kMaxSaturation);
  const float sepia = std::clamp(sanitize(settings.sepia, 0.0f), kMinSepia, kMaxSepia);
  const float vignette = std::clamp(sanitize(settings.vignette, 0.0f), kMinVignette, kMaxVignette);

  const float exposure_scale = std::exp2(ev);
  const bool apply_sepia = (sepia > 1e-5f);
  const bool apply_vignette = (vignette > 1e-5f);
  constexpr float kInv255 = 1.0f / 255.0f;

  const float inv_w = 1.0f / static_cast<float>(width);
  const float inv_h = 1.0f / static_cast<float>(height);

  for (uint32_t y = 0; y < height; ++y) {
    const float v = (static_cast<float>(y) + 0.5f) * inv_h * 2.0f - 1.0f;
    const float v2 = v * v;
    uint8_t* row = rgba + static_cast<size_t>(y) * static_cast<size_t>(width) * 4u;

    for (uint32_t x = 0; x < width; ++x) {
      uint8_t* px = row + static_cast<size_t>(x) * 4u;

      float r = static_cast<float>(px[0]) * kInv255;
      float g = static_cast<float>(px[1]) * kInv255;
      float b = static_cast<float>(px[2]) * kInv255;

      // 1. Exposure gain (2^EV).
      r *= exposure_scale;
      g *= exposure_scale;
      b *= exposure_scale;

      // 2. Rec.709 luminance-preserving saturation mix.
      const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
      r = luma + (r - luma) * saturation;
      g = luma + (g - luma) * saturation;
      b = luma + (b - luma) * saturation;

      // 3. Pivot contrast around mid-gray (0.5).
      r = (r - 0.5f) * contrast + 0.5f;
      g = (g - 0.5f) * contrast + 0.5f;
      b = (b - 0.5f) * contrast + 0.5f;

      r = std::clamp(r, 0.0f, 1.0f);
      g = std::clamp(g, 0.0f, 1.0f);
      b = std::clamp(b, 0.0f, 1.0f);

      // 4. Photographic sepia matrix blend.
      if (apply_sepia) {
        const float sr = 0.393f * r + 0.769f * g + 0.189f * b;
        const float sg = 0.349f * r + 0.686f * g + 0.168f * b;
        const float sb = 0.272f * r + 0.534f * g + 0.131f * b;
        r += (sr - r) * sepia;
        g += (sg - g) * sepia;
        b += (sb - b) * sepia;
      }

      // 5. Smooth radial vignette falloff from center to corners.
      if (apply_vignette) {
        const float u = (static_cast<float>(x) + 0.5f) * inv_w * 2.0f - 1.0f;
        const float r2 = u * u + v2;
        const float t = std::clamp((r2 - 0.15f) / 1.85f, 0.0f, 1.0f);
        const float falloff = t * t * (3.0f - 2.0f * t);
        const float vig_gain = 1.0f - vignette * 0.85f * falloff;
        r *= vig_gain;
        g *= vig_gain;
        b *= vig_gain;
      }

      px[0] = static_cast<uint8_t>(std::lround(std::clamp(r, 0.0f, 1.0f) * 255.0f));
      px[1] = static_cast<uint8_t>(std::lround(std::clamp(g, 0.0f, 1.0f) * 255.0f));
      px[2] = static_cast<uint8_t>(std::lround(std::clamp(b, 0.0f, 1.0f) * 255.0f));
      px[3] = 255u;
    }
  }
}

}  // namespace carview
