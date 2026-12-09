#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "traffic/roads.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;

namespace fh2ui {
namespace {
std::weak_ptr<Fh2RetailUiBridge> g_active_bridge;
}  // namespace

std::shared_ptr<Fh2RetailUiBridge> active_bridge() {
  return g_active_bridge.lock();
}
void set_active_bridge(const std::shared_ptr<Fh2RetailUiBridge>& bridge) {
  g_active_bridge = bridge;
}
std::string upper_utf8(std::string_view s) {
  return ui::unicode_uppercase_utf8(s);
}

int child(const SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  for (int c : sd.children_of(parent)) {
    if (sd.object_name(c) == name) return c;
  }
  return -1;
}

int child_ci(const SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  const std::string want = lower_ascii(name);
  for (int c : sd.children_of(parent)) {
    if (lower_ascii(sd.object_name(c)) == want) return c;
  }
  return -1;
}

int child_path(const SceneDraw& sd, int parent, std::string_view path) {
  int n = parent;
  while (n >= 0 && !path.empty()) {
    const size_t cut = path.find('/');
    n = child(sd, n, path.substr(0, cut));
    path = (cut == std::string_view::npos) ? std::string_view{} : path.substr(cut + 1);
  }
  return n;
}

int first_text_child(const SceneDraw& sd, int parent) {
  if (parent < 0 || !sd.scene()) return -1;
  const auto& sc = *sd.scene();
  for (int c : sd.children_of(parent)) {
    const int oi = sc.nodes[size_t(c)].object_index;
    if (oi >= 0 && size_t(oi) < sc.objects.size() && sc.objects[size_t(oi)].kind == fh1::UiObjectKind::kText) {
      return c;
    }
    if (const int nested = first_text_child(sd, c); nested >= 0) return nested;
  }
  return -1;
}

void show_subtree_raised(SceneScreen& sc, int node, float root_alpha) {
  if (node < 0) return;
  sc.show(node, root_alpha);
  const fh1::UiScene* scene = sc.scene().scene();
  std::function<void(int)> walk = [&](int cur) {
    for (int c : sc.scene().children_of(cur)) {
      if (scene && scene->nodes[size_t(c)].opacity <= 1e-4f) {
        sc.at(c).alpha = 1.0f;
      }
      walk(c);
    }
  };
  walk(node);
}

std::string format_credits(int64_t cr) {
  std::string s = std::to_string(std::max<int64_t>(0, cr));
  std::string out;
  out.reserve(s.size() + s.size() / 3);
  for (size_t i = 0; i < s.size(); ++i) {
    if (i > 0 && (s.size() - i) % 3 == 0) out.push_back(',');
    out.push_back(s[i]);
  }
  return out;
}

bool has_unformatted_placeholder(std::string_view s) {
  for (size_t i = 0; i + 1 < s.size(); ++i) {
    if (s[i] == '{' && std::isdigit(static_cast<unsigned char>(s[i + 1]))) {
      const size_t close = s.find('}', i + 2);
      if (close != std::string_view::npos && close <= i + 3) return true;
    }
    if (s[i] == '%') {
      const char n = s[i + 1];
      if (n == 's' || n == 'd' || n == 'i' || n == 'u' || n == 'f' || n == 'l') return true;
    }
  }
  return false;
}

std::string loc_format_1(std::string_view tmpl, std::string_view arg0) {
  std::string out;
  out.reserve(tmpl.size() + arg0.size());
  size_t pos = 0;
  while (pos < tmpl.size()) {
    const size_t hit = tmpl.find("{0}", pos);
    if (hit == std::string_view::npos) {
      out.append(tmpl.substr(pos));
      break;
    }
    out.append(tmpl.substr(pos, hit - pos));
    out.append(arg0);
    pos = hit + 3u;
  }
  return out;
}

std::string loc_table_raw(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id) {
  if (!loc || id.empty()) return {};
  // Support qualified "Table:IDS_..." references (e.g. LoadingDefs.xml "Tips:IDS_*").
  if (const size_t colon = id.find(':'); colon != std::string_view::npos && colon > 0 && colon + 1 < id.size()) {
    if (auto res = loc->resolve_in_table(id.substr(0, colon), id.substr(colon + 1)); res && !res->empty()) {
      return *res;
    }
    return {};
  }
  if (!table.empty()) {
    if (auto res = loc->resolve_in_table(table, id); res && !res->empty()) return *res;
  }
  return {};
}

// Strict table-scoped localization lookup: NEVER falls back to global cross-table
// loc->resolve(id), preventing 16-bit hash collisions across unrelated .str tables.
// Also rejects unformatted {0}/{1}/%s templates and runaway multi-sentence strings.
std::string loc_table(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id,
                      std::string_view fallback, size_t max_len) {
  std::string res = loc_table_raw(loc, table, id);
  if (!res.empty() && !has_unformatted_placeholder(res)) {
    const size_t cap =
        (max_len > 0u) ? max_len : (!fallback.empty() ? std::max<size_t>(fallback.size() * 3u + 16u, 48u) : 0u);
    if (cap == 0u || res.size() <= cap) {
      return res;
    }
  }
  return std::string(fallback);
}

std::string loc_upper(const shift::catalog::StringTableResolver* loc, std::string_view table, std::string_view id,
                      std::string_view fallback, size_t max_len) {
  return upper_utf8(loc_table(loc, table, id, fallback, max_len));
}

std::string loc_lang_fallback(std::string_view lang, std::string_view en, std::string_view es, std::string_view fr,
                              std::string_view de, std::string_view it) {
  const std::string l = lower_ascii(lang);
  if (l.rfind("es", 0) == 0 && !es.empty()) return std::string(es);
  if (l.rfind("fr", 0) == 0 && !fr.empty()) return std::string(fr);
  if (l.rfind("de", 0) == 0 && !de.empty()) return std::string(de);
  if (l.rfind("it", 0) == 0 && !it.empty()) return std::string(it);
  return std::string(en);
}

std::string format_fh2_perk_desc(std::string_view title, std::string_view raw_desc) {
  if (raw_desc.empty()) return "Unlock this Horizon Festival perk.";
  if (!has_unformatted_placeholder(raw_desc)) return std::string(raw_desc);
  const std::string t = lower_ascii(title);
  const std::string d = lower_ascii(raw_desc);
  std::string val = "10%";
  if (d.find("0.1") != std::string::npos || t.find("shortcut") != std::string::npos) {
    val = "0.2";
  } else if (d.find("later") != std::string::npos || t.find("hang on") != std::string::npos) {
    val = "1.5s";
  } else if (d.find("multiplier") != std::string::npos || t.find("legend") != std::string::npos) {
    val = "6x";
  } else if (d.find("vote") != std::string::npos || t.find("bribe") != std::string::npos) {
    val = "2x";
  } else if (d.find("infected") != std::string::npos || d.find("ghost") != std::string::npos ||
             t.find("immune") != std::string::npos || t.find("ghost") != std::string::npos) {
    val = "5s";
  } else if (d.find("150mph") != std::string::npos || t.find("fast lane") != std::string::npos) {
    val = "10,000";
  } else if (d.find("paint") != std::string::npos || t.find("chameleon") != std::string::npos) {
    val = "100%";
  } else if (d.find("sponsor") != std::string::npos || d.find("combo") != std::string::npos ||
             d.find("challenge") != std::string::npos || d.find("range") != std::string::npos ||
             t.find("sell-out") != std::string::npos || t.find("eagle") != std::string::npos ||
             t.find("show off") != std::string::npos) {
    val = "25%";
  } else if (d.find("clean") != std::string::npos || d.find("drift") != std::string::npos ||
             d.find("near miss") != std::string::npos || d.find("wristband") != std::string::npos ||
             t.find("drift") != std::string::npos || t.find("clean") != std::string::npos) {
    val = "20%";
  } else if (d.find("head to head") != std::string::npos || d.find("rivals") != std::string::npos ||
             t.find("bounty") != std::string::npos || t.find("brute") != std::string::npos) {
    val = "15%";
  } else if (d.find("discount") != std::string::npos || d.find("upgrade") != std::string::npos ||
             d.find("autoshow") != std::string::npos || d.find("xp") != std::string::npos ||
             t.find("discount") != std::string::npos || t.find("bargain") != std::string::npos) {
    val = "10%";
  }
  std::string out = loc_format_1(raw_desc, val);
  // Guard against any secondary {1} placeholder in unexpected strings.
  if (has_unformatted_placeholder(out)) {
    return "Permanent " + val + " Horizon Festival perk bonus.";
  }
  return out;
}

// Computes tight canvas-space bounding box of a scene node or its visible model descendants
// using RE-05 scene_node_cropped_rect().
bool node_subtree_bounds(const SceneDraw& sd, int node, std::array<float, 4>& out_rect) {
  if (node < 0) return false;
  std::array<float, 4> direct{};
  if (scene_node_cropped_rect(sd, node, direct) && (direct[2] - direct[0] > 4.0f) && (direct[3] - direct[1] > 4.0f)) {
    out_rect = direct;
    return true;
  }
  bool any = false;
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  std::function<void(int)> walk = [&](int cur) {
    const std::string_view nm = sd.object_name(cur);
    if (nm == "Guides" || nm == "Shadow" || nm == "MessageCount" || nm == "JoinFriend" || nm == "Lock_USE_Small" ||
        nm.rfind("Locked_Tile", 0) == 0 || nm.rfind("Infographics_", 0) == 0) {
      return;
    }
    std::array<float, 4> r{};
    if (scene_node_cropped_rect(sd, cur, r) && (r[2] - r[0] > 2.0f) && (r[3] - r[1] > 2.0f)) {
      // Ignore oversized full-screen backdrops when computing button bounds.
      if ((r[2] - r[0]) < 900.0f || (r[3] - r[1]) < 450.0f) {
        x0 = std::min(x0, r[0]);
        y0 = std::min(y0, r[1]);
        x1 = std::max(x1, r[2]);
        y1 = std::max(y1, r[3]);
        any = true;
      }
    }
    for (int c : sd.children_of(cur)) walk(c);
  };
  walk(node);
  if (!any || x1 <= x0 + 2.0f || y1 <= y0 + 2.0f) return false;
  out_rect = {x0, y0, x1, y1};
  return true;
}

bool emit_node_hit(ui::List& out_ui, const SceneDraw& sd, const SceneFrame& f, int node, uint32_t group, int index,
                   float dx_canvas, float dy_canvas, float stretch_x) {
  std::array<float, 4> r{};
  if (!node_subtree_bounds(sd, node, r)) return false;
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
  out_ui.add_hit(f.x(x0), f.y(y0), f.x(x1), f.y(y1), group, index);
  return true;
}

std::string class_sm_texture(std::string_view cls) {
  const std::string c = upper_utf8(cls);
  if (c == "D") return "PICLASS/CLASS_D_SM";
  if (c == "C") return "PICLASS/CLASS_C_SM";
  if (c == "B") return "PICLASS/CLASS_B_SM";
  if (c == "A") return "PICLASS/CLASS_A_SM";
  if (c == "S1") return "PICLASS/CLASS_S1_SM";
  if (c == "S2") return "PICLASS/CLASS_S2_SM";
  if (c == "X" || c == "R1" || c == "R2" || c == "R3") return "PICLASS/CLASS_X_SM";
  return "PICLASS/CLASS_S1_SM";
}

std::string class_lg_texture(std::string_view cls) {
  const std::string c = upper_utf8(cls);
  if (c == "D") return "PICLASS/CLASS_D";
  if (c == "C") return "PICLASS/CLASS_C";
  if (c == "B") return "PICLASS/CLASS_B";
  if (c == "A") return "PICLASS/CLASS_A";
  if (c == "S1") return "PICLASS/CLASS_S1";
  if (c == "S2") return "PICLASS/CLASS_S2";
  if (c == "X") return "PICLASS/CLASS_X";
  return "PICLASS/CLASS_A";
}

// Truncates text cleanly with "..." so its measured width never exceeds `max_w` (canvas px).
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

// Binds FH2's shared Anthem PlayerBar (MiddleRow CarInfo + BottomRow PlayerInfo/CreditInfo,
// hiding TopRow SP/MP wristband clutter and reflowing PlayerInfo left of CreditInfo with zero overlap).
void bind_anthem_player_bar(SceneScreen& sc, int player_bar, const Fh2RetailMenuContext& ctx) {
  if (player_bar < 0) return;
  const SceneDraw& sd = sc.scene();
  if (sd.scene()) {
    const int p_parent = sd.scene()->nodes[size_t(player_bar)].parent;
    if (p_parent >= 0) sc.show(p_parent, 1.0f);
  }
  sc.show(player_bar, 1.0f);
  sc.hide(child(sd, player_bar, "TopRow"));
  if (const int mid = child(sd, player_bar, "MiddleRow"); mid >= 0) {
    sc.show(mid, 1.0f);
    const int ci = child(sd, mid, "CarInfo");
    sc.show(ci, 1.0f);
    const int car_txt = child(sd, ci, "TEXT_CAR");
    sc.text(car_txt, clamp_text_width(sd, car_txt, ctx.car_name, 320.0f));
    if (const int cls_sm = child(sd, ci, "CLASS_SM"); cls_sm >= 0) {
      sc.show(cls_sm, 1.0f);
      const int grp = child(sd, cls_sm, "Group");
      const int pi_node = (grp >= 0) ? child(sd, grp, "TEXT_PI") : sd.find("TEXT_PI", cls_sm);
      sc.text(pi_node, std::to_string(ctx.car_pi));
      if (const int badge = sd.find("CLASS_A", cls_sm); badge >= 0) {
        sc.at(badge).texture = class_sm_texture(ctx.car_class);
      }
    }
  }
  if (const int bot = child(sd, player_bar, "BottomRow"); bot >= 0) {
    sc.show(bot, 1.0f);
    const std::string cr_str = format_credits(ctx.credits);
    float credit_left_x = 1140.0f;
    if (const int cr = child(sd, bot, "CreditInfo"); cr >= 0) {
      sc.show(cr, 1.0f);
      const int cr_txt = child(sd, cr, "TEXT_CR");
      const int cr_ico = child(sd, cr, "CreditIcon_38px");
      sc.text(cr_txt, cr_str);
      const float cr_w = (cr_txt >= 0) ? sd.measure(cr_txt, cr_str) : 64.0f;
      const float target_cr_x = 1200.0f - cr_w;
      const float orig_cr_x = (cr_txt >= 0) ? sd.at(cr_txt)[0] : 1205.0f;
      const float shift_cr = target_cr_x - orig_cr_x;
      sc.at(cr).dx = shift_cr;
      credit_left_x = (cr_ico >= 0) ? (sd.rect(cr_ico)[0] + shift_cr) : (target_cr_x - 32.0f);
    }
    const int sb1 = child(sd, bot, "SplitBar1");
    const float split_x = credit_left_x - 14.0f;
    if (sb1 >= 0) {
      sc.at(sb1).dx = split_x - sd.at(sb1)[0];
    }
    if (const int pi = child(sd, bot, "PlayerInfo"); pi >= 0) {
      sc.show(pi, 1.0f);
      const int ptxt = child(sd, pi, "TEXT_Player");
      sc.text(ptxt, ctx.player_name);
      const float pw = (ptxt >= 0) ? sd.measure(ptxt, ctx.player_name) : 96.0f;
      const float target_p_x = split_x - 16.0f - pw;
      const float orig_p_x = (ptxt >= 0) ? sd.at(ptxt)[0] : 1089.0f;
      sc.at(pi).dx = target_p_x - orig_p_x;
      if (const int wb = child(sd, pi, "Wristband"); wb >= 0) {
        sc.show(wb, 1.0f);
        const std::string wb_tex = fh2_wristband_pb_texture(ctx.driver_level);
        std::function<void(int)> set_wb = [&](int n) {
          if (sd.object_name(n) != "Text" && !sd.texture_key_of(n).empty()) sc.at(n).texture = wb_tex;
          for (int c : sd.children_of(n)) set_wb(c);
        };
        set_wb(wb);
        if (const int lv = sd.find("Text", wb); lv >= 0) sc.text(lv, std::to_string(std::max(1, ctx.driver_level)));
      }
    }
    sc.hide(child(sd, bot, "TokenInfo"));
    sc.hide(child(sd, bot, "SplitBar2"));
  }
}

// Hides the inline scene ButtonBar placeholders (which have empty labels) and keeps its
// bottom ButtonGrad gradient so our FH2 help bar draws cleanly over it.
void prepare_inline_button_bar(SceneScreen& sc, int button_bar) {
  if (button_bar < 0) return;
  const SceneDraw& sd = sc.scene();
  sc.show(button_bar, 1.0f);
  sc.hide(child(sd, button_bar, "Buttons"));
}

// Draws FH2's retail BUTTON_BAR_SCENE controller prompts along the bottom edge,
// emitting kFh2HitHelpBtn HitZones on every rendered prompt pill.
void draw_fh2_help_bar(ui::List& out_ui, float fw, float fh,
                       const std::vector<std::pair<std::string, std::string>>& prompts) {
  std::vector<ui4kit::ButtonPrompt> bp;
  bp.reserve(prompts.size());
  for (const auto& [btn, label] : prompts) {
    if (!label.empty()) bp.push_back({btn, label});
  }
  if (bp.empty()) return;
  if (ui4kit::draw_retail_button_bar_scene(out_ui, fw, fh, bp, kFh2HitHelpBtn, /*show_grad=*/false)) return;
  if (ui4::suppress_retail_fallback("BUTTON_BAR_SCENE")) return;
  ui4::record_retail_fallback_draw("BUTTON_BAR_SCENE");

  const float s = fh / 720.0f;
  const SceneFrame f = hud_frame(HudAnchor::kBottomLeft, fw, fh, s);
  const float cy = 668.0f;
  const float r = 9.5f;
  float x = 76.0f;

  ui::TextStyle st{};
  st.font = ui::Font::kB;
  st.size = 13.8f * s;
  st.color = ui::rgba(246, 248, 252, 248);
  st.keep_case = true;

  int hit_idx = 0;
  for (const auto& pr : bp) {
    const float hw = ui4::button_glyph_half_width(pr.button.c_str(), r);
    const float gcx = x + hw, lbl_x = gcx + hw + 8.0f;
    const float tw_c = ui::List::measure(pr.label, st) / std::max(0.1f, s);
    out_ui.add_hit(f.x(x - 6.0f), f.y(cy - 14.0f), f.x(lbl_x + tw_c + 12.0f), f.y(cy + 14.0f), kFh2HitHelpBtn,
                   hit_idx++);
    ui4::button_glyph(out_ui, f.x(gcx), f.y(cy), r * s, pr.button.c_str());
    out_ui.text(f.x(lbl_x), f.y(cy - 7.5f), pr.label, st);
    x = lbl_x + tw_c + 24.0f;
  }
}

}  // namespace fh2ui

