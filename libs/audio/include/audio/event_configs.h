// Event configuration tables and 3D spatial/rolloff/Doppler rules:
//   - TiresConfig (Tires.xml + SurfaceChanges.xml)
//   - CollisionAudioConfig (CollisionData.xml)
//   - UiAudioMap (ui4audio.xml, duplicate cue first-wins + ggroup tolerance)
//   - BackfireConfig (BackfireTimerConfig.xml + BackfireVolumeConfig.xml)
//   - RolloffConfig (GlobalRolloffs.xml + GlobalRolloffsTraffic.xml, 6-point
//     rolloff curve, replay FOV scaling, 3D clamps & Doppler)
//   - select_bov_variant (TurboPSI thresholds 4.5 / 13.0)
// Spec: SPEC-AUDIO-EVENTS Parts 2 and 3.
#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "audio/engine_sound.h"

namespace audio {

struct TireSurfaceEntry {
  std::string physics_surface;
  std::string lod1_group;
  std::string lod2_group;
  int surface_index = 0;
  // Pre-lowercased keys populated at parse/merge time for RT-safe lookups.
  std::string physics_surface_low;
  std::string lod1_group_low;
};

struct SurfaceChangePair {
  std::string s1, s2;
  std::string s1_to_s2;
  std::string s2_to_s1;
  float s1_to_s2_gain = 1.0f;
  float s1_to_s2_pitch = 1.0f;
  float s2_to_s1_gain = 1.0f;
  float s2_to_s1_pitch = 1.0f;
  // Pre-lowercased surface names populated at parse/merge time.
  std::string s1_low;
  std::string s2_low;
};

struct SurfaceChangeSpec {
  std::string event;
  float gain = 1.0f;
  float pitch = 1.0f;
};

struct SurfaceChangeSpecView {
  std::string_view event;
  float gain = 1.0f;
  float pitch = 1.0f;
};

struct TiresConfig {
  std::vector<TireSurfaceEntry> surfaces;
  std::vector<SurfaceChangePair> changes;
  std::vector<std::string> physics_surfaces_by_index;
  bool surface_index_from_physics_xml = false;

  bool parse_tires(std::string_view xml, std::string* error = nullptr);
  bool parse_surface_changes(std::string_view xml, std::string* error = nullptr);
  bool apply_physics_surface_types_xml(std::string_view xml);
  bool merge_tires(std::string_view xml, std::string* error = nullptr);
  bool merge_surface_changes(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr,
            const std::filesystem::path& state_root = {});

  const TireSurfaceEntry* find_surface(std::string_view physics_surface) const noexcept;
  const TireSurfaceEntry* find_surface_by_index(int surface_index) const noexcept;
  std::string_view physics_surface_name_by_index(int surface_index) const noexcept;
  // Unique 0-based index into `surfaces` (preserves all 42+ distinct surface names without
  // lossy SurfaceIndex collisions); returns -1 if not found.
  int find_surface_entry_index(std::string_view physics_surface) const noexcept;
  const TireSurfaceEntry* surface_at(int entry_index) const noexcept;
  // Returns the event name (e.g. "HardToHard", "DirtToHard", "Silent", or empty).
  std::string surface_change_event(std::string_view from_surface, std::string_view to_surface) const;
  // Returns event name + gain/pitch multipliers from SurfaceChanges.xml.
  SurfaceChangeSpec surface_change_spec(std::string_view from_surface, std::string_view to_surface) const;
  SurfaceChangeSpec surface_change_spec_by_index(int from_idx, int to_idx) const;
  // Zero-allocation view variants for the realtime audio thread.
  SurfaceChangeSpecView surface_change_spec_view(std::string_view from_surface, std::string_view to_surface) const noexcept;
  SurfaceChangeSpecView surface_change_spec_view_by_index(int from_idx, int to_idx) const noexcept;
  SurfaceChangeSpecView surface_change_spec_view_by_entry(int from_entry, int to_entry) const noexcept;
};

struct CollisionEventSpec {
  std::string surface1, surface2;
  std::string smashable_stem;  // <BreakEvent Smashable="..."> key (lower-case stem / type)
  bool is_break = false;
  std::string impact3d;   // "<Group>/<Event>"
  std::string impact_lfe; // "<Group>/<Event>"
  std::string scrape3d;   // "<Group>/<Event>"
  std::string whoosh3d;   // "<Group>/<Event>"
  // Pre-lowercased lookup keys & cached LFE silence flag for RT-safe audio-thread lookups.
  std::string surface1_low;
  std::string surface2_low;
  bool impact_lfe_silent = false;
};

struct CollisionAudioConfig {
  double ms_between_diff_collisions = 75.0;
  std::vector<CollisionEventSpec> pairs;

