#include "ui/ui4_scene_toolkit.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "hud_screen.h"
#include "shift/core/string_utils.h"
#include "ui/ui4_hud_widgets.h"

namespace carview {

namespace {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

void clean_grid_tile_guides(SceneScreen& sc, const SceneDraw& sd, int node) {
  const std::string_view nm = sd.object_name(node);
  if (nm == "Guides" || nm == "MessageCount" || nm == "JoinFriend" || nm == "Lock_USE_Small" ||
      nm.rfind("Locked_Tile", 0) == 0 || nm.rfind("Infographics_", 0) == 0) {
    sc.hide(node);
    return;
  }
  for (int c : sd.children_of(node)) clean_grid_tile_guides(sc, sd, c);
}

void bind_grid_tile_contents(SceneScreen& sc, const SceneDraw& sd, int node, const ui4kit::GridTileSpec& sp) {
  const std::string_view nm = sd.object_name(node);
  if (nm == "Guides" || nm == "MessageCount" || nm == "JoinFriend" || nm == "Lock_USE_Small" ||
      nm.rfind("Locked_Tile", 0) == 0 || nm.rfind("Infographics_", 0) == 0) {
    return;
  }
  if (nm == "White_BG") {
    if (!sp.bg_texture.empty()) {
      sc.show(node, 1.0f);
      sc.at(node).texture = sp.bg_texture;
      sc.at(node).tint = sp.bg_tint ? sp.bg_tint : ui::rgba(255, 255, 255, 255);
    } else if (sp.bg_tint != 0u) {
      sc.show(node, 1.0f);
      sc.at(node).tint = sp.bg_tint;
    } else {
      sc.show(node, 0.90f);
      sc.at(node).tint = ui::rgba(255, 255, 255, 232);
    }
  } else if (nm == "Button_Text") {
    ui4kit::bind_fitted_text(sc, node, sp.title, sp.max_title_w, sp.title_tint);
  } else if (nm == "Desc_Text") {
    if (sp.hide_desc || sp.desc.empty()) {
      sc.hide(node);
    } else {
      ui4kit::bind_fitted_text(sc, node, sp.desc, sp.max_title_w, sp.desc_tint);
    }
  }
  for (int c : sd.children_of(node)) bind_grid_tile_contents(sc, sd, c, sp);
}

int find_modal_option_bg(const SceneDraw& sd, int btn_node) {
  for (const char* cand : {"Pill01", "Rectangle", "White_BG", "BG"}) {
    if (const int n = ui4kit::find_child(sd, btn_node, cand); n >= 0) return n;
  }
  if (const int grp = ui4kit::find_child(sd, btn_node, "Group"); grp >= 0) {
    for (const char* cand : {"Pill01", "Rectangle", "White_BG", "BG"}) {
      if (const int n = ui4kit::find_child(sd, grp, cand); n >= 0) return n;
    }
  }
  return -1;
}

void bind_modal_common_nodes(SceneScreen& sc, const SceneDraw& sd, const ui4kit::ModalSpec& spec) {
  sc.bindings().fit_text = false;
  if (const int bg = sc.node("Background"); bg >= 0) sc.show(bg, std::min(spec.bg_alpha, 0.45f));
  sc.hide(sc.node("PLACEHOLDER"));
  if (spec.options.empty()) sc.hide(sc.node("Panel_bottom"));
  if (const int sp_box = sc.node("SpinnerBox"); sp_box >= 0) {
    if (spec.show_spinner) {
      ui4kit::show_subtree_raised(sc, sp_box, 1.0f);
      if (const int sp = ui4kit::find_child(sd, sp_box, "Spinner"); sp >= 0) {
        sc.at(sp).extra_angle = spec.spinner_angle_rad;
      }
    } else {
      sc.hide(sp_box);
    }
  }
  if (const int tb = sc.node("TitleBox"); tb >= 0) {
    ui4kit::show_subtree_raised(sc, tb, 1.0f);
    int tn = ui4kit::find_child(sd, tb, "Title");
    if (tn < 0) tn = ui4kit::find_first_text(sd, tb);
    if (tn >= 0) sc.text(tn, spec.title);
  }
  if (const int db = sc.node("DescriptionBox"); db >= 0) {
    ui4kit::show_subtree_raised(sc, db, 1.0f);
    int mn = ui4kit::find_child(sd, db, "Message");
    if (mn < 0) mn = ui4kit::find_first_text(sd, db);
    size_t line_count = 1u;
    if (mn >= 0) {
      const float box_w = sd.text_width(mn) > 40.0f ? sd.text_width(mn) : 340.0f;
      float wrap_width = box_w;
      if (spec.options.empty()) {
        if (const int panel = ui4kit::find_child(sd, db, "Panel"); panel >= 0) {
          const auto bounds = sd.rect(panel);
          const float margin = std::max(0.0f, sd.at(mn)[0] - bounds[0]);
          const float usable = bounds[2] - bounds[0] - 2.0f * margin;
          if (usable > 0.0f) wrap_width = std::min(wrap_width, usable);
        }
      }
      const std::string wrapped = sc.wrap(mn, spec.message, wrap_width);
      line_count = 1u + size_t(std::count(wrapped.begin(), wrapped.end(), '\n'));
      sc.text(mn, wrapped);
    }
    // Fit H_MESSAGE_POPUP DescriptionBox/Panel tightly to message height so no floating
    // empty dark box appears beneath short messages like LEAVING GARAGE.
    if (spec.options.empty()) {
      if (const int panel = ui4kit::find_child(sd, db, "Panel"); panel >= 0) {
        const auto rc = sd.rect(panel);
        const float tall = rc[3] - rc[1];
        const float shown = tall * 0.35f;
        const float want = 78.0f + 32.0f * float(line_count);
        if (shown > 1.0f) {
          const float sy = std::clamp(want / shown, 0.15f, 1.0f);
          sc.at(panel).stretch_y = sy;
          const float top_y = (mn >= 0) ? (sd.at(mn)[1] - 24.0f) : 318.0f;
          sc.at(panel).dy = top_y - (0.5f * (rc[1] + rc[3]) - 0.5f * sy * tall);
        }
      }
      if (const int mb = sc.node("MessageBox"); mb >= 0) {
        sc.hide(ui4kit::find_child(sd, mb, "Rectangle"));
      }
    }
  }
}

}  // namespace

// ---- Ui4SceneTimelineCache ----

SceneTimeline& Ui4SceneTimelineCache::acquire(std::string_view slot_key, const fh1::UiScene* scene,
                                              bool init_all_components) {
  Entry& entry = entries_[std::string(slot_key)];
  if (entry.scene != scene) {
    entry.scene = scene;
    entry.timeline.bind(scene, init_all_components);
  } else if (scene != nullptr && entry.timeline.scene() != scene) {
    entry.timeline.bind(scene, init_all_components);
  }
  return entry.timeline;
}

void Ui4SceneTimelineCache::reset_slot(std::string_view slot_key) {
  if (auto it = entries_.find(std::string(slot_key)); it != entries_.end()) {
    it->second.timeline.reset();
  }
}

void Ui4SceneTimelineCache::clear() {
  entries_.clear();
}

bool Ui4SceneTimelineCache::drive_slide(SceneScreen& sc, std::string_view slot_key, std::string_view slide_name,
                                        float dt_sec, uint32_t component, bool init_all_components, int apply_root) {
  if (!sc.ok() || !scene_timelines_enabled()) return false;
  const fh1::UiScene* raw = sc.scene().scene();
  SceneTimeline& tl = acquire(slot_key, raw, init_all_components);
  if (!tl.ok()) return false;
  if (!slide_name.empty() && raw->bgf.find_slide(component, slide_name) >= 0 && tl.slide(component) != slide_name) {
    (void)tl.go_to(component, slide_name);
  }
  if (dt_sec > 0.0f) tl.advance(std::clamp(dt_sec, 0.0f, 0.1f));
  if (apply_root >= 0) {
    tl.apply_subtree(sc.bindings(), sc.scene(), apply_root);
  } else {
    tl.apply(sc.bindings());
  }
  return true;
}

bool Ui4SceneTimelineCache::drive_node_slide(SceneScreen& sc, std::string_view slot_key, int comp_node,
                                             std::string_view slide_name, float dt_sec, int apply_root) {
  if (!sc.ok() || comp_node < 0 || !scene_timelines_enabled()) return false;
  const fh1::UiScene* raw = sc.scene().scene();
  SceneTimeline& tl = acquire(slot_key, raw, /*init_all_components=*/false);
  if (!tl.ok()) return false;
  const int item = tl.item_of_node(comp_node);
  if (item < 0) return false;
  const uint32_t comp = uint32_t(item);
  if (!slide_name.empty() && raw->bgf.find_slide(comp, slide_name) >= 0 && tl.slide(comp) != slide_name) {
    (void)tl.go_to(comp, slide_name);
  }
  if (dt_sec > 0.0f) tl.advance(std::clamp(dt_sec, 0.0f, 0.1f));
  tl.apply_subtree(sc.bindings(), sc.scene(), apply_root >= 0 ? apply_root : comp_node);
  return true;
}

int Ui4SceneTimelineCache::fire_event(SceneScreen& sc, std::string_view slot_key, std::string_view event_name,
                                      float dt_sec, int owner, bool init_all_components, int apply_root) {
  if (!sc.ok() || !scene_timelines_enabled()) return 0;
  SceneTimeline& tl = acquire(slot_key, sc.scene().scene(), init_all_components);
  if (!tl.ok()) return 0;
  const int fired = event_name.empty() ? 0 : tl.fire(event_name, owner);
  if (dt_sec > 0.0f) tl.advance(std::clamp(dt_sec, 0.0f, 0.1f));
  if (apply_root >= 0) {
    tl.apply_subtree(sc.bindings(), sc.scene(), apply_root);
  } else {
    tl.apply(sc.bindings());
  }
  return fired;
}

Ui4SceneTimelineCache& ui4_timeline_cache() {
  static Ui4SceneTimelineCache instance;
  return instance;
}

// ---- ui4kit helpers ----

namespace ui4kit {

int find_child(const SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  for (int c : sd.children_of(parent)) {
    if (sd.object_name(c) == name) return c;
  }
  return -1;
}

int find_child_ci(const SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  const std::string want = lower_ascii(name);
  for (int c : sd.children_of(parent)) {
    if (lower_ascii(sd.object_name(c)) == want) return c;
  }
  return -1;
}

int find_child_path(const SceneDraw& sd, int parent, std::string_view path) {
  int n = parent;
  while (n >= 0 && !path.empty()) {
    const size_t cut = path.find('/');
    n = find_child(sd, n, path.substr(0, cut));
    path = (cut == std::string_view::npos) ? std::string_view{} : path.substr(cut + 1);
  }
  return n;
}

int find_first_text(const SceneDraw& sd, int parent) {
  if (parent < 0 || !sd.scene()) return -1;
  const auto& sc = *sd.scene();
  for (int c : sd.children_of(parent)) {
    const int oi = sc.nodes[size_t(c)].object_index;
    if (oi >= 0 && size_t(oi) < sc.objects.size() && sc.objects[size_t(oi)].kind == fh1::UiObjectKind::kText) {
      return c;
    }
    if (const int nested = find_first_text(sd, c); nested >= 0) return nested;
  }
  return -1;
}

void show_subtree_raised(SceneScreen& sc, int node, float root_alpha) {
  if (node < 0) return;
  sc.show(node, root_alpha);
  const fh1::UiScene* raw = sc.scene().scene();
  std::function<void(int)> walk = [&](int cur) {
    for (int c : sc.scene().children_of(cur)) {
      if (raw && raw->nodes[size_t(c)].opacity <= 1e-4f) sc.at(c).alpha = 1.0f;
      walk(c);
    }
  };
  walk(node);
}

void hide_siblings_except(SceneScreen& sc, int parent, std::span<const int> keep_nodes) {
  const std::vector<int> kids = sc.scene().children_of(parent);
  for (int kid : kids) {
    const bool keep = std::find(keep_nodes.begin(), keep_nodes.end(), kid) != keep_nodes.end();
    if (!keep) sc.hide(kid);
  }
}

std::string clamp_text_width(const SceneDraw& sd, int node, std::string_view raw, float max_w) {
  if (node < 0 || max_w <= 16.0f || sd.measure(node, raw) <= max_w) return std::string(raw);
  std::string s(raw);
  while (s.size() > 3u) {
    s.pop_back();
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0u) == 0x80u) s.pop_back();
    if (sd.measure(node, s + "...") <= max_w) return s + "...";
  }
  return s.empty() ? std::string(raw) : (s + "...");
}

