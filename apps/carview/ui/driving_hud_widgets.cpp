#include "ui/driving_hud_widgets.h"

#include <algorithm>
#include <string>
#include <vector>

#include "shift/core/string_utils.h"

namespace carview {
namespace {

void bind_radio_pill(SceneScreen& sc, int parent, std::string_view text, uint32_t tint) {
  if (parent < 0) return;
  if (text.empty()) {
    sc.hide(parent);
    return;
  }
  sc.show(parent);
  const int text_node = sc.node("Text", parent);
  const int bar = sc.node("Bar", parent);
  if (text_node < 0) return;
  sc.show(text_node);
  sc.text(text_node, std::string(text));
  if (bar < 0) return;
  const auto& sd = sc.scene();
  const float text_width = sd.measure(text_node, text);
  const auto bounds = sd.rect(bar);
  sc.show(bar);
  auto& ov = sc.at(bar);
  ov.dx = sd.at(text_node)[0] - text_width - 18.0f - bounds[0];
  ov.visible_width = std::clamp(text_width + 32.0f, 80.0f, std::max(80.0f, bounds[2] - bounds[0]));
  ov.tint = tint;
}

std::string_view logo_stem(std::string_view name) {
  const auto slash = name.find_last_of("/\\");
  if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
  if (shift::core::iends_with_ascii(name, ".xds")) name.remove_suffix(4);
  return name;
}

void bind_station_logo(SceneScreen& sc, int logos, int off, std::string_view logo, bool reuse_first_logo) {
  const auto& sd = sc.scene();
  int match = -1;
  int fallback = -1;
  const auto stem = logo_stem(logo);
  for (int child : sd.children_of(logos)) {
    sc.hide(child);
    if (child == off || stem.empty() || match >= 0) continue;
    std::vector<int> search{child};
    for (size_t i = 0; i < search.size(); ++i) {
      const int node = search[i];
      const auto texture = sd.texture_key_of(node);
      if (fallback < 0 && !texture.empty()) fallback = node;
      if (!reuse_first_logo && !texture.empty() &&
          (shift::core::iequals_ascii(logo_stem(texture), stem) ||
           shift::core::iequals_ascii(sd.object_name(node), stem))) {
        match = node;
        break;
      }
      for (int desc : sd.children_of(node)) search.push_back(desc);
    }
  }

  if (match < 0 && !logo.empty() && logo.find('/') != std::string_view::npos && fallback >= 0) {
    match = fallback;
    sc.at(match).texture = std::string(logo);
  }
  for (int node = match; node >= 0 && node != logos; node = sd.scene()->nodes[size_t(node)].parent) {
    sc.show(node);
  }
}

float keep_inside(float min_edge, float max_edge, float extent, float inset) {
  const float upper_shift = extent - inset - max_edge;
  const float lower_shift = inset - min_edge;
  return std::clamp(0.0f, lower_shift, std::max(lower_shift, upper_shift));
}

}  // namespace

bool render_radio_hud(ui::List& out, const RadioHudWidgetSpec& spec, float width, float height) {
  if (spec.alpha <= 0.005f) return false;
  SceneScreen sc("H_RADIO_ONLY");
  const int root = sc.node("RadioStation");
  if (root < 0) return false;
  const int complete = sc.node("CompleteElement", root);
  const int content = complete >= 0 ? sc.node("Content", complete) : -1;
  if (content < 0) return false;
  sc.bindings().fit_text = false;
  sc.bindings().opacity = spec.alpha;
  for (int node : {root, complete, content}) sc.show(node);
  const int logos = sc.node("RSLogos", content);
  if (logos >= 0) {
    sc.show(logos);
    const int off = sc.node("RadioOffIcon", logos);
    bind_station_logo(sc, logos, off, spec.off ? std::string_view{} : spec.logo, spec.reuse_first_logo);
    if (spec.off) bind_radio_pill(sc, off, spec.title, ui4::kPillGrey);
  }
  bind_radio_pill(sc, sc.node("Track", content), spec.off ? std::string_view{} : spec.title, ui4::kPillGrey);
  bind_radio_pill(sc, sc.node("Artist", content), spec.off ? std::string_view{} : spec.artist, spec.artist_tint);
  return sc.draw(out, SceneScreen::frame(width, height), root) > 0;
}

void bind_objective_line(SceneScreen& scene, int line, std::string_view text, bool show_icon) {
  if (line < 0) return;
  if (text.empty()) {
    scene.hide(line);
    return;
  }
  scene.show(line);
  const int bar = scene.node("Bar", line);
  if (bar < 0) return;
  scene.show(bar);
  if (const int icon = scene.node("Icon", bar); show_icon)
    scene.show(icon);
  else
    scene.hide(icon);
  if (const int node = scene.node("Text", bar); node >= 0) {
    scene.show(node);
    scene.text(node, std::string(text));
  }
}

bool draw_safe_objective(SceneScreen& scene, ui::List& out, SceneFrame frame, int root, float width, float height) {
  thread_local ui::List measured;
  measured.clear();
  if (scene.draw(measured, frame, root) == 0 || measured.empty()) return false;
  const auto items = measured.items();
  std::array<float, 4> bounds{items.front().rect[0], items.front().rect[1], items.front().rect[2],
                              items.front().rect[3]};
  for (const auto& item : items.subspan(1)) {
    bounds[0] = std::min(bounds[0], item.rect[0]);
    bounds[1] = std::min(bounds[1], item.rect[1]);
    bounds[2] = std::max(bounds[2], item.rect[2]);
    bounds[3] = std::max(bounds[3], item.rect[3]);
  }
  const float safe_inset = 24.0f * frame.s;
  frame.ox += keep_inside(bounds[0], bounds[2], width, safe_inset);
  frame.oy += keep_inside(bounds[1], bounds[3], height, safe_inset);
  return scene.draw(out, frame, root) > 0;
}

}  // namespace carview
