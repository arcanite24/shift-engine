#include "scene_screen.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <system_error>

#include "fh1data/db_parity_tables.h"
#include "fh1data/stringtables.h"
#include "game_hud.h"
#include "scene_timeline.h"

namespace carview {

uint32_t string_key(const StringRef& ref) {
  const uint16_t id = ref.id.empty() ? ref.raw : fh1::string_hash(ref.id);
  return uint32_t(fh1::string_hash(ref.table)) << 16 | id;
}

std::optional<std::string> lookup(const StringRef& ref) {
  const std::string key = "_&" + std::to_string(string_key(ref));
  std::string t = game_text_raw(key);
  if (t.empty() || t == key) return std::nullopt;
  // Strip the markup as game_text() does, but keep the "{0}".."{9}" format
  // slots for format1().
  auto swap_all = [&t](const std::string& from, const std::string& to) {
    for (size_t p = t.find(from); p != std::string::npos; p = t.find(from, p + to.size())) t.replace(p, from.size(), to);
  };
  for (char d = '0'; d <= '9'; ++d) swap_all({'{', d, '}'}, {'\x01', d, '\x02'});
  t = strip_ui_inline_tags(std::move(t));
  for (char d = '0'; d <= '9'; ++d) swap_all({'\x01', d, '\x02'}, {'{', d, '}'});
  return t;
}

std::string text_of(const StringRef& ref) {
  if (ref.engine_label) return std::string(ref.fallback);
  if (auto t = lookup(ref)) return *t;
  return std::string(ref.fallback);
}

std::string format1(std::string_view fmt, std::string_view arg0) {
  std::string out(fmt);
  if (auto p = out.find("{0}"); p != std::string::npos) out.replace(p, 3, arg0);
  return out;
}

std::string_view ui_play_name(UiEvent e) {
  switch (e) {
    case UiEvent::kOpen: return "Pause";
    case UiEvent::kClose: return "UnPause";
    case UiEvent::kMove: return "Vscroll";
    case UiEvent::kAccept: return "Accept";
    case UiEvent::kBack: return "Cancel";
    case UiEvent::kDeny: return "DenyAccess";
  }
  return {};
}

int wrap_row(int selected, int by, int count) {
  if (count <= 0) return 0;
  return ((selected + by) % count + count) % count;
}

int window_first(int selected, int count, int window) {
  if (window <= 0 || count <= window) return 0;
  return std::clamp(selected - window / 2, 0, count - window);
}

SceneScreen::SceneScreen(std::string_view scene_name, bool turn)
    : name_(scene_name), draw_(resolve_scene_draw(name_, turn)) {}

int SceneScreen::node(std::string_view path, int under) const {
  if (!draw_.ok()) return -1;
  if (path.find('/') != std::string_view::npos) return draw_.find_path(path, under);
  return draw_.find(path, under);
}

bool SceneScreen::text(int n, std::string s) {
  if (n < 0) return false;
  at(n).text = std::move(s);
  return true;
}

bool SceneScreen::hide(int n) {
  if (n < 0) return false;
  at(n).visible = false;
  return true;
}

bool SceneScreen::show(int n, float alpha) {
  if (n < 0) return false;
  at(n).visible = true;
  at(n).alpha = alpha;
  return true;
}

std::string SceneScreen::wrap(int n, std::string_view s, float width) const {
  if (n < 0) return std::string(s);
  const float box = width > 0.0f ? width : draw_.text_width(n);
  if (box <= 0.0f) return std::string(s);
  std::string out, line;
  size_t i = 0;
  while (i <= s.size()) {
    const size_t end = std::min(s.find_first_of(" \n", i), s.size());
    const std::string_view word = s.substr(i, end - i);
    const std::string next = line.empty() ? std::string(word) : line + " " + std::string(word);
    if (!line.empty() && draw_.measure(n, next) > box) {
      out += line + "\n";
      line = std::string(word);
    } else {
      line = next;
    }
    if (end < s.size() && s[end] == '\n') out += line + "\n", line.clear();
    i = end + 1;
  }
  return out + line;
}

SceneFrame SceneScreen::frame(float w, float h) {
  const float s = std::min(w / 1280.0f, h / 720.0f);
  return {0.5f * w - 640.0f * s, 0.5f * h - 360.0f * s, s, w, h};
}

namespace {

bool is_backdrop_node_name(std::string_view nm) {
  return nm == "BG_Fade" || nm == "Background" || nm == "Dimmer" || nm == "BG" || nm == "Fade" || nm == "Black" ||
         nm == "BlackOut" || nm == "Vignette" || nm == "BG_Noise" || nm == "BG_Noise2";
}

void expand_non_16x9_backdrops(const SceneDraw& draw, const SceneFrame& f, SceneBindings& b) {
  const fh1::UiScene* raw = draw.scene();
  if (!raw || f.s <= 1e-4f || f.vp_w <= 0.0f || f.vp_h <= 0.0f) return;
  const float req_sx = std::max(1.0f, f.vp_w / (1280.0f * f.s));
  const float req_sy = std::max(1.0f, f.vp_h / (720.0f * f.s));
  if (req_sx <= 1.002f && req_sy <= 1.002f) return;
  const float cover = std::max(req_sx, req_sy);

  for (size_t i = 0; i < raw->nodes.size(); ++i) {
    const fh1::UiNode& n = raw->nodes[i];
    if (n.object_index < 0 || size_t(n.object_index) >= raw->objects.size()) continue;
    if (raw->objects[size_t(n.object_index)].kind != fh1::UiObjectKind::kModel) continue;
    const auto it_id = b.by_node.find(int(i));
    if (it_id != b.by_node.end() && it_id->second.visible.has_value() && !*it_id->second.visible) continue;
    const std::string_view nm = draw.object_name(int(i));
    const auto r = draw.rect(int(i));
    const float rw = r[2] - r[0];
    const float rh = r[3] - r[1];
    const bool covers_canvas = (rw >= 1240.0f && rh >= 690.0f && r[0] <= 24.0f && r[1] <= 24.0f);
    const bool is_full_width_grad = (nm == "ButtonGrad" && rw >= 1240.0f && r[0] <= 24.0f);
    if (is_full_width_grad) {
      b.by_node[int(i)].stretch_x = std::max(b.by_node[int(i)].stretch_x, req_sx);
      continue;
    }
    if (!covers_canvas && !(is_backdrop_node_name(nm) && rw >= 1100.0f && rh >= 600.0f)) continue;
    auto& ov = b.by_node[int(i)];
    if (nm == "BG") {
      ov.stretch_x = std::max(ov.stretch_x, cover);
      ov.stretch_y = std::max(ov.stretch_y, cover);
    } else {
      ov.stretch_x = std::max(ov.stretch_x, req_sx);
      ov.stretch_y = std::max(ov.stretch_y, req_sy);
    }
  }
}

}  // namespace

int SceneScreen::draw(ui::List& l, const SceneFrame& f, int root) const {
  if (!draw_.ok()) return 0;
  int drawn = 0;
  if (root < 0 && f.vp_w > 0.0f && f.vp_h > 0.0f && (std::fabs(f.ox) > 1.0f || std::fabs(f.oy) > 1.0f)) {
    SceneBindings expanded = b_;
    expand_non_16x9_backdrops(draw_, f, expanded);
    drawn = draw_.draw_subtree(l, f, root, expanded);
  } else {
    drawn = draw_.draw_subtree(l, f, root, b_);
  }
  if (drawn > 0) ui4::record_scene_screen_draw(name_);
  return drawn;
}

bool SceneScreen::play(SceneTimeline& tl) {
  tl.bind(draw_.scene());
  if (!tl.ok() || !scene_timelines_enabled()) return false;
  tl.apply(b_);
  return true;
}

int SuperStackerCtrl::add_element(const SuperStackerElement& elem) {
  if (int(elements.size()) >= kMaxElements) return -1;
  elements.push_back(elem);
  elements.back().resolved_x = elem.initial_x;
  return int(elements.size()) - 1;
}

int SuperStackerCtrl::add_element_from_node(const SceneScreen& sc, int node, std::string_view placeholder_text) {
  if (int(elements.size()) >= kMaxElements || !sc.ok() || node < 0) return -1;
  const fh1::UiScene* raw = sc.scene().scene();
  if (!raw || size_t(node) >= raw->nodes.size()) return -1;
  const fh1::UiNode& n = raw->nodes[size_t(node)];
  SuperStackerElement el;
  el.node = node;
  el.initial_x = sc.scene().at(node)[0];
  el.scale_x = std::fabs(n.sx) > 1e-6f ? n.sx : 1.0f;
  if (n.object_index >= 0 && size_t(n.object_index) < raw->objects.size()) {
    const fh1::UiObject& obj = raw->objects[size_t(n.object_index)];
    if (obj.kind == fh1::UiObjectKind::kText) {
      el.is_text = true;
      el.horz_align = obj.text_align;
      const float w0 = obj.text_width >= 0.0f
                           ? obj.text_width
                           : sc.scene().measure(node, placeholder_text.empty() ? std::string_view(obj.text_default)
                                                                               : placeholder_text);
      el.initial_width = w0 * el.scale_x;
      el.measured_width = w0;
    }
  }
  return add_element(el);
}

int SuperStackerCtrl::add_scaler(const SuperStackerScaler& scaler) {
  if (int(scalers.size()) >= kMaxScalers) return -1;
  scalers.push_back(scaler);
  auto& s = scalers.back();
  s.resolved_x = s.initial_x;
  s.resolved_scale_x = s.initial_scale_x;
  s.resolved_u_scale = s.initial_u_scale;
  s.resolved_u_offset = s.initial_u_offset;
  return int(scalers.size()) - 1;
}

void SuperStackerCtrl::measure_deltas() {
  const int n = std::min(int(elements.size()), kMaxElements);
  cumulative_delta.fill(0.0f);
  float running = 0.0f;
  for (int i = 0; i < n; ++i) {
    cumulative_delta[size_t(i)] = running;
    const SuperStackerElement& el = elements[size_t(i)];
    if (el.is_text) {
      const float cur_w = std::max(0.0f, el.measured_width) * el.scale_x;
      running += (cur_w - el.initial_width);
    }
  }
  cumulative_delta[size_t(n)] = running;
  total_delta = running;
}

void SuperStackerCtrl::apply_layout() {
  const int n = std::min(int(elements.size()), kMaxElements);
  const float align_offset = (alignment == 0) ? (-0.5f * total_delta) : (alignment == 1 ? 0.0f : -total_delta);
  for (int i = 0; i < n; ++i) {
    SuperStackerElement& el = elements[size_t(i)];
    float x = el.initial_x + cumulative_delta[size_t(i)] + align_offset;
    if (position_text && el.is_text) {
      const float span_i = cumulative_delta[size_t(i + 1)] - cumulative_delta[size_t(i)];
      if (el.horz_align == 1u) x += 0.5f * span_i;
      else if (el.horz_align == 2u) x += span_i;
    }
    el.resolved_x = x;
  }
  const int ns = std::min(int(scalers.size()), kMaxScalers);
  for (int j = 0; j < ns; ++j) {
    SuperStackerScaler& sc = scalers[size_t(j)];
    const int first = std::clamp(sc.first_element, 0, n);
    const float start_d = cumulative_delta[size_t(first)];
    const float end_d =
        (sc.last_element < 0 || sc.last_element >= n) ? total_delta : cumulative_delta[size_t(sc.last_element + 1)];
    const float span_d = end_d - start_d;
    const float sz = std::fabs(sc.size) > 1e-6f ? sc.size : 100.0f;
    switch (sc.mode) {
      case SuperStackerScalerMode::kGeometryScale: {
        sc.resolved_x = sc.initial_x + start_d + 0.5f * span_d + align_offset;
        sc.resolved_scale_x = (sc.initial_scale_x * sz + span_d) / sz;
        sc.resolved_u_scale = sc.initial_u_scale;
        sc.resolved_u_offset = sc.initial_u_offset;
        break;
      }
      case SuperStackerScalerMode::kUvMagic: {
        const float us = std::fabs(sc.initial_u_scale) > 1e-6f ? sc.initial_u_scale : 1.0f;
        const float denom = (sc.initial_scale_x * sz) / us;
        const float u_step = std::fabs(denom) > 1e-6f ? (span_d / denom) : 0.0f;
        sc.resolved_scale_x = sc.initial_scale_x;
        sc.resolved_u_scale = sc.initial_u_scale;
        if (sc.initial_u_offset >= 0.0f) {
          sc.resolved_u_offset = std::clamp(sc.initial_u_offset - u_step, 0.0f, 1.0f);
          sc.resolved_x = sc.initial_x + start_d + align_offset;
        } else {
          sc.resolved_u_offset = std::clamp(sc.initial_u_offset + u_step, -1.0f, 0.0f);
          sc.resolved_x = sc.initial_x + start_d + align_offset + span_d;
        }
        break;
      }
      case SuperStackerScalerMode::kProportionalScaleU: {
        sc.resolved_x = sc.initial_x + start_d + 0.5f * span_d + align_offset;
        sc.resolved_scale_x = (sc.initial_scale_x * sz + span_d) / sz;
        const float ratio =
            std::fabs(sc.initial_scale_x) > 1e-6f ? (sc.resolved_scale_x / sc.initial_scale_x) : 1.0f;
        sc.resolved_u_scale = sc.initial_u_scale * ratio;
        sc.resolved_u_offset = std::fabs(ratio) > 1e-6f ? (sc.initial_u_offset / ratio) : sc.initial_u_offset;
        break;
      }
    }
  }
}

void SuperStackerCtrl::update() {
  if (linked) return;
  measure_deltas();
  apply_layout();
}

void SuperStackerCtrl::apply_to(SceneScreen& sc) const {
  const int n = std::min(int(elements.size()), kMaxElements);
  for (int i = 0; i < n; ++i) {
    const auto& el = elements[size_t(i)];
    if (el.node < 0) continue;
    sc.at(el.node).dx = el.resolved_x - el.initial_x;
  }
  const int ns = std::min(int(scalers.size()), kMaxScalers);
  for (int j = 0; j < ns; ++j) {
    const auto& s = scalers[size_t(j)];
    if (s.node < 0) continue;
    NodeOverride& ov = sc.at(s.node);
    ov.dx = s.resolved_x - s.initial_x;
    if (s.mode == SuperStackerScalerMode::kGeometryScale || s.mode == SuperStackerScalerMode::kProportionalScaleU) {
      if (std::fabs(s.initial_scale_x) > 1e-6f) ov.stretch_x = s.resolved_scale_x / s.initial_scale_x;
    }
    if (s.mode == SuperStackerScalerMode::kUvMagic || s.mode == SuperStackerScalerMode::kProportionalScaleU) {
      NodeAnim& an = sc.bindings().anim[s.node];
      an.tex0_u = s.resolved_u_offset;
      if (s.mode == SuperStackerScalerMode::kProportionalScaleU) an.tex0_u_scale = s.resolved_u_scale;
    }
  }
}

bool SuperStackerLinkageCtrl::add_stacker(SuperStackerCtrl* stacker, float gap, int center_index, int right_index) {
  if (!stacker || int(slots.size()) >= kMaxLinked) return false;
  stacker->linked = true;
  slots.push_back({stacker, gap, center_index, right_index});
  return true;
}

void SuperStackerLinkageCtrl::update() {
  if (slots.empty()) return;
  bool first_valid = true;
  max_delta = 0.0f;
  for (auto& slot : slots) {
    if (!slot.stacker) continue;
    slot.stacker->measure_deltas();
    const float d = slot.stacker->total_delta + slot.gap;
    if (first_valid || d > max_delta) {
      max_delta = d;
      first_valid = false;
    }
  }
  for (auto& slot : slots) {
    if (!slot.stacker) continue;
    auto& st = *slot.stacker;
    const int n = std::min(int(st.elements.size()), SuperStackerCtrl::kMaxElements);
    const float slack = std::max(0.0f, max_delta - (st.cumulative_delta[size_t(n)] + slot.gap));
    const int r_idx = (slot.right_index >= 0) ? std::clamp(slot.right_index, 0, n) : (n + 1);
    if (slot.center_index >= 0) {
      const int c_begin = std::clamp(slot.center_index, 0, n);
      const int c_end = std::min(r_idx, n + 1);
      for (int i = c_begin; i < c_end; ++i) st.cumulative_delta[size_t(i)] += 0.5f * slack;
    }
    if (slot.right_index >= 0) {
      for (int i = r_idx; i <= n; ++i) st.cumulative_delta[size_t(i)] += slack;
    }
    st.total_delta = max_delta;
    st.apply_layout();
  }
}

std::string menu_size_event_name(int data_count, int max_visible_slots, bool fire_size_events) {
  if (!fire_size_events) return {};
  const int n = std::max(0, std::min(data_count, std::max(0, max_visible_slots)));
  return "SIZE" + std::to_string(n);
}

bool scene_node_cropped_rect(const SceneDraw& sd, int node, std::array<float, 4>& out_rect, bool* crop_applied) {
  if (crop_applied) *crop_applied = false;
  if (!sd.ok() || node < 0) return false;
  const fh1::UiScene* raw = sd.scene();
  if (!raw || size_t(node) >= raw->nodes.size()) return false;
  const fh1::UiNode& n = raw->nodes[size_t(node)];
  const bool is_group = (n.object_index < 0 || size_t(n.object_index) >= raw->objects.size() ||
                         raw->objects[size_t(n.object_index)].kind == fh1::UiObjectKind::kGroup);
  if (is_group) {
    bool any = false;
    bool any_cropped = false;
    std::array<float, 4> u{1e9f, 1e9f, -1e9f, -1e9f};
    for (int c : sd.children_of(node)) {
      if (c < 0 || size_t(c) >= raw->nodes.size()) continue;
      const fh1::UiNode& cn = raw->nodes[size_t(c)];
      if (cn.alpha <= 1e-4f) continue;
      if (cn.object_index >= 0 && size_t(cn.object_index) < raw->objects.size()) {
        const auto ck = raw->objects[size_t(cn.object_index)].kind;
        if (ck != fh1::UiObjectKind::kGroup && ck != fh1::UiObjectKind::kModel) continue;
      }
      std::array<float, 4> cr{};
      bool c_crop = false;
      if (!scene_node_cropped_rect(sd, c, cr, &c_crop)) continue;
      u[0] = std::min(u[0], cr[0]);
      u[1] = std::min(u[1], cr[1]);
      u[2] = std::max(u[2], cr[2]);
      u[3] = std::max(u[3], cr[3]);
      any = true;
      if (c_crop) any_cropped = true;
    }
    if (!any || u[2] <= u[0] + 1e-4f || u[3] <= u[1] + 1e-4f) return false;
    out_rect = u;
    if (crop_applied) *crop_applied = any_cropped;
    return true;
  }
  std::array<float, 4> r = sd.rect(node);
  if (r[2] <= r[0] + 1e-4f || r[3] <= r[1] + 1e-4f) {
    if (const fh1::UiGeometry* geo = raw->geometry_of(node)) {
      const auto [cx, cy] = sd.at(node);
      r = {cx + geo->bounds_min[0] * n.sx, cy - geo->bounds_max[1] * n.sy, cx + geo->bounds_max[0] * n.sx,
           cy - geo->bounds_min[1] * n.sy};
    }
  }
  if (r[2] <= r[0] + 1e-4f || r[3] <= r[1] + 1e-4f) return false;

  if (n.object_index >= 0 && size_t(n.object_index) < raw->objects.size() &&
      raw->objects[size_t(n.object_index)].kind == fh1::UiObjectKind::kModel) {
    const fh1::UiObject* mat = nullptr;
    const fh1::UiObject* tex[2] = {};
    int ntex = 0;
    for (size_t k = size_t(n.object_index) + 1; k < raw->objects.size(); ++k) {
      const auto& q = raw->objects[k];
      if (q.kind == fh1::UiObjectKind::kMaterial && !mat) {
        mat = &q;
      } else if (q.kind == fh1::UiObjectKind::kTexture && mat && q.owner == mat->id) {
        if (ntex < 2) tex[ntex] = &q;
        ++ntex;
      } else {
        break;
      }
    }
    if (ntex >= 1 && tex[0]) {
      const uint32_t addr_u = tex[0]->tex_sampler_enums[2] != 0u ? tex[0]->tex_sampler_enums[2] : tex[0]->tex_address_mode;
      const uint32_t addr_v = tex[0]->tex_sampler_enums[3] != 0u ? tex[0]->tex_sampler_enums[3] : tex[0]->tex_address_mode;
      const BigPaneQuadCrop crop = compute_bigpane_quad_crop(
          r, tex[0]->tex_u_scale, tex[0]->tex_u_offset, tex[0]->tex_v_offset, addr_u, addr_v,
          tex[1] ? tex[1]->tex_u_scale : 1.0f, tex[1] ? tex[1]->tex_u_offset : 0.0f,
          tex[1] ? tex[1]->tex_v_offset : 0.0f);
      if (crop.applied) {
        float y0 = crop.y0;
        float y1 = crop.y1;
        if (std::fabs(tex[0]->tex_v_offset) > 1e-4f && crop.visible_h > 1e-4f) {
          const float full_h = r[3] - r[1];
          const float cy = 0.5f * (r[1] + r[3]) + 0.5f * tex[0]->tex_v_offset * full_h;
          y0 = cy - 0.5f * crop.visible_h;
          y1 = cy + 0.5f * crop.visible_h;
        }
        out_rect = {crop.x0, y0, crop.x1, y1};
        if (crop_applied) *crop_applied = true;
        return true;
      }
    }
  }
  out_rect = r;
  return true;
}

namespace {

std::mutex g_fh1_parity_mu;
const fh1::StringTables* g_fh1_strings = nullptr;
fh1::DbParityTables g_fh1_db_parity;
std::filesystem::path g_fh1_db_parity_root;
std::filesystem::path g_fh1_db_parity_state;
bool g_fh1_db_parity_loaded = false;

bool has_slt_extension(const std::filesystem::path& p) {
  std::string ext = p.extension().string();
  for (char& ch : ext) ch = char(std::tolower(static_cast<unsigned char>(ch)));
  return ext == ".slt";
}

}  // namespace

void set_fh1_string_tables(const fh1::StringTables* tables) {
  std::lock_guard<std::mutex> lock(g_fh1_parity_mu);
  g_fh1_strings = tables;
}

const fh1::StringTables& fh1_string_tables() {
  static const fh1::StringTables kEmpty;
  std::lock_guard<std::mutex> lock(g_fh1_parity_mu);
  return g_fh1_strings ? *g_fh1_strings : kEmpty;
}

const fh1::DbParityTables& fh1_db_parity_tables() {
  return g_fh1_db_parity;
}

bool ensure_fh1_db_parity_tables_loaded(const std::filesystem::path& game_root,
                                        const std::filesystem::path& state_root) {
  std::lock_guard<std::mutex> lock(g_fh1_parity_mu);
  if (g_fh1_db_parity_loaded && g_fh1_db_parity_root == game_root && g_fh1_db_parity_state == state_root) {
    return !g_fh1_db_parity.environments.empty() || !g_fh1_db_parity.color_classes.empty();
  }
  std::vector<std::filesystem::path> db_paths;
  std::error_code ec;
  if (!game_root.empty()) {
    const auto p1 = game_root / "media" / "db" / "gamedb.slt";
    const auto p2 = game_root / "db" / "gamedb.slt";
    if (std::filesystem::is_regular_file(p1, ec))
      db_paths.push_back(p1);
    else if (std::filesystem::is_regular_file(p2, ec))
      db_paths.push_back(p2);
  }
  if (!state_root.empty()) {
    std::vector<std::filesystem::path> merges;
    const auto dlc_root = state_root / "user" / "0000000000000000" / "4D5309C9" / "00000002";
    if (std::filesystem::is_directory(dlc_root, ec)) {
      for (const auto& entry : std::filesystem::recursive_directory_iterator(dlc_root, ec)) {
        if (entry.is_regular_file(ec) && has_slt_extension(entry.path())) merges.push_back(entry.path());
      }
    }
    std::sort(merges.begin(), merges.end());
    db_paths.insert(db_paths.end(), merges.begin(), merges.end());
  }
  g_fh1_db_parity_root = game_root;
  g_fh1_db_parity_state = state_root;
  g_fh1_db_parity_loaded = true;
  if (db_paths.empty()) return false;
  return fh1::load_db_parity_tables_merged(db_paths, g_fh1_db_parity, nullptr);
}

}  // namespace carview
