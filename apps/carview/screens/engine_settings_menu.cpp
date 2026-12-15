#include "screens/engine_settings_menu.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "engine_overlay_ui.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

constexpr int kScancodeA = 4;
constexpr int kScancodeZ = 29;
constexpr int kScancode1 = 30;
constexpr int kScancode9 = 38;
constexpr int kScancode0 = 39;
constexpr int kScancodeReturn = 40;
constexpr int kScancodeEscape = 41;
constexpr int kScancodeBackspace = 42;
constexpr int kScancodeTab = 43;
constexpr int kScancodeSpace = 44;
constexpr int kScancodeMinus = 45;
constexpr int kScancodeEquals = 46;
constexpr int kScancodeLeftBracket = 47;
constexpr int kScancodeRightBracket = 48;
constexpr int kScancodeBackslash = 49;
constexpr int kScancodeSemicolon = 51;
constexpr int kScancodeApostrophe = 52;
constexpr int kScancodeGrave = 53;
constexpr int kScancodeComma = 54;
constexpr int kScancodePeriod = 55;
constexpr int kScancodeSlash = 56;
constexpr int kScancodeF1 = 58;
constexpr int kScancodeF3 = 60;
constexpr int kScancodeF6 = 63;
constexpr int kScancodeF12 = 69;
constexpr int kScancodeInsert = 73;
constexpr int kScancodeHome = 74;
constexpr int kScancodePageUp = 75;
constexpr int kScancodeDelete = 76;
constexpr int kScancodeEnd = 77;
constexpr int kScancodePageDown = 78;
constexpr int kScancodeRight = 79;
constexpr int kScancodeLeft = 80;
constexpr int kScancodeDown = 81;
constexpr int kScancodeUp = 82;
constexpr int kScancodeLCtrl = 224;
constexpr int kScancodeLShift = 225;
constexpr int kScancodeLAlt = 226;
constexpr int kScancodeRCtrl = 228;
constexpr int kScancodeRShift = 229;
constexpr int kScancodeRAlt = 230;
constexpr int kSdlkScancodeMask = 1 << 30;

int effective_scancode(int sdl_scancode, int sdl_keycode) {
  if (sdl_scancode > 0) return sdl_scancode;
  if ((sdl_keycode & kSdlkScancodeMask) != 0) return sdl_keycode & ~kSdlkScancodeMask;
  return 0;
}

std::string key_name_from_raw(int sdl_scancode, int sdl_keycode) {
  const int sc = effective_scancode(sdl_scancode, sdl_keycode);
  if (sc >= kScancodeA && sc <= kScancodeZ) return std::string(1u, static_cast<char>('A' + (sc - kScancodeA)));
  if (sc >= kScancode1 && sc <= kScancode9) return std::string(1u, static_cast<char>('1' + (sc - kScancode1)));
  if (sc == kScancode0) return "0";
  if (sc >= kScancodeF1 && sc <= kScancodeF12) return "F" + std::to_string(1 + (sc - kScancodeF1));
  switch (sc) {
    case kScancodeReturn:
      return "Return";
    case kScancodeBackspace:
      return "Backspace";
    case kScancodeTab:
      return "Tab";
    case kScancodeSpace:
      return "Space";
    case kScancodeMinus:
      return "-";
    case kScancodeEquals:
      return "=";
    case kScancodeLeftBracket:
      return "[";
    case kScancodeRightBracket:
      return "]";
    case kScancodeBackslash:
      return "\\";
    case kScancodeSemicolon:
      return ";";
    case kScancodeApostrophe:
      return "'";
    case kScancodeGrave:
      return "`";
    case kScancodeComma:
      return "Comma";
    case kScancodePeriod:
      return "Period";
    case kScancodeSlash:
      return "/";
    case kScancodeInsert:
      return "Insert";
    case kScancodeHome:
      return "Home";
    case kScancodePageUp:
      return "PageUp";
    case kScancodeDelete:
      return "Delete";
    case kScancodeEnd:
      return "End";
    case kScancodePageDown:
      return "PageDown";
    case kScancodeRight:
      return "Right";
    case kScancodeLeft:
      return "Left";
    case kScancodeDown:
      return "Down";
    case kScancodeUp:
      return "Up";
    case kScancodeLCtrl:
      return "LeftCtrl";
    case kScancodeLShift:
      return "LeftShift";
    case kScancodeLAlt:
      return "LeftAlt";
    case kScancodeRCtrl:
      return "RightCtrl";
    case kScancodeRShift:
      return "RightShift";
    case kScancodeRAlt:
      return "RightAlt";
    default:
      break;
  }
  if (sdl_keycode == 32) return "Space";
  if (sdl_keycode == 9) return "Tab";
  if (sdl_keycode == 13) return "Return";
  if (sdl_keycode == 8) return "Backspace";
  if (sdl_keycode == ',') return "Comma";
  if (sdl_keycode == '.') return "Period";
  if (sdl_keycode >= 'a' && sdl_keycode <= 'z') {
    return std::string(1u, static_cast<char>(std::toupper(static_cast<unsigned char>(sdl_keycode))));
  }
  if (sdl_keycode >= 33 && sdl_keycode <= 126) return std::string(1u, static_cast<char>(sdl_keycode));
  return {};
}

