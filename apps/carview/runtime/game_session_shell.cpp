#include "runtime/game_session.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>

#include "cars/livery_compositor.h"
#include "garage/garage.h"
#include "shift/catalog/pi_bands.h"
#include "shift/core/string_utils.h"
#include "titles/shared/forzatech_side_thumbs.h"
#include "wave_d_physics_bridge.h"

namespace carview {

namespace {

namespace fs = std::filesystem;
using shift::core::lower_ascii;
using shift::core::upper_ascii;

std::string norm_shell_make(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char ch : s) {
    const unsigned char uc = static_cast<unsigned char>(ch);
    if (ch == '|')
      out.push_back('-');
    else if (ch == '\t' || ch == '\r' || ch == '\n')
      out.push_back(' ');
    else if (uc >= 32u && uc <= 126u) {
      if (ch == '~' || ch == '^' || ch == '`')
        out.push_back('-');
      else if (ch == '{' || ch == '}')
        out.push_back(' ');
      else
        out.push_back(static_cast<char>(std::toupper(uc)));
    }
  }
  return out;
}

void composite_and_apply_livery(GameSession& s, const cars::livery::LiveryDocument& ldoc) {
  cars::LiveryCompositor comp;
  cars::LiveryCanvas canvas;
  std::string lerr;
  if (comp.composite(ldoc, 1024u, canvas, /*apply_seam_bleed=*/true, /*full_uv_mode=*/true)) {
    if (s.sys.gpu_host.set_car_livery_rgba(s.player_asset_idx, canvas.rgba, canvas.width, canvas.height, lerr) &&
        !s.sys.car_paints.empty()) {
      s.sys.car_paints[0] = ldoc.base_paint_rgb;
    }
  }
}

void populate_disc_vinyl_shapes(GameSession& s) {
  if (s.caps.uses_third_party_procedural) return;
  std::vector<std::string> disc_shapes;
  for (const std::string& lv_path : {"media/livery.zip", "media/ui/livery.zip", "media/cars/livery.zip"}) {
    std::vector<uint8_t> lv_bytes;
    if (!s.vfs.read_file(lv_path, lv_bytes, nullptr)) continue;
    std::vector<shift::vfs::ZipMemberInfo> members;
    if (shift::vfs::list_zip_members_from_bytes(lv_bytes, members, nullptr)) {
      for (const auto& m : members) {
        if (disc_shapes.size() >= 64) break;
        if (!m.name.empty() && m.name.back() != '/') disc_shapes.push_back(m.name);
      }
    }
    if (!disc_shapes.empty()) break;
  }
  if (!disc_shapes.empty()) s.sys.game_shell.set_disc_vinyl_shapes(std::move(disc_shapes));
}

}  // namespace

