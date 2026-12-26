// FM4 native audio contract implementation (clean-room, 100% VFS, zero Q020 oscillators).
#include "audio/fm4_audio_contract.h"

#include <algorithm>
#include <cmath>

#include "audio/xml.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace audio {
namespace {

constexpr std::array<Fm4AudioCategorySpec, kFm4AudioCategoryCount> kFm4Categories = {{
    {0u, "gamePlayerEngine", 0.60f, Category::kFocusCar, true},
    {1u, "gameOpponentEngine", 1.00f, Category::kOppCar, true},
    {2u, "gameTransmission", 0.60f, Category::kTransmission, true},
    {3u, "gameEngineDamage", 0.30f, Category::kEngineDamage, true},
    {4u, "gameBackfire", 1.00f, Category::kBackfire, true},
    {5u, "gameSuperCharger", 0.50f, Category::kSuperCharger, true},
    {6u, "gameTurbo", 0.50f, Category::kTurbo, true},
    {7u, "gameSuspension", 0.30f, Category::kSuspension, true},
    {8u, "gameCarWind", 0.50f, Category::kCarWind, true},
    {9u, "gameActiveAero", 0.55f, Category::kCarWind, true},
    {10u, "gameTire", 0.50f, Category::kTire, true},
    {11u, "gameCollision", 0.60f, Category::kCollision, true},
    {12u, "gameAmbientDynamic", 0.30f, Category::kAmbientDynamic, true},
    {13u, "gameAmbientStatic", 0.80f, Category::kAmbientStatic, true},
    {14u, "gameMusic", 0.70f, Category::kGameMusic, true},
    {15u, "menuMusic", 0.40f, Category::kMenuMusic, false},
    {16u, "menuMovieMusic", 0.70f, Category::kMenuMusic, false},
    {17u, "menuUI", 0.70f, Category::kGameUI, false},
    {18u, "gameUI", 0.70f, Category::kGameUI, false},
    {19u, "defaultAudioCue", 0.00f, Category::kAmbientDynamic, false},
}};

constexpr std::array<std::string_view, 9> kFm4HomespaceTracks = {
    "homespace02", "homespace03", "homespace04",    "homespace07",   "homespace13",
    "homespace20", "topgear",     "homespace_alps", "topgearstudio",
};

float sanitize_gain(float v, float fallback) noexcept {
  return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : fallback;
}

std::string pick_first_existing(const shift::vfs::VirtualFileSystem& vfs,
                                std::initializer_list<std::string_view> candidates) {
  for (std::string_view cand : candidates) {
    if (!cand.empty() && vfs.exists(cand)) return std::string(cand);
  }
  return {};
}

std::string strip_slod_suffix(std::string_view car_media) {
  std::string lo = shift::core::lower_ascii(car_media);
  if (lo.size() > 5u && lo.compare(lo.size() - 5u, 5u, "_slod") == 0) {
    lo.resize(lo.size() - 5u);
  }
  return lo;
}

}  // namespace

std::span<const Fm4AudioCategorySpec> fm4_audio_category_specs() noexcept {
  return kFm4Categories;
}

std::span<const std::string_view> fm4_homespace_studio_track_keys() noexcept {
  return kFm4HomespaceTracks;
}

bool parse_fm4_audio_engine_config(std::string_view xml, Fm4AudioConfigGains& out) {
  out = {};
  for (const auto& spec : kFm4Categories) out.gains[spec.index] = spec.retail_default;
  if (xml.empty()) return false;
  XmlNode root;
  if (!parse_xml(xml, root, nullptr)) return false;
  bool any = false;
  for (const auto& spec : kFm4Categories) {
    if (root.has(spec.config_attr)) {
      out.gains[spec.index] = float(root.number(spec.config_attr, spec.retail_default));
      any = true;
    }
  }
  out.car_on_car_collision_mod = float(root.number("carOnCarCollisionModifier", out.car_on_car_collision_mod));
  out.car_bottomout_collision_val = float(root.number("carBottomoutCollisionVal", out.car_bottomout_collision_val));
  out.parsed = any;
  return any;
}