void bind_fitted_text(SceneScreen& sc, int node, std::string_view raw, float max_w, uint32_t tint, float min_scale) {
  if (node < 0) return;
  const SceneDraw& sd = sc.scene();
  sc.show(node, 1.0f);
  const float tw = sd.measure(node, raw);
  float sc_fit = 1.0f;
  if (max_w > 16.0f && tw > max_w && tw > 1.0f) {
    sc_fit = std::clamp(max_w / tw, std::clamp(min_scale, 0.35f, 1.0f), 1.0f);
    sc.at(node).scale = sc_fit;
  }
  const std::string out = (max_w > 16.0f && tw * sc_fit > max_w + 1.0f)
                              ? clamp_text_width(sd, node, raw, (max_w / sc_fit) + 1.0f)
                              : std::string(raw);
  sc.text(node, out);
  if (tint != 0u) sc.at(node).tint = tint;
}

bool emit_scene_hit(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, int node, uint32_t group, int index,
                    float dx_canvas, float dy_canvas, float stretch_x) {
  std::array<float, 4> r{};
  if (!scene_node_cropped_rect(sd, node, r)) return false;
  float x0 = r[0] + dx_canvas;
  float y0 = r[1] + dy_canvas;
  float x1 = r[2] + dx_canvas;
  float y1 = r[3] + dy_canvas;
  if (std::fabs(stretch_x - 1.0f) > 1e-3f) {
    const float cx = 0.5f * (x0 + x1);
    const float hw = 0.5f * (x1 - x0) * stretch_x;
    x0 = cx - hw;
    x1 = cx + hw;
  }
  if (x1 <= x0 + 1.0f || y1 <= y0 + 1.0f) return false;
  out_ui.add_hit(f.x(x0), f.y(y0), f.x(x1), f.y(y1), group, index);
  return true;
}