void GameSession::populate_shell_catalog_and_events() {
  uint64_t start_cr = 150000;
  uint32_t start_lv = 1;
  uint64_t start_xp = 0;
  title->get_initial_shell_progression(*this, start_cr, start_lv, start_xp);
  sys.game_shell.init(game_id, badge, start_cr, start_lv, start_xp);

  constexpr size_t kMaxShellCars = 600u;
  std::vector<ShellCarEntry> shell_cars;
  const std::string active_media_lo = lower_ascii(car_stats.media_name);
  if (catalog) {
    bool has_title_garage = false;
    for (const auto& c : catalog->cars()) {
      if (title->is_car_owned_in_garage(int64_t(c.id))) {
        has_title_garage = true;
        break;
      }
    }
    shell_cars.reserve(std::min<size_t>(catalog->cars().size(), kMaxShellCars));
    for (const auto& c : catalog->cars()) {
      if (c.media_name.empty()) continue;
      const std::string media_lo = lower_ascii(c.media_name);
      if (media_lo == "null") continue;
      const bool is_active = (media_lo == active_media_lo);
      if (!is_active && (!c.selectable || !c.drivable)) continue;
      if (!is_active && shell_cars.size() >= kMaxShellCars) continue;
      if (!caps.uses_third_party_procedural && !vfs.exists("media/cars/" + media_lo + ".zip")) continue;
      ShellCarEntry e{};
      e.ordinal = c.id;
      e.media_name = c.media_name;
      const auto* mk = catalog->find_make(c.make_id);
      const std::string_view raw_mk = mk ? std::string_view(mk->display_name) : std::string_view{};
      e.display_name = loc.resolve_car_name(c.display_name, c.media_name, raw_mk);
      e.make_name = resolve_make_label(c.make_id, c.media_name);
      e.year = c.year > 1900 ? c.year : 2008;
      e.drive_type_id = (c.drive_type_id >= 1 && c.drive_type_id <= 3) ? c.drive_type_id : 2;
      e.engine_placement_id = (c.engine_placement_id >= 1 && c.engine_placement_id <= 3) ? c.engine_placement_id : 1;
      e.purchasable = !c.unicorn && !c.barn_find;
      e.base_pi = c.performance_index >= 100
                      ? std::clamp(int(c.performance_index), 100, 999)
                      : (c.performance_index > 50 ? c.performance_index : (is_active ? 685 : 550));
      e.current_pi = e.base_pi;
      e.class_letter = MultiGameShell::class_letter_for_pi(game_id, e.current_pi);
      e.price_cr = c.base_cost > 0 ? uint64_t(c.base_cost) : uint64_t(std::max(12000, e.base_pi * 120));
      e.owned =
          is_active || title->is_car_owned_in_garage(int64_t(c.id)) || (!has_title_garage && shell_cars.size() < 4);
      if (c.has_ratings) {
        for (size_t ri = 0; ri < 5u; ++ri) e.stats_0_10[ri] = std::clamp(c.ratings_0_10[ri], 0.5f, 10.0f);
      } else {
        const float npi = std::clamp(float(e.base_pi) / 999.0f, 0.25f, 0.99f);
        e.stats_0_10 = {std::clamp(npi * 9.8f, 3.0f, 10.0f), std::clamp(npi * 9.3f + 0.3f, 3.2f, 10.0f),
                        std::clamp(npi * 9.6f + 0.2f, 3.0f, 10.0f), std::clamp(npi * 9.0f + 0.4f, 3.0f, 10.0f),
                        std::clamp(npi * 9.1f + 0.5f, 3.2f, 10.0f)};
      }
      if (is_active)
        shell_cars.insert(shell_cars.begin(), std::move(e));
      else
        shell_cars.push_back(std::move(e));
    }
  }
  if (shell_cars.empty()) {
    ShellCarEntry e{};
    e.media_name = car_stats.media_name;
    e.display_name = active_car_label;
    e.make_name = loc.resolve_make_name({}, car_stats.media_name);
    e.year = 2009;
    e.base_pi = 885;
    e.current_pi = 885;
    e.class_letter = MultiGameShell::class_letter_for_pi(game_id, e.current_pi);
    e.price_cr = 120000;
    e.owned = true;
    shell_cars.push_back(std::move(e));
  }
  sys.game_shell.set_catalog_cars(std::move(shell_cars));
  sys.game_shell.set_events(title->build_initial_shell_events(*this));
  sys.game_shell.set_tuning(sys.tuning);
  sys.game_shell.set_assists(sys.assists_cfg);
  populate_shell_upgrades_for_car(catalog.get(), car_stats.media_name, sys.game_shell);
  title->on_shell_ready(*this);

  std::string init_title = title->initial_race_flow_title(*this);
  if (init_title.empty()) init_title = resolve_track_label(track_label, track_label) + " Grand Prix";
  sys.race_flow.start_race(init_title, 3u, 18500u, 1850u, /*countdown=*/false);
  sys.race_flow.step(0.0, 1u, false, 1u, uint32_t(std::max<size_t>(total_cars, 4u)), 82.47, true);
  const std::vector<std::string> init_standings = {
      "1. PLAYER  (" + active_car_label + ")  1:22.47",
      "2. M. ROSSI  (Porsche 962c)  +0.84s",
      "3. K. TAKAHASHI  (Audi R10 TDI)  +1.92s",
      "4. L. MULLER  (Peugeot 908)  +3.15s",
  };
  sys.game_shell.set_post_race(
      sys.race_flow.build_post_race_summary(sys.assists_cfg, start_lv, start_xp, 2u, init_standings));
  sys.race_flow.reset();
  populate_disc_vinyl_shapes(*this);

  if (!cfg->menu_screen.empty()) {
    const std::string menu_lo = lower_ascii(cfg->menu_screen);
    if (menu_lo == "starter" || menu_lo == "startercar" || menu_lo == "starter_car") {
      sys.game_shell.open_starter_car_picker();
    } else {
      sys.game_shell.open_from_arg(cfg->menu_screen);
    }
    std::printf("[%s] shell: opened %s (car='%s')\n", badge.c_str(),
                MultiGameShell::screen_name(sys.game_shell.active_screen()), active_car_label.c_str());
    if (sys.game_shell.active_screen() == ShellScreen::kLiveryEditor) {
      composite_and_apply_livery(*this, sys.game_shell.livery_document());
    }
  }
  shell_art_loaded.assign(sys.game_shell.catalog_car_count(), false);
  if (!caps.uses_third_party_procedural) {
    ui4_side_thumb_cache().init(&vfs, base_state_root / "cache" / "side_thumbs_v3");
    last_shell_atlas_count = sys.ui_bridge.cached_texture_count();
    ensure_shell_visible_artwork();
  }
}