const std::vector<std::string>& canonical_tab_names() {
  static const std::vector<std::string> kTabs = {"DISPLAY", "AUDIO", "GAMEPLAY", "CONTROLS", "ENGINE"};
  return kTabs;
}

bool try_parse_percent(std::string_view value, float& out_pct) {
  if (value.empty() || value.back() != '%') return false;
  std::string num(value.substr(0u, value.size() - 1u));
  char* end = nullptr;
  const double v = std::strtod(num.c_str(), &end);
  if (end == num.c_str() || !end || *end != '\0') return false;
  out_pct = static_cast<float>(v);
  return true;
}

std::string setting_description(const SettingsPage::DisplayRow& dr) {
  if (dr.is_save) {
    return "Applies all modified settings immediately and writes them to settings.txt for future sessions.";
  }
  if (dr.is_rebind) {
    return dr.capturing
               ? "Listening for a keyboard key. Press any key to assign this control, or press Escape to cancel."
               : "Press Confirm or click to capture a new keyboard key for this driving action. Conflicting keys swap "
                 "cleanly.";
  }
  const std::string id = shift::core::lower_ascii(dr.id);
  if (id == "fps cap") return "Limits frame pacing to reduce heat and stabilize frame times (0 matches display Hz).";
  if (id == "vsync") return "Selects presentation mode: FIFO (tear-free), Mailbox (low latency), or Immediate.";
  if (id == "preset") return "Applies a coordinated graphics quality preset across shadows, anti-aliasing, and LOD.";
  if (id == "resolution" || id == "render scale") {
    return "Sets internal 3D scene resolution while keeping UI crisp at native display resolution.";
  }
  if (id == "upscaler" || id == "sharpening") {
    return "Configures spatial or temporal upscaling and RCAS/CAS sharpening strength.";
  }
  if (id == "msaa" || id == "anti-aliasing") {
    return "Controls hardware MSAA (+ Alpha-to-Coverage) and modern post-process AA (FXAA, SMAA 1x, or native TAA).";
  }
  if (id == "shadows" || id == "shadow pcss" || id == "shadow distance") {
    return "Controls cascaded sun shadow resolution, percentage-closer soft shadows, and draw range.";
  }
  if (id == "ssao" || id == "contact shadows") {
    return "Adds screen-space ambient occlusion and fine-scale contact shading around tyres and chassis.";
  }
  if (id == "tonemapper" || id == "bloom" || id == "brightness") {
    return "Tunes HDR-to-display filmic tone mapping, bloom highlights, and gamma brightness offset.";
  }
  if (id == "fullscreen") return "Switches between fullscreen and windowed presentation without restarting.";
  if (id == "texture cap" || id == "anisotropy" || id == "mip bias" || id == "model lod" || id == "draw distance" ||
      id == "max lod") {
    return "Adjusts texture filtering sharpness, VRAM mip cap, model detail distance, and world streaming range.";
  }
  if (id == "master volume" || id == "radio volume" || id == "sound" || id == "radio" || id == "mute") {
    return "Controls live master output level, radio/soundtrack mix, and instant mute across all audio buses.";
  }
  if (id.rfind("mix ", 0u) == 0u) {
    return "Fine-tunes the relative bus gain (0% to 200%) for engine, tyres, wind, ambience, music, or voice.";
  }
  if (id == "units") return "Switches speedometer and distance readouts live between Imperial (MPH) and Metric (km/h).";
  if (id == "braking" || id == "steering" || id == "traction control" || id == "stability control" ||
      id == "shifting" || id == "driving line" || id == "rewind" || id == "difficulty" || id == "difficulty preset") {
    return "Adjusts driving assists and AI difficulty live. Tougher assists increase event credit bonuses.";
  }
  return "Use Left/Right or click the arrows to adjust this setting live. Changes apply immediately with no restart.";
}