std::string controller_button_texture_key(std::string_view button) {
  const std::string up = upper_ascii(button);
  if (up == "A") return "CONTROLLER/A_BUTTON";
  if (up == "B") return "CONTROLLER/B_BUTTON";
  if (up == "X") return "CONTROLLER/X_BUTTON";
  if (up == "Y") return "CONTROLLER/Y_BUTTON";
  if (up == "LB") return "CONTROLLER/LBUMPER";
  if (up == "RB") return "CONTROLLER/RBUMPER";
  if (up == "LT") return "CONTROLLER/LTRIGGER";
  if (up == "RT") return "CONTROLLER/RTRIGGER";
  if (up == "START") return "CONTROLLER/START_BUTTON";
  if (up == "BACK" || up == "VIEW") return "CONTROLLER/BACK_BUTTON";
  if (up == "LS" || up == "LSTICK") return "CONTROLLER/L_THUMBSTICK";
  if (up == "RS" || up == "RSTICK") return "CONTROLLER/RTHUMBSTICK";
  if (up == "DPAD") return "CONTROLLER/D_PAD";
  return "CONTROLLER/A_BUTTON";
}

int bind_scene_button_bar(SceneScreen& sc, int button_bar_node, std::span<const ButtonPrompt> prompts,
                          std::vector<ButtonHitSlot>* out_hit_slots, bool show_grad) {
  if (button_bar_node < 0) return 0;
  const SceneDraw& sd = sc.scene();
  sc.show(button_bar_node, 1.0f);
  if (const int grad = find_child(sd, button_bar_node, "ButtonGrad"); grad >= 0) {
    if (show_grad)
      sc.show(grad, 1.0f);
    else
      sc.hide(grad);
  }
  const int btns = find_child(sd, button_bar_node, "Buttons");
  if (btns < 0) return 0;
  sc.show(btns, 1.0f);
  if (const int stacker = find_child(sd, btns, "Stacker"); stacker >= 0) sc.show(stacker, 1.0f);

  // Anchor to HelpButton0's real BSG canvas X so our strip locks to retail spacing.
  const int hb0 = sd.find("HelpButton0", btns);
  const int logo0 = (hb0 >= 0) ? sd.find("BUTTON_LOGO", hb0) : -1;
  const int txt0 = (hb0 >= 0) ? sd.find("Text_BUTTON", hb0) : -1;
  float cursor_x = 76.0f;
  if (logo0 >= 0 && sd.rect(logo0)[0] > 8.0f && sd.rect(logo0)[0] < 320.0f) {
    cursor_x = sd.rect(logo0)[0];
  } else if (hb0 >= 0 && sd.at(hb0)[0] > 8.0f && sd.at(hb0)[0] < 320.0f) {
    cursor_x = sd.at(hb0)[0];
  }
  float icon_gap = 7.0f;
  if (logo0 >= 0 && txt0 >= 0) {
    const float raw_gap = sd.at(txt0)[0] - sd.rect(logo0)[2];
    if (raw_gap >= 3.0f && raw_gap <= 18.0f) icon_gap = raw_gap;
  }

  int bound = 0;
  for (int i = 0; i < 7; ++i) {
    const int hb = sd.find("HelpButton" + std::to_string(i), btns);
    if (hb < 0) continue;
    if (size_t(bound) >= prompts.size()) {
      sc.hide(hb);
      continue;
    }
    const auto& pr = prompts[size_t(bound)];
    if (pr.label.empty()) {
      sc.hide(hb);
      ++bound;
      continue;
    }
    show_subtree_raised(sc, hb, 1.0f);
    const int lm = sd.find("LeftMarker", hb);
    if (lm >= 0) sc.show(lm, 1.0f);
    const int logo = sd.find("BUTTON_LOGO", hb);
    const int txt = sd.find("Text_BUTTON", hb);
    if (logo >= 0) {
      sc.show(logo, 1.0f);
      sc.at(logo).texture = controller_button_texture_key(pr.button);
    }
    const float base_x = (logo >= 0) ? sd.rect(logo)[0] : sd.at(hb)[0];
    const float dx = cursor_x - base_x;
    sc.at(hb).dx = dx;
    float item_w = 96.0f;
    if (txt >= 0) {
      sc.show(txt, 1.0f);
      sc.at(txt).tint = ui::rgba(246, 248, 252, 255);
      sc.text(txt, pr.label);
      const float logo_w = (logo >= 0) ? std::max(18.0f, sd.rect(logo)[2] - sd.rect(logo)[0]) : 22.0f;
      const float text_w = sd.measure(txt, pr.label);
      const float cur_txt_x = sd.at(txt)[0] + dx;
      const float want_txt_x = cursor_x + logo_w + icon_gap;
      sc.at(txt).dx = want_txt_x - cur_txt_x;
      item_w = logo_w + icon_gap + text_w;
    }
    if (out_hit_slots && logo >= 0) {
      const auto rect = sd.rect(logo);
      if (rect[3] > rect[1])
        out_hit_slots->push_back({{cursor_x - 4.0f, rect[1] - 4.0f, cursor_x + item_w + 4.0f, rect[3] + 4.0f}, bound});
    }
    cursor_x += item_w + 22.0f;
    ++bound;
  }
  return bound;
}