bool GameSession::ensure_shell_car_artwork(size_t idx) {
  if (caps.uses_third_party_procedural || idx >= sys.game_shell.catalog_car_count()) return false;
  if (idx >= shell_art_loaded.size()) shell_art_loaded.resize(sys.game_shell.catalog_car_count(), false);
  if (shell_art_loaded[idx]) return false;
  const size_t before_count = sys.ui_bridge.cached_texture_count();
  shell_art_loaded[idx] = true;
  const ShellCarEntry* car = sys.game_shell.catalog_car(idx);
  if (!car) return false;
  const Ui4AtlasSlot thumb =
      sys.ui_bridge.resolve_car_thumbnail(&sys.renderer, vfs, car->ordinal, car->media_name, 608);
  const Ui4AtlasSlot make_logo = sys.ui_bridge.resolve_manufacturer_logo(&sys.renderer, vfs, car->make_name, 128);
  sys.game_shell.set_car_artwork(idx, thumb.uv, thumb.valid, make_logo.uv, make_logo.valid);
  if (car->ordinal > 0 && !car->media_name.empty()) {
    std::vector<uint8_t> cached_side;
    if (ui4_side_thumb_cache().try_load_cached(car->ordinal, cached_side)) {
      const Ui4AtlasSlot st =
          sys.ui_bridge.upload_rgba(&sys.renderer, "__side_thumb::" + std::to_string(car->ordinal),
                                    Ui4SideThumbCache::kWidth, Ui4SideThumbCache::kHeight, cached_side);
      sys.game_shell.set_car_side_thumb(idx, st.uv, st.valid);
    } else {
      SideThumbRequest req{};
      req.shell_index = idx;
      req.ordinal = car->ordinal;
      req.media_name = car->media_name;
      if (catalog) {
        if (const auto* cc = catalog->find_car(car->ordinal); cc && cc->has_oem_paint) {
          req.paint_rgb = cc->oem_paint_rgb;
          req.metallic = cc->oem_paint_metallic;
        }
        req.has_geom = catalog->query_car_visual_geometry(car->ordinal, req.geom);
      }
      ui4_side_thumb_cache().request(std::move(req));
    }
  }
  const size_t after_count = sys.ui_bridge.cached_texture_count();
  const bool evicted = (after_count < before_count) || (after_count < last_shell_atlas_count);
  last_shell_atlas_count = after_count;
  return evicted;
}

