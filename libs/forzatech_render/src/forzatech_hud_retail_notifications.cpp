// Retail FH1 Anark UI4 (947_HUD::CombinedNotification) toast and prompt dispatch.
#include "forzatech_hud_retail.h"

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <string_view>

#include "forzatech_hud_auth.h"
#include "forzatech_hud_retail_internal.h"
#include "scene_timeline.h"

namespace shift::forzatech_render {
namespace {

using namespace hud_retail_detail;

constexpr float kNotifyIconW = 60.0f;
constexpr float kNotifyPadL = 12.0f;
constexpr float kNotifyGap = 10.0f;
constexpr float kNotifyPadR = 20.0f;
constexpr float kNotifyCentreX = 644.0f;
constexpr float kNotifyTagPad = 8.0f;
constexpr float kNotifyTagDy = -8.0f;
constexpr float kNotifyLogoStretch = 1.33f;
constexpr float kNotifyLogoDx = 2.0f;
constexpr double kNotifyIn = 0.25;
constexpr double kNotifyOut = 0.5;
constexpr double kDefaultNotifyLife = 4.5;

struct NotifyPayload {
  std::string title;
  std::string detail;
  std::string tag;
  std::string credits;
  uint8_t icon = 0u;
  uint8_t raw_type = 0u;
  uint32_t seq = 0u;
  double age = 0.0;
  double life = kDefaultNotifyLife;
  float fallback_alpha = 1.0f;
  bool use_timeline = false;
};

float notify_alpha(double age, double life) {
  if (age < 0.0 || age > life) return 0.0f;
  const float in = float(std::clamp(age / kNotifyIn, 0.0, 1.0));
  const float out = float(std::clamp((life - age) / kNotifyOut, 0.0, 1.0));
  return std::min(in, out);
}

std::string strip_non_arg_tags(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '{') {
      const bool is_arg = (i + 2 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9' && s[i + 2] == '}');
      if (!is_arg) {
        const size_t close = s.find('}', i + 1);
        if (close != std::string_view::npos && close - i <= 64u) {
          i = close + 1;
          continue;
        }
      }
    }
    out.push_back(s[i++]);
  }
  return out;
}

std::string format_notify_args(std::string_view fmt, std::initializer_list<std::string_view> args) {
  std::string out;
  out.reserve(fmt.size() + 16u);
  for (size_t i = 0; i < fmt.size(); ++i) {
    if (fmt[i] == '{' && i + 2 < fmt.size() && fmt[i + 1] >= '0' && fmt[i + 1] <= '9' && fmt[i + 2] == '}') {
      const size_t idx = size_t(fmt[i + 1] - '0');
      if (idx < args.size()) {
        out.append(*(args.begin() + idx));
        i += 2;
        continue;
      }
    }
    out.push_back(fmt[i]);
  }
  return out;
}

NotifyPayload resolve_notify_payload(const RetailHudAssetHost::State& st, const ShiftDrivingHudState& hud,
                                     uint32_t frame_flags, bool has_notify, bool split_gear_hud) {
  NotifyPayload out;
  if (!has_notify) {
    out.title = hud.sponsor_name;
    char prog[128];
    std::snprintf(prog, sizeof(prog), "%d / %d  %s", hud.sponsor_progress, hud.sponsor_target, hud.sponsor_desc);
    out.detail = prog;
    out.icon = 1u;
    out.use_timeline = false;
    out.fallback_alpha = 1.0f;
    return out;
  }

  out.icon = hud.notify_icon;
  out.raw_type = hud.notify_pad0;
  out.tag = hud.notify_tag;
  out.seq = hud.notify_seq;
  out.life = (hud.notify_life_s > 0.0f) ? double(hud.notify_life_s) : kDefaultNotifyLife;
  out.age = (hud.notify_life_s <= 0.0f && hud.notify_age_s <= 0.0f) ? kNotifyIn : double(hud.notify_age_s);
  out.use_timeline = true;
  out.fallback_alpha = notify_alpha(out.age, out.life);

  std::string loc_title_str;
  std::string loc_msg_str;
  if (hud.notify_kind == 1u && hud.notify_title[0] == '\0') {
    const int found = hud.notify_arg0;
    const int total = (hud.notify_arg1 > 0) ? hud.notify_arg1 : 100;
    const std::string found_s = std::to_string(found);
    const std::string total_s = std::to_string(total);
    const std::string pct_s = found_s + "%";
    if (auto loc_title = st.strings.resolve_in_table("Activities", "IDS_FlyerCollected")) {
      loc_title_str = format_notify_args(strip_non_arg_tags(*loc_title), {found_s, total_s});
    } else if (!split_gear_hud) {
      loc_title_str = format_notify_args("{0}/{1} DISCOUNT SIGNS SMASHED", {found_s, total_s});
    }
    if (auto loc_msg = st.strings.resolve_in_table("Activities", "IDS_FlyerCollected_Message")) {
      loc_msg_str = format_notify_args(strip_non_arg_tags(*loc_msg), {pct_s});
    } else if (!split_gear_hud) {
      loc_msg_str = format_notify_args("Total upgrades discount: {0}", {pct_s});
    }
  }

  const AuthNotifyResolved resolved = resolve_auth_notify_text(frame_flags, hud, loc_title_str, loc_msg_str);
  out.title = resolved.title;
  if (const size_t nl = resolved.detail.find('\n'); nl != std::string::npos) {
    out.detail = resolved.detail.substr(0u, nl);
    out.credits = resolved.detail.substr(nl + 1u);
  } else {
    out.detail = resolved.detail;
  }
  return out;
}