float max_percent_for_row(const SettingsPage& page, const std::string& id) {
  const auto labels = page.choice_labels(id);
  if (labels.size() < 3u) return 0.0f;
  float max_pct = 100.0f;
  for (const auto& lbl : labels) {
    float candidate = 0.0f;
    if (try_parse_percent(lbl, candidate)) max_pct = std::max(max_pct, candidate);
  }
  return max_pct;
}

overlay_ui::RowParams build_row_params(const SettingsPage& page, const SettingsPage::DisplayRow& dr,
                                       const shift::ui::EngineOverlayTheme& t) {
  overlay_ui::RowParams rp{};
  rp.label = dr.name;
  rp.value = dr.value;
  rp.selected = dr.selected;
  rp.arrows = (!dr.is_save && !dr.is_rebind);
  if (dr.is_save) {
    rp.badge_tag = "ENTER";
    rp.badge_color = t.status_ok;
    rp.row_accent = t.status_ok;
    return rp;
  }
  if (dr.is_rebind) {
    rp.badge_tag = dr.capturing ? "WAIT" : "KEY";
    rp.badge_color = dr.capturing ? t.status_warn : t.status_info;
    return rp;
  }
  const std::string val_lo = shift::core::lower_ascii(dr.value);
  if (val_lo == "on" || val_lo == "off") {
    rp.has_checkbox = true;
    rp.checked = (val_lo == "on");
    return rp;
  }
  float pct = 0.0f;
  const float max_pct = try_parse_percent(dr.value, pct) ? max_percent_for_row(page, dr.id) : 0.0f;
  if (max_pct > 0.0f) {
    rp.has_slider = true;
    rp.slider_norm = std::clamp(pct / max_pct, 0.0f, 1.0f);
  }
  return rp;
}

}  // namespace

void EngineSettingsMenu::load_tokens(const std::vector<std::string>& tokens) {
  page_.load(tokens);
}

void EngineSettingsMenu::open(bool perf_overlay_open) {
  perf_overlay_open_ = perf_overlay_open;
  notice_.clear();
  page_.open();
}

void EngineSettingsMenu::close() {
  page_.close();
}

bool EngineSettingsMenu::is_open() const {
  return page_.is_open();
}

bool EngineSettingsMenu::capturing_key() const {
  return page_.capturing_key();
}

void EngineSettingsMenu::set_perf_overlay_open(bool open) {
  perf_overlay_open_ = open;
}

void EngineSettingsMenu::set_notice(std::string notice) {
  notice_ = std::move(notice);
}

std::vector<SettingsPage::DisplayRow> EngineSettingsMenu::active_tab_rows() const {
  std::vector<SettingsPage::DisplayRow> out;
  const SettingsPage::Tab active = page_.active_tab();
  for (const auto& dr : page_.display_rows()) {
    if (dr.tab == active) out.push_back(dr);
  }
  return out;
}

EngineSettingsStepResult EngineSettingsMenu::execute_confirm() {
  EngineSettingsStepResult res{};
  if (page_.on_save_line()) {
    page_.mark_clean();
    page_.close();
    res.apply_live = true;
    res.persist = true;
    res.closed = true;
    notice_ = "Settings saved and applied";
    return res;
  }
  if (page_.on_rebind_row()) {
    page_.begin_rebind();
    notice_ = "Press any key to rebind (ESC to cancel)";
    return res;
  }
  page_.step(1);
  res.apply_live = true;
  return res;
}

EngineSettingsStepResult EngineSettingsMenu::execute_close_and_save() {
  EngineSettingsStepResult res{};
  page_.mark_clean();
  page_.close();
  res.apply_live = true;
  res.persist = true;
  res.closed = true;
  return res;
}