bool draw_retail_button_bar_scene(ui::List& out_ui, float fw, float fh, std::span<const ButtonPrompt> prompts,
                                  uint32_t hit_group, bool show_grad) {
  if (prompts.empty()) return false;
  SceneScreen sc("BUTTON_BAR_SCENE");
  if (!sc.ok()) return false;
  sc.bindings().fit_text = false;
  std::vector<ButtonHitSlot> hit_slots;
  const int bb = sc.node("ButtonBar");
  if (bind_scene_button_bar(sc, bb, prompts, &hit_slots, show_grad) <= 0) return false;
  const float s = fh / 720.0f;
  const SceneFrame f = hud_frame(HudAnchor::kBottomLeft, fw, fh, s);
  const int drawn = sc.draw(out_ui, f, bb);
  for (const auto& [rect, index] : hit_slots) {
    out_ui.add_hit(f.x(rect[0]), f.y(rect[1]), f.x(rect[2]), f.y(rect[3]), hit_group, index);
  }
  return drawn > 0;
}

bool draw_retail_saving_spinner(ui::List& out_ui, std::string_view label, double anim_time_s, float alpha, float fw,
                                float fh, bool fullscreen_dark) {
  const float a = std::clamp(alpha, 0.0f, 1.0f);
  if (a <= 0.01f) return false;
  if (fullscreen_dark) out_ui.rect(0.0f, 0.0f, fw, fh, ui::rgba(4, 6, 10, uint8_t(a * 255.0f)));
  SceneScreen sc("035_D_LOADING");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  sc.bindings().opacity = a;
  sc.hide(sc.node("TitleTape"));
  sc.hide(sc.node("COMPONENT_PROGRESS_BAR"));
  sc.hide(sc.node("TEXT_MESSAGE_TITLE"));
  if (!fullscreen_dark) sc.hide(sc.node("Vignette"));
  const int info = sc.node("Info");
  if (info < 0) return false;
  show_subtree_raised(sc, info, 1.0f);
  const int sp = find_child(sd, info, "Spinner");
  const int spin = find_child(sd, sp, "LoadSpinner");
  const int txt = find_child(sd, info, "TEXT_LOADING");
  const float sx = (spin >= 0) ? sd.at(spin)[0] : 1196.0f;
  const float sy = (spin >= 0) ? sd.at(spin)[1] : 654.0f;
  // TEXT_LOADING in 035_D_LOADING is right-aligned to the left of LoadSpinner (bottom-right).
  sc.at(info).dx = 1196.0f - sx;
  sc.at(info).dy = 654.0f - sy;
  if (spin >= 0) sc.at(spin).extra_angle = -float(anim_time_s * 5.2);
  if (txt >= 0) {
    sc.show(txt, 1.0f);
    sc.text(txt, std::string(label));
    sc.at(txt).dx = (sx - 28.0f) - sd.at(txt)[0];
    sc.at(txt).dy = sy - sd.at(txt)[1];
  }
  return sc.draw(out_ui, f, info) > 0;
}