bool apply_notify_state_anim(carview::SceneScreen& sc, int root, int state_node, double age, double life, uint32_t seq,
                             RetailHudAssetHost::State& st) {
  const fh1::UiScene* raw = sc.scene().scene();
  const bool new_seq = (seq != 0u && seq != st.notify_last_seq);
  if (new_seq) st.notify_last_seq = seq;
  const bool was_bound = (st.notify_tl.scene() == raw && st.notify_tl.ok());
  st.notify_tl.bind(raw, /*init_all_components=*/false);
  if (new_seq && was_bound) st.notify_tl.reset(/*init_all_components=*/false);
  if (!st.notify_tl.ok() || !carview::scene_timelines_enabled() || root < 0 || state_node < 0) return false;
  const int comp = st.notify_tl.item_of_node(root);
  if (comp < 0) return false;
  const auto& bgf = raw->bgf;
  const int hide = bgf.find_slide(uint32_t(comp), "HIDE");
  if (hide < 0 || bgf.find_slide(uint32_t(comp), "SHOW") < 0) return false;

  float hide_ms = 0.0f;
  for (const auto& tr : bgf.slides[size_t(hide)].tracks) {
    for (const auto& r : tr.refs) {
      if (!r.action && r.enabled && r.index < bgf.curves.size() && !bgf.curves[r.index].keys.empty()) {
        hide_ms = std::max(hide_ms, bgf.curves[r.index].keys.back().time_ms);
      }
    }
  }
  const double left_ms = (life - age) * 1000.0;
  const bool hiding = (left_ms <= double(hide_ms));
  const char* want = hiding ? "HIDE" : "SHOW";
  if (st.notify_tl.slide(uint32_t(comp)) != want) st.notify_tl.go_to(uint32_t(comp), want);
  const float time_ms = float(hiding ? std::max(0.0, double(hide_ms) - left_ms) : std::max(0.0, age * 1000.0));
  st.notify_tl.set_time(uint32_t(comp), time_ms);

  carview::SceneBindings sub;
  st.notify_tl.apply_subtree(sub, sc.scene(), state_node);
  if (auto it = sub.anim.find(state_node); it != sub.anim.end()) {
    sc.bindings().anim[state_node] = it->second;
  }
  return true;
}

void bind_notify_icons(carview::SceneScreen& sc, const carview::SceneDraw& sd, int tape, uint8_t icon, float left) {
  const int icons = direct_child(sd, tape, "Icons");
  if (icons < 0) return;
  const float icon_cx = left + kNotifyPadL + 0.5f * kNotifyIconW;
  const bool sponsor = (icon == 1u);
  const bool mail = (icon == 2u);
  for (int c : sd.children_of(icons)) {
    const std::string_view n = sd.object_name(c);
    const bool on = sponsor ? (n == "SponsorScaler") : (mail ? (n == "MailIcon") : (n == "MiscIcon"));
    if (!on) {
      sc.hide(c);
      continue;
    }
    if (sponsor) show_all(sc, c);
    sc.at(c).dx = icon_cx - sd.at(c)[0];
  }
  if (const int logo = find_child_path(sd, icons, "SponsorScaler/Sponsor"); sponsor && logo >= 0) {
    sc.at(logo).stretch_x = kNotifyLogoStretch;
    sc.at(logo).dx = kNotifyLogoDx;
  }
}