bool resolve_visible_shell_artwork_pass(GameSession& s) {
  const size_t total = s.sys.game_shell.catalog_car_count();
  bool evicted = false;
  if (s.sys.ui_bridge.cached_texture_count() < s.last_shell_atlas_count) {
    std::fill(s.shell_art_loaded.begin(), s.shell_art_loaded.end(), false);
    s.title->ensure_title_shell_artwork(s);
    s.last_shell_atlas_count = s.sys.ui_bridge.cached_texture_count();
  }
  if (const ShellCarEntry* active = s.sys.game_shell.active_car()) {
    const std::string active_lo = lower_ascii(active->media_name);
    for (size_t i = 0; i < total; ++i) {
      if (const ShellCarEntry* c = s.sys.game_shell.catalog_car(i); c && lower_ascii(c->media_name) == active_lo) {
        if (s.ensure_shell_car_artwork(i)) evicted = true;
        break;
      }
    }
  } else if (s.ensure_shell_car_artwork(0)) {
    evicted = true;
  }
  for (const auto& ready : ui4_side_thumb_cache().take_ready()) {
    const Ui4AtlasSlot st = s.sys.ui_bridge.upload_rgba(
        &s.sys.renderer, "__side_thumb::" + std::to_string(ready.ordinal), ready.width, ready.height, ready.rgba);
    if (st.valid) s.sys.game_shell.set_car_side_thumb(ready.shell_index, st.uv, true);
  }
  const ShellScreen scr = s.sys.game_shell.active_screen();
  if (scr == ShellScreen::kGarage || scr == ShellScreen::kMainMenu) {
    const std::vector<size_t> vis = s.sys.game_shell.visible_garage_indices();
    if (!vis.empty()) {
      const size_t cur = std::min(s.sys.game_shell.garage_cursor(), vis.size() - 1u);
      const size_t lo = (cur > 4u) ? (cur - 4u) : 0u;
      const size_t hi = std::min(vis.size(), cur + 9u);
      for (size_t vi = lo; vi < hi; ++vi) {
        if (s.ensure_shell_car_artwork(vis[vi])) evicted = true;
      }
    }
  } else if (scr == ShellScreen::kStarterCar) {
    for (const auto& opt : s.sys.game_shell.fh2_starter_options()) {
      const std::string opt_lo = lower_ascii(opt.media_name);
      for (size_t i = 0; i < total; ++i) {
        if (const ShellCarEntry* c = s.sys.game_shell.catalog_car(i); c && lower_ascii(c->media_name) == opt_lo) {
          if (s.ensure_shell_car_artwork(i)) evicted = true;
          break;
        }
      }
    }
  }
  return evicted;
}

void GameSession::ensure_shell_visible_artwork() {
  if (caps.uses_third_party_procedural || sys.game_shell.catalog_car_count() == 0) return;
  if (resolve_visible_shell_artwork_pass(*this)) {
    std::fill(shell_art_loaded.begin(), shell_art_loaded.end(), false);
    title->ensure_title_shell_artwork(*this);
    last_shell_atlas_count = sys.ui_bridge.cached_texture_count();
    (void)resolve_visible_shell_artwork_pass(*this);
  }
}

