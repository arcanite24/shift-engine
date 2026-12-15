#include "runtime/session_settings_applier.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "audio/vfs_audio_host.h"
#include "audio_host.h"
#include "render_modern.h"
#include "renderer.h"
#include "runtime/camera_rig.h"
#include "runtime/control_mapper.h"
#include "runtime/driving_assists.h"
#include "runtime/opponent_difficulty.h"
#include "runtime/replay_rewind.h"
#include "screens/shell_host.h"
#include "settings.h"
#include "settings_page.h"
#include "showroom.h"

namespace carview {
namespace {

DriveCameraMode map_camera_mode(int cam_mode) {
  switch (cam_mode) {
    case 0:
      return DriveCameraMode::kChase;
    case 1:
      return DriveCameraMode::kFarChase;
    case 2:
      return DriveCameraMode::kCockpit;
    case 3:
      return DriveCameraMode::kHood;
    case 4:
      return DriveCameraMode::kBumper;
    default:
      return DriveCameraMode::kChase;
  }
}

float draw_distance_multiplier(modern::LodQuality q) {
  switch (q) {
    case modern::LodQuality::kLow:
      return 0.75f;
    case modern::LodQuality::kMedium:
      return 0.90f;
    case modern::LodQuality::kUltra:
      return 1.25f;
    default:
      return 1.0f;
  }
}

float model_lod_multiplier(modern::LodQuality q) {
  switch (q) {
    case modern::LodQuality::kLow:
      return 0.55f;
    case modern::LodQuality::kMedium:
      return 0.80f;
    case modern::LodQuality::kUltra:
      return 1.45f;
    default:
      return 1.0f;
  }
}

ShadowSettings build_shadow_settings(const LiveSettings& ls, const modern::GraphicsSettings& next_g, bool low_preset) {
  const std::string level = !ls.shadows.empty() ? ls.shadows : (low_preset ? "low" : "high");
  ShadowSettings sh{};
  const float dist_mul = draw_distance_multiplier(next_g.draw_distance);
  if (level == "low") {
#ifdef __ANDROID__
    sh.size = 1024u;
    sh.radius = 28.0f * dist_mul;
    sh.taps = 1u;
#else
    sh.size = 1024u;
    sh.radius = 40.0f * dist_mul;
    sh.taps = 1u;
#endif
    sh.cascades = 2u;
  } else if (level == "high") {
#ifdef __ANDROID__
    sh.size = 2048u;
    sh.radius = 24.0f * dist_mul;
#else
    sh.size = 2048u;
    sh.radius = 60.0f * dist_mul;
#endif
    sh.taps = 4u;
    sh.cascades = static_cast<uint32_t>(modern::shadow_cascade_count(next_g.shadow_pcss));
  }
  return sh;
}

void apply_showroom_graphics(const modern::GraphicsSettings& prev_g, const modern::GraphicsSettings& next_g,
                             bool low_preset, bool msaa_rebuilt, bool need_shader_rebuild, bool samp_changed,
                             const SessionSettingsTargets& t) {
  if (!t.showroom) return;

  t.showroom->set_low_memory_mode(low_preset);
  if (need_shader_rebuild && !msaa_rebuilt) {
    std::string pipe_err;
    if (!t.showroom->rebuild_msaa_pipelines(pipe_err) && !pipe_err.empty()) {
      std::fprintf(stderr, "carview: live shader pipeline rebuild failed: %s\n", pipe_err.c_str());
    }
  }
  if (samp_changed || next_g.max_lod != prev_g.max_lod) {
    std::string samp_err;
    if (!t.showroom->rebuild_sampler(samp_err) && !samp_err.empty()) {
      std::fprintf(stderr, "carview: live sampler rebuild failed: %s\n", samp_err.c_str());
    }
  }

  const modern::TextureCap eff_cap = next_g.max_lod ? modern::TextureCap::kFull : next_g.texture_cap;
  t.showroom->set_texture_cap(eff_cap);
  if (next_g.max_lod != prev_g.max_lod || next_g.texture_cap != prev_g.texture_cap) {
    t.showroom->flush_world_textures_for_cap();
  }

  t.showroom->set_model_lod_scale(next_g.max_lod ? 1.8f : model_lod_multiplier(next_g.model_lod));
  t.showroom->set_force_max_lod(next_g.max_lod);
  const float dmul = next_g.max_lod ? 1.35f : draw_distance_multiplier(next_g.draw_distance);
#ifdef __ANDROID__
  t.showroom->set_world_fade(85.0f * dmul, 25.0f * dmul, 215.0f * dmul, 280.0f * dmul);
#else
  t.showroom->set_world_fade(150.0f * dmul, 35.0f * dmul, 360.0f * dmul, 440.0f * dmul);
#endif
}

void apply_graphics_live(const LiveSettings& ls, const SessionSettingsTargets& t) {
  GraphicsPresetSpec pspec{};
#ifdef __ANDROID__
  const std::string eff_preset = ls.preset.empty() ? std::string("smooth-60") : ls.preset;
#else
  const std::string& eff_preset = ls.preset;
#endif
  const bool have_pspec = !eff_preset.empty() && resolve_graphics_preset(eff_preset, pspec);
  const bool low_preset =
      have_pspec ? pspec.low_preset : (eff_preset == "low" || eff_preset == "low-power" || eff_preset == "smooth-60");

  const modern::GraphicsSettings next_g = modern::clamp_graphics(ls.graphics);
  if (t.frame_pacer) {
    t.frame_pacer->set_interval(modern::fps_cap_interval(next_g.fps_cap, t.display_hz));
  }

  if (t.renderer) {
    const modern::GraphicsSettings prev_g = t.renderer->graphics_settings();
    const uint32_t prev_msaa = t.renderer->sample_count();

    t.renderer->set_graphics_settings(next_g);
    t.renderer->set_display_brightness_offset(Renderer::brightness_offset_for(ls.brightness));

    auto post = t.renderer->post_settings();
    const bool want_bloom = (ls.bloom_mode >= 0) ? (ls.bloom_mode == 1) : !low_preset;
    if (post.bloom != want_bloom) {
      post.bloom = want_bloom;
      t.renderer->set_post_settings(post);
    }

    bool msaa_rebuilt = false;
    if (next_g.msaa != prev_msaa) {
      std::string msaa_err;
      if (t.renderer->set_msaa(next_g.msaa, msaa_err)) {
        if (t.showroom && !t.showroom->rebuild_msaa_pipelines(msaa_err) && !msaa_err.empty()) {
          std::fprintf(stderr, "carview: live MSAA pipeline rebuild failed: %s\n", msaa_err.c_str());
        }
        msaa_rebuilt = true;
      } else if (!msaa_err.empty()) {
        std::fprintf(stderr, "carview: live MSAA switch failed: %s\n", msaa_err.c_str());
      }
    }

    const ShadowSettings sh = build_shadow_settings(ls, next_g, low_preset);
    std::string sh_err;
    if (t.renderer->reconfigure_shadows(sh, sh_err)) {
      if (t.showroom) t.showroom->refresh_shadow_descriptors();
    } else if (!sh_err.empty()) {
      std::fprintf(stderr, "carview: live shadow rebuild failed: %s\n", sh_err.c_str());
    }

    const bool samp_changed = t.renderer->set_sampler_filtering(next_g.anisotropy, next_g.mip_bias);
    const bool need_shader_rebuild = (next_g.shadow_pcss != prev_g.shadow_pcss) ||
                                     (next_g.hex_tiling != prev_g.hex_tiling) ||
                                     (next_g.car_detail != prev_g.car_detail) || (next_g.ssr != prev_g.ssr);

    apply_showroom_graphics(prev_g, next_g, low_preset, msaa_rebuilt, need_shader_rebuild, samp_changed, t);
  }

  if (t.on_lod_and_draw_distance) {
    t.on_lod_and_draw_distance(next_g);
  }

#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
  if (t.win) {
    const bool cur_fs = (SDL_GetWindowFlags(t.win) & SDL_WINDOW_FULLSCREEN) != 0u;
    if (cur_fs != ls.fullscreen) {
      SDL_SetWindowFullscreen(t.win, ls.fullscreen);
    }
  }
#endif
}

void apply_gameplay_live(const LiveSettings& ls, const SessionSettingsTargets& t) {
  if (t.live_metric_units) {
    *t.live_metric_units = ls.metric_units;
  }

  if (t.assists) {
    const auto& src = ls.controls.assists;
    t.assists->autobrake = (src.braking == 0);
    t.assists->abs = (src.braking != 2);
    t.assists->steering_mode = static_cast<SteeringAssistMode>(std::clamp(src.steering, 0, 2));
    t.assists->tcs = src.traction_control;
    t.assists->stm = src.stability_control;
    t.assists->set_shifting_mode(static_cast<ShiftingMode>(std::clamp(src.shifting, 0, 2)));
    t.assists->suggested_line = static_cast<SuggestedLineMode>(std::clamp(src.driving_line, 0, 2));
    t.assists->rewind_enabled = src.rewind;
    t.assists->damage_mode = (ls.damage_mode == 0)
                                 ? DamageMode::kNone
                                 : ((ls.damage_mode == 2) ? DamageMode::kSimulation : DamageMode::kCosmetic);
    if (ls.difficulty >= 0) {
      t.assists->ai_difficulty = map_difficulty_tier(ls.difficulty);
    }
    if (t.shell) {
      t.shell->set_assists(*t.assists);
    }
  }

  if (t.input_host) {
    t.input_host->set_steering_mode(std::clamp(ls.controls.assists.steering, 0, 2));
    t.input_host->set_deadzones(ls.controls.deadzones);
  }

  if (t.cam_rig && ls.camera_mode >= 0) {
    t.cam_rig->set_mode(map_camera_mode(ls.camera_mode));
  }

  if (t.rewind_buf && !ls.controls.assists.rewind) {
    t.rewind_buf->reset();
  }

  if (t.on_assists_changed) {
    t.on_assists_changed();
  }
}

void apply_audio_live(const std::vector<std::string>& tokens, const SessionSettingsTargets& t) {
  const AudioConfig acfg = AudioConfig::from_tokens(tokens);
  if (t.live_audio_cfg) {
    *t.live_audio_cfg = acfg;
  }

  if (t.audio_host) {
    const bool eff_mute = acfg.mute || !acfg.sound;
    t.audio_host->set_muted(eff_mute);
    t.audio_host->set_master_volume(acfg.master_volume);
    const float base_music =
        t.audio_host->profile().music_default_gain > 0.0f ? t.audio_host->profile().music_default_gain : 0.42f;
    const float eff_music =
        acfg.radio_on ? (base_music * acfg.radio_volume * acfg.bus_mix[static_cast<size_t>(audio::Bus::kMusic)]) : 0.0f;
    t.audio_host->set_music_volume(eff_music);
    t.audio_host->set_engine_volume(acfg.bus_mix[static_cast<size_t>(audio::Bus::kEngine)]);
    const float sfx_vol = 0.25f * (acfg.bus_mix[static_cast<size_t>(audio::Bus::kTyres)] +
                                   acfg.bus_mix[static_cast<size_t>(audio::Bus::kWind)] +
                                   acfg.bus_mix[static_cast<size_t>(audio::Bus::kAmbience)] +
                                   acfg.bus_mix[static_cast<size_t>(audio::Bus::kOtherCars)]);
    t.audio_host->set_sfx_volume(sfx_vol);
  }

  if (t.on_audio_changed) {
    t.on_audio_changed(acfg);
  }
}

}  // namespace

void hydrate_session_settings(SettingsPage& page, const std::vector<std::string>& merged_tokens,
                              const SessionSettingsTargets& t) {
  page.load(merged_tokens);
  (void)apply_session_settings_live(page, t, /*persist_to_disk=*/false, nullptr);
  page.mark_clean();
}

bool apply_session_settings_live(const SettingsPage& page, const SessionSettingsTargets& t, bool persist_to_disk,
                                 std::string* notice_out) {
  const LiveSettings ls = page.live_settings();
  const std::vector<std::string> tokens = page.tokens();

  apply_graphics_live(ls, t);
  apply_gameplay_live(ls, t);
  apply_audio_live(tokens, t);

  if (!persist_to_disk || settings_file_disabled()) {
    if (notice_out) *notice_out = "Settings applied live";
    return true;
  }

  const auto file = settings_path();
  if (file.empty()) {
    if (notice_out) *notice_out = "Settings applied (no user settings path)";
    return false;
  }

  std::string err;
  if (!write_settings(file, tokens, &err)) {
    if (notice_out) {
      *notice_out = err.empty() ? "Settings save failed" : ("Settings save failed: " + err);
    }
    return false;
  }

  if (notice_out) *notice_out = "Settings applied and saved";
  return true;
}

}  // namespace carview