void bind_notify_tag(carview::SceneScreen& sc, const carview::SceneDraw& sd, int tape, std::string_view tag) {
  const int rank = direct_child(sd, tape, "RankIcon");
  if (rank < 0) return;
  if (tag.empty()) {
    sc.hide(rank);
    return;
  }
  show_all(sc, rank);
  const int bar = direct_child(sd, rank, "Bar");
  const int text = direct_child(sd, bar, "Text");
  const int pill = direct_child(sd, bar, "Bar");
  sc.text(text, std::string(tag));
  const float ttw = sd.measure(text, tag);
  if (text >= 0) {
    sc.at(text).dx = left_at(sd, text, tag, 640.0f - 0.5f * ttw);
    sc.at(text).dy = kNotifyTagDy;
    sc.at(text).tint = kDiscInk;
  }
  if (pill >= 0) {
    const float pl = 640.0f - 0.5f * ttw - kNotifyTagPad;
    sc.at(pill).dx = pl - sd.rect(pill)[0];
    sc.at(pill).dy = kNotifyTagDy;
    sc.at(pill).visible_width = ttw + 2.0f * kNotifyTagPad;
  }
}

void draw_combined_notification(RetailHudAssetHost::State& st, carview::SceneScreen& sc, carview::ui::List& l,
                                const ShiftDrivingHudState& hud, uint32_t frame_flags, bool has_notify,
                                bool split_gear_hud, float fw, float fh, float sc_val) {
  const NotifyPayload p = resolve_notify_payload(st, hud, frame_flags, has_notify, split_gear_hud);
  if (p.title.empty()) return;
  if (p.use_timeline && (p.age < 0.0 || p.age >= p.life)) return;

  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("CombinedNotification");
  const int state_node = direct_child(sd, root, "State");
  const int tape = find_child_path(sd, root, "State/DoubleTape");
  if (root < 0 || tape < 0) return;

  sc.bindings().fit_text = false;
  const bool animated = p.use_timeline && apply_notify_state_anim(sc, root, state_node, p.age, p.life, p.seq, st);
  if (!animated) {
    if (p.fallback_alpha <= 0.01f) return;
    sc.bindings().ignore_zero_alpha = true;
    sc.bindings().opacity = p.fallback_alpha;
  }

  const int t1 = direct_child(sd, tape, "TEXT1");
  const int t2 = direct_child(sd, tape, "TEXT2");
  const int t3 = direct_child(sd, tape, "TEXT3");
  const int credits_n = direct_child(sd, tape, "Credits");
  if (!p.tag.empty() && t3 >= 0) {
    sc.show(t3, 1.0f);
    sc.text(t3, p.tag);
  } else {
    sc.hide(t3);
  }
  if (!p.credits.empty() && credits_n >= 0) {
    show_all(sc, credits_n, 1.0f);
    sc.text(credits_n, p.credits);
  } else {
    sc.hide(credits_n);
  }
  if (st.notify_tl.ok() && carview::scene_timelines_enabled()) {
    const int comp = st.notify_tl.item_of_node(root);
    if (comp >= 0) {
      const char* mode_slide = nullptr;
      if (p.raw_type >= 1u && p.raw_type <= 8u) {
        static constexpr const char* kSponsorModes[8] = {"SET_MODE_SPONSOR1", "SET_MODE_SPONSOR2", "SET_MODE_SPONSOR3",
                                                         "SET_MODE_SPONSOR4", "SET_MODE_SPONSOR5", "SET_MODE_SPONSOR6",
                                                         "SET_MODE_SPONSOR7", "SET_MODE_SPONSOR8"};
        mode_slide = kSponsorModes[p.raw_type - 1u];
      } else if (p.icon == 1u) {
        mode_slide = "SET_MODE_SPONSOR";
      } else if (p.icon == 2u) {
        mode_slide = "SET_MODE_MAIL";
      } else {
        mode_slide = "SET_MODE_GENERAL";
      }
      if (sc.scene().scene()->bgf.find_slide(uint32_t(comp), mode_slide) >= 0) {
        st.notify_tl.go_to(uint32_t(comp), mode_slide);
      }
    }
  }

  const bool one_line = p.detail.empty();
  const float tw = std::max(sd.measure(t2, p.title), one_line ? 0.0f : sd.measure(t1, p.detail));
  const float total = kNotifyPadL + kNotifyIconW + kNotifyGap + tw + kNotifyPadR;
  const float left = kNotifyCentreX - 0.5f * total;
  const float text_x = left + kNotifyPadL + kNotifyIconW + kNotifyGap;

  sc.text(t2, p.title);
  if (t2 >= 0) {
    sc.at(t2).dx = left_at(sd, t2, p.title, text_x);
    sc.at(t2).tint = kWhite;
    if (one_line && t1 >= 0) sc.at(t2).dy = 0.5f * (sd.at(t1)[1] - sd.at(t2)[1]);
  }
  if (one_line) {
    sc.hide(t1);
  } else {
    sc.text(t1, p.detail);
    if (t1 >= 0) {
      sc.at(t1).dx = left_at(sd, t1, p.detail, text_x);
      sc.at(t1).tint = kSkillYellow;
    }
  }

  for (const char* panel_name : {"Panel", "Panel2"}) {
    const int panel = direct_child(sd, tape, panel_name);
    if (panel < 0) continue;
    sc.at(panel).dx = left - sd.rect(panel)[0];
    sc.at(panel).visible_width = total;
  }

  bind_notify_icons(sc, sd, tape, p.icon, left);
  bind_notify_tag(sc, sd, tape, p.tag);
  sc.draw(l, make_hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root);
}