void map_fm4_auth_category_gains(std::span<const float> fm4_gains, float vo_duck_scalar,
                                 std::array<float, kCategories>& out_matrix_gains, float* active_aero_out) noexcept {
  out_matrix_gains.fill(1.0f);
  const float duck = sanitize_gain(vo_duck_scalar, 1.0f);
  auto read_slot = [&](size_t idx) noexcept -> float {
    if (idx < fm4_gains.size()) return sanitize_gain(fm4_gains[idx], kFm4Categories[idx].retail_default);
    return kFm4Categories[idx].retail_default;
  };
  const float wind = read_slot(8u);
  const float aero = read_slot(9u);
  if (active_aero_out) *active_aero_out = aero * duck;

  out_matrix_gains[size_t(Category::kFocusCar)] = read_slot(0u) * duck;
  out_matrix_gains[size_t(Category::kOppCar)] = read_slot(1u) * duck;
  out_matrix_gains[size_t(Category::kTransmission)] = read_slot(2u) * duck;
  out_matrix_gains[size_t(Category::kEngineDamage)] = read_slot(3u) * duck;
  out_matrix_gains[size_t(Category::kBackfire)] = read_slot(4u) * duck;
  out_matrix_gains[size_t(Category::kSuperCharger)] = read_slot(5u) * duck;
  out_matrix_gains[size_t(Category::kTurbo)] = read_slot(6u) * duck;
  out_matrix_gains[size_t(Category::kSuspension)] = read_slot(7u) * duck;
  out_matrix_gains[size_t(Category::kCarWind)] = std::max(wind, aero) * duck;
  out_matrix_gains[size_t(Category::kTire)] = read_slot(10u) * duck;
  out_matrix_gains[size_t(Category::kCollision)] = read_slot(11u) * duck;
  out_matrix_gains[size_t(Category::kAmbientDynamic)] = read_slot(12u) * duck;
  out_matrix_gains[size_t(Category::kAmbientStatic)] = read_slot(13u) * duck;
  out_matrix_gains[size_t(Category::kGameMusic)] = read_slot(14u) * duck;
  out_matrix_gains[size_t(Category::kHomespaceAmbientDynamic)] = read_slot(12u) * duck;
  out_matrix_gains[size_t(Category::kHomespaceMusic)] = read_slot(15u);
  out_matrix_gains[size_t(Category::kMenuMusic)] = std::max(read_slot(15u), read_slot(16u));
  out_matrix_gains[size_t(Category::kGameUI)] = std::max(read_slot(17u), read_slot(18u));
  out_matrix_gains[size_t(Category::kVO)] = 1.0f;
  out_matrix_gains[size_t(Category::kSatNav)] = 1.0f;
  out_matrix_gains[size_t(Category::kDJModifier)] = 1.0f;
  out_matrix_gains[size_t(Category::kRallyCoDriver)] = 1.0f;
}

bool consume_snapshot_dynamics_node(const XmlNode& child, DynamicsData& dynamics) {
  if (iequals(child.name, "DynamicsData")) {
    if (const XmlNode* cd = child.child("CrashData")) {
      dynamics.crash_threshold_mph = float(cd->number("threshold", dynamics.crash_threshold_mph));
      dynamics.crash_drop_mph = float(cd->number("drop", dynamics.crash_drop_mph));
    }
    if (const XmlNode* ts = child.child("TopSpeedData")) {
      dynamics.top_speed_threshold = float(ts->number("threshold", dynamics.top_speed_threshold));
    }
    if (const XmlNode* mh = child.child("MusicHighpass")) {
      dynamics.music_hp_fadein = float(mh->number("fadeinrate", dynamics.music_hp_fadein));
      dynamics.music_hp_fadeout = float(mh->number("fadeoutrate", dynamics.music_hp_fadeout));
      dynamics.music_hp_cutoff = float(mh->number("zonefilterlevel", dynamics.music_hp_cutoff));
    }
    return true;
  }
  if (iequals(child.name, "MusicHighpass")) {
    dynamics.music_hp_fadein = float(child.number("fadeinrate", dynamics.music_hp_fadein));
    dynamics.music_hp_fadeout = float(child.number("fadeoutrate", dynamics.music_hp_fadeout));
    dynamics.music_hp_cutoff = float(child.number("zonefilterlevel", dynamics.music_hp_cutoff));
    return true;
  }
  return false;
}

