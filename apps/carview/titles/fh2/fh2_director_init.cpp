#include "titles/fh2/fh2_director.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "runtime/game_session.h"
#include "runtime/open_world_traffic_host.h"
#include "screens/engine_pause_menu.h"
#include "screens/engine_settings_menu.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_activities.h"
#include "titles/fh2/fh2_parity_hooks.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui.h"
#include "ui/ui4_retail_types.h"
#include "wave_d_physics_bridge.h"

namespace carview {

namespace fs = std::filesystem;
using shift::core::lower_ascii;

namespace {

constexpr std::array<const char*, 14> kFh2AuthenticTrafficMedia = {
    "FOR_Fiesta_09",     "FOR_Ka_11",     "FIA_PuntoEvoSport_10", "VW_Fox_11", "VW_BoraVR6_03",    "FOR_Transit_11",
    "PG_BoxTruck_14",    "PG_Bus_14",     "ALF_BreraTi_09",       "AUD_S4_04", "MER_A200Turbo_09", "MER_C32AMG_04",
    "SUB_LegacyB4GT_05", "TOY_YarisS_08",
};

constexpr std::array<const char*, 6> kFh2AuthenticDrivatarMedia = {
    "LAM_Huracan_14", "FER_458Italia_09", "AUD_R8V10Plus_13", "BMW_M4_14", "ALF_4C_14", "REN_MeganeRS250_10",
};

constexpr std::array<std::array<float, 3>, 8> kEuroTrafficPaints{{
    {0.88f, 0.90f, 0.92f},
    {0.64f, 0.67f, 0.71f},
    {0.18f, 0.21f, 0.25f},
    {0.12f, 0.24f, 0.46f},
    {0.70f, 0.14f, 0.14f},
    {0.24f, 0.36f, 0.28f},
    {0.76f, 0.68f, 0.52f},
    {0.36f, 0.40f, 0.44f},
}};

TrafficModelSlot build_fh2_model_slot(GameSession& s, size_t asset_idx, const std::string& media_name,
                                      int64_t car_id_override) {
  TrafficModelSlot slot{};
  slot.car_id = car_id_override;
  slot.scene_asset_idx = asset_idx;
  slot.media_name = media_name;
  slot.params = build_vehicle_params_from_catalog_detailed(s.catalog.get(), s.vfs, media_name, nullptr, nullptr,
                                                           s.sys.handling_policy.substep_hz, s.badge);
  if (slot.params.size.z <= 0.1 || slot.params.size.x <= 0.1) {
    slot.params = OpenWorldTrafficHost::default_sedan_params();
  }
  if (const auto* cc = s.catalog ? s.catalog->find_car_by_media(media_name) : nullptr) {
    const auto swatches = s.catalog->query_car_oem_paints(cc->id);
    for (size_t si = 0; si < swatches.size() && si < 8u; ++si) {
      slot.oem_paints.push_back(swatches[si].rgb);
    }
  }
  if (slot.oem_paints.empty()) {
    slot.oem_paints.assign(kEuroTrafficPaints.begin(), kEuroTrafficPaints.end());
  }
  if (s.sys.gpu_host.car_wheel_geometry(asset_idx, slot.wheel_centres_body, slot.wheel_radius)) {
    slot.has_wheel_centres = true;
  }
  return slot;
}

}  // namespace

Fh2SessionDirector::Fh2SessionDirector() : traffic_host_(std::make_unique<OpenWorldTrafficHost>()) {}

Fh2SessionDirector::~Fh2SessionDirector() {
  if (async_save_) async_save_->flush_and_stop();
  if (boot_flow_registered_) {
    set_active_fh2_boot_flow_host(nullptr);
    boot_flow_registered_ = false;
  }
}

void Fh2SessionDirector::on_audio_settings_changed(GameSession& /*s*/, const AudioConfig& cfg) {
  audio_bridge_.apply_audio_config(cfg);
}

TitleSessionCaps Fh2SessionDirector::caps() const {
  TitleSessionCaps c{};
  c.badge = "FH2";
  c.hud_accent_rgba = ui::rgba(246, 152, 24, 255);
  c.default_showroom_room = "uiautoshow";
  c.tod_vfs_dir = "media/tracks/anthem";
  c.supports_tuning = true;
  c.suppress_showroom_dev_hud = true;
  c.use_horizon_surface_table = true;
  c.load_disc_surface_xml = true;
  c.load_world_smashables = true;
  c.load_world_tod = true;
  c.has_realtimesky = true;
  c.allow_open_world_hubs = true;
  c.max_distinct_rivals = 7u;
  return c;
}

bool Fh2SessionDirector::mount_and_open_catalog(GameSession& s, int& out_exit_code) {
  if (s.game_root.empty()) {
    const char* env_primary = std::getenv("SHIFT_FH2_ISO");
    const char* env_alt = std::getenv("SHIFT_FH2_ROOT");
    if (env_primary && *env_primary)
      s.game_root = env_primary;
    else if (env_alt && *env_alt)
      s.game_root = env_alt;
  }
  if (s.game_root.empty()) {
    std::fprintf(stderr, "carview: --game %s requires --game-dir <disc-dir-or-iso>\n", s.game_id.c_str());
    out_exit_code = 2;
    return false;
  }

  layout_ = fh2_mod_.layout();
  fs::path tu_root = s.cfg->tu_path;
  if (tu_root.empty()) {
    if (const char* env_tu = std::getenv("SHIFT_FH2_TU"); env_tu && *env_tu) tu_root = env_tu;
  }
  const fs::path* tu_ptr = tu_root.empty() ? nullptr : &tu_root;
  shift::games::fh2::Fh2MountStats mstats{};
  std::string err;
  if (!fh2_mod_.mount_content(s.vfs, s.game_root, &s.cfg->resolved_state_paths.root, &err, tu_ptr, &mstats)) {
    std::fprintf(stderr, "carview(fh2): mount failed: %s\n", err.c_str());
    out_exit_code = 1;
    return false;
  }
  if (mstats.tu_mounted) {
    std::printf("[FH2] tu2: mounted=1 pkgs=%zu files=%zu media_zip=%zu title='%s'\n", mstats.tu_packages_mounted,
                mstats.tu_file_count, mstats.tu_media_zip_members, mstats.tu_display_name.c_str());
  }
  const auto detected_edition = shift::games::fh2::detect_fh2_edition(s.vfs);
  std::printf("[FH2] edition: %s\n", detected_edition == shift::games::fh2::Fh2EditionKind::kFastAndFurious
                                         ? "Fast & Furious (4D530AB5)"
                                         : "Base Southern Europe (4D530AA4)");

  auto sql_cat = std::make_unique<shift::catalog::ForzaSqliteCatalog>();
  if (!sql_cat->load_from_vfs(s.vfs, layout_, &err)) {
    std::fprintf(stderr, "carview(%s): catalog load failed: %s\n", s.game_id.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  s.catalog = std::move(sql_cat);
  has_preloaded_save_ = false;
  preloaded_save_ = shift::games::fh2::Fh2SaveState{};
  if (!s.cfg->no_save && !s.base_state_root.empty()) {
    std::string save_err;
    has_preloaded_save_ = shift::games::fh2::load_fh2_state(s.base_state_root, preloaded_save_, &save_err);
    if (has_preloaded_save_) {
      std::printf("[FH2] preloaded save: car=%s opening_done=%d arrived=%d hub=%s pos=(%.1f,%.1f,%.1f)\n",
                  preloaded_save_.active_car_media.c_str(), preloaded_save_.opening_completed ? 1 : 0,
                  preloaded_save_.arrived_at_festival ? 1 : 0, preloaded_save_.active_hub.c_str(),
                  preloaded_save_.position[0], preloaded_save_.position[1], preloaded_save_.position[2]);
    }
  }
  return true;
}

bool Fh2SessionDirector::open_world_backend(GameSession& s, int& out_exit_code) {
  auto ow = std::make_unique<world::OpenWorldBackend>();
  auto manifest = s.showroom_mode ? fh2_mod_.showroom_manifest(s.showroom_room) : fh2_mod_.default_world_manifest();
  double fx = 0.0, fz = 0.0;
  double stream_radius = s.showroom_mode ? 200.0 : 500.0;
  const bool resume_completed_save = has_preloaded_save_ && preloaded_save_.opening_completed;
  const bool resume_arrived_festival =
      has_preloaded_save_ && preloaded_save_.arrived_at_festival && !preloaded_save_.opening_completed;
  const bool fresh_boot_coastal = !s.showroom_mode && !s.cfg->have_spawn && s.cfg->hub_name.empty() &&
                                  !s.cfg->headless && !s.cfg->no_title && s.cfg->ftue_script_path.empty() &&
                                  s.mode_lo.empty() && !resume_completed_save && !resume_arrived_festival;
  if (!s.showroom_mode) {
    if (s.cfg->have_spawn) {
      fx = s.cfg->spawn[0];
      fz = s.cfg->spawn[2];
      manifest.default_spawn = {float(s.cfg->spawn[0]), float(s.cfg->spawn[1]), float(s.cfg->spawn[2])};
      manifest.default_heading_rad = float(s.cfg->spawn[3]);
    } else if (!s.cfg->hub_name.empty()) {
      std::array<float, 3> hpos{};
      float hhead = 0.0f;
      if (world::try_hub_spawn_for_name(s.cfg->hub_name, hpos, &hhead)) {
        fx = hpos[0];
        fz = hpos[2];
        manifest.default_spawn = hpos;
        manifest.default_heading_rad = hhead;
      }
    } else if (resume_completed_save) {
      fx = preloaded_save_.position[0];
      fz = preloaded_save_.position[2];
      manifest.default_spawn = {float(preloaded_save_.position[0]), float(preloaded_save_.position[1]),
                                float(preloaded_save_.position[2])};
      manifest.default_heading_rad = float(preloaded_save_.heading_rad);
      s.current_hub_name = preloaded_save_.active_hub.empty() ? std::string("Nice") : preloaded_save_.active_hub;
    } else if (resume_arrived_festival) {
      const auto& stg = shift::games::fh2::Fh2FlowController::kFestivalAutoshowStage;
      fx = stg[0];
      fz = stg[2];
      manifest.default_spawn = {float(stg[0]), float(stg[1]), float(stg[2])};
      manifest.default_heading_rad = 0.35f;
      s.current_hub_name = "Nice";
    } else if (fresh_boot_coastal) {
      const auto sp = shift::games::fh2::Fh2FlowController::coastal_arrival_spawn();
      fx = sp.x;
      fz = sp.z;
      stream_radius = 500.0;
      manifest.default_spawn = {float(sp.x), float(sp.y), float(sp.z)};
      manifest.default_heading_rad = float(sp.heading_rad);
      s.current_hub_name = "Castelletto";
    }
  }
  std::string err;
  if (!ow->open_from_vfs(s.vfs, manifest, fx, fz, stream_radius, &err)) {
    std::fprintf(stderr, "carview(fh2): world '%s' load failed: %s\n", manifest.world_name.c_str(), err.c_str());
    out_exit_code = 1;
    return false;
  }
  s.track_label = s.showroom_mode
                      ? ("Showroom: " + s.showroom_room)
                      : (s.cfg->hub_name.empty() ? s.default_world : (s.default_world + " (" + s.cfg->hub_name + ")"));
  s.backend = std::move(ow);
  return true;
}

std::string Fh2SessionDirector::preferred_world_dir_stem(const GameSession& /*s*/) const {
  return "anthem";
}

std::string Fh2SessionDirector::default_showroom_cam_seq(const GameSession& /*s*/, std::string_view room) const {
  const std::string room_lo = lower_ascii(room);
  if (room_lo == "uiworkshop") return "WorkshopCams.xml";
  if (room_lo == "uipaintshop") return "HomeSpaceCams";
  return {};
}

std::string Fh2SessionDirector::override_initial_car_media(const GameSession& s, std::string_view mode_lo) const {
  if (!s.showroom_mode && (mode_lo.empty() || mode_lo == "freeroam") && has_preloaded_save_ &&
      preloaded_save_.opening_completed && !preloaded_save_.active_car_media.empty()) {
    return preloaded_save_.active_car_media;
  }
  const bool fresh_boot_arrival = !s.showroom_mode && !s.cfg->headless && !s.cfg->no_title &&
                                  s.cfg->ftue_script_path.empty() && s.cfg->car.empty() && mode_lo.empty() &&
                                  !(has_preloaded_save_ && preloaded_save_.opening_completed);
  if (mode_lo == "intro" || fresh_boot_arrival) {
    for (const char* cover_cand : {"LAM_Huracan_15", "LAM_Huracan_14"}) {
      if (s.vfs.exists("media/cars/" + lower_ascii(cover_cand) + ".zip")) return cover_cand;
    }
  } else if (mode_lo == "fnf") {
    for (const char* fnf_cand : {"DOD_ChargerRT_70_FnF", "TOY_Supra_98_FnF", "NIS_GTR_12_FnF", "PLY_RoadRunner_70_FnF",
                                 "LAM_Huracan_15", "LAM_Huracan_14"}) {
      if (s.vfs.exists("media/cars/" + lower_ascii(fnf_cand) + ".zip")) return fnf_cand;
    }
  }
  return {};
}

std::vector<std::string> Fh2SessionDirector::discover_hot_swap_tracks(const GameSession& /*s*/) const {
  return {"Nice", "Sisteron", "Montellino", "Castelletto", "SanGiovanni", "SaintMartin"};
}

int Fh2SessionDirector::adjust_effective_ai_count(const GameSession& s, int current_ai_count, bool ai_count_explicit,
                                                  std::string_view mode_lo) const {
  if (!s.showroom_mode && mode_lo == "championship" && !ai_count_explicit) return 7;
  return current_ai_count;
}

void Fh2SessionDirector::on_gpu_ready(GameSession& s) {
  if (s.showroom_mode) return;
  std::vector<uint8_t> day_dds, night_dds, day_lut, night_lut;
  if (s.vfs.read_file("Media/Tracks/Anthem/ColorGradingLookup.dds", day_dds, nullptr) ||
      s.vfs.read_file("media/tracks/anthem/colorgradinglookup.dds", day_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(day_dds, day_lut)) day_lut.clear();
  }
  if (s.vfs.read_file("Media/Tracks/Anthem/ColorGradingLookup_Night.dds", night_dds, nullptr) ||
      s.vfs.read_file("media/tracks/anthem/colorgradinglookup_night.dds", night_dds, nullptr)) {
    if (!world::parse_dds_3d_lut_rgba16(night_dds, night_lut)) night_lut.clear();
  }
  if (!day_lut.empty() || !night_lut.empty()) {
    s.sys.gpu_host.set_disc_color_luts(day_lut, night_lut);
    std::printf("[FH2] disc-lut: day=%d night=%d\n", day_lut.empty() ? 0 : 1, night_lut.empty() ? 0 : 1);
  }
}

void Fh2SessionDirector::on_ui_init_before_host(GameSession& s) {
  retail_ui_ = install_retail_ui_vfs(s.vfs, s.loc, RetailUiVfsOptions{.title_id = "fh2"});
  retail_ui_cb_ = build_fh2_retail_ui_callbacks();
}

void Fh2SessionDirector::on_base_vehicle_params_ready(GameSession& s) {
  init_fh2_parity_runtime(s.vfs, s.catalog ? s.catalog->visual_database() : nullptr, "EN");
  if (!s.cfg->import_dir.empty()) {
    std::string imp_err;
    if (shift::games::fh2::import_fh2_retail_profile(s.cfg->import_dir, retail_mirror_, &imp_err)) {
      have_retail_mirror_ = true;
      if (retail_mirror_.active_car_upgrades.valid) {
        apply_fh2_profile_upgrades(retail_mirror_.active_car_upgrades, s.sys.base_params);
      }
      std::printf("[FH2] imported retail profile from %s (cr=%lld, cars=%zu, perks=%zu, mass=%.1fkg, tq=%.1fNm)\n",
                  s.cfg->import_dir.string().c_str(), static_cast<long long>(retail_mirror_.save.credits),
                  retail_mirror_.save.garage.cars.size(), retail_mirror_.unlocked_perks.size(), s.sys.base_params.mass,
                  s.sys.base_params.torque_scale);
      return;
    }
    std::fprintf(stderr, "[FH2] retail profile import warning: %s\n", imp_err.c_str());
  }
  if (!has_preloaded_save_ || !s.catalog) return;
  apply_fh2_saved_car_upgrades_and_tune(s, preloaded_save_, retail_mirror_);
}

void Fh2SessionDirector::snap_initial_freeroam_spawn(GameSession& s) {
  if (s.cfg->have_spawn || s.sys.vehicles.empty() || fh2_session_->navigation().nav().ways.empty()) return;
  const auto& nav = fh2_session_->navigation().nav();
  const drive::Vec3 cur = s.sys.vehicles[0]->position();
  double best_d2 = 1e18;
  double rx = cur.x, ry = cur.y, rz = cur.z, rhead = 0.0;
  bool found_road = false;
  static constexpr std::array<std::array<double, 2>, 4> kRoadFootprint{{
      {-1.2, -1.2},
      {1.2, -1.2},
      {-1.2, 1.2},
      {1.2, 1.2},
  }};

  for (size_t wi = 0; wi < nav.ways.size(); ++wi) {
    const auto& w = nav.ways[wi];
    if (w.node_count < 2) continue;
    for (uint32_t k = 0; k + 1 < w.node_count; ++k) {
      const uint32_t n0i = nav.way_node(uint32_t(wi), k);
      const uint32_t n1i = nav.way_node(uint32_t(wi), k + 1);
      if (n0i >= nav.nodes.size() || n1i >= nav.nodes.size()) continue;
      const auto& n0 = nav.nodes[n0i];
      const auto& n1 = nav.nodes[n1i];
      const double dx = double(n0.x) - cur.x;
      const double dz = double(n0.z) - cur.z;
      const double d2 = dx * dx + dz * dz;
      if (d2 >= best_d2 || d2 > 650.0 * 650.0) continue;
      double gy = double(n0.y);
      if (!s.backend->collision().sample_height(double(n0.x), double(n0.z), gy)) continue;
      if (std::fabs(double(n0.y)) > 0.01 && std::fabs(gy - double(n0.y)) > 4.0) continue;
      const double sdx = double(n1.x - n0.x);
      const double sdz = double(n1.z - n0.z);
      if (sdx * sdx + sdz * sdz < 4.0) continue;
      bool flat_node = true;
      for (const auto& off : kRoadFootprint) {
        double wy = 0.0;
        if (!s.backend->collision().sample_height(double(n0.x) + off[0], double(n0.z) + off[1], wy) ||
            std::fabs(wy - gy) > 0.85) {
          flat_node = false;
          break;
        }
      }
      if (!flat_node) continue;
      best_d2 = d2;
      rx = double(n0.x);
      ry = gy;
      rz = double(n0.z);
      rhead = std::atan2(sdx, sdz);
      found_road = true;
    }
  }
  if (found_road) {
    s.sys.vehicles[0]->reset(drive::Vec3{rx, ry + 0.18, rz}, rhead);
    s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
  }
}

void Fh2SessionDirector::load_traffic_and_drivatar_pools(GameSession& s) {
  if (s.swappable_cars.empty()) return;
  const std::string player_lo = lower_ascii(s.car_stats.media_name);
  std::vector<std::string> euro_traffic_cands, euro_driv_cands, road_cands, sport_cands, general_cands;
  auto push_if_on_disc = [&](std::vector<std::string>& out, const std::string& media) {
    const std::string lo = lower_ascii(media);
    if (lo.empty() || lo == "null" || lo == player_lo) return;
    if (!s.vfs.exists("media/cars/" + lo + ".zip")) return;
    for (const auto& ex : out) {
      if (lower_ascii(ex) == lo) return;
    }
    out.push_back(media);
  };
  if (fh2_session_ && fh2_session_->navigation().ready() && s.catalog) {
    for (const auto& tm : fh2_session_->navigation().traffic_config().models) {
      if (const auto* cc = s.catalog->find_car(tm.id); cc && !cc->media_name.empty()) {
        push_if_on_disc(euro_traffic_cands, cc->media_name);
      }
    }
  }
  for (const char* media : kFh2AuthenticTrafficMedia) push_if_on_disc(euro_traffic_cands, media);
  for (const char* media : kFh2AuthenticDrivatarMedia) push_if_on_disc(euro_driv_cands, media);
  for (const auto& cname : s.swappable_cars) {
    const std::string lo = lower_ascii(cname);
    if (lo.empty() || lo == "null" || lo == player_lo) continue;
    const auto* cc = s.catalog->find_car_by_media(cname);
    if (cc && (cc->class_id >= 4 || cc->performance_index >= 650))
      sport_cands.push_back(cname);
    else if (cc && cc->class_id > 0 && cc->class_id <= 3)
      road_cands.push_back(cname);
    else
      general_cands.push_back(cname);
  }

  auto try_from = [&](std::vector<size_t>& dst, std::vector<std::string>& dst_media, const std::vector<size_t>& avoid,
                      const std::vector<std::string>& src, size_t target_count, bool sequential) {
    if (src.empty() || dst.size() >= target_count) return;
    const size_t stride = sequential ? 1u : std::max<size_t>(1, src.size() / std::max<size_t>(1, target_count * 3u));
    for (size_t k = 0, att = 0; k < src.size() && dst.size() < target_count && att < 24u; k += stride, ++att) {
      LoadedCarStats tstats{};
      size_t tidx = s.player_asset_idx;
      std::string terr;
      if (!s.sys.gpu_host.load_and_upload_car(s.vfs, *s.catalog, src[k], s.default_car, s.mat_profile, tstats, tidx,
                                              terr)) {
        continue;
      }
      if (tidx == s.player_asset_idx) continue;
      if (std::find(dst.begin(), dst.end(), tidx) != dst.end()) continue;
      if (std::find(avoid.begin(), avoid.end(), tidx) != avoid.end()) continue;
      dst.push_back(tidx);
      dst_media.push_back(tstats.media_name.empty() ? src[k] : tstats.media_name);
    }
  };
  try_from(traffic_asset_indices_, traffic_asset_media_, {}, euro_traffic_cands, 6u, true);
  try_from(traffic_asset_indices_, traffic_asset_media_, {}, road_cands, 6u, false);
  try_from(traffic_asset_indices_, traffic_asset_media_, {}, general_cands, 6u, false);
  try_from(traffic_asset_indices_, traffic_asset_media_, {}, s.swappable_cars, 6u, false);
  try_from(drivatar_asset_indices_, drivatar_asset_media_, traffic_asset_indices_, euro_driv_cands, 5u, true);
  try_from(drivatar_asset_indices_, drivatar_asset_media_, traffic_asset_indices_, sport_cands, 5u, false);
  try_from(drivatar_asset_indices_, drivatar_asset_media_, traffic_asset_indices_, general_cands, 5u, false);
  try_from(drivatar_asset_indices_, drivatar_asset_media_, traffic_asset_indices_, s.swappable_cars, 5u, false);

  if (traffic_asset_indices_.empty()) {
    traffic_asset_indices_ = drivatar_asset_indices_;
    traffic_asset_media_ = drivatar_asset_media_;
  }
  if (drivatar_asset_indices_.empty()) {
    drivatar_asset_indices_ = traffic_asset_indices_;
    drivatar_asset_media_ = traffic_asset_media_;
  }
  if (traffic_asset_indices_.empty()) {
    traffic_asset_indices_.push_back(s.player_asset_idx);
    traffic_asset_media_.push_back(s.car_stats.media_name);
  }
  if (drivatar_asset_indices_.empty()) {
    drivatar_asset_indices_.push_back(s.player_asset_idx);
    drivatar_asset_media_.push_back(s.car_stats.media_name);
  }
  std::printf("[%s] traffic-cars: loaded=%zu traffic + %zu drivatar distinct models\n", s.badge.c_str(),
              traffic_asset_indices_.size(), drivatar_asset_indices_.size());
}

void Fh2SessionDirector::configure_traffic_host(GameSession& s) {
  if (!traffic_host_) traffic_host_ = std::make_unique<OpenWorldTrafficHost>();
  traffic_host_->clear_models();

  std::vector<int64_t> traffic_ids;
  traffic_ids.reserve(traffic_asset_indices_.size());
  for (size_t i = 0; i < traffic_asset_indices_.size(); ++i) {
    const std::string& media = (i < traffic_asset_media_.size()) ? traffic_asset_media_[i] : s.car_stats.media_name;
    const auto* cc = s.catalog ? s.catalog->find_car_by_media(media) : nullptr;
    const int64_t cid = (cc && cc->id > 0) ? cc->id : (900001 + int64_t(i));
    traffic_ids.push_back(cid);
    traffic_host_->register_model(build_fh2_model_slot(s, traffic_asset_indices_[i], media, cid));
  }
  for (size_t i = 0; i < drivatar_asset_indices_.size(); ++i) {
    const std::string& media = (i < drivatar_asset_media_.size()) ? drivatar_asset_media_[i] : s.car_stats.media_name;
    if (std::find(traffic_asset_indices_.begin(), traffic_asset_indices_.end(), drivatar_asset_indices_[i]) !=
        traffic_asset_indices_.end()) {
      continue;
    }
    traffic_host_->register_model(build_fh2_model_slot(s, drivatar_asset_indices_[i], media, 0));
  }

  const bool nav_ready = fh2_session_ && fh2_session_->navigation().ready();
  const traffic::Roads* roads_ptr = nav_ready ? &fh2_session_->navigation().roads() : nullptr;
  const traffic::NavMap* nav_ptr = nav_ready ? &fh2_session_->navigation().nav() : nullptr;
  traffic::TrafficConfig tcfg = nav_ready ? fh2_session_->navigation().traffic_config() : traffic::TrafficConfig{};
  tcfg.max_loaded_models = std::max(tcfg.max_loaded_models, std::max(4, int(traffic_ids.size())));
  for (int64_t cid : traffic_ids) {
    const bool present = std::any_of(tcfg.models.begin(), tcfg.models.end(),
                                     [cid](const traffic::TrafficModel& m) { return m.id == cid; });
    if (!present) tcfg.models.push_back({cid, 0, false, false});
  }
  for (auto& [did, entry] : tcfg.traffic) {
    (void)did;
    if (entry.allowed.empty()) continue;
    const bool any_ok =
        std::any_of(traffic_ids.begin(), traffic_ids.end(), [&](int64_t cid) { return entry.allows(cid); });
    if (!any_ok) entry.allowed.clear();
  }

  static constexpr std::array<const char*, 6> kEuroNames = {
      "LUCA ROSSI", "CAMILLE LAURENT", "MATTEO CONTI", "SOPHIE MOREAU", "MARCO BIANCHI", "JULIEN FABRE",
  };
  std::vector<freeroam::FestivalRacerSpec> roster;
  roster.reserve(kEuroNames.size());
  for (size_t ri = 0; ri < kEuroNames.size(); ++ri) {
    const std::string media = !drivatar_asset_media_.empty() ? drivatar_asset_media_[ri % drivatar_asset_media_.size()]
                                                             : s.car_stats.media_name;
    const auto* cc = s.catalog ? s.catalog->find_car_by_media(media) : nullptr;
    const int pi = (cc && cc->performance_index > 0) ? cc->performance_index : (720 + int(ri) * 24);
    const std::string cls = MultiGameShell::class_letter_for_pi(s.game_id, pi);
    const double mass = (cc && cc->curb_weight > 400.0) ? cc->curb_weight : 1480.0;
    roster.push_back(freeroam::FestivalRacerSpec{0, media, kEuroNames[ri], cls, pi, mass});
  }

  traffic_host_->configure(roads_ptr, nav_ptr, tcfg, roster, 2014u);
  const int player_pi =
      (s.catalog && s.catalog->find_car_by_media(s.car_stats.media_name))
          ? std::max(100, int(s.catalog->find_car_by_media(s.car_stats.media_name)->performance_index))
          : 750;
  traffic_host_->set_player_pi(player_pi);
  traffic_host_->set_difficulty_scale(std::clamp(0.75 + 0.005 * double(s.sys.assists_cfg.ai_difficulty), 0.7, 1.5));
}

void Fh2SessionDirector::trigger_boot_mode(GameSession& s) {
  if (!fh2_session_ || s.sys.vehicles.empty()) return;
  if (s.mode_lo == "intro") {
    fh2_session_->start_opening_sequence();
    while (fh2_session_->opening().stage() != shift::games::fh2::Fh2OpeningStage::kHuracanArrivalDrive &&
           fh2_session_->opening().advance_stage()) {}
    intro_active_ = true;
    intro_picker_opened_ = false;
    intro_driven_m_ = 0.0;
    intro_last_pos_ = s.sys.vehicles[0]->position();
    intro_has_last_pos_ = true;
    const auto& fest_dest = shift::games::fh2::Fh2FlowController::kFestivalDestinationHub;
    map_waypoint_active_ = true;
    map_waypoint_pos_ = fest_dest;
    if (fh2_session_->navigation().ready()) {
      (void)fh2_session_->navigation().set_gps_destination(fest_dest[0], fest_dest[2], traffic::GpsDestKind::kFestival,
                                                           "Horizon Festival", intro_last_pos_.x, intro_last_pos_.z,
                                                           traffic::GpsRouting::kInitialExperience);
    }
    std::printf("[FH2] intro-sequence started: car=%s stage=%s\n", s.car_stats.media_name.c_str(),
                shift::games::fh2::to_string(fh2_session_->opening().stage()));
  } else if (s.mode_lo == "championship") {
    (void)start_championship_live(s, 1);
  } else if (s.mode_lo == "bucketlist") {
    (void)start_bucket_list_live_core(s, 1);
  } else if (s.mode_lo == "roadtrip") {
    (void)start_road_trip_live(s, 0);
  } else if (s.mode_lo == "carmeet") {
    (void)enter_car_meet_live(s, active_hub_name(s));
  } else if (s.mode_lo == "h2h" || s.mode_lo == "headtohead") {
    (void)start_h2h_live(s);
  } else if (s.mode_lo == "fnf") {
    fnf_active_ = true;
    fnf_event_idx_ = 0;
    const auto& fevs = fh2_session_->fnf_events();
    for (size_t fi = 0; fi < fevs.size(); ++fi) {
      if (!fevs[fi].completed) {
        fnf_event_idx_ = int(fi);
        break;
      }
    }
    setup_fnf_finish_waypoint(s);
    std::printf("[FH2] fnf-mode started: event=%d/%zu\n", fnf_event_idx_ + 1, fevs.size());
  }
}

void Fh2SessionDirector::on_world_and_grid_ready(GameSession& s) {
  if (s.showroom_mode) return;
  fh2_session_ = std::make_unique<shift::games::fh2::Fh2OpenWorldSession>();
  std::string serr;
  if (fh2_session_->init(s.vfs, s.cfg->no_save ? std::filesystem::path{} : s.base_state_root, &serr)) {
    fh2_session_->set_external_traffic_host(true);
    fh2_session_->navigation().set_hour(s.cfg->hour);

    const bool resume_saved_pose =
        !s.cfg->have_spawn && s.cfg->hub_name.empty() && has_preloaded_save_ && preloaded_save_.opening_completed;
    if (resume_saved_pose && !s.sys.vehicles.empty()) {
      double gy = preloaded_save_.position[1];
      (void)s.backend->collision().sample_height(preloaded_save_.position[0], preloaded_save_.position[2], gy);
      s.sys.vehicles[0]->reset(drive::Vec3{preloaded_save_.position[0], gy + 0.18, preloaded_save_.position[2]},
                               preloaded_save_.heading_rad);
      s.sys.vehicles[0]->settle_on_ground(*s.sys.ground);
      const auto& rgb = preloaded_save_.active_paint_rgb;
      if (rgb[0] >= 0.0f && rgb[1] >= 0.0f && rgb[2] >= 0.0f && !s.has_livery_base_paint) {
        if (!s.sys.car_paints.empty()) s.sys.car_paints[0] = rgb;
        s.livery_base_paint = rgb;
        s.sys.gpu_host.set_player_body_paint(s.player_asset_idx, rgb);
      }
      if (!s.cfg->hour_explicit && preloaded_save_.tod_hour >= 0.0f) {
        const double saved_hr = double(preloaded_save_.tod_hour);
        s.tod_clock.set_hour(saved_hr);
        if (s.has_tod) {
          s.tod_state = s.tod_system.evaluate(s.tod_clock);
          calibrate_tod_state(s.tod_state);
          s.sky_sample = s.sky_model->evaluate(float(saved_hr));
          std::string sky_err;
          (void)s.sys.gpu_host.upload_sky_dome(s.sky_sample, sky_err);
        }
        on_tod_hour_changed(saved_hr);
      }
    } else if (s.cfg->have_spawn || s.current_hub_name != "Castelletto") {
      snap_initial_freeroam_spawn(s);
    }

    prev_board_smashed_ = fh2_session_->collectibles().board_smashed_flags();
    hide_fh2_smashed_bonus_boards(s, *fh2_session_);
    prev_barn_states_.clear();
    for (const auto& bs : fh2_session_->collectibles().barn_states()) prev_barn_states_.push_back(bs.state);
    if (!s.car_stats.media_name.empty()) {
      (void)fh2_session_->car_challenges().select_car_by_media(s.car_stats.media_name);
    }
    prev_car_challenges_completed_ = fh2_session_->car_challenges().total_completed();

    const drive::Vec3 p_anch = s.sys.vehicles[0]->position();
    const drive::Vec3 f_anch = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    festival_anchor_ = {float(p_anch.x), float(p_anch.y), float(p_anch.z)};
    festival_anchor_heading_ = float(std::atan2(f_anch.x, f_anch.z));
    has_festival_anchor_ = true;

    const size_t sc_recs = showcase_dir_.load_from_vfs(s.vfs, &fh2_session_->catalog());
    if (s.mode_lo == "showcase" || !s.cfg->showcase_name.empty()) {
      const std::string sc_target = s.cfg->showcase_name.empty() ? "jets" : s.cfg->showcase_name;
      if (!showcase_dir_.start_showcase_by_name(sc_target, &festival_anchor_, festival_anchor_heading_)) {
        (void)showcase_dir_.start_showcase(3, &festival_anchor_, festival_anchor_heading_);
      }
      sync_showcase_pgeo_model(s, sc_target);
      std::printf("[FH2] showcase: started '%s' (vfs_recordings=%zu real_rec=%d pgeo=%d)\n",
                  showcase_dir_.hud_banner().c_str(), sc_recs, showcase_dir_.using_real_recording() ? 1 : 0,
                  s.sys.gpu_host.has_showcase_pgeo_model() ? 1 : 0);
    }
    const auto hs = fh2_session_->hud_summary();
    std::printf("[%s] career: hub=%s hubs=%d/%d boards=%d/%d barns=%d/%d cr=%lld xp=%d\n", s.badge.c_str(),
                hs.active_hub_name.c_str(), hs.hubs_visited, hs.total_hubs, hs.bonus_boards_smashed,
                hs.bonus_boards_total, hs.barns_collected, hs.barns_total, static_cast<long long>(hs.credits),
                hs.driver_xp);
  } else {
    fh2_session_.reset();
  }

  load_traffic_and_drivatar_pools(s);
  configure_traffic_host(s);
  if (!s.sys.vehicles.empty()) {
    const drive::Vec3 p0 = s.sys.vehicles[0]->position();
    const drive::Vec3 fwd0 = drive::rotate(s.sys.vehicles[0]->orientation(), {0.0, 0.0, 1.0});
    const double tod_sec = s.has_tod ? s.tod_clock.tod_sec : (s.cfg->hour * 3600.0);
    if (traffic_host_) traffic_host_->repopulate(p0, fwd0, *s.sys.ground, tod_sec);
    populate_speed_traps(s);
    sync_ocean_and_post_zone(s, /*log_startup=*/true);
    std::printf("[FH2] traffic-host: models=%zu traffic=%zu drivatars=%zu speed_traps=%zu\n",
                traffic_host_ ? traffic_host_->model_count() : 0u, traffic_host_ ? traffic_host_->traffic_count() : 0u,
                traffic_host_ ? traffic_host_->drivatar_count() : 0u, speed_traps_.size());
  }
  trigger_boot_mode(s);
}

void Fh2SessionDirector::init_title_audio(GameSession& s, bool start_muted) {
  if (fh2_session_) hydrate_fh2_garage_to_shell(s, *fh2_session_);
  const drive::Vehicle* pv0 = s.sys.vehicles.empty() ? nullptr : s.sys.vehicles[0].get();
  const auto& u = retail_mirror_.active_car_upgrades;
  const audio::CarAudioUpgrades au{u.intake_level, u.exhaust_level, 0, u.camshaft_level, u.transmission_level};
  configure_session_audio_adapter(audio_bridge_, s.sys.audio_host, &s.vfs, s.cfg->game_root_given, s.cfg->sound_dir,
                                  s.cfg->audio_tap_path, s.game_id, s.badge, s.car_stats.media_name, au, pv0,
                                  s.cfg->headless, start_muted);
  if (!audio_bridge_.active() && !s.sys.vehicles.empty()) {
    bool handled = false;
    (void)load_engine_audio_for_car(s, s.car_stats.media_name, s.sys.vehicles[0]->params().redline_rpm, handled);
  }
  const bool has_existing_save =
      !s.cfg->no_save && (have_retail_mirror_ || (fh2_session_ && fh2_session_->opening().is_completed()));
  s.sys.audio_host.set_radio_off(has_existing_save);
  if (has_existing_save) audio_bridge_.set_music_gain(0.0f);
  const bool arrived_at_festival =
      !s.cfg->no_save && !has_existing_save && fh2_session_ && fh2_session_->has_arrived_at_festival();
  boot_flow_.init(*s.cfg, s.vfs, /*is_fh2=*/true, has_existing_save, s.car_stats.media_name, s.sys.ui4_host,
                  &s.sys.audio_host, arrived_at_festival);
  set_active_fh2_boot_flow_host(&boot_flow_);
  boot_flow_registered_ = true;
  flow_stage_driven_m_ = 0.0;
  flow_last_pos_ = s.sys.vehicles.empty() ? drive::Vec3{} : s.sys.vehicles[0]->position();
}

bool Fh2SessionDirector::load_engine_audio_for_car(GameSession& s, std::string_view media_name, double redline_rpm,
                                                   bool& out_handled) {
  out_handled = true;
  if (fh2_session_) restore_fh2_car_paint_and_selection(s, *fh2_session_, media_name);
  derive_fh2_audio_upgrades(s, fh2_session_.get(), media_name, retail_mirror_.active_car_upgrades);
  const auto& u = retail_mirror_.active_car_upgrades;
  const audio::CarAudioUpgrades au{u.intake_level, u.exhaust_level, 0, u.camshaft_level, u.transmission_level};
  const double idle_r = s.sys.vehicles.empty() ? 850.0 : s.sys.vehicles[0]->params().idle_rpm;
  return load_session_car_engine_audio(audio_bridge_, s.sys.audio_host, s.catalog.get(), media_name, idle_r,
                                       redline_rpm, au);
}

void Fh2SessionDirector::push_vehicle_audio(GameSession& s, const drive::Vehicle& v) {
  using Snap = audio::AudioSnapshotMode;
  SessionAudioFrameMixParams p{};
  const auto rph = race_ui_flow_.phase;
  const bool race_menu = rph == Fh2RaceFlowPhase::kEventEntryMenu || rph == Fh2RaceFlowPhase::kPreRaceMenu ||
                         rph == Fh2RaceFlowPhase::kStartingGridView || rph == Fh2RaceFlowPhase::kDifficultyView;
  const bool loading = garage_flow_.is_loading() || freeroam_ui_.ft_loading_timer_s > 0.0 ||
                       freeroam_ui_.shell_launch_tx.active || rph == Fh2RaceFlowPhase::kSavingLoading;
  const bool autoshow = s.sys.game_shell.active_screen() == ShellScreen::kGarage && s.sys.game_shell.garage_buy_mode();
  const auto screen = s.sys.ui4_host.active_screen();
  const bool paused = s.sys.game_shell.is_open() || (s.pause_menu && s.pause_menu->is_open()) ||
                      (s.settings_menu && s.settings_menu->is_open()) || s.sys.photo_mode.active() ||
                      screen == MultiGameUiScreen::kMapOrSeason || screen == MultiGameUiScreen::kPostRace ||
                      screen == MultiGameUiScreen::kPause || screen == MultiGameUiScreen::kControls;
  if (!audio_bridge_.active()) {
    s.sys.audio_host.mixer().set_gameplay_paused(paused || loading || race_menu ||
                                                 screen == MultiGameUiScreen::kPreRace);
    return;
  }
  if (boot_flow_.enabled() && boot_flow_.is_blocking_driving()) {
    const bool vid = boot_flow_.is_fmv_presenting() || boot_flow_.is_press_start_backdrop_active();
    p.snapshot_mode = vid ? Snap::kVideo : Snap::kLoading;
  } else if (loading) {
    p.snapshot_mode = Snap::kLoading;
  } else if (garage_flow_.is_in_workshop_bay() || autoshow) {
    p.snapshot_mode = Snap::kUiInterior;
  } else if (garage_flow_.is_active() || freeroam_ui_.hub_garage_menu_open || freeroam_ui_.ft_confirm_open ||
             race_menu) {
    p.snapshot_mode = Snap::kUiExterior;
  } else if (paused) {
    p.snapshot_mode = Snap::kPaused;
  } else if (s.sys.rewind_buf.is_rewinding_or_preview()) {
    p.snapshot_mode = Snap::kRewind;
    p.rewind_mode = (s.sys.rewind_buf.rewind_flow_state() == RewindFlowState::kPausedPreview) ? 2 : 1;
    p.rewind_step_seq = s.sys.rewind_buf.rewind_step_seq();
  } else if (rph != Fh2RaceFlowPhase::kNone || s.sys.race_flow.state() != RaceFlowState::kIdle) {
    p.snapshot_mode = Snap::kRace;
    p.race_mode = (rph == Fh2RaceFlowPhase::kRacing) ? 3 : ((rph == Fh2RaceFlowPhase::kCountdown) ? 2 : 1);
    if (rph == Fh2RaceFlowPhase::kRacing)
      p.stinger_stage = 3;
    else if (rph == Fh2RaceFlowPhase::kCountdown)
      p.stinger_stage = (race_ui_flow_.phase_elapsed_s >= 2.25) ? 2 : ((race_ui_flow_.phase_elapsed_s >= 0.55) ? 1 : 0);
  }
  p.biome =
      resolve_fh2_audio_biome(garage_flow_.is_in_workshop_bay(), p.snapshot_mode, active_hub_name(s), v.position());
  p.time_of_day_hour = s.has_tod ? s.tod_clock.hour() : s.cfg->hour;
  p.radio_off = s.sys.audio_host.radio_off();
  p.host_muted = s.sys.audio_host.muted();
  const int room = autoshow ? 1 : garage_flow_.entered_workshop_paint ? 2 : 3;
  audio_bridge_.engine()->set_homespace_mode(p.snapshot_mode == Snap::kUiInterior ? room : 0);
  apply_session_frame_audio_mix(audio_bridge_, s.live_audio_cfg, v, p);
}

void Fh2SessionDirector::shutdown_title_audio(GameSession& s) {
  shutdown_session_audio_adapter(audio_bridge_, s.sys.audio_host, s.badge, s.cfg->audit_out_path);
}

}  // namespace carview