void draw_speed_camera_widget(carview::SceneScreen& sc, carview::ui::List& l, const ShiftDrivingHudState& hud, float fw,
                              float fh, float sc_val) {
  if (hud.speed_trap_flash_alpha > 0.01f) {
    const float fa = std::clamp(hud.speed_trap_flash_alpha, 0.0f, 1.0f);
    const float edge = 28.0f * sc_val;
    const uint32_t hi = carview::ui::rgba(255, 255, 255, uint8_t(210.0f * fa));
    const uint32_t lo = carview::ui::rgba(255, 255, 255, 0);
    l.fullscreen_band(0.0f, 0.0f, fw, edge, hi, lo);
    l.fullscreen_band(0.0f, fh - edge, fw, fh, lo, hi);
    l.frame(0.0f, 0.0f, fw, fh, carview::ui::rgba(255, 255, 255, uint8_t(235.0f * fa)), 6.0f * sc_val);
  }
  if (!hud.speed_trap_active) return;
  const carview::SceneDraw& sd = sc.scene();
  const int root = sc.node("SpeedCamera");
  const int group = find_child(sd, root, "SpeedGroup");
  if (root < 0 || group < 0) return;
  const double val = hud.metric_units ? double(hud.speed_trap_kmh) : (double(hud.speed_trap_kmh) * 0.62137119);
  char sbuf[32];
  std::snprintf(sbuf, sizeof(sbuf), "%.1f", val);
  sc.bindings().fit_text = false;
  sc.show(root, 1.0f);
  sc.show(group, 1.0f);
  if (const int title = find_child(sd, group, "Title"); title >= 0) {
    show_all(sc, title, 1.0f);
    sc.text(find_child(sd, title, "Text"), hud.speed_trap_name[0] ? std::string(hud.speed_trap_name) : "SPEED TRAP");
  }
  if (const int speed = find_child(sd, group, "Speed"); speed >= 0) {
    show_all(sc, speed, 1.0f);
    sc.text(find_child(sd, speed, "speed"), sbuf);
    sc.text(find_child(sd, speed, "mph"), hud.metric_units ? "KM/H" : "MPH");
  }
  const int pb_node = find_child(sd, group, "SpeedPB");
  if (hud.speed_trap_pb && pb_node >= 0) {
    show_all(sc, pb_node, 1.0f);
    sc.text(find_child(sd, pb_node, "Text"), sbuf);
  } else {
    sc.hide(pb_node);
  }
  if (const int icon = find_child(sd, group, "PBIcon"); icon >= 0) {
    if (hud.speed_trap_pb) {
      show_all(sc, icon, 1.0f);
      sc.text(find_child(sd, icon, "NEW_PB"), "NEW PB!");
    } else {
      sc.hide(icon);
    }
  }
  thread_local carview::SceneTimeline sc_tl;
  sc_tl.bind(sd.scene(), /*init_all_components=*/false);
  if (sc_tl.ok() && carview::scene_timelines_enabled()) {
    const int comp = sc_tl.item_of_node(root);
    const char* want = hud.speed_trap_pb ? "SHOW_NEWPB" : "SHOW_OLDPB";
    if (comp >= 0 && sd.scene()->bgf.find_slide(uint32_t(comp), want) >= 0) {
      if (sc_tl.slide(uint32_t(comp)) != want) sc_tl.go_to(uint32_t(comp), want);
      sc_tl.apply_subtree(sc.bindings(), sd, root);
    }
  }
  sc.hide(find_child(sd, root, "CompLines"));
  sc.hide(find_child(sd, root, "Summary"));
  sc.hide(find_child(sd, root, "LeaderboardText"));
  sc.draw(l, make_hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root);
}

