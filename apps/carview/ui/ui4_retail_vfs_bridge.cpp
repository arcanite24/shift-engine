#include "ui/ui4_retail_internal.h"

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

#include "audio/fmod_session_adapter.h"
#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "screens/map/ui4_map_tiles.h"
#include "shift/core/string_utils.h"
#include "traffic/roads.h"
#include "ui/ui4_director_host.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::lower_ascii;
using namespace ui4retail;

namespace ui4retail {
namespace {

std::weak_ptr<RetailUiBridge> g_active_bridge;

bool load_bridge_texture_into_atlas(const std::shared_ptr<RetailUiBridge>& state,
                                    const shift::vfs::VirtualFileSystem& vfs, const std::string& path,
                                    std::array<float, 4>& uv) {
  if (carview::ui::atlas_find(path, uv)) return true;
  if (state->failed_textures.count(path)) return false;

  const bool common = shift::core::istarts_with_ascii(path, "T:");
  std::string rel = shift::vfs::normalize_vpath(common ? std::string_view(path).substr(2) : path);
  if (rel.empty()) return false;
  if (!rel.ends_with(".xds")) rel += ".xds";
  auto& first = common ? state->tex_zip : state->horizon_zip;
  auto& second = common ? state->horizon_zip : state->tex_zip;
  std::vector<uint8_t> raw;
  const auto read_leaf = [&](const shift::vfs::StreamingZipArchive& archive) {
    std::string resolved;
    return archive.find_by_basename(rel, resolved) && archive.read_member(resolved, raw);
  };
  const bool got = (!common && vfs.read_file("media/ui/textures/horizon/" + rel, raw)) ||
                   vfs.read_file("media/ui/textures/" + rel, raw) || vfs.read_file("media/ui/" + rel, raw) ||
                   first.read_member(rel, raw) || second.read_member(rel, raw) || read_leaf(first) || read_leaf(second);
  if (!got || raw.empty()) {
    state->failed_textures.insert(path);
    return false;
  }

  uint32_t img_w = 0, img_h = 0;
  std::vector<uint8_t> img_rgba;
  if (!decode_xds_to_srgb_rgba(raw, img_w, img_h, img_rgba)) {
    state->failed_textures.insert(path);
    return false;
  }

  const bool is_full_loading = rel.find("loadingimages_1280x720") != std::string::npos;
  const bool is_bg =
      is_full_loading || rel.find("bgloading") != std::string::npos || rel.find("openingtitles") != std::string::npos;
  const uint32_t max_dim = is_full_loading ? 1280u : (is_bg ? 1024u : 512u);
  downsample_rgba_halving(img_w, img_h, img_rgba, max_dim);
  return carview::ui::atlas_image(path, img_w, img_h, img_rgba, uv);
}

const fh1::UiScene* load_bridge_scene_cached(const std::shared_ptr<RetailUiBridge>& state,
                                             const shift::vfs::VirtualFileSystem& vfs, const std::string& name) {
  const std::string key = lower_ascii(name);
  if (auto it = state->scene_cache.find(key); it != state->scene_cache.end()) {
    return it->second.get();
  }
  auto& slot = state->scene_cache[key];
  const std::string stem = "scenes/ui4/" + key;
  const auto read = [&](std::string_view extension, std::vector<uint8_t>& bytes) {
    const std::string member = stem + std::string(extension);
    return vfs.read_file("media/ui/" + member, bytes) || state->ui_zip.read_member(member, bytes);
  };
  std::vector<uint8_t> fbf, bsg, bgf;
  if (!read(".fbf", fbf) || !read(".bsg", bsg)) return nullptr;
  auto sc = std::make_unique<fh1::UiScene>();
  if (!fh1::parse_ui_fbf(fbf, *sc, nullptr) || !fh1::parse_ui_bsg(bsg, *sc, nullptr)) {
    return nullptr;
  }
  if (read(".bgf", bgf) && fh1::parse_ui_bgf(bgf, sc->bgf, nullptr)) {
    sc->has_bgf = true;
    fh1::apply_ui_bgf_defaults(*sc);
    if (key == "108_c_buy_carselect") fh1::apply_ui_bgf_node_transforms(*sc);
  }
  slot = std::move(sc);
  return slot.get();
}

}  // namespace

std::shared_ptr<RetailUiBridge> active_bridge() {
  return g_active_bridge.lock();
}
void set_active_bridge(const std::shared_ptr<RetailUiBridge>& bridge) {
  g_active_bridge = bridge;
}
std::string upper_utf8(std::string_view s) {
  return ui::unicode_uppercase_utf8(s);
}

int child(const SceneDraw& sd, int parent, std::string_view name) {
  return ui4kit::find_child(sd, parent, name);
}
int child_ci(const SceneDraw& sd, int parent, std::string_view name) {
  return ui4kit::find_child_ci(sd, parent, name);
}
int child_path(const SceneDraw& sd, int parent, std::string_view path) {
  return ui4kit::find_child_path(sd, parent, path);
}
int first_text_child(const SceneDraw& sd, int parent) {
  return ui4kit::find_first_text(sd, parent);
}
void show_subtree_raised(SceneScreen& sc, int node, float root_alpha) {
  ui4kit::show_subtree_raised(sc, node, root_alpha);
}

std::string format_credits(int64_t cr) {
  return ui4::thousands_str(std::max<int64_t>(0, cr));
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

// Strict table-scoped localization lookup: never falls back to global cross-table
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

// Computes tight canvas-space bounding box of a scene node or its visible model descendants.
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

std::string default_wristband_pb_texture(int driver_level) {
  static constexpr std::array<int, 10> kThresholds = {5, 10, 20, 35, 50, 75, 100, 150, 250, 500};
  int tier = 0;
  for (int t : kThresholds) {
    if (driver_level >= t) ++tier;
  }
  return "T:UI4/Anthem/Wristband_Textures/PlayerBar/Wristband_Text_" + std::to_string(tier);
}

// Binds the shared UI4 PlayerBar (MiddleRow CarInfo + BottomRow PlayerInfo/CreditInfo,
// reflowing PlayerInfo left of CreditInfo with zero overlap).
void bind_player_bar(SceneScreen& sc, int player_bar, const RetailMenuContext& ctx) {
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
        const std::string wb_tex = (ctx.callbacks && ctx.callbacks->resolve_wristband_texture)
                                       ? ctx.callbacks->resolve_wristband_texture(ctx.driver_level)
                                       : default_wristband_pb_texture(ctx.driver_level);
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

void prepare_inline_button_bar(SceneScreen& sc, int button_bar) {
  if (button_bar < 0) return;
  const SceneDraw& sd = sc.scene();
  sc.show(button_bar, 1.0f);
  sc.hide(child(sd, button_bar, "Buttons"));
}

void draw_retail_help_bar(ui::List& out_ui, float fw, float fh,
                          const std::vector<std::pair<std::string, std::string>>& prompts) {
  std::vector<ui4kit::ButtonPrompt> bp;
  bp.reserve(prompts.size());
  for (const auto& [btn, label] : prompts) {
    if (!label.empty()) bp.push_back({btn, label});
  }
  if (bp.empty()) return;
  if (ui4kit::draw_retail_button_bar_scene(out_ui, fw, fh, bp, kRetailHitHelpBtn, /*show_grad=*/false)) return;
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
    out_ui.add_hit(f.x(x - 6.0f), f.y(cy - 14.0f), f.x(lbl_x + tw_c + 12.0f), f.y(cy + 14.0f), kRetailHitHelpBtn,
                   hit_idx++);
    ui4::button_glyph(out_ui, f.x(gcx), f.y(cy), r * s, pr.button.c_str());
    out_ui.text(f.x(lbl_x), f.y(cy - 7.5f), pr.label, st);
    x = lbl_x + tw_c + 24.0f;
  }
}

void populate_retail_loading_tip(const MultiGameUi4Host& ui4_host, const shift::catalog::StringTableResolver& loc,
                                 double anim_time_sec, RetailMenuContext& mctx) {
  const size_t tip_cnt = ui4_host.loading_tip_count();
  const size_t interval = size_t(std::max(0.0, anim_time_sec / 8.0));
  mctx.loading_tip_index = tip_cnt > 0u ? int(interval % tip_cnt) : 0;
  mctx.loading_bg_index = interval;
  auto resolve = [&](std::string_view tbl, std::string_view id, std::string_view raw) -> std::string {
    if (auto r = id.empty() ? std::nullopt : loc.resolve_in_table(tbl, id); r && !r->empty()) return *r;
    if (auto r = raw.empty() ? std::nullopt : loc.resolve(raw); r && !r->empty()) return *r;
    return {};
  };
  if (const auto* entry = ui4_host.select_loading_tip(mctx.loading_group, anim_time_sec)) {
    mctx.loading_layout = std::clamp(entry->layout, 1, 3);
    mctx.loading_title = resolve(entry->title_table, entry->title_id, entry->title_raw);
    mctx.loading_tip = resolve(entry->message_table, entry->message_id, entry->message_raw);
  } else if (tip_cnt > 0u) {
    const auto [tk, bk] = ui4_host.loading_tip_keys(size_t(mctx.loading_tip_index));
    mctx.loading_title = resolve({}, {}, tk);
    mctx.loading_tip = resolve({}, {}, bk);
  }
}

}  // namespace ui4retail

std::shared_ptr<RetailUiBridge> install_retail_ui_vfs(const shift::vfs::VirtualFileSystem& vfs,
                                                      const shift::catalog::StringTableResolver& loc,
                                                      const RetailUiVfsOptions& opts) {
  auto state = std::make_shared<RetailUiBridge>();
  state->vfs = &vfs;
  state->loc = &loc;
  (void)state->ui_zip.open(vfs, opts.ui_zip_vpath, nullptr);
  (void)state->tex_zip.open(vfs, opts.tex_zip_vpath, nullptr);
  (void)state->horizon_zip.open(vfs, opts.horizon_zip_vpath, nullptr);
  constexpr std::string_view kTexturesRoot = "media/ui/textures/";
  const std::string& loading_prefix = opts.loading_images_prefix;
  auto& backgrounds = state->loading_backgrounds;
  if (!loading_prefix.empty()) {
    for (const auto& member : state->tex_zip.list_members_with_suffix(".xds"))
      if (member.starts_with(loading_prefix)) backgrounds.push_back("T:" + member);
    for (const auto& path : vfs.list_files(std::string(kTexturesRoot) + loading_prefix))
      if (path.ends_with(".xds")) backgrounds.push_back("T:" + path.substr(kTexturesRoot.size()));
    std::ranges::sort(backgrounds);
    backgrounds.erase(std::unique(backgrounds.begin(), backgrounds.end()), backgrounds.end());
  }
  ui4retail::set_active_bridge(state);

  carview::set_game_text([state](const std::string& raw) -> std::string {
    if (!state->loc) return raw;
    if (auto resolved = state->loc->resolve(raw)) return *resolved;
    return raw;
  });
  carview::set_ui_textures([state, &vfs](const std::string& path, std::array<float, 4>& uv) -> bool {
    return ui4retail::load_bridge_texture_into_atlas(state, vfs, path, uv);
  });
  carview::set_ui_scenes([state, &vfs](const std::string& name) -> const fh1::UiScene* {
    return ui4retail::load_bridge_scene_cached(state, vfs, name);
  });

  carview::install_scene_help_bar();
  auto& dir_host = carview::ui4_director_host();
  dir_host.init_from_vfs(vfs, opts.title_id);
  dir_host.set_audio_sink([](const shift::ui::v4::Ui4AudioEvent& ev) {
    auto* a = active_fmod_audio_adapter();
    if (!a || !a->active()) return;
    if (auto* eng = a->engine(); eng && !ev.play_name.empty()) {
      eng->play_ui_event(ev.play_name, ev.scene_name);
      return;
    }
    constexpr audio::UiCue kCues[4] = {audio::UiCue::kMove, audio::UiCue::kAccept, audio::UiCue::kCancel,
                                       audio::UiCue::kMenuOpen};
    a->trigger_ui(kCues[Ui4DirectorHost::classify_audio_cue_kind(ev.play_name)]);
  });
  return state;
}

bool draw_retail_overlay_screen(MultiGameUiScreen screen, Renderer* renderer, Ui4GpuBridge& bridge,
                                MultiGameUi4Host& ui4_host, const shift::ui::UiViewModel& vm,
                                const RetailMenuContext& ctx, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) {
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  auto& dir_host = ui4_director_host();
  dir_host.set_active_renderer(renderer);
  dir_host.clear_pending_gpu_ui4();
  dir_host.tick(1.0f / 60.0f, fw, fh);
  switch (screen) {
    case MultiGameUiScreen::kTitle:
      return ui4retail::draw_title_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kLoading:
      return ui4retail::draw_loading_scene(ctx, &ui4_host, fw, fh, out_ui);
    case MultiGameUiScreen::kControls:
      return ui4retail::draw_controls_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kPause:
      return ui4retail::draw_pause_scene(ctx, nullptr, fw, fh, out_ui);
    case MultiGameUiScreen::kMapOrSeason:
      return ui4retail::draw_world_map_scene(renderer, bridge, ui4_host, vm, ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kPreRace:
      return ui4retail::draw_starting_grid_scene(ctx, fw, fh, out_ui);
    case MultiGameUiScreen::kPostRace:
      return ui4retail::draw_post_race_scene(ctx, fw, fh, out_ui);
    default:
      return false;
  }
}

bool draw_retail_shell_screen(const MultiGameShell& shell, const RetailMenuContext& ctx, uint32_t fb_w, uint32_t fb_h,
                              ui::List& out_ui) {
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  ui4_director_host().clear_pending_gpu_ui4();
  ui4_director_host().tick(1.0f / 60.0f, fw, fh);
  switch (shell.active_screen()) {
    case ShellScreen::kMainMenu: {
      RetailMenuContext mctx = ctx;
      if (ctx.callbacks && ctx.callbacks->get_pause_tab) {
        mctx.pause_tab = ctx.callbacks->get_pause_tab(shell);
      }
      mctx.pause_tile = int(shell.main_cursor());
      return ui4retail::draw_pause_scene(mctx, &shell, fw, fh, out_ui);
    }
    case ShellScreen::kGarage:
    case ShellScreen::kStarterCar:
      if (ctx.callbacks && ctx.callbacks->draw_garage_shell_scene) {
        return ctx.callbacks->draw_garage_shell_scene(shell, ctx, fw, fh, out_ui);
      }
      return (shell.active_screen() != ShellScreen::kStarterCar) &&
             ui4retail::draw_retail_buy_car_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kPerks:
      return (ctx.callbacks && ctx.callbacks->draw_skill_tree_shell_scene) &&
             ctx.callbacks->draw_skill_tree_shell_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kEventPicker:
      return (ctx.callbacks && ctx.callbacks->draw_event_hub_shell_scene) &&
             ctx.callbacks->draw_event_hub_shell_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kPreRace:
      return ui4retail::draw_prerace_assists_scene(shell, ctx, fw, fh, out_ui);
    case ShellScreen::kPostRace: {
      RetailMenuContext pctx = ctx;
      if (!pctx.post_race) pctx.post_race = &shell.post_race();
      return ui4retail::draw_post_race_scene(pctx, fw, fh, out_ui);
    }
    default:
      return false;
  }
}

}  // namespace carview