bool resolve_snapshot_node_group(const XmlNode& child, DynamicsData& dynamics, SnapshotGroup& out_group) {
  if (child.has("group")) return snapshot_group_from_name(child.attr("group"), out_group);
  if (iequals(child.name, "Crash")) {
    dynamics.crash_threshold_mph = float(child.number("threshold", dynamics.crash_threshold_mph));
    dynamics.crash_drop_mph = float(child.number("drop", dynamics.crash_drop_mph));
    out_group = SnapshotGroup::kImpact;
    return true;
  }
  if (iequals(child.name, "Topspeed") || iequals(child.name, "TopSpeed")) {
    dynamics.top_speed_threshold = float(child.number("threshold", dynamics.top_speed_threshold));
    out_group = SnapshotGroup::kSpeed;
    return true;
  }
  if (iequals(child.name, "EnterZone") || iequals(child.name, "ExitZone")) {
    out_group = SnapshotGroup::kSpeedZones;
    return true;
  }
  return false;
}

Fm4AudioVfsLayout resolve_fm4_audio_vfs_paths(const shift::vfs::VirtualFileSystem& vfs, std::string_view car_media,
                                              std::string_view lang) {
  Fm4AudioVfsLayout out{};
  for (std::string_view track : kFm4HomespaceTracks) {
    const std::string bin_zip = "media/tracks/" + std::string(track) + "/bin.zip";
    if (vfs.exists(bin_zip)) out.homespace_track_zips.push_back(bin_zip);
  }
  out.homespace_env_fev = pick_first_existing(vfs, {"media/audio/homespace/environment/hs_env_desert.fev",
                                                    "media/audio/homespace/environment/hs_env_alps.fev"});
  out.homespace_car_audio_xml = pick_first_existing(vfs, {"media/audio/homespace/homespacecaraudio.xml"});
  out.homespace_env_audio_xml = pick_first_existing(vfs, {"media/audio/homespace/homespaceenvaudio.xml"});
  out.homespace_car_vo_xml = pick_first_existing(vfs, {"media/audio/homespace/homespacecarvo.xml"});

  const std::string lang_lo = shift::core::lower_ascii(lang.empty() ? "en" : lang);
  const std::string car_lo = strip_slod_suffix(car_media);
  if (!car_lo.empty()) {
    const std::string car_fev = "media/audio/homespace/vehicle/" + car_lo + ".fev";
    const std::string car_vo_lang = "media/audio/homespace/vehicle/" + car_lo + "_" + lang_lo + ".fev";
    const std::string car_vo_en = "media/audio/homespace/vehicle/" + car_lo + "_en.fev";
    out.autovista_car_fev = pick_first_existing(vfs, {car_fev});
    out.autovista_car_vo_fev = pick_first_existing(vfs, {car_vo_lang, car_vo_en});
  }

  const std::string vo_dlc_lang = "media/audio/vo/" + lang_lo + "/vo_dlc.fev";
  out.vo_dlc_fev = pick_first_existing(vfs, {vo_dlc_lang, "media/audio/vo/en/vo_dlc.fev"});
  out.tires_fev = pick_first_existing(vfs, {"media/audio/cars/tires/tires.fev"});
  out.active_aero_fev = pick_first_existing(vfs, {"media/audio/cars/activeaero/activeaero.fev"});
  out.ie_music_fev = pick_first_existing(vfs, {"media/audio/music/iemusic/iemusic.fev"});
  out.disc2_music_fev = pick_first_existing(vfs, {"media/audio/disc2music/iemusic.fev"});
  out.env_layer_mapping_xml = pick_first_existing(vfs, {"media/audio/music/environmentlayermapping.xml"});
  out.race_layer1_xml = pick_first_existing(vfs, {"media/audio/music/inracelayer1playlist.xml"});
  out.race_layer2_xml = pick_first_existing(vfs, {"media/audio/music/inracelayer2playlist.xml"});
  return out;
}

}  // namespace audio
