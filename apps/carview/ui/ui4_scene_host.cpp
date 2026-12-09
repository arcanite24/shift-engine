#include "ui/ui4_gpu_bridge.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <initializer_list>
#include <unordered_map>
#include <unordered_set>

#include "screens/world_map_projection.h"
#include "shift/core/string_utils.h"
#include "titles/shared/forzatech_ui_codecs.h"

namespace carview {
namespace {

using shift::core::iends_with_ascii;
using shift::core::lower_ascii;

struct SceneCandidate {
  std::string stem;
  std::string archive_vpath;
  std::string fbf_path;
  std::string bsg_path;
  std::string bgf_path;
  bool from_archive = true;
};

void collect_candidates_from_paths(const std::vector<std::string>& paths, const std::string& archive_vpath,
                                   bool from_archive, std::vector<SceneCandidate>& out) {
  std::unordered_map<std::string, std::array<std::string, 3>> grouped;
  for (const auto& p : paths) {
    int kind = -1;
    if (iends_with_ascii(p, ".fbf"))
      kind = 0;
    else if (iends_with_ascii(p, ".bsg"))
      kind = 1;
    else if (iends_with_ascii(p, ".bgf"))
      kind = 2;
    if (kind < 0) continue;
    const std::string stem_key = lower_ascii(p.substr(0, p.size() - 4));
    grouped[stem_key][size_t(kind)] = p;
  }
  for (auto& [stem_key, files] : grouped) {
    if (files[0].empty() || files[1].empty()) continue;
    SceneCandidate c{};
    c.stem = stem_key;
    c.archive_vpath = archive_vpath;
    c.fbf_path = std::move(files[0]);
    c.bsg_path = std::move(files[1]);
    c.bgf_path = std::move(files[2]);
    c.from_archive = from_archive;
    out.push_back(std::move(c));
  }
}

bool try_load_candidate(const shift::vfs::VirtualFileSystem& vfs, const shift::vfs::StreamingZipArchive* ui_zip,
                        const SceneCandidate& cand, std::unique_ptr<shift::ui::AnarkUiRuntime>& out_rt,
                        size_t& out_cmds) {
  std::vector<uint8_t> fbf, bsg, bgf;
  bool ok = false;
  if (cand.from_archive && ui_zip != nullptr) {
    ok = ui_zip->read_member(cand.fbf_path, fbf, nullptr) && ui_zip->read_member(cand.bsg_path, bsg, nullptr);
    if (ok && !cand.bgf_path.empty()) (void)ui_zip->read_member(cand.bgf_path, bgf, nullptr);
  } else {
    ok = vfs.read_file(cand.fbf_path, fbf, nullptr) && vfs.read_file(cand.bsg_path, bsg, nullptr);
    if (ok && !cand.bgf_path.empty()) (void)vfs.read_file(cand.bgf_path, bgf, nullptr);
  }
  if (!ok) return false;

  auto rt = std::make_unique<shift::ui::AnarkUiRuntime>();
  if (!rt->load_scene_bytes(cand.stem, fbf, bsg, bgf, nullptr)) return false;
  rt->step(1.0f / 60.0f);
  shift::ui::UiCanvasFrame probe_frame{};
  probe_frame.width = 1280.0f;
  probe_frame.height = 720.0f;
  std::vector<shift::ui::UiDrawCommand> probe_cmds;
  rt->emit_draw_list(probe_frame, probe_cmds);
  out_cmds = probe_cmds.size();
  out_rt = std::move(rt);
  return true;
}

std::string vm_lookup_text(const shift::ui::UiViewModel& vm, std::initializer_list<const char*> keys) {
  for (const char* k : keys) {
    if (auto it = vm.strings.find(k); it != vm.strings.end() && !it->second.empty()) {
      return it->second;
    }
    if (auto nit = vm.numbers.find(k); nit != vm.numbers.end()) {
      char buf[64];
      std::snprintf(buf, sizeof(buf), "%.0f", double(nit->second));
      return buf;
    }
  }
  return {};
}

void apply_viewmodel_to_scene_nodes(shift::ui::AnarkUiRuntime& rt, const shift::ui::UiViewModel& vm) {
  const std::string speed_s = vm_lookup_text(vm, {"speed_text", "speed", "speed_kmh", "speed_mph"});
  const std::string rpm_s = vm_lookup_text(vm, {"rpm_text", "rpm"});
  const std::string gear_s = vm_lookup_text(vm, {"gear_text", "gear"});
  const std::string lap_s = vm_lookup_text(vm, {"lap_text", "lap"});
  const std::string pos_s = vm_lookup_text(vm, {"position_text", "position"});
  const std::string car_s = vm_lookup_text(vm, {"car_name", "car"});
  const std::string track_s = vm_lookup_text(vm, {"track_name", "track"});
  const std::string radio_s = vm_lookup_text(vm, {"radio", "soundtrack", "station"});
  const std::string credits_s = vm_lookup_text(vm, {"credits_text", "credits"});
  const std::string xp_s = vm_lookup_text(vm, {"xp_text", "xp"});
  const std::string level_s = vm_lookup_text(vm, {"level_text", "level"});
  const std::string career_s = vm_lookup_text(vm, {"career_status", "status"});

  bool dirty_lap = false;
  if (auto fit = vm.flags.find("dirty_lap"); fit != vm.flags.end()) dirty_lap = fit->second;

  const auto& sc = rt.scene();
  for (size_t i = 0; i < sc.nodes.size(); ++i) {
    const int oi = sc.nodes[i].object_index;
    if (oi < 0 || size_t(oi) >= sc.objects.size()) continue;
    const auto& obj = sc.objects[size_t(oi)];
    if (obj.kind != ft360::UiObjectKind::kText) continue;
    if (vm.strings.find(obj.name) != vm.strings.end()) continue;

    const std::string lo = lower_ascii(obj.name);
    if (!speed_s.empty() && (lo.find("speed") != std::string::npos || lo.find("mph") != std::string::npos ||
                             lo.find("kmh") != std::string::npos)) {
      rt.set_node_text(int(i), speed_s);
    } else if (!rpm_s.empty() && (lo.find("rpm") != std::string::npos || lo.find("tach") != std::string::npos)) {
      rt.set_node_text(int(i), rpm_s);
    } else if (!gear_s.empty() && lo.find("gear") != std::string::npos) {
      rt.set_node_text(int(i), gear_s);
    } else if (lo.find("dirty") != std::string::npos) {
      rt.set_node_text(int(i), dirty_lap ? "[!]" : "");
    } else if (!lap_s.empty() && lo.find("lap") != std::string::npos) {
      rt.set_node_text(int(i), lap_s);
    } else if (!pos_s.empty() && (lo.find("pos") != std::string::npos || lo.find("place") != std::string::npos ||
                                  lo.find("rank") != std::string::npos)) {
      rt.set_node_text(int(i), pos_s);
    } else if (!car_s.empty() && (lo.find("carname") != std::string::npos || lo.find("car_name") != std::string::npos ||
                                  lo.find("vehicle") != std::string::npos)) {
      rt.set_node_text(int(i), car_s);
    } else if (!track_s.empty() && (lo.find("track") != std::string::npos || lo.find("circuit") != std::string::npos ||
                                    lo.find("location") != std::string::npos)) {
      rt.set_node_text(int(i), track_s);
    } else if (!radio_s.empty() && (lo.find("radio") != std::string::npos || lo.find("station") != std::string::npos ||
                                    lo.find("music") != std::string::npos)) {
      rt.set_node_text(int(i), radio_s);
    } else if (!credits_s.empty() && (lo.find("credit") != std::string::npos || lo.find("_cr") != std::string::npos)) {
      rt.set_node_text(int(i), credits_s);
    } else if (!xp_s.empty() &&
               (lo.find("_xp") != std::string::npos || lo == "xp" || lo.find("driverxp") != std::string::npos)) {
      rt.set_node_text(int(i), xp_s);
    } else if (!level_s.empty() && (lo.find("level") != std::string::npos || lo.find("lvl") != std::string::npos)) {
      rt.set_node_text(int(i), level_s);
    } else if (!career_s.empty() &&
               (lo.find("career") != std::string::npos || lo.find("status") != std::string::npos)) {
      rt.set_node_text(int(i), career_s);
    }
  }
}

void step_and_emit_runtime(shift::ui::AnarkUiRuntime& rt, const shift::ui::UiViewModel& vm, float dt,
                           std::vector<shift::ui::UiDrawCommand>& out_cmds) {
  rt.bind_view_model(vm);
  apply_viewmodel_to_scene_nodes(rt, vm);
  rt.step(std::clamp(dt, 0.0f, 0.1f));
  shift::ui::UiCanvasFrame frame{};
  frame.width = 1280.0f;
  frame.height = 720.0f;
  rt.emit_draw_list(frame, out_cmds);
}

}  // namespace

MultiGameUiScreen parse_multi_game_ui_screen(std::string_view name) {
  const std::string lo = lower_ascii(name);
  if (lo == "pause" || lo == "pausemenu" || lo == "pause_menu") return MultiGameUiScreen::kPause;
  if (lo == "map" || lo == "worldmap" || lo == "world_map" || lo == "roadtrip" || lo == "road_trip" || lo == "season" ||
      lo == "seasonplay" || lo == "career" || lo == "calendar" || lo == "map_or_season") {
    return MultiGameUiScreen::kMapOrSeason;
  }
  if (lo == "prerace" || lo == "pre_race" || lo == "pre-race" || lo == "event" || lo == "lobby" || lo == "grid") {
    return MultiGameUiScreen::kPreRace;
  }
  if (lo == "postrace" || lo == "post_race" || lo == "post-race" || lo == "results" || lo == "result" ||
      lo == "leaderboard") {
    return MultiGameUiScreen::kPostRace;
  }
  if (lo == "title" || lo == "pressstart" || lo == "press_start" || lo == "press-start" || lo == "boot" ||
      lo == "titlescreen" || lo == "title_screen") {
    return MultiGameUiScreen::kTitle;
  }
  if (lo == "loading" || lo == "load" || lo == "loadingscreen" || lo == "loading_screen") {
    return MultiGameUiScreen::kLoading;
  }
  if (lo == "controls" || lo == "controller" || lo == "gamma" || lo == "control" || lo == "keybinds" ||
      lo == "controls_gamma") {
    return MultiGameUiScreen::kControls;
  }
  return MultiGameUiScreen::kHud;
}

const char* multi_game_ui_screen_name(MultiGameUiScreen screen) {
  switch (screen) {
    case MultiGameUiScreen::kHud:
      return "hud";
    case MultiGameUiScreen::kPause:
      return "pause";
    case MultiGameUiScreen::kMapOrSeason:
      return "map_or_season";
    case MultiGameUiScreen::kPreRace:
      return "prerace";
    case MultiGameUiScreen::kPostRace:
      return "postrace";
    case MultiGameUiScreen::kTitle:
      return "title";
    case MultiGameUiScreen::kLoading:
      return "loading";
    case MultiGameUiScreen::kControls:
      return "controls";
  }
  return "hud";
}

bool is_fullscreen_overlay_screen(MultiGameUiScreen screen) {
  return screen == MultiGameUiScreen::kTitle || screen == MultiGameUiScreen::kLoading ||
         screen == MultiGameUiScreen::kControls;
}

bool MultiGameUi4Host::init(const shift::vfs::VirtualFileSystem& vfs, std::string_view game_id, std::string* error) {
  vfs_ = &vfs;
  game_id_ = lower_ascii(game_id);
  last_cmds_.clear();
  last_cmd_count_ = 0;
  loading_defs_.clear();
  loading_tips_.clear();
  for (auto& s : slots_) s = ScreenSlot{};

  shift::vfs::StreamingZipArchive ui_zip;
  const bool have_ui_zip = ui_zip.open(vfs, "media/ui.zip", nullptr);

  std::vector<uint8_t> loading_defs_bytes;
  bool have_defs = vfs.read_file("media/ui/LoadingDefs.xml", loading_defs_bytes, nullptr);
  if (!have_defs && have_ui_zip) {
    std::string matched;
    if (ui_zip.has_member("loadingdefs.xml")) {
      have_defs = ui_zip.read_member("loadingdefs.xml", loading_defs_bytes, nullptr);
    } else if (ui_zip.find_by_basename("loadingdefs.xml", matched)) {
      have_defs = ui_zip.read_member(matched, loading_defs_bytes, nullptr);
    }
  }
  if (have_defs && !loading_defs_bytes.empty()) {
    std::string_view xml(reinterpret_cast<const char*>(loading_defs_bytes.data()), loading_defs_bytes.size());
    if (loading_defs_.parse_xml(xml)) {
      for (const auto& grp : loading_defs_.groups()) {
        for (const auto& tip : grp.tips) {
          loading_tips_.emplace_back(tip.title_raw, tip.message_raw);
        }
      }
    }
    if (loading_tips_.empty()) {
      parse_forzatech_loading_tips_xml(xml, loading_tips_);
    }
  }

  std::vector<SceneCandidate> candidates;
  if (have_ui_zip) collect_candidates_from_paths(ui_zip.list_members(), "media/ui.zip", true, candidates);
  const auto loose_files = vfs.list_files("media/ui");
  if (!loose_files.empty()) collect_candidates_from_paths(loose_files, {}, false, candidates);

  if (candidates.empty()) {
    if (error) *error = "no Anark UI4 scenes found in media/ui.zip or media/ui/";
    return false;
  }

  std::unordered_set<std::string> used_stems;
  for (size_t s_idx = 0; s_idx < kScreenCount; ++s_idx) {
    const MultiGameUiScreen scr = static_cast<MultiGameUiScreen>(s_idx);
    std::vector<std::pair<int, size_t>> ranked;
    for (size_t ci = 0; ci < candidates.size(); ++ci) {
      const int sc = score_forzatech_ui4_scene(candidates[ci].stem, game_id_, scr);
      if (sc > 0) ranked.emplace_back(sc, ci);
    }
    std::sort(ranked.begin(), ranked.end(), [&](const auto& a, const auto& b) {
      if (a.first != b.first) return a.first > b.first;
      return candidates[a.second].stem < candidates[b.second].stem;
    });

    std::unique_ptr<shift::ui::AnarkUiRuntime> fallback_rt;
    size_t fallback_ci = size_t(-1);
    size_t tried = 0;
    constexpr size_t kMaxProbePerScreen = 10;

    for (int pass = 0; pass < 2 && !slots_[s_idx].loaded; ++pass) {
      for (const auto& [score_val, ci] : ranked) {
        (void)score_val;
        const bool already_used = used_stems.find(candidates[ci].stem) != used_stems.end();
        if ((pass == 0 && already_used) || (pass == 1 && !already_used)) continue;
        if (tried >= kMaxProbePerScreen) break;
        ++tried;

        std::unique_ptr<shift::ui::AnarkUiRuntime> rt;
        size_t cmd_count = 0;
        if (!try_load_candidate(vfs, have_ui_zip ? &ui_zip : nullptr, candidates[ci], rt, cmd_count)) continue;

        if (cmd_count > 0) {
          slots_[s_idx] = {true, candidates[ci].archive_vpath, candidates[ci].stem, std::move(rt)};
          used_stems.insert(candidates[ci].stem);
          break;
        }
        if (!fallback_rt) {
          fallback_rt = std::move(rt);
          fallback_ci = ci;
        }
      }
    }

    if (!slots_[s_idx].loaded && fallback_rt && fallback_ci < candidates.size()) {
      slots_[s_idx] = {true, candidates[fallback_ci].archive_vpath, candidates[fallback_ci].stem,
                       std::move(fallback_rt)};
      used_stems.insert(candidates[fallback_ci].stem);
    }
  }

  if (loaded_scene_count() == 0) {
    if (error) *error = "failed to load any matching disc UI4 scenes for " + game_id_;
    return false;
  }
  return true;
}

bool MultiGameUi4Host::has_disc_scene(MultiGameUiScreen s) const {
  const size_t idx = size_t(s);
  return idx < kScreenCount && slots_[idx].loaded && slots_[idx].runtime != nullptr;
}

std::string MultiGameUi4Host::scene_name(MultiGameUiScreen s) const {
  const size_t idx = size_t(s);
  if (idx >= kScreenCount || !slots_[idx].loaded) return {};
  return slots_[idx].scene_stem;
}

std::string MultiGameUi4Host::active_scene_name() const {
  return scene_name(active_screen_);
}

size_t MultiGameUi4Host::loaded_scene_count() const {
  size_t count = 0;
  for (const auto& s : slots_) {
    if (s.loaded && s.runtime != nullptr) ++count;
  }
  return count;
}

void MultiGameUi4Host::cycle_screen() {
  active_screen_ = static_cast<MultiGameUiScreen>((uint8_t(active_screen_) + 1u) % uint8_t(kScreenCount));
}

std::pair<std::string, std::string> MultiGameUi4Host::loading_tip_keys(size_t index) const {
  if (loading_tips_.empty()) return {};
  return loading_tips_[index % loading_tips_.size()];
}

const shift::ui::LoadingTipEntry* MultiGameUi4Host::select_loading_tip(std::string_view group_name,
                                                                       double elapsed_s) const {
  return loading_defs_.select_tip(group_name, elapsed_s);
}

bool MultiGameUi4Host::render_active(Renderer* renderer, Ui4GpuBridge& bridge, const shift::ui::UiViewModel& vm,
                                     float dt, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui) {
  last_cmds_.clear();
  last_cmd_count_ = 0;
  map_anim_time_ += std::clamp(dt, 0.0f, 0.1f);

  if (is_fullscreen_overlay_screen(active_screen_)) {
    const size_t idx = size_t(active_screen_);
    if (idx < kScreenCount && slots_[idx].loaded && slots_[idx].runtime) {
      step_and_emit_runtime(*slots_[idx].runtime, vm, dt, last_cmds_);
      last_cmd_count_ = last_cmds_.size();
    }
    if (active_screen_ == MultiGameUiScreen::kTitle) {
      render_title_screen(renderer, bridge, vm, fb_w, fb_h, out_ui);
    } else if (active_screen_ == MultiGameUiScreen::kLoading) {
      render_loading_screen(renderer, bridge, vm, fb_w, fb_h, out_ui);
    } else if (active_screen_ == MultiGameUiScreen::kControls) {
      render_controls_screen(renderer, bridge, vm, fb_w, fb_h, out_ui);
    }
    if (last_cmd_count_ == 0u) last_cmd_count_ = out_ui.items().size();
    return !out_ui.empty();
  }

  const size_t idx = size_t(active_screen_);
  if (idx >= kScreenCount || !slots_[idx].loaded || !slots_[idx].runtime) return false;

  auto& slot = slots_[idx];
  step_and_emit_runtime(*slot.runtime, vm, dt, last_cmds_);
  last_cmd_count_ = last_cmds_.size();
  if (last_cmds_.empty()) return false;

  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  const float scale = std::min(fw / 1280.0f, fh / 720.0f);
  const float dst_w = 1280.0f * scale;
  const float dst_h = 720.0f * scale;
  const float dst_x = 0.5f * (fw - dst_w);
  const float dst_y = 0.5f * (fh - dst_h);

  bridge.emit_to_ui_list(renderer, vfs_, slot.archive_vpath, last_cmds_, 1280.0f, 720.0f, dst_x, dst_y, dst_w, dst_h,
                         out_ui);
  return true;
}

namespace {
constexpr WorldMapBounds kSouthernEuropeMapBounds{-7000.0, 20000.0, 1000.0, 12000.0};
constexpr std::array<const char*, 6> kWorldMapHubNames = {
    "Sisteron", "Saint-Martin", "Nice", "Castelletto", "San Giovanni", "Montellino",
};
}  // namespace

bool fh2_map_world_to_uv(double wx, double wz, float& out_u, float& out_v) {
  return world_to_map_uv(kSouthernEuropeMapBounds, wx, wz, out_u, out_v);
}

bool fh2_map_uv_to_world(float u, float v, double& out_wx, double& out_wz) {
  return map_uv_to_world(kSouthernEuropeMapBounds, u, v, out_wx, out_wz);
}

const char* MultiGameUi4Host::fh2_map_hub_name(int idx) {
  constexpr int kCount = int(kWorldMapHubNames.size());
  int norm = idx % kCount;
  if (norm < 0) norm += kCount;
  return kWorldMapHubNames[size_t(norm)];
}

void MultiGameUi4Host::fh2_map_select_delta(int delta) {
  constexpr int kCount = int(kWorldMapHubNames.size());
  int next = (fh2_map_state_.selected_hub_idx + delta) % kCount;
  if (next < 0) next += kCount;
  fh2_map_state_.selected_hub_idx = next;
}

void MultiGameUi4Host::fh2_map_zoom_delta(float dz) {
  fh2_map_state_.zoom = std::clamp(fh2_map_state_.zoom + dz, 1.0f, 2.6f);
}

void MultiGameUi4Host::fh2_map_pan_delta(float du, float dv) {
  fh2_map_state_.pan_u = std::clamp(fh2_map_state_.pan_u + du, -0.35f, 0.35f);
  fh2_map_state_.pan_v = std::clamp(fh2_map_state_.pan_v + dv, -0.35f, 0.35f);
}

}  // namespace carview