EngineSettingsStepResult EngineSettingsMenu::reset_selected_row() {
  EngineSettingsStepResult res{};
  if (page_.on_save_line() || page_.on_rebind_row()) return res;
  for (const auto& dr : active_tab_rows()) {
    if (dr.selected && !dr.id.empty()) {
      page_.reset_rows({dr.id});
      res.apply_live = true;
      notice_ = "Reset '" + dr.name + "' to default";
      break;
    }
  }
  return res;
}

EngineSettingsStepResult EngineSettingsMenu::handle_nav(ShellNavInput nav) {
  EngineSettingsStepResult res{};
  if (!page_.is_open()) return res;

  if (page_.capturing_key()) {
    if (nav == ShellNavInput::kBack) {
      page_.cancel_rebind();
      notice_ = "Key rebind cancelled";
    }
    return res;
  }

  switch (nav) {
    case ShellNavInput::kUp:
      page_.move(-1);
      break;
    case ShellNavInput::kDown:
      page_.move(1);
      break;
    case ShellNavInput::kLeft:
      if (!page_.on_save_line() && !page_.on_rebind_row()) {
        page_.step(-1);
        res.apply_live = true;
      }
      break;
    case ShellNavInput::kRight:
      if (!page_.on_save_line() && !page_.on_rebind_row()) {
        page_.step(1);
        res.apply_live = true;
      }
      break;
    case ShellNavInput::kTabPrev:
      page_.switch_tab(-1);
      break;
    case ShellNavInput::kTabNext:
      page_.switch_tab(1);
      break;
    case ShellNavInput::kSecondary:
      perf_overlay_open_ = !perf_overlay_open_;
      res.toggle_perf_overlay = true;
      notice_ = perf_overlay_open_ ? "Performance overlay enabled (F3)" : "Performance overlay hidden (F3)";
      break;
    case ShellNavInput::kConfirm:
      return execute_confirm();
    case ShellNavInput::kBack:
      return execute_close_and_save();
    default:
      break;
  }
  return res;
}

EngineSettingsStepResult EngineSettingsMenu::handle_raw_key(int sdl_scancode, int sdl_keycode) {
  EngineSettingsStepResult res{};
  if (!page_.is_open()) return res;

  const int sc = effective_scancode(sdl_scancode, sdl_keycode);
  const bool is_escape = (sc == kScancodeEscape || sdl_keycode == 27);

  if (page_.capturing_key()) {
    if (is_escape) {
      page_.cancel_rebind();
      notice_ = "Key rebind cancelled";
      return res;
    }
    const std::string kn = key_name_from_raw(sdl_scancode, sdl_keycode);
    if (!kn.empty() && page_.commit_rebind(kn)) {
      res.apply_live = true;
      notice_ = "Bound key: " + kn;
    }
    return res;
  }

  if (sc == kScancodeF3) {
    perf_overlay_open_ = !perf_overlay_open_;
    res.toggle_perf_overlay = true;
    notice_ = perf_overlay_open_ ? "Performance overlay enabled (F3)" : "Performance overlay hidden (F3)";
    return res;
  }
  if (is_escape || sc == kScancodeF6) {
    return execute_close_and_save();
  }
  if (sc == kScancodeTab || sdl_keycode == 9 || sc == (kScancodeA + ('e' - 'a')) || sdl_keycode == 'e' ||
      sdl_keycode == 'E') {
    page_.switch_tab(1);
    return res;
  }
  if (sc == (kScancodeA + ('q' - 'a')) || sdl_keycode == 'q' || sdl_keycode == 'Q') {
    page_.switch_tab(-1);
    return res;
  }
  if (sc == (kScancodeA + ('r' - 'a')) || sdl_keycode == 'r' || sdl_keycode == 'R' || sc == kScancodeBackspace ||
      sdl_keycode == 8) {
    return reset_selected_row();
  }
  return res;
}

