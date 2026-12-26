#include "fh1data/layout.h"

#include <cctype>

namespace fh1 {
namespace fs = std::filesystem;

namespace {

bool eq_ci(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

fs::path find_ci_child(const fs::path& dir, std::string_view name) {
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return {};
  const fs::path direct = dir / name;
  if (fs::exists(direct, ec)) return direct;
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (eq_ci(entry.path().filename().string(), name)) return entry.path();
  }
  return {};
}

std::string strip_leading_media(std::string_view rel) {
  if (rel.size() >= 6 && eq_ci(rel.substr(0, 6), "media/")) return std::string(rel.substr(6));
  if (rel.size() >= 6 && eq_ci(rel.substr(0, 6), "media\\")) return std::string(rel.substr(6));
  return std::string(rel);
}

}  // namespace

std::string Forza360Layout::track_dir(std::string_view track_name) const {
  return tracks_dir + "/" + std::string(track_name);
}

std::string Forza360Layout::track_bin_zip(std::string_view track_name) const {
  return tracks_dir + "/" + std::string(track_name) + "/bin.zip";
}

std::string Forza360Layout::car_zip(std::string_view car_media_name) const {
  return cars_dir + "/" + std::string(car_media_name) + ".zip";
}

Forza360Layout forza360_layout_fh1() {
  Forza360Layout l;
  l.title = Forza360Title::kFh1;
  l.game_id = "fh1";
  l.title_id = 0x4D5309C9u;
  l.default_track = "colorado";
  l.expected_carbin_minor = 0x11u;
  l.expected_fpvs_version = 0x32u;
  l.expected_fev_version = 0x4000u;
  l.uses_tiled_fiz_collision = true;
  l.uses_dynamic_24h_sky = true;
  return l;
}

Forza360Layout forza360_layout_fh2() {
  Forza360Layout l = forza360_layout_fh1();
  l.title = Forza360Title::kFh2;
  l.game_id = "fh2";
  l.title_id = 0x4D530AA4u;
  l.default_track = "Anthem";
  l.expected_carbin_minor = 0x11u;
  l.expected_fpvs_version = 0x33u;
  l.expected_fev_version = 0x4000u;
  l.uses_tiled_fiz_collision = true;
  l.uses_dynamic_24h_sky = true;
  return l;
}

Forza360Layout forza360_layout_fm3() {
  Forza360Layout l;
  l.title = Forza360Title::kFm3;
  l.game_id = "fm3";
  l.title_id = 0x4D53084Du;
  l.media_dir = "Media";
  l.db_rel_path = "Media/DB/gamedb.slt";
  l.car_parts_list_rel_path = "Media/DB/CarPartsList.xml";
  l.tracks_dir = "Media/Tracks";
  l.default_track = "LagunaSeca";
  l.cars_dir = "Media/Cars";
  l.wheels_dir = "Media/Wheels";
  l.brakes_dir = "Media/Brakes";
  l.livery_archive = "Media/Livery.zip";
  l.ui_archive = "Media/UI.zip";
  l.ui_dir = "Media/UI";
  l.fonts_archive = "Media/UI/Fonts.zip";
  l.textures_archive = "Media/UI/Textures.zip";
  l.stringtables_dir = "Media/StringTables";
  l.audio_dir = "Media/Audio";
  l.shaders_dir = "Media/Shaders";
  l.profile_schema_dir = "Media/ProfileSchema";
  l.digital_gauges_dir = "Media/DigitalGauges";
  l.ai_tracks_dir = "Media/AI/Tracks";
  l.perf_pred_path = "Media/AI/PerfPrediction/carperfpred.bin";
  l.expected_carbin_minor = 0x0Du;
  l.expected_fpvs_version = 0x18u;
  l.expected_fev_version = 0x3700u;
  l.uses_tiled_fiz_collision = false;
  l.uses_dynamic_24h_sky = false;
  return l;
}

Forza360Layout forza360_layout_fm4() {
  Forza360Layout l = forza360_layout_fm3();
  l.title = Forza360Title::kFm4;
  l.game_id = "fm4";
  l.title_id = 0x4D530910u;
  l.default_track = "BerneseAlps";
  l.digital_gauges_dir.clear();  // FM4 embeds per-car digitalgauge/dash_<car>.bgf inside each car archive.
  l.expected_carbin_minor = 0x0Fu;
  l.expected_fpvs_version = 0x1Bu;
  l.expected_fev_version = 0x4000u;
  l.uses_tiled_fiz_collision = false;
  l.uses_dynamic_24h_sky = false;
  return l;
}

Forza360Layout forza360_layout_for_id(std::string_view game_id) {
  if (eq_ci(game_id, "fh2") || eq_ci(game_id, "horizon2")) return forza360_layout_fh2();
  if (eq_ci(game_id, "fm3") || eq_ci(game_id, "motorsport3")) return forza360_layout_fm3();
  if (eq_ci(game_id, "fm4") || eq_ci(game_id, "motorsport4")) return forza360_layout_fm4();
  return forza360_layout_fh1();
}

fs::path resolve_layout_path(const fs::path& game_root, std::string_view rel_path) {
  if (game_root.empty() || rel_path.empty()) return {};
  std::error_code ec;
  fs::path base = game_root;
  std::string effective = std::string(rel_path);
  if (eq_ci(game_root.filename().string(), "media")) {
    effective = strip_leading_media(rel_path);
  }
  fs::path cur = base;
  size_t pos = 0;
  while (pos < effective.size()) {
    size_t next = effective.find_first_of("/\\", pos);
    std::string_view part =
        (next == std::string_view::npos) ? std::string_view(effective).substr(pos)
                                         : std::string_view(effective).substr(pos, next - pos);
    pos = (next == std::string_view::npos) ? effective.size() : next + 1;
    if (part.empty() || part == ".") continue;
    cur = find_ci_child(cur, part);
    if (cur.empty()) return {};
  }
  return fs::exists(cur, ec) ? cur : fs::path{};
}

}  // namespace fh1