bool draw_retail_message_modal(ui::List& out_ui, const ModalSpec& spec, float fw, float fh, float dt_sec) {
  const bool has_options = !spec.options.empty();
  SceneScreen sc(has_options ? "Anth_MESSAGE_OPTIONS_POPUP" : "H_MESSAGE_POPUP");
  if (!sc.ok() && has_options) sc = SceneScreen("H_MESSAGE_POPUP");
  if (!sc.ok()) return false;

  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  (void)ui4_timeline_cache().drive_slide(sc, std::string("modal:") + sc.name(), "SHOW", dt_sec, 0u, false);
  bind_modal_common_nodes(sc, sd, spec);

  std::vector<int> opt_nodes;
  if (has_options) {
    const int sel = std::clamp(spec.selected_option, 0, int(spec.options.size()) - 1);
    for (int i = 0; i < 5; ++i) {
      const int bn = sc.node("BUTTON_" + std::to_string(i + 1));
      if (bn < 0) continue;
      if (size_t(i) >= spec.options.size()) {
        sc.hide(bn);
        continue;
      }
      show_subtree_raised(sc, bn, 1.0f);
      const bool focused = (i == sel);
      if (const int bg = find_modal_option_bg(sd, bn); bg >= 0) {
        sc.show(bg, 1.0f);
        sc.at(bg).tint = focused ? spec.selected_tint : spec.unselected_tint;
      }
      if (const int sh = find_child(sd, bn, "Shadow"); sh >= 0) sc.show(sh, focused ? 0.85f : 0.35f);
      if (const int tn = find_first_text(sd, bn); tn >= 0) {
        sc.show(tn, 1.0f);
        sc.text(tn, spec.options[size_t(i)]);
        sc.at(tn).tint = focused ? spec.selected_text_tint : spec.unselected_text_tint;
      }
      opt_nodes.push_back(bn);
    }
    sc.hide(sc.node("NAV_POSITION_INDICATOR"));
  }

  sc.hide(sc.node("ButtonBar"));
  out_ui.fullscreen_backdrop(0.0f, 0.0f, fw, fh, ui::rgba(8, 12, 18, 178));
  const int drawn = sc.draw(out_ui, f);
  for (size_t i = 0; i < opt_nodes.size(); ++i) {
    (void)emit_scene_hit(out_ui, sd, f, opt_nodes[i], ui::kHitRow, int(i));
  }
  if (spec.draw_footer && !spec.prompts.empty()) {
    (void)draw_retail_button_bar_scene(out_ui, fw, fh, spec.prompts, ui4::kHitButton, /*show_grad=*/false);
  }
  return drawn > 0;
}