std::shared_ptr<Fh2RetailUiBridge> install_fh2_retail_ui_vfs(const shift::vfs::VirtualFileSystem& vfs,
                                                             const shift::catalog::StringTableResolver& loc) {
  auto state = std::make_shared<Fh2RetailUiBridge>();
  state->vfs = &vfs;
  state->loc = &loc;
  (void)state->ui_zip.open(vfs, "media/ui.zip", nullptr);
  (void)state->tex_zip.open(vfs, "media/ui/textures.zip", nullptr);
  (void)state->horizon_zip.open(vfs, "media/ui/textures/horizon.zip", nullptr);
  fh2ui::set_active_bridge(state);

  carview::set_game_text([state](const std::string& raw) -> std::string {
    if (!state->loc) return raw;
    if (auto resolved = state->loc->resolve(raw)) return *resolved;
    return raw;
  });

  carview::set_ui_textures([state](const std::string& path, std::array<float, 4>& uv) -> bool {
    if (carview::ui::atlas_find(path, uv)) return true;
    if (state->failed_textures.count(path)) return false;

    std::string rel = path;
    bool prefer_tex_zip = false;
    if (rel.size() >= 2 && rel[0] == 'T' && rel[1] == ':') {
      prefer_tex_zip = true;
      rel.erase(0, 2);
    }
    for (char& ch : rel) {
      if (ch == '\\') ch = '/';
    }
    if (!iends_with_ascii(rel, ".xds")) rel += ".xds";
    const std::string rel_lo = lower_ascii(rel);
    const size_t slash = rel_lo.find_last_of('/');
    const std::string base = (slash == std::string::npos) ? rel_lo : rel_lo.substr(slash + 1);

    auto try_read_zip = [&](shift::vfs::StreamingZipArchive& z, std::vector<uint8_t>& out) -> bool {
      if (!z.is_open()) return false;
      std::string resolved;
      if (z.has_member(rel_lo)) {
        resolved = rel_lo;
      } else if (!z.find_by_basename(base, resolved)) {
        return false;
      }
      return z.read_member(resolved, out, nullptr);
    };

    std::vector<uint8_t> raw;
    bool got = false;
    if (prefer_tex_zip) {
      got = try_read_zip(state->tex_zip, raw) || try_read_zip(state->horizon_zip, raw);
    } else {
      got = try_read_zip(state->horizon_zip, raw) || try_read_zip(state->tex_zip, raw);
    }
    if (!got && state->vfs) {
      got = state->vfs->read_file("media/ui/textures/" + rel_lo, raw, nullptr) ||
            state->vfs->read_file("media/ui/" + rel_lo, raw, nullptr);
    }
    if (!got || raw.empty()) {
      state->failed_textures.insert(path);
      return false;
    }

    fh1::XdsResult x = fh1::decode_xds(raw, false);
    if (x.levels.empty()) {
      state->failed_textures.insert(path);
      return false;
    }
    if (!x.header.gamma && x.header.format == 6u) {
      fh1::convert_linear_premul_to_srgb_straight(x.levels[0]);
    }

    const bool is_anthem_loading = (rel_lo.find("loadingimages_1280x720") != std::string::npos);
    const bool is_bg = is_anthem_loading || rel_lo.find("bgloading") != std::string::npos ||
                       rel_lo.find("openingtitles") != std::string::npos;
    const uint32_t max_dim = is_anthem_loading ? 1280u : (is_bg ? 1024u : 512u);
    fh1::RgbaImage img = std::move(x.levels[0]);
    downsample_halving_to_limit(img, max_dim);
    return carview::ui::atlas_image(path, img.width, img.height, img.rgba, uv);
  });

  carview::set_ui_scenes([state](const std::string& name) -> const fh1::UiScene* {
    const std::string key = lower_ascii(name);
    if (auto it = state->scene_cache.find(key); it != state->scene_cache.end()) {
      return it->second.get();
    }
    auto& slot = state->scene_cache[key];
    if (!state->ui_zip.is_open()) return nullptr;
    const std::string stem = "scenes/ui4/" + key;
    std::vector<uint8_t> fbf, bsg, bgf;
    if (!state->ui_zip.read_member(stem + ".fbf", fbf, nullptr) ||
        !state->ui_zip.read_member(stem + ".bsg", bsg, nullptr)) {
      return nullptr;
    }
    auto sc = std::make_unique<fh1::UiScene>();
    if (!fh1::parse_ui_fbf(fbf, *sc, nullptr) || !fh1::parse_ui_bsg(bsg, *sc, nullptr)) {
      return nullptr;
    }
    if (state->ui_zip.read_member(stem + ".bgf", bgf, nullptr) && fh1::parse_ui_bgf(bgf, sc->bgf, nullptr)) {
      sc->has_bgf = true;
      fh1::apply_ui_bgf_defaults(*sc);
    }
    slot = std::move(sc);
    return slot.get();
  });

  carview::install_scene_help_bar();
  return state;
}