  bool parse(std::string_view xml, std::string* error = nullptr);
  bool merge(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr,
            const std::filesystem::path& state_root = {});

  const CollisionEventSpec* find_pair(std::string_view s1, std::string_view s2) const noexcept;
  const CollisionEventSpec* find_break(std::string_view smashable_stem) const noexcept;
};

struct UiAudioEntry {
  std::string play;
  std::string group;
  std::string cue;
  bool is_looping = false;
  bool is_blank() const;
  std::string full_path() const;
};

struct UiAudioMap {
  std::vector<UiAudioEntry> defaults;
  std::map<std::string, std::vector<UiAudioEntry>> overrides;  // lower-case override name -> entries
  std::map<std::string, std::string> scene_overrides;          // lower-case scene name -> lower-case override name

  bool parse(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr);

  int total_entries() const;
  const UiAudioEntry* resolve(std::string_view play_name, std::string_view scene_name = {}) const;
};

struct BackfireLevelTiming {
  double min_time_ms = 0, max_time_ms = 0;
  double min_norm_rpm = 0, max_norm_rpm = 0;
  double silence_weighting = 100;
  Param volume;
};

struct BackfireConfig {
  std::array<BackfireLevelTiming, 4> levels{};

  bool parse_timer(std::string_view xml, std::string* error = nullptr);
  bool parse_volume(std::string_view xml, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, std::string* error = nullptr);
};

// 6-point piecewise-linear 3D rolloff curve (SPEC-AUDIO-EVENTS Part 3).
struct RolloffCurve {
  float min_dist = 10.0f;
  float max_dist = 30.0f;
  float begin_fade_to_zero_dist = 70.0f;
  float fade_to_zero_dist = 100.0f;
  float vol_pct1 = 0.35f;  // AudioEngineConfig.xml customRolloffVolumePercentage1
  float vol_pct2 = 0.10f;  // AudioEngineConfig.xml customRolloffVolumePercentage2
  float vol_pct3 = 0.05f;  // AudioEngineConfig.xml customRolloffVolumePercentage3

  float eval(float distance_m, float fov_scale = 1.0f) const;
};

struct RolloffConfig {
  RolloffCurve intake_chuff{};
  RolloffCurve burble{};
  RolloffCurve backfire{};
  RolloffCurve chassis_intake{};
  RolloffCurve chassis_ambient{};
  RolloffCurve chassis_exhaust_l{};
  RolloffCurve chassis_exhaust_r{};

  void set_volume_percentages(float p1, float p2, float p3);
  bool parse(std::string_view xml, bool replay = false, std::string* error = nullptr);
  bool load(const std::filesystem::path& game_root, bool traffic = false, bool replay = false,
            std::string* error = nullptr);
};

// Replay camera FOV zoom scaling (SPEC-AUDIO-EVENTS Part 3):
// exact confirmed fov_ref = 0.78 rad (44.69 deg), listenerRolloffScalar = 0.45.
float replay_fov_rolloff_scale(float fov_rad, float fov_ref_rad = 0.78f, float listener_scalar = 0.45f);

// Converts SI collision impulse magnitude |J_SI| (N*s) to FH1 CollisionData
// MomentumDiff (physics mass in 100 kg units -> clamp(|J_SI| / 100.0, 0, 299)).
float collision_momentum_diff_from_si(float impulse_si_ns);

// Clamped 3D vector helper (position [-20000, 20000] m, velocity [-300, 300] m/s)
// and Doppler pitch factor (c = 340 m/s).
struct Vec3f {
  float x = 0, y = 0, z = 0;
};

Vec3f clamp_audio_position(Vec3f p);
Vec3f clamp_audio_velocity(Vec3f v);
float compute_doppler_pitch(Vec3f listener_pos, Vec3f listener_vel, Vec3f emitter_pos, Vec3f emitter_vel,
                            float doppler_factor = 1.0f);
// Computes equal-power stereo pan (L, R) from listener forward/right axes and emitter direction.
void compute_stereo_pan(Vec3f listener_pos, Vec3f listener_right, Vec3f emitter_pos, float& left, float& right);

// Confirmed Turbo BOV threshold rule (SPEC-AUDIO-EVENTS Part 2).
enum class BovVariant : uint8_t { kNone = 0, kLo, kHi };
BovVariant select_bov_variant(double turbo_psi);

}  // namespace audio