bool draw_retail_popup_menu(ui::List& out_ui, const ModalSpec& spec, float fw, float fh, float dt_sec) {
  SceneScreen sc("H_POPUP_MENU");
  if (!sc.ok()) return draw_retail_message_modal(out_ui, spec, fw, fh, dt_sec);

  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  (void)ui4_timeline_cache().drive_slide(sc, "modal:H_POPUP_MENU", "SHOW", dt_sec, 0u, false);
  bind_modal_common_nodes(sc, sd, spec);
  sc.hide(sc.node("ScrollBar"));
  sc.hide(sc.node("NAV_POSITION_INDICATOR"));

  std::vector<int> opt_nodes;
  const int opts_root = sc.node("Options");
  const int sel = spec.options.empty() ? 0 : std::clamp(spec.selected_option, 0, int(spec.options.size()) - 1);
  for (int i = 0; i < 6; ++i) {
    const std::string bname = "Button" + std::to_string(i);
    const int bn = (opts_root >= 0) ? find_child(sd, opts_root, bname) : sc.node(bname);
    if (bn < 0) continue;
    if (size_t(i) >= spec.options.size()) {
      sc.hide(bn);
      continue;
    }
    show_subtree_raised(sc, bn, 1.0f);
    const bool focused = (i == sel);
    if (const int bg = find_modal_option_bg(sd, bn); bg >= 0) {
      sc.show(bg, 1.0f);
      sc.at(bg).tint = focused ? spec.selected_tint : spec.unselected_tint;
    }
    if (const int sh = find_child(sd, bn, "Shadow"); sh >= 0) sc.show(sh, focused ? 0.85f : 0.35f);
    int tn = find_child(sd, bn, "TEXT_BUTTON");
    if (tn < 0) tn = find_first_text(sd, bn);
    if (tn >= 0) {
      sc.show(tn, 1.0f);
      sc.text(tn, spec.options[size_t(i)]);
      sc.at(tn).tint = focused ? spec.selected_text_tint : spec.unselected_text_tint;
    }
    opt_nodes.push_back(bn);
  }

  sc.hide(sc.node("ButtonBar"));
  out_ui.fullscreen_backdrop(0.0f, 0.0f, fw, fh, ui::rgba(8, 12, 18, 178));
  const int drawn = sc.draw(out_ui, f);
  for (size_t i = 0; i < opt_nodes.size(); ++i) {
    (void)emit_scene_hit(out_ui, sd, f, opt_nodes[i], ui::kHitRow, int(i));
  }
  if (spec.draw_footer && !spec.prompts.empty()) {
    (void)draw_retail_button_bar_scene(out_ui, fw, fh, spec.prompts, ui4::kHitButton, /*show_grad=*/false);
  }
  return drawn > 0;
}

