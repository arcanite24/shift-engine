// FH1 Render Scenarios (media/renderscenarios.zip <DynamicRenderSettings>) XML parser.
#include "fh1data/render_scenarios.h"

#include <cstdlib>

#include "shift/core/string_utils.h"

namespace fh1 {
namespace {

bool parse_bool_val(float v) {
  return v > 0.5f;
}

bool parse_scalar(std::string_view raw, float& out) {
  const std::string t = shift::core::lower_ascii(shift::core::trim_ascii(raw));
  if (t.empty()) return false;
  if (t == "true" || t == "yes" || t == "on") {
    out = 1.0f;
    return true;
  }
  if (t == "false" || t == "no" || t == "off") {
    out = 0.0f;
    return true;
  }
  char* end = nullptr;
  const float val = std::strtof(t.c_str(), &end);
  if (end == t.c_str()) return false;
  out = val;
  return true;
}

void apply_patch(const std::unordered_map<std::string, float>& kv, RenderScenarioSettings& out) {
  for (const auto& [k, v] : kv) {
    if (k == "depthoffield")
      out.depth_of_field = parse_bool_val(v);
    else if (k == "motionblur")
      out.motion_blur = parse_bool_val(v);
    else if (k == "cardrawdriver")
      out.car_draw_driver = parse_bool_val(v);
    else if (k == "cardamage")
      out.car_damage = parse_bool_val(v);
    else if (k == "cardamagetextures")
      out.car_damage_textures = parse_bool_val(v);
    else if (k == "carkeeplod0")
      out.car_keep_lod0 = parse_bool_val(v);
    else if (k == "crowddraw" || k == "crowddraw3d")
      out.crowd_draw = parse_bool_val(v);
    else if (k == "softparticles")
      out.soft_particles = parse_bool_val(v);
    else if (k == "carlodtransdist")
      out.car_lod_trans_dist = v;
    else if (k == "particleratescale")
      out.particle_rate_scale = v;
    else if (k == "envmapfrequencyscale")
      out.env_map_freq_scale = v;
    else if (k == "exposureshiftscale")
      out.exposure_shift_scale = v;
  }
}

}  // namespace

bool RenderScenarioTable::parse_xml_entry(std::string_view scenario_name, std::string_view xml_text) {
  if (scenario_name.empty() || xml_text.empty()) return false;
  const std::string clean = shift::core::strip_xml_comments(xml_text);
  Patch patch{};
  size_t pos = 0u;
  while (pos < clean.size()) {
    const size_t lt = clean.find('<', pos);
    if (lt == std::string::npos) break;
    const size_t gt = clean.find('>', lt + 1u);
    if (gt == std::string::npos) break;
    pos = gt + 1u;
    if (lt + 1u >= gt || clean[lt + 1u] == '/' || clean[lt + 1u] == '?' || clean[lt + 1u] == '!') continue;
    std::string_view tag_body(clean.data() + lt + 1u, gt - lt - 1u);
    const bool self_closing = !tag_body.empty() && tag_body.back() == '/';
    const size_t sp = tag_body.find_first_of(" \t\r\n/");
    const std::string tag = shift::core::lower_ascii(sp == std::string_view::npos ? tag_body : tag_body.substr(0, sp));
    if (self_closing) {
      const size_t vpos = tag_body.find("value=");
      if (vpos != std::string_view::npos) {
        const size_t q0 = tag_body.find_first_of("\"'", vpos + 6u);
        const size_t q1 =
            (q0 != std::string_view::npos) ? tag_body.find(tag_body[q0], q0 + 1u) : std::string_view::npos;
        float fv = 0.0f;
        if (q1 != std::string_view::npos && parse_scalar(tag_body.substr(q0 + 1u, q1 - q0 - 1u), fv)) {
          patch.values[tag] = fv;
        }
      }
      continue;
    }
    const size_t end_lt = clean.find("</", pos);
    if (end_lt == std::string::npos) continue;
    const std::string_view inner(clean.data() + pos, end_lt - pos);
    if (inner.find('<') != std::string_view::npos) continue;
    float fv = 0.0f;
    if (parse_scalar(inner, fv)) patch.values[tag] = fv;
  }
  overrides_[shift::core::lower_ascii(scenario_name)] = std::move(patch);
  return true;
}

RenderScenarioSettings RenderScenarioTable::resolve(std::string_view scenario_name) const {
  RenderScenarioSettings out{};
  if (auto it = overrides_.find("global"); it != overrides_.end()) apply_patch(it->second.values, out);
  const std::string key = shift::core::lower_ascii(scenario_name);
  if (!key.empty() && key != "global") {
    if (auto it = overrides_.find(key); it != overrides_.end()) apply_patch(it->second.values, out);
  }
  return out;
}

}  // namespace fh1
