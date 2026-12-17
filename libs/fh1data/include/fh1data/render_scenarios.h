// FH1 Render Scenarios (media/renderscenarios.zip <DynamicRenderSettings>) XML parser.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace fh1 {

struct RenderScenarioSettings {
  bool depth_of_field = true;
  bool motion_blur = true;
  bool car_draw_driver = true;
  bool car_damage = true;
  bool car_damage_textures = true;
  bool car_keep_lod0 = false;
  bool crowd_draw = true;
  bool soft_particles = true;
  float car_lod_trans_dist = 1.0f;
  float particle_rate_scale = 1.0f;
  float env_map_freq_scale = 1.0f;
  float exposure_shift_scale = 1.0f;
};

class RenderScenarioTable {
 public:
  bool parse_xml_entry(std::string_view scenario_name, std::string_view xml_text);
  RenderScenarioSettings resolve(std::string_view scenario_name) const;
  size_t count() const { return overrides_.size(); }

 private:
  struct Patch {
    std::unordered_map<std::string, float> values;
  };
  std::unordered_map<std::string, Patch> overrides_;
};

}  // namespace fh1