void draw_instruction_and_autosave(carview::SceneScreen& sc, carview::ui::List& l, const ShiftDrivingHudState& hud,
                                   float fw, float fh, float sc_val) {
  const carview::SceneDraw& sd = sc.scene();
  if (hud.instruction_active && hud.instruction_text[0] != '\0') {
    if (const int inst = sc.node("HUDInstruction"); inst >= 0) {
      sc.bindings().fit_text = false;
      show_all(sc, inst, 1.0f);
      if (const int txt = find_child(sd, inst, "TEXT_INSTRUCTION"); txt >= 0) {
        sc.text(txt, hud.instruction_text);
      } else if (const int t2 = find_child(sd, inst, "Text"); t2 >= 0) {
        sc.text(t2, hud.instruction_text);
      }
      sc.draw(l, make_hud_frame(hud.instruction_bottom ? HudAnchor::kBottom : HudAnchor::kTop, fw, fh, sc_val), inst);
    }
  }
  if (hud.autosave_active) {
    if (const int asv = sc.node("AutosaveIcon"); asv >= 0) {
      show_all(sc, asv, 1.0f);
      sc.draw(l, make_hud_frame(HudAnchor::kBottomRight, fw, fh, sc_val), asv);
    }
  }
}

}  // namespace

void RetailHudAssetHost::draw_notifications_and_prompts(carview::ui::List& l, const ShiftDrivingHudState& hud,
                                                        uint32_t frame_flags, float fw, float fh, float sc_val) const {
  if (!ready_ || !state_) return;
  if (hud.prompt_title[0] != '\0') {
    if (carview::SceneScreen* prompt_sc = acquire_hud_screen()) {
      (void)draw_activation_prompt(*this, *prompt_sc, l, hud, frame_flags, fw, fh, sc_val);
    }
  }
  if (hud.speed_trap_active || hud.speed_trap_flash_alpha > 0.01f) {
    if (carview::SceneScreen* sc = acquire_hud_screen()) {
      draw_speed_camera_widget(*sc, l, hud, fw, fh, sc_val);
    }
  }
  if ((hud.instruction_active && hud.instruction_text[0] != '\0') || hud.autosave_active) {
    if (carview::SceneScreen* sc = acquire_hud_screen()) {
      draw_instruction_and_autosave(*sc, l, hud, fw, fh, sc_val);
    }
  }
  const bool has_notify = (hud.notify_active != 0u);
  const bool has_legacy_sponsor = !has_notify && (hud.sponsor_active != 0u && hud.sponsor_name[0] != '\0');
  if (!has_notify && !has_legacy_sponsor) return;
  if (carview::SceneScreen* notify_sc = acquire_hud_screen()) {
    draw_combined_notification(*state_, *notify_sc, l, hud, frame_flags, has_notify, split_gear_hud_, fw, fh, sc_val);
  }
}

