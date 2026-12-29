// Title-agnostic interior showroom / paint-shop studio lighting & post settings
// derived from retail TrackSettings.xml + staticcarcubemap.xpr (FH1 hub_room parity).
#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "world/tod.h"

namespace shift::vfs {
class VirtualFileSystem;
}

namespace carview {

struct PostSettings;

struct StudioInteriorLighting {
  std::array<float, 3> ambient{0.04f, 0.03f, 0.03f};
  std::array<float, 3> hemi_top{0.30f, 0.30f, 0.30f};
  std::array<float, 3> hemi_bottom{0.10f, 0.10f, 0.10f};
  std::array<float, 3> light_travel{0.0f, -1.0f, 0.0f};
  std::array<float, 3> car_key{0.63f, 0.63f, 0.63f};
  std::array<float, 3> world_key{0.0f, 0.0f, 0.0f};
  std::array<float, 3> cube_mean{0.42f, 0.42f, 0.44f};
  std::array<float, 3> ibl_ambient{1.45f, 1.45f, 1.48f};
  float ibl_ambient_scale = 4.8f;
  float ibl_ambient_saturation = 0.65f;
  bool dynamic_cubemap = false;

  bool has_filmic_tone = false;
  std::array<float, 6> hable{0.151f, 0.038f, 0.566f, 0.210f, 0.003f, 0.141f};
  float white = 1.50f;
  float exposure_ev = 0.75f;
  float exposure_min = -2.0f;
  float exposure_max = 2.0f;
  float desaturate = 0.92f;
  std::array<float, 3> luminance{0.2125f, 0.7154f, 0.0721f};
  float bloom_cutoff = 1.4f;
  float bloom_scale = 0.85f;
  std::array<float, 5> bloom_weights{0.3f, 0.2f, 0.2f, 0.2f, 0.5f};

  bool has_cubemap = false;
  bool parsed_xml = false;
};

// Parses TrackSettings.xml from the directory containing `cubemap_vpath` (when present in VFS).
bool parse_studio_track_settings_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view cubemap_vpath,
                                          StudioInteriorLighting& out);

// Computes linear RGB mean across 6 HDR cubemap faces and updates `out.ibl_ambient`.
void update_studio_cubemap_mean(const std::array<std::vector<std::array<float, 3>>, 6>& faces,
                                StudioInteriorLighting& out);

// Builds an interior TodState matching FH1 hub_room.cpp / drive_frame_render.cpp.
world::TodState build_studio_interior_tod(const StudioInteriorLighting& studio);

// Overrides studio world lighting with live guest auth lighting when active.
void apply_showroom_auth_lighting_override(const world::TodState* tod_state, world::TodState& eff_tod);

// Applies retail TrackSettings.xml filmic tone, exposure, and bloom for an active studio room.
void apply_studio_interior_post(const StudioInteriorLighting& studio, double cfg_exposure_given, PostSettings& ps);

// Registers/queries the active studio interior lighting for session_post.cpp.
void set_active_studio_interior_lighting(const StudioInteriorLighting* studio);
const StudioInteriorLighting* active_studio_interior_lighting();

}  // namespace carview