bool bind_retail_grid_menu(SceneScreen& sc, const GridMenuConfig& cfg, std::vector<int>* out_tile_nodes) {
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;

  sc.show(sc.node("BG_Fade"), cfg.bg_fade_alpha);
  sc.hide(sc.node("Multiplayer_Timer"));
  sc.hide(sc.node("PopupTimeGroup"));
  sc.hide(sc.node("EndOfRaceCountdown"));
  sc.hide(sc.node("ScreenTitle"));
  if (!cfg.show_player_bar) sc.hide(sc.node("PlayerBar"));

  const int gm_root = sc.node("Grid_Menu");
  const int gm_parent = find_child(sd, gm_root, "Group");
  const int gm1 =
      (gm_parent >= 0) ? find_child(sd, gm_parent, "Grid_Menu_01") : find_child(sd, gm_root, "Grid_Menu_01");
  if (gm1 < 0) return false;
  // Hide sibling alternate menus (e.g. Anth_RaceMenu's IE_Menu, or extra Grid_Menu_02..05 pages).
  if (gm_parent >= 0) {
    const std::array<int, 1> keep = {gm1};
    hide_siblings_except(sc, gm_parent, keep);
  }
  sc.show(gm1, 1.0f);
  sc.hide(find_child(sd, gm_root, "Guides"));
  sc.hide(find_child(sd, gm1, "Guides"));

  if (const int tt_root = find_child(sd, gm1, "TitleTape"); tt_root >= 0) {
    if (const int tt = find_child(sd, tt_root, "Group"); tt >= 0) {
      const int tt_prev = find_child(sd, tt, "TitleTapeText_Previous");
      const int tt_main = find_child(sd, tt, "TitleTapeText");
      if (cfg.title_prefix.empty()) {
        sc.hide(tt_prev);
        sc.text(tt_main, cfg.title_main);
        if (tt_prev >= 0 && tt_main >= 0) sc.at(tt_main).dx = sd.at(tt_prev)[0] - sd.at(tt_main)[0];
      } else {
        sc.show(tt_prev, 1.0f);
        sc.text(tt_prev, cfg.title_prefix);
        sc.show(tt_main, 1.0f);
        sc.text(tt_main, cfg.title_main);
        if (tt_prev >= 0 && tt_main >= 0) {
          const float pw = sd.measure(tt_prev, cfg.title_prefix);
          sc.at(tt_main).dx = (sd.at(tt_prev)[0] + pw + 12.0f) - sd.at(tt_main)[0];
        }
      }
      ui4hud::fit_title_tape(sc, tt_root, cfg.title_main);
    }
  }

  const int grp = find_child(sd, gm1, "Group");
  const std::vector<int> btns = (grp >= 0) ? sd.children_of(grp) : sd.children_of(gm1);
  if (out_tile_nodes) out_tile_nodes->clear();

  size_t tile_idx = 0u;
  for (int btn : btns) {
    const std::string_view nm = sd.object_name(btn);
    if (nm == "TitleTape") continue;
    if (nm == "Guides") {
      sc.hide(btn);
      continue;
    }
    if (tile_idx >= cfg.tiles.size()) {
      sc.hide(btn);
      continue;
    }
    sc.show(btn, 1.0f);
    clean_grid_tile_guides(sc, sd, btn);
    const bool sel = (int(tile_idx) == cfg.selected_tile);
    if (const int hl = find_child(sd, btn, "Orange_HL"); hl >= 0) {
      if (sel) {
        sc.show(hl, 1.0f);
        sc.at(hl).tint = cfg.highlight_tint;
        // Snap Orange_HL onto the focused tile's bottom edge when its raw BSG rest pose lies off-tile.
        int bg = find_child(sd, btn, "White_BG");
        if (bg < 0) bg = sd.find("TicketImage", btn);
        if (bg >= 0) {
          const auto br = sd.rect(bg);
          const auto hr = sd.rect(hl);
          const bool needs_snap = (hr[0] < br[0] - 8.0f || hr[2] > br[2] + 8.0f || hr[1] < br[1] - 8.0f ||
                                   hr[3] > br[3] + 8.0f || std::fabs(hr[3] - br[3]) > 14.0f);
          if (needs_snap && br[2] > br[0] + 8.0f && hr[2] > hr[0] + 1.0f) {
            const float hl_h = std::clamp(hr[3] - hr[1], 4.0f, 12.0f);
            sc.at(hl).stretch_x = (br[2] - br[0]) / (hr[2] - hr[0]);
            sc.at(hl).dx = 0.5f * (br[0] + br[2]) - 0.5f * (hr[0] + hr[2]);
            sc.at(hl).dy = (br[3] - hl_h) - hr[1];
          }
        }
      } else {
        sc.hide(hl);
      }
    }
    if (const int sh = find_child(sd, btn, "Shadow"); sh >= 0) sc.show(sh, sel ? 0.85f : 0.40f);
    bind_grid_tile_contents(sc, sd, btn, cfg.tiles[tile_idx]);
    // Keep tall-card titles aligned near the top of the card (e.g. Anth_Garage / Upgrades),
    // skipping half-height photo tiles whose hidden White_BG spans a full double-tall slot.
    if (const int bg = find_child(sd, btn, "White_BG");
        bg >= 0 && sd.find("Pause_Home_Online", btn) < 0 && sd.find("Hub_OnlineRoadtrip_372x183", btn) < 0) {
      const auto br = sd.rect(bg);
      const int bt = sd.find("Button_Text", btn);
      if (bt >= 0 && (br[3] - br[1]) > 280.0f && sd.at(bt)[1] > br[1] + 90.0f) {
        sc.at(bt).dy = (br[1] + 28.0f) - sd.at(bt)[1];
      }
    }
    if (out_tile_nodes) out_tile_nodes->push_back(btn);
    ++tile_idx;
  }
  return tile_idx > 0u;
}