shift::ui::UiViewModel GameSession::build_ui_view_model(const std::string& career_line, const std::string& radio_line,
                                                        double sim_time_s) const {
  shift::ui::UiViewModel vm{};
  const auto& veh = *sys.vehicles[0];
  const drive::Vec3 vpos = veh.position();
  const float speed_kmh = float(std::fabs(veh.speed()) * 3.6);
  const float speed_mph = speed_kmh * 0.621371f;
  const float speed_disp = live_metric_units ? speed_kmh : speed_mph;
  const float rpm = float(veh.rpm());
  const int gear = veh.gear();
  const auto* prog = sys.racing_line ? sys.director.racer(0) : nullptr;
  const uint32_t lap = prog ? prog->lap : 1u;
  const uint32_t total_laps = (sys.racing_line != nullptr) ? 3u : 1u;
  const uint32_t pos = prog ? prog->position : 1u;

  char buf[64];
  vm.set_number("player_x", float(vpos.x));
  vm.set_number("player_y", float(vpos.y));
  vm.set_number("player_z", float(vpos.z));
  vm.set_number("speed", speed_disp);
  vm.set_number("speed_kmh", speed_kmh);
  vm.set_number("speed_mph", speed_mph);
  std::snprintf(buf, sizeof(buf), "%.0f", double(speed_disp));
  vm.set_string("speed_text", buf);
  vm.set_string("speed_units", live_metric_units ? "KM/H" : "MPH");
  vm.set_number("rpm", rpm);
  vm.set_number("redline_rpm", float(veh.params().redline_rpm));
  std::snprintf(buf, sizeof(buf), "%.0f", double(rpm));
  vm.set_string("rpm_text", buf);
  vm.set_number("gear", float(gear));
  vm.set_string("gear_text", gear < 0 ? "R" : (gear == 0 ? "N" : std::to_string(gear)));
  vm.set_number("lap", float(lap));
  vm.set_number("total_laps", float(total_laps));
  std::snprintf(buf, sizeof(buf), "%u/%u", lap, total_laps);
  vm.set_string("lap_text", buf);
  vm.set_number("position", float(pos));
  vm.set_number("total_cars", float(total_cars));
  std::snprintf(buf, sizeof(buf), "%u/%zu", pos, total_cars);
  vm.set_string("position_text", buf);
  vm.set_flag("dirty_lap", prog ? prog->dirty_lap : false);

  const std::string display_track = resolve_track_label(track_label, track_label);
  vm.set_string("car_name", resolve_car_label(car_stats.media_name));
  vm.set_string("track_name", display_track);
  vm.set_string("hub_name", display_track);
  vm.set_string("radio", radio_line);
  vm.set_string("soundtrack", radio_line);
  vm.set_string("career_status", career_line);
  vm.set_string("screen", multi_game_ui_screen_name(sys.ui4_host.active_screen()));
  vm.set_string("locale_code", upper_ascii(canonical_lang));

  if (const size_t tip_count = sys.ui4_host.loading_tip_count(); tip_count > 0u) {
    const auto [tkey, bkey] = sys.ui4_host.loading_tip_keys(size_t(std::max(0.0, sim_time_s) / 8.0) % tip_count);
    auto resolve_tip = [&](std::string_view key) -> std::string {
      if (key.empty()) return {};
      if (auto resolved = loc.resolve(key); resolved && !resolved->empty()) return *resolved;
      if (!shift::catalog::StringTableResolver::is_unresolved_key(key)) return std::string(key);
      return {};
    };
    if (std::string tt = resolve_tip(tkey); !tt.empty()) vm.set_string("loading_tip_title", std::move(tt));
    if (std::string tb = resolve_tip(bkey); !tb.empty()) vm.set_string("loading_tip_body", std::move(tb));
  }

  int64_t credits = 0, xp = 0;
  int level = 1;
  title->get_ui_progression(*this, credits, xp, level);
  title->augment_ui_view_model(*this, vm, sim_time_s);
  vm.set_number("credits", float(credits));
  vm.set_string("credits_text", std::to_string(credits) + " CR");
  vm.set_number("xp", float(xp));
  vm.set_string("xp_text", std::to_string(xp) + " XP");
  vm.set_number("level", float(level));
  vm.set_string("level_text", "LVL " + std::to_string(level));
  return vm;
}

void handle_shell_restart_race(GameSession& s) {
  s.sys.game_shell.close();
  s.sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
  s.sys.assists_cfg = s.sys.game_shell.assists();
  s.sync_assists_to_runtime();
  bool handled = false;
  s.title->try_handle_restart_race(s, handled);
  if (handled) return;

  const auto* ev = s.sys.game_shell.selected_event();
  const std::string ev_title = ev ? ev->title : (s.track_label + " Grand Prix");
  const uint32_t ev_laps = ev ? std::max<uint32_t>(1u, ev->laps) : 3u;
  if (s.sys.racing_line && !s.showroom_mode) {
    race::RaceRulesConfig rcfg{
        s.sys.racing_line->is_closed_circuit() ? race::RaceModeKind::kCircuitRace : race::RaceModeKind::kPointToPoint,
        ev_laps};
    s.sys.director.configure(*s.sys.racing_line, rcfg, s.total_cars);
    configure_race_director_checkpoints(s.sys.director, *s.sys.racing_line, /*is_cross_country=*/false);
    const auto rgrid = s.sys.director.build_starting_grid(s.total_cars, 7.5, 2.1);
    for (size_t gi = 0; gi < s.total_cars && gi < rgrid.size(); ++gi) {
      double gy = rgrid[gi].y, hit_y = 0.0;
      if (s.backend->collision().sample_height(rgrid[gi].x, rgrid[gi].z, hit_y)) gy = hit_y;
      s.sys.vehicles[gi]->reset(drive::Vec3{rgrid[gi].x, gy + 0.18, rgrid[gi].z}, rgrid[gi].heading_rad);
      s.sys.vehicles[gi]->settle_on_ground(*s.sys.ground);
      drive::init_consumables(s.sys.consumables[gi], s.sys.vehicles[gi]->params(), s.sys.tuning, 55.0);
      s.sys.pit_ctrls[gi] = drive::PitStopController{};
    }
    s.skid_sys.clear();
    s.reset_rewind_all();
    s.prev_player_lap = 1u;
    s.prev_player_lap_s = 0.0;
    s.player_last_lap_s = 0.0;
  }
  s.sys.race_flow.start_race(ev_title, ev_laps, ev ? ev->reward_cr : 18500u, ev ? ev->reward_xp : 1650u,
                             /*countdown=*/!s.showroom_mode);
}