EngineSettingsStepResult EngineSettingsMenu::handle_pointer(float mx_px, float my_px, uint32_t fb_w, uint32_t fb_h,
                                                            bool clicked, const std::vector<ui::HitZone>& hits) {
  EngineSettingsStepResult res{};
  if (!page_.is_open() || fb_w == 0u || fb_h == 0u) return res;
  if (page_.capturing_key()) return res;

  ui::HitZone hz{};
  if (!ui::hit_test_zones(hits, mx_px, my_px, hz)) return res;

  if (hz.group == ui::kHitTab) {
    if (clicked && hz.index >= 0 && hz.index < static_cast<int>(SettingsPage::Tab::kCount)) {
      page_.select_tab(hz.index);
    }
    return res;
  }

  const auto rows = active_tab_rows();
  if (hz.index < 0 || static_cast<size_t>(hz.index) >= rows.size()) return res;
  const auto& dr = rows[static_cast<size_t>(hz.index)];

  if (hz.group == ui::kHitRow) {
    page_.select_row(dr.flat_index);
    if (clicked) return execute_confirm();
    return res;
  }
  if (hz.group == ui::kHitStepLeft || hz.group == ui::kHitStepRight) {
    page_.select_row(dr.flat_index);
    if (clicked && !dr.is_save && !dr.is_rebind) {
      page_.step(hz.group == ui::kHitStepLeft ? -1 : 1);
      res.apply_live = true;
    }
    return res;
  }
  return res;
}

void EngineSettingsMenu::render(ui::List& out_ui, uint32_t fb_w, uint32_t fb_h, std::string_view title_badge) const {
  if (!page_.is_open() || fb_w == 0u || fb_h == 0u) return;

  const auto& t = overlay_ui::theme();
  const auto& tabs = canonical_tab_names();
  const int active_tab = std::clamp(static_cast<int>(page_.active_tab()), 0, static_cast<int>(tabs.size()) - 1);
  const auto rows = active_tab_rows();

  overlay_ui::BladeSpec spec{};
  spec.title = "ENGINE SETTINGS";
  spec.eyebrow = title_badge.empty() ? (t.display_name + "  //  LIVE CONFIGURATION")
                                     : (std::string(title_badge) + "  //  LIVE CONFIGURATION");
  spec.status_kicker = "PERF OVERLAY (F3)";
  spec.status_value = perf_overlay_open_ ? "ACTIVE" : "OFF";
  spec.status_tag = perf_overlay_open_ ? "ON" : "F3";
  spec.status_color = perf_overlay_open_ ? t.status_ok : t.status_info;
  spec.tabs = tabs;
  spec.active_tab = active_tab;
  spec.show_tab_bumpers = true;
  spec.list_header = tabs[static_cast<size_t>(active_tab)];
  spec.max_visible = 9;

  int sel_idx = 0;
  spec.rows.reserve(rows.size());
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto& dr = rows[i];
    if (dr.selected) sel_idx = static_cast<int>(i);
    spec.rows.push_back(build_row_params(page_, dr, t));
  }

  spec.selected_index = sel_idx;
  spec.list_header_right =
      rows.empty() ? std::string("0 / 0") : (std::to_string(sel_idx + 1) + " / " + std::to_string(rows.size()));

  spec.detail_header = "SETTING DETAILS";
  if (!rows.empty()) {
    const auto& sel = rows[static_cast<size_t>(sel_idx)];
    spec.detail_title = sel.name;
    spec.detail_paragraphs.push_back(setting_description(sel));
    spec.detail_kvs.push_back({"Current Value", sel.value, t.accent_secondary});
    spec.detail_kvs.push_back({"Category", tabs[static_cast<size_t>(active_tab)], t.text_primary});
    spec.detail_kvs.push_back(
        {"Unsaved Changes", page_.dirty() ? "Pending" : "Synced", page_.dirty() ? t.status_warn : t.status_ok});
    spec.detail_kvs.push_back({"Apply Mode", "Live (No Restart)", t.status_ok});
    spec.detail_kvs.push_back({"Perf Overlay (F3)", perf_overlay_open_ ? "Enabled" : "Hidden",
                               perf_overlay_open_ ? t.status_ok : t.text_secondary});
  }
  spec.detail_footer =
      "Press R/Backspace to reset row, F3 to toggle Performance Overlay, or Save/Back to write settings.txt.";
  spec.notice = notice_;

  if (page_.capturing_key()) {
    spec.prompts = {{"ESC", "Cancel Capture"}};
  } else {
    spec.prompts = {
        {"A", "Change / Select"},
        {"DPAD_LR", "Adjust"},
        {"LB", "Prev Tab"},
        {"RB", "Next Tab"},
        {"Y", perf_overlay_open_ ? "Hide Perf HUD" : "Show Perf HUD"},
        {"B", "Save & Close"},
    };
  }

  overlay_ui::blade_screen(out_ui, static_cast<float>(fb_w), static_cast<float>(fb_h), spec);
}

}  // namespace carview