void draw_minimap_poi_icon(carview::ui::List& list, const MinimapIconSheets& sheets, float px, float py, float sc,
                           float s, uint8_t icon_id, uint32_t fallback_col, bool is_new, bool is_completed) {
  using carview::ui::rgba;
  const float psc = std::clamp(sc, 0.80f, 1.02f);
  if (sheets.split_hud && icon_id == 0u && sheets.has_large) {
    const std::array<float, 4> hub_uv{sheets.large_uv[0] + 5.0f * sheets.ldu, sheets.large_uv[1],
                                      sheets.large_uv[0] + 6.0f * sheets.ldu, sheets.large_uv[1] + 2.0f * sheets.ldv};
    const float hw = 36.0f * s * psc, hh = 72.0f * s * psc;
    list.image(px - hw, py - 1.65f * hh, px + hw, py + 0.35f * hh, hub_uv, rgba(255, 255, 255, 252));
    return;
  }
  if (sheets.split_hud && (icon_id == 7u || icon_id == 10u || icon_id == 11u) && sheets.has_sheet) {
    const float hs = (icon_id == 7u ? 30.0f : 28.0f) * s * psc;
    list.image(px - hs, py - hs, px + hs, py + hs, sheets.cell(icon_id == 7u ? 3 : 4, 0), rgba(255, 255, 255, 252));
    return;
  }
  if (sheets.has_sheet) {
    struct PoiIconDef {
      int col, row;
      float dyn_size;
      bool ring_green;
    };
    static constexpr std::array<PoiIconDef, 14> kPoiDefs{{
        {4, 2, 35.0f, false},  // 0: racecentral / festival hub
        {1, 2, 45.0f, false},  // 1: gas_station / horizon outpost
        {3, 2, 35.0f, false},  // 2: workshop / Dak's Garage
        {6, 2, 35.0f, false},  // 3: autoshow
        {2, 2, 35.0f, false},  // 4: paintshop
        {5, 2, 35.0f, false},  // 5: carclub
        {7, 2, 35.0f, false},  // 6: dlccenter / marketplace
        {1, 0, 45.0f, true},   // 7: career race event (+ wristband ring)
        {2, 1, 45.0f, false},  // 8: streetrace
        {0, 1, 45.0f, false},  // 9: exhibition / showcase
        {1, 3, 45.0f, false},  // 10: speed camera
        {7, 4, 45.0f, false},  // 11: speed zone
        {6, 3, 20.0f, false},  // 12: discount sign / flyer
        {0, 4, 45.0f, false},  // 13: barn find
    }};
    const auto& def = kPoiDefs[size_t(icon_id) % kPoiDefs.size()];
    int col = def.col, row = def.row;
    uint8_t alpha = 252u;
    if (is_completed) {
      if (icon_id == 12u) {
        col = 7;
        row = 3;
        alpha = 192u;
      } else if (icon_id == 13u) {
        col = 1;
        row = 4;
      } else if (icon_id == 10u) {
        col = 0;
        row = 3;
      } else if (icon_id == 11u) {
        col = 6;
        row = 4;
      }
    }
    const float icon_scale = (icon_id <= 6u) ? 0.96f : (icon_id == 7u ? 0.72f : 0.80f);
    if (icon_id <= 6u && !is_completed) alpha = 235u;
    const float hs = def.dyn_size * icon_scale * s * psc;
    list.image(px - hs, py - hs, px + hs, py + hs, sheets.cell(col, row), rgba(255, 255, 255, alpha));
    if (def.ring_green) {
      const uint32_t rc = (fallback_col && fallback_col != 0xFFFFFFFFu) ? fallback_col : rgba(102, 222, 40, 252);
      list.image(px - hs, py - hs, px + hs, py + hs, sheets.cell(0, 0), rc);
    }
    if (is_completed && (icon_id == 7u || icon_id == 8u || icon_id == 9u)) {
      list.image(px - hs, py - hs, px + hs, py + hs, sheets.cell(5, 1), rgba(255, 255, 255, 252));
    }
    if (is_new && !is_completed && icon_id <= 9u) {
      const float nhs = 45.0f * 0.70f * s * psc;
      const float ny = py - ((icon_id <= 6u) ? 20.0f : 23.0f) * s * psc;
      list.image_rotated(px, ny, nhs, nhs, 0.05236f, sheets.cell(3, 4), rgba(255, 255, 255, 252));
    }
  } else {
    const float r = 4.5f * s * sc;
    list.circle(px, py, r + 1.0f * s, rgba(0, 0, 0, 175));
    list.circle(px, py, r, fallback_col ? fallback_col : rgba(240, 242, 246, 235));
  }
}

}  // namespace shift::forzatech_render