void GameSession::handle_shell_result(const ShellStepResult& sres) {
  if (sres.swap_car && !sres.selected_car_media.empty()) {
    (void)hot_swap_player_car(sres.selected_car_media, /*apply_shell_upgrades=*/true);
  }
  title->handle_shell_result(*this, sres);

  if (sres.apply_tuning || sres.dirty_physics_rebuild || sys.game_shell.consume_dirty_physics_rebuild()) {
    sys.tuning = sys.game_shell.tuning();
    const CarFittedUpgrades fitted = sys.game_shell.fitted_upgrades();
    WaveDVehicleBuildDetails pdet{};
    sys.base_params = build_vehicle_params_from_catalog_detailed(
        catalog.get(), vfs, car_stats.media_name, &fitted, &sys.tuning, sys.handling_policy.substep_hz, badge, &pdet);
    player_offroad_front_grip = pdet.offroad_front_grip;
    player_offroad_rear_grip = pdet.offroad_rear_grip;
    player_offroad_power = pdet.offroad_power;
    if (!sys.car_half_extents.empty()) sys.car_half_extents[0] = pdet.half_extents;
    if (!sys.car_offroad_front_grip.empty()) sys.car_offroad_front_grip[0] = pdet.offroad_front_grip;
    if (!sys.car_offroad_rear_grip.empty()) sys.car_offroad_rear_grip[0] = pdet.offroad_rear_grip;
    if (!sys.car_offroad_power.empty()) sys.car_offroad_power[0] = pdet.offroad_power;
    rebuild_player_vehicle_preserving_pose();
    if (!sys.vehicles.empty()) {
      (void)load_engine_audio_for_car(car_stats.media_name, sys.vehicles[0]->params().redline_rpm);
    }
  }
  if (sres.assists_changed) {
    sys.assists_cfg = sys.game_shell.assists();
    sync_assists_to_runtime();
  }
  if (sres.apply_custom_livery) composite_and_apply_livery(*this, sys.game_shell.livery_document());
  if (sres.save_livery_file && !cfg->no_save) {
    std::error_code ec;
    const fs::path ldir = base_state_root / "liveries";
    fs::create_directories(ldir, ec);
    std::ofstream outf(ldir / (lower_ascii(car_stats.media_name) + ".shiftlivery"), std::ios::binary | std::ios::trunc);
    if (outf) {
      const std::string txt = sys.game_shell.export_livery_text();
      outf.write(txt.data(), std::streamsize(txt.size()));
    }
  }
  if (sres.load_livery_file) {
    std::ifstream inf(base_state_root / "liveries" / (lower_ascii(car_stats.media_name) + ".shiftlivery"),
                      std::ios::binary);
    if (inf) {
      std::string txt((std::istreambuf_iterator<char>(inf)), std::istreambuf_iterator<char>());
      if (sys.game_shell.import_livery_text(txt)) composite_and_apply_livery(*this, sys.game_shell.livery_document());
    }
  }
  if (sres.apply_livery) {
    if (sres.selected_livery == "none" || sres.selected_livery.empty()) {
      sys.gpu_host.clear_car_livery(player_asset_idx);
      if (!sys.car_paints.empty()) {
        sys.car_paints[0] =
            resolve_oem_paint_for_car(catalog.get(), car_stats.media_name, mat_profile.default_hero_paint);
      }
    } else {
      composite_and_apply_livery(*this, cars::LiveryCompositor::make_preset_livery(sres.selected_livery));
    }
  }
  if (sres.switch_hub_or_track && !sres.selected_world_or_hub.empty()) {
    const auto* ev = sys.game_shell.selected_event();
    (void)reload_world_or_hub(sres.selected_world_or_hub, ev ? ev->laps : 3u);
  }
  if (sres.start_race) {
    sys.assists_cfg = sys.game_shell.assists();
    sync_assists_to_runtime();
    const auto* ev = sys.game_shell.selected_event();
    const std::string ev_title = ev ? ev->title : (track_label + " Grand Prix");
    const uint32_t ev_laps = ev ? std::max<uint32_t>(1u, ev->laps) : 3u;
    if (sys.racing_line && !showroom_mode) {
      race::RaceRulesConfig rcfg{race::RaceModeKind::kCircuitRace, ev_laps};
      sys.director.configure(*sys.racing_line, rcfg, total_cars);
      configure_race_director_checkpoints(sys.director, *sys.racing_line, /*is_cross_country=*/false);
    }
    sys.race_flow.start_race(ev_title, ev_laps, ev ? ev->reward_cr : 18500u, ev ? ev->reward_xp : 1650u,
                             /*countdown=*/!showroom_mode);
  }
  if (sres.restart_race) handle_shell_restart_race(*this);
  if (sres.open_photo_mode) {
    sys.game_shell.close();
    sys.ui4_host.set_screen(MultiGameUiScreen::kHud);
    if (!sys.photo_mode.active() && !sys.vehicles.empty()) {
      const drive::Vec3 p = sys.vehicles[0]->position();
      const drive::Vec3 fwd = drive::rotate(sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
      sys.photo_mode.set_ground_floor_y(float(p.y));
      sys.photo_mode.enter({float(p.x), float(p.y), float(p.z)}, float(std::atan2(fwd.x, fwd.z)));
    }
  }
  if (sres.open_controls) {
    sys.game_shell.close();
    controls_return_to_shell = true;
    controls_return_to_pause = false;
    sys.ui4_host.set_screen(MultiGameUiScreen::kControls);
  }
  if (sres.open_engine_settings) {
    sys.game_shell.close();
    open_engine_settings_menu(/*return_to_pause=*/false);
  }
  const bool mutated_state = sres.save_requested || sres.swap_car || sres.apply_tuning || sres.dirty_physics_rebuild ||
                             sres.apply_custom_livery || sres.apply_livery;
  if (mutated_state) title->on_shell_credits_mutated(*this, sres);
}

bool extract_garage_shell_upgrades(const garage::Car& gcar, CarFittedUpgrades& out) {
  out = CarFittedUpgrades{};
  bool any = false;
  auto read_slot = [&](const std::string& k, int64_t min_v, auto& dst, bool mark_any) {
    if (const auto it = gcar.slots.find(k); it != gcar.slots.end() && it->second >= min_v) {
      dst = static_cast<std::decay_t<decltype(dst)>>(it->second);
      if (mark_any) any = true;
    }
  };
  for (size_t i = 0; i < out.levels.size(); ++i) {
    read_slot("ShellUpg_" + std::to_string(i), 1, out.levels[i], true);
    read_slot("ShellPart_" + std::to_string(i), 1, out.part_ids[i], false);
  }
  read_slot("ShellEngSwap", 0, out.fitted_engine_swap_id, true);
  read_slot("ShellDriveSwap", 0, out.fitted_drivetrain_swap, true);
  read_slot("ShellAspSwap", 0, out.fitted_aspiration_swap, true);
  return any;
}

void store_garage_shell_upgrades(const CarFittedUpgrades& fitted, int active_pi, std::string_view game_id,
                                 garage::Car& gcar) {
  auto set_or_erase = [&](const std::string& k, int64_t v, int64_t min_keep) {
    if (v >= min_keep)
      gcar.slots[k] = v;
    else
      gcar.slots.erase(k);
  };
  for (size_t i = 0; i < fitted.levels.size(); ++i) {
    set_or_erase("ShellUpg_" + std::to_string(i), fitted.levels[i], 1);
    set_or_erase("ShellPart_" + std::to_string(i), fitted.part_ids[i], 1);
  }
  set_or_erase("ShellEngSwap", fitted.fitted_engine_swap_id, 0);
  set_or_erase("ShellDriveSwap", fitted.fitted_drivetrain_swap, 0);
  set_or_erase("ShellAspSwap", fitted.fitted_aspiration_swap, 0);
  if (active_pi >= 100) {
    const auto& bands = shift::catalog::default_pi_class_bands_for_game(game_id);
    gcar.performance_index = shift::catalog::shown_pi_to_raw_pi(active_pi, bands);
    gcar.class_id = shift::catalog::class_id_for_shown_pi(active_pi, bands);
  }
}

}  // namespace carview