void emit_grid_menu_hits(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, std::span<const int> tile_nodes,
                         std::span<const GridTileSpec> tiles) {
  const size_t n = std::min(tile_nodes.size(), tiles.size());
  for (size_t i = 0; i < n; ++i) {
    const int idx = (tiles[i].hit_index >= 0) ? tiles[i].hit_index : int(i);
    (void)emit_scene_hit(out_ui, sd, f, tile_nodes[i], ui::kHitRow, idx);
  }
}

float animated_node_y(SceneScreen& sc, int node) {
  const SceneDraw& sd = sc.scene();
  const fh1::UiScene* raw = sd.scene();
  if (!raw || node < 0 || size_t(node) >= raw->nodes.size()) return 0.0f;
  std::vector<int> chain;
  for (int cur = node; cur >= 0 && size_t(cur) < raw->nodes.size(); cur = raw->nodes[size_t(cur)].parent)
    chain.push_back(cur);
  SceneAnimMap m{};
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    const auto ait = sc.bindings().anim.find(*it);
    if (ait == sc.bindings().anim.end()) continue;
    const NodeAnim& an = ait->second;
    if (an.dx == 0.0f && an.dy == 0.0f && an.sx == 1.0f && an.sy == 1.0f) continue;
    const auto c = sd.at(*it), p = m.apply(c[0], c[1]);
    const float ax = m.ax * an.sx, ay = m.ay * an.sy;
    m = {ax, ay, p[0] + m.ax * an.dx - ax * c[0], p[1] + m.ay * an.dy - ay * c[1]};
  }
  return m.apply(sd.at(node)[0], sd.at(node)[1])[1];
}

}  // namespace ui4kit
}  // namespace carview