bool draw_fh2_retail_overlay_screen(MultiGameUiScreen screen, Renderer* renderer, Ui4GpuBridge& bridge,
                                    MultiGameUi4Host& ui4_host, const shift::ui::UiViewModel& vm,
                                    const Fh2RetailMenuContext& ctx, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) {
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  switch (screen) {
    case MultiGameUiScreen::kTitle:
      return draw_fh2_title_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kLoading:
      return draw_fh2_loading_scene(ctx, &ui4_host, fw, fh, out_ui);
    case MultiGameUiScreen::kControls:
      return draw_fh2_controls_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kPause:
      return draw_fh2_pause_scene(ctx, nullptr, fw, fh, out_ui);
    case MultiGameUiScreen::kMapOrSeason:
      return draw_fh2_map_scene(renderer, bridge, ui4_host, vm, ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kPreRace:
      return draw_fh2_starting_grid_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kPostRace:
      return draw_fh2_post_race_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kHud:
    default:
      return false;
  }
}

bool draw_fh2_retail_shell_screen(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, uint32_t fb_w,
                                  uint32_t fb_h, ui::List& out_ui) {
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  switch (shell.active_screen()) {
    case ShellScreen::kMainMenu: {
      Fh2RetailMenuContext mctx = ctx;
      mctx.pause_tab = shell.fh2_pause_tab();
      mctx.pause_tile = int(shell.main_cursor());
      return draw_fh2_pause_scene(mctx, &shell, fw, fh, out_ui);
    }
    case ShellScreen::kGarage:
    case ShellScreen::kStarterCar:
      return draw_fh2_garage_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kPerks:
      return draw_fh2_skill_tree_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kEventPicker:
      return draw_fh2_event_hub_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kUpgradeTuning:
      return draw_fh2_upgrade_tuning_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kLiveryEditor:
      return draw_fh2_paint_livery_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kWheelspin:
      return draw_fh2_wheelspin_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kPreRace:
      return draw_fh2_prerace_assists_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kPostRace: {
      Fh2RetailMenuContext pctx = ctx;
      if (!pctx.post_race) pctx.post_race = &shell.post_race();
      return draw_fh2_post_race_scene(pctx, fw, fh, out_ui);
    }
    default:
      return false;
  }
}

}  // namespace carview
