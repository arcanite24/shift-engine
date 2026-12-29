// Multi-title FmodSessionEngine extensions: world/ribbon switching, FM3
// interactive soundtrack (EnvironmentLayerMapping.xml + InRaceLayer1/2Playlist.xml
// + paired *_Intro.xma stems via MultiTitleMusicDirector), and FH2 360 .lst radio support.
#include "audio/fm3_music_playlist.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "audio/fmod_session_engine.h"
#include "audio/multi_title_audio.h"
#include "audio/vfs_audio_bridge.h"
#include "audio/xma_decode.h"
#include "audio/xml.h"
#include "cars/sources.h"
#include "fh1data/db_upgrade_catalog.h"
#include "multititle_acoustics_loader.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace audio {
namespace {

std::string normalize_music_vpath(std::string_view raw) {
  std::string s(raw);
  for (char& c : s) {
    if (c == '\\') c = '/';
  }
  const std::string lo = shift::core::lower_ascii(s);
  if (lo.rfind("game:/", 0) == 0) return shift::vfs::normalize_vpath(lo.substr(6));
  if (lo.rfind("game:", 0) == 0) return shift::vfs::normalize_vpath(lo.substr(5));
  if (lo.find('/') == std::string::npos) return shift::vfs::normalize_vpath("media/audio/music/" + lo);
  return shift::vfs::normalize_vpath(lo);
}

std::string escape_xml_attr(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    if (c == '&')
      out += "&amp;";
    else if (c == '"')
      out += "&quot;";
    else if (c == '<')
      out += "&lt;";
    else if (c == '>')
      out += "&gt;";
    else
      out.push_back(c);
  }
  return out;
}

std::string read_vpath_text(const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& root,
                            std::string_view vpath) {
  if (vfs) {
    std::vector<uint8_t> raw;
    if (vfs->read_file(vpath, raw, nullptr) && !raw.empty()) {
      return std::string(reinterpret_cast<const char*>(raw.data()), raw.size());
    }
  }
  if (!root.empty()) {
    return io_read_text(root / std::filesystem::path(vpath));
  }
  return {};
}

bool read_vpath_bytes(const shift::vfs::VirtualFileSystem* vfs, const std::filesystem::path& root,
                      std::string_view vpath, std::vector<uint8_t>& out) {
  out.clear();
  if (vfs && vfs->read_file(vpath, out, nullptr) && !out.empty()) return true;
  if (!root.empty() && io_read_bytes(root / std::filesystem::path(vpath), out) && !out.empty()) return true;
  return false;
}

}  // namespace

int parse_fm3_environment_layer(std::string_view mapping_xml, std::string_view world_name) {
  if (mapping_xml.empty() || world_name.empty()) return 0;
  XmlNode root;
  if (!parse_xml(mapping_xml, root, nullptr)) return 0;
  for (const auto& c : root.children) {
    if (!iequals(c.name, "Environment")) continue;
    if (!iequals(c.attr("mediaName"), world_name)) continue;
    const int layer = int(c.number("layer", 0.0));
    if (layer >= 1 && layer <= 3) return layer;
  }
  return 0;
}

std::vector<Fm3PlaylistSong> parse_fm3_playlist_xml(std::string_view playlist_xml) {
  std::vector<Fm3PlaylistSong> out;
  if (playlist_xml.empty()) return out;
  XmlNode root;
  if (!parse_xml(playlist_xml, root, nullptr)) return out;
  for (const auto& c : root.children) {
    if (!iequals(c.name, "Song")) continue;
    const std::string fn = c.attr("filename");
    if (fn.empty()) continue;
    Fm3PlaylistSong song{};
    song.vfs_path = normalize_music_vpath(fn);
    const std::string intro = c.attr("intro");
    if (!intro.empty()) song.intro_vfs_path = normalize_music_vpath(intro);
    song.title = c.attr("title");
    song.artist = c.attr("artist");
    song.album = c.attr("album");
    song.intro_offset_ms = uint32_t(std::max(0.0, c.number("introoffset", 0.0)));
    song.initial_experience = iequals(c.attr("initialExperience"), "true");
    out.push_back(std::move(song));
  }
  return out;
}

bool parse_radio_lst_entries(std::string_view lst_text,
                             std::vector<std::pair<std::string, uint32_t>>& out_name_to_subsound) {
  out_name_to_subsound.clear();
  uint32_t idx = 0u;
  size_t pos = 0u;
  while (pos < lst_text.size()) {
    size_t eol = lst_text.find('\n', pos);
    if (eol == std::string_view::npos) eol = lst_text.size();
    std::string_view line = lst_text.substr(pos, eol - pos);
    pos = (eol < lst_text.size()) ? (eol + 1u) : lst_text.size();
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1u);
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1u);
    if (line.empty()) continue;
    const size_t comma = line.find(',');
    std::string_view path_part = (comma == std::string_view::npos) ? line : line.substr(0u, comma);
    while (!path_part.empty() && (path_part.back() == ' ' || path_part.back() == '\t')) path_part.remove_suffix(1u);
    const size_t slash = path_part.find_last_of("\\/");
    std::string_view base = (slash == std::string_view::npos) ? path_part : path_part.substr(slash + 1u);
    const size_t dot = base.find_last_of('.');
    if (dot != std::string_view::npos) base = base.substr(0u, dot);
    if (!base.empty()) {
      out_name_to_subsound.emplace_back(shift::core::lower_ascii(base), idx);
    }
    ++idx;
  }
  return !out_name_to_subsound.empty();
}

std::string synthesize_soundbank_info_xml_from_lst(std::string_view lst_text, double default_length_ms) {
  std::vector<std::pair<std::string, uint32_t>> entries;
  if (!parse_radio_lst_entries(lst_text, entries)) return {};
  const double len_ms = std::max(1000.0, default_length_ms);
  const double ident_ms = std::max(0.0, len_ms - 1500.0);
  std::ostringstream oss;
  oss << "<SoundBanks>\n";
  for (const auto& [name, idx] : entries) {
    oss << "  <Bank Name=\"" << escape_xml_attr(name) << "\">\n"
        << "    <SoundBankInfo SoundBankIndex=\"" << idx << "\" OffsetEventStart=\"0\" OffsetIdentStart=\""
        << uint64_t(ident_ms) << "\" OffsetStartNextTrack=\"0\" FileLength=\"" << uint64_t(len_ms) << "\"/>\n"
        << "  </Bank>\n";
  }
  oss << "</SoundBanks>\n";
  return oss.str();
}

bool FmodSessionEngine::load_radio_with_lst_fallback(std::string_view lang) {
  const std::string upper_lang = shift::core::upper_ascii(lang.empty() ? "EN" : lang);
  const std::string sys_xml = read_vpath_text(vfs_, root_, "media/audio/radio/radiosystem.xml");
  if (sys_xml.empty()) return false;
  std::string music_info = read_vpath_text(vfs_, root_, "media/audio/radio/radiosoundbankinfo_music.xml");
  if (music_info.empty()) {
    const std::string music_lst = read_vpath_text(vfs_, root_, "media/audio/radio/radio_music.lst");
    music_info = synthesize_soundbank_info_xml_from_lst(music_lst, 210000.0);
  }
  std::string vo_lang = upper_lang;
  std::string vo_info = read_vpath_text(vfs_, root_, "media/audio/radio/radiosoundbankinfo_vo_" + vo_lang + ".xml");
  if (vo_info.empty()) {
    std::string vo_lst = read_vpath_text(vfs_, root_, "media/audio/radio/radio_vo_" + vo_lang + ".lst");
    if (vo_lst.empty() && vo_lang != "EN") {
      vo_lang = "EN";
      vo_lst = read_vpath_text(vfs_, root_, "media/audio/radio/radio_vo_en.lst");
    }
    vo_info = synthesize_soundbank_info_xml_from_lst(vo_lst, 6000.0);
  }
  if (music_info.empty() || vo_info.empty()) return false;
  const std::filesystem::path music_bank = root_ / "media" / "audio" / "radio" / "Radio_Music.fsb";
  const std::filesystem::path vo_bank = root_ / "media" / "audio" / "radio" / ("Radio_VO_" + vo_lang + ".fsb");
  if (!io_exists(music_bank) || !io_exists(vo_bank)) return false;
  if (!parse_radio(sys_xml, music_info, vo_info, radio_data_, nullptr)) return false;
  const std::string vp_xml = read_vpath_text(vfs_, root_, "media/audio/radio/radiodjvoxpops.xml");
  if (!vp_xml.empty()) (void)parse_radio_vox_pops(vp_xml, radio_data_.vox_pops, nullptr);
  radio_data_.music_bank = music_bank;
  radio_data_.vo_bank = vo_bank;
  radio_data_.language = vo_lang;
  return true;
}

bool FmodSessionEngine::load_fm3_soundtrack(std::string_view world_name) {
  std::vector<Fm3PlaylistSong> songs;
  auto append_unique = [&](std::vector<Fm3PlaylistSong>&& batch) {
    for (auto& s : batch) {
      const std::string key = shift::core::lower_ascii(s.vfs_path);
      bool exists = false;
      for (const auto& cur : songs) {
        if (shift::core::lower_ascii(cur.vfs_path) == key) {
          exists = true;
          break;
        }
      }
      if (!exists) songs.push_back(std::move(s));
    }
  };
  const std::string map_xml = read_vpath_text(vfs_, root_, "media/audio/music/environmentlayermapping.xml");
  int layer = parse_fm3_environment_layer(map_xml, world_name);
  if (layer == 0) layer = 3;
  fm3_music_layer_ = layer;
  // Load active world's primary environment layer first (preserving default sequential order),
  // then append the remaining race layer and UI playlists so any guest-requested track or
  // *_Intro.xma stem resolves regardless of current environment layer.
  const char* primary =
      (layer == 2) ? "media/audio/music/inracelayer2playlist.xml" : "media/audio/music/inracelayer1playlist.xml";
  const char* secondary =
      (layer == 2) ? "media/audio/music/inracelayer1playlist.xml" : "media/audio/music/inracelayer2playlist.xml";
  append_unique(parse_fm3_playlist_xml(read_vpath_text(vfs_, root_, primary)));
  append_unique(parse_fm3_playlist_xml(read_vpath_text(vfs_, root_, secondary)));
  append_unique(parse_fm3_playlist_xml(read_vpath_text(vfs_, root_, "media/audio/music/indefaultuiplaylist.xml")));
  append_unique(parse_fm3_playlist_xml(read_vpath_text(vfs_, root_, "media/audio/music/inuiplaylist2.xml")));
  if (songs.empty()) {
    std::lock_guard<std::mutex> lock(render_mu_);
    soundtrack_.reset();
    return false;
  }

  auto dir = std::make_unique<MultiTitleMusicDirector>();
  const std::string label = audio_profile_for_game(desc_.game_id).default_soundtrack_label;
  const std::string station_name = label.empty() ? std::string("FM3 Soundtrack") : label;
  const shift::vfs::VirtualFileSystem* vfs_ptr = vfs_;
  const std::filesystem::path root_copy = root_;
  dir->set_lazy_decoder(
      [vfs_ptr, root_copy](const MusicTrackEntry& meta, std::vector<float>& out_pcm, int& out_ch, int& out_rate) {
        std::vector<uint8_t> raw;
        if (meta.vfs_path.empty() || !read_vpath_bytes(vfs_ptr, root_copy, meta.vfs_path, raw)) return false;
        return decode_loose_xma_interleaved(raw, out_pcm, out_ch, out_rate, nullptr);
      });

  for (size_t i = 0; i < songs.size(); ++i) {
    const auto& s = songs[i];
    const bool has_intro =
        !s.intro_vfs_path.empty() && ((vfs_ && vfs_->exists(s.intro_vfs_path)) || io_exists(root_ / s.intro_vfs_path));
    if (has_intro) {
      MusicTrackEntry intro_entry{};
      intro_entry.id = "fm3_intro_" + std::to_string(i);
      intro_entry.title = s.title;
      intro_entry.artist = s.artist;
      intro_entry.station = station_name;
      intro_entry.vfs_path = s.intro_vfs_path;
      intro_entry.is_loose_xma = true;
      intro_entry.is_intro_cue = true;
      dir->add_track(intro_entry);
    }
    MusicTrackEntry main_entry{};
    main_entry.id = "fm3_track_" + std::to_string(i);
    main_entry.title = s.title;
    main_entry.artist = s.artist;
    main_entry.station = station_name;
    main_entry.vfs_path = s.vfs_path;
    main_entry.is_loose_xma = true;
    dir->add_track(main_entry);
  }
  // Eagerly decode track 0 (and its paired main track if track 0 is an intro cue) so playback starts cleanly,
  // while every remaining soundtrack entry decodes lazily on track switch or playback advance.
  if (dir->track_count() > 0u) {
    (void)dir->ensure_track_decoded(0);
    if (dir->track_count() > 1u) (void)dir->ensure_track_decoded(1);
  }
  dir->set_allow_decode_in_mix(false);
  dir->set_volume(1.0f);
  std::lock_guard<std::mutex> lock(render_mu_);
  soundtrack_ = std::move(dir);
  return soundtrack_->track_count() > 0u;
}

bool FmodSessionEngine::mix_soundtrack_music(float* out, size_t frames) {
  if (!soundtrack_ || soundtrack_->track_count() == 0u) return false;
  const float gain = music_gain();
  if (!std::isfinite(gain) || gain <= 1e-4f || snapshot_mode() == AudioSnapshotMode::kVideo) return false;
  soundtrack_->set_volume(gain);
  soundtrack_->set_duck_gain(radio_vo_playing_ ? float(radio_data_.levels.duck) : 1.0f);
  std::fill(out, out + frames * 2u, 0.0f);
  soundtrack_->mix_into(out, frames, kSampleRate);
  return true;
}

bool FmodSessionEngine::set_world(std::string_view world_name, std::string_view ribbon_name,
                                  const std::array<float, 3>& spawn_pos) {
  std::lock_guard<std::mutex> lk(control_mu_);
  if (!active_.load(std::memory_order_acquire)) return false;
  if (!world_name.empty()) desc_.world_key = std::string(world_name);
  if (!ribbon_name.empty()) desc_.ribbon_key = std::string(ribbon_name);
  {
    std::lock_guard<std::mutex> render_lock(render_mu_);
    acoustics_.clear_soundscapes();
  }
  load_world_acoustics(root_, cache_dir_, spawn_pos);
  if (!radio_) {
    (void)load_fm3_soundtrack(desc_.world_key);
  }
  return true;
}

size_t FmodSessionEngine::soundtrack_track_count() const {
  std::lock_guard<std::mutex> lock(render_mu_);
  return soundtrack_ ? soundtrack_->track_count() : 0u;
}

void FmodSessionEngine::init_fh2_location_radio_emitters(RadioPlayer& rp) const {
  if (!radio_ || radio_data_.location_stations.empty()) return;
  // Retail FH2 RadioSystem.xml defines 5 3D PA stations (indices 4..8):
  // Radio5_3d_PreRace, Radio6_3d_Autoshow, Radio7_3d_Workshop, Radio8_3d_Paintshop, Radio9_3d_Streetrace.
  // Bind emitters around Anthem Festival Hub & Homespace PA coordinates (verified in Anthem Ribbon_00).
  static constexpr struct {
    const char* match;
    std::array<float, 3> pos;
    float min_d;
    float max_d;
  } kFh2PaZones[] = {
      {"prerace", {1792.0f, 34.0f, 3580.0f}, 12.0f, 220.0f},
      {"autoshow", {0.0f, 2.0f, 0.0f}, 6.0f, 90.0f},
      {"workshop", {0.0f, 2.0f, 0.0f}, 6.0f, 90.0f},
      {"paintshop", {0.0f, 2.0f, 0.0f}, 6.0f, 90.0f},
      {"streetrace", {1750.0f, 32.0f, 3540.0f}, 10.0f, 180.0f},
  };
  std::vector<LocationRadioEmitter> emitters;
  for (int st_idx : radio_data_.location_stations) {
    if (st_idx < 0 || size_t(st_idx) >= radio_data_.stations.size()) continue;
    const std::string low = shift::core::lower_ascii(radio_data_.stations[size_t(st_idx)].name);
    for (const auto& z : kFh2PaZones) {
      if (low.find(z.match) != std::string::npos) {
        LocationRadioEmitter em{};
        em.station = st_idx;
        em.pos = z.pos;
        em.min_distance = z.min_d;
        em.max_distance = z.max_d;
        emitters.push_back(em);
        break;
      }
    }
  }
  if (!emitters.empty()) rp.set_location_emitters(std::move(emitters));
}

std::array<float, 2> FmodSessionEngine::compute_non_matrix_tyre_collision_gains(const RetailMixLevels& levels) {
  // Titles without AudioMixerSnapshots.xml (e.g. FM3) bypass AudioEngine::external_mix_scale() and rely
  // on Mixer::bus_level(). Normalize retail AudioEngineConfig.xml gameTire / gameCollision against FH1's
  // reference config and snapshot FocusCar ratio (kFh1EngineMaster * 0.35 = 0.42 vs kEngineMaster = 0.60).
  const float eng_ratio = std::max(levels.player / RetailMixLevels::kPlayerReference, 0.25f);
  const float tyre_gain = std::clamp((levels.tyre / RetailMixLevels::kTyreReference) / eng_ratio, 0.25f, 2.0f);
  const float coll_ratio = levels.collision / RetailMixLevels::kCollisionReference;
  const float coll_gain = std::clamp(coll_ratio * float(kEngineMaster / (kFh1EngineMaster * 0.35)), 0.25f, 2.0f);
  return {tyre_gain, coll_gain};
}

void FmodSessionEngine::apply_initial_mix_bus_gains() {
  set_mix_bus_gain(Bus::kOtherCars, 1.0f);
  set_mix_bus_gain(Bus::kWind, 1.0f);
  set_mix_bus_gain(Bus::kAmbience, 1.0f);
  if (!engine_.has_snapshot_matrix() && desc_.game_id != "fm3") {
    const auto [tyre_g, coll_g] = compute_non_matrix_tyre_collision_gains(mix_levels_);
    set_mix_bus_gain(Bus::kTyres, tyre_g);
    set_mix_bus_gain(Bus::kCollision, coll_g);
  } else {
    set_mix_bus_gain(Bus::kTyres, 1.0f);
    set_mix_bus_gain(Bus::kCollision, 1.0f);
  }
}

void FmodSessionEngine::set_live_pa_emitter(bool active, const std::array<float, 3>& pos, float min_dist,
                                            float max_dist) {
  std::lock_guard<std::mutex> lock(render_mu_);
  live_pa_active_.store(active, std::memory_order_release);
  if (!radio_ || !radio_player_ptr_) return;
  if (active) {
    const float lo = (std::isfinite(min_dist) && min_dist > 0.5f) ? min_dist : 10.0f;
    const float hi = (std::isfinite(max_dist) && max_dist > lo + 1.0f) ? max_dist : std::max(lo + 20.0f, 180.0f);
    std::vector<LocationRadioEmitter> emitters;
    if (!radio_data_.location_stations.empty()) {
      for (int st_idx : radio_data_.location_stations) {
        if (st_idx < 0 || size_t(st_idx) >= radio_data_.stations.size()) continue;
        LocationRadioEmitter em{};
        em.station = st_idx;
        em.pos = pos;
        em.min_distance = lo;
        em.max_distance = hi;
        emitters.push_back(em);
        break;  // Single live guest PA source supersedes static fallback anchors.
      }
    }
    radio_player_ptr_->set_location_emitters(std::move(emitters));
  } else if (desc_.game_id == "fh2") {
    init_fh2_location_radio_emitters(*radio_player_ptr_);
  } else if (desc_.game_id == "fh1") {
    radio_player_ptr_->set_location_emitters(default_colorado_location_emitters(*radio_));
  } else {
    radio_player_ptr_->set_location_emitters({});
  }
}

void FmodSessionEngine::load_fm3_ribbon_acoustics() {
  if (desc_.world_key.empty()) return;
  const std::string w = shift::core::lower_ascii(desc_.world_key);
  const std::string r =
      shift::core::lower_ascii(desc_.ribbon_key.empty() ? std::string("ribbon_00") : desc_.ribbon_key);
  const std::string base = "media/audio/tracks/" + w + "/" + r + "/" + w + r;

  if (acoustics_.emitters().empty()) {
    const std::string ribbon_xml = read_vpath_text(vfs_, root_, base + ".xml");
    if (!ribbon_xml.empty()) {
      std::vector<AmbientEmitter3D> emitters;
      if (parse_ribbon_audio_xml(ribbon_xml, emitters, nullptr) && !emitters.empty()) {
        for (auto& em : emitters) acoustics_.add_emitter(std::move(em));
      }
    }
  }
  if (acoustics_.reverb_templates().empty()) {
    const std::string reverb_xml = read_vpath_text(vfs_, root_, base + "reverb.xml");
    if (!reverb_xml.empty()) {
      std::vector<ReverbTemplate> revs;
      if (parse_reverb_xml(reverb_xml, revs, nullptr) && !revs.empty()) {
        int def_idx = 0;
        apply_reverb_start_index(reverb_xml, revs, def_idx);
        acoustics_.set_reverb_templates(std::move(revs));
        acoustics_.set_default_reverb_index(def_idx);
      }
    }
  }
  if (!acoustics_.emitters().empty()) {
    auto reach = load_ambience_event_reach(root_, desc_.world_key);
    if (!reach.empty()) acoustics_.set_event_reach(std::move(reach));
  }
}

void FmodSessionEngine::load_stock_audio_levels() {
  stock_audio_levels_.clear();
  std::vector<uint8_t> db_bytes;
  if (!read_vpath_bytes(vfs_, root_, "media/db/gamedb.slt", db_bytes)) return;
  std::unordered_map<std::string, fh1::StockEngineAudioLevels> table;
  if (!fh1::load_stock_engine_audio_levels_from_sqlite_bytes(db_bytes, table, nullptr) || table.empty()) return;
  stock_audio_levels_.reserve(table.size());
  for (auto& [media, lv] : table) {
    stock_audio_levels_.push_back({media, lv.intake_level, lv.exhaust_level, lv.cam_level});
  }
  std::sort(stock_audio_levels_.begin(), stock_audio_levels_.end(),
            [](const StockAudioLevelEntry& a, const StockAudioLevelEntry& b) { return a.media < b.media; });
}

CarAudioUpgrades FmodSessionEngine::resolve_car_upgrades(std::string_view car_media,
                                                         const CarAudioUpgrades& requested) const {
  CarAudioUpgrades out = requested;
  if (stock_audio_levels_.empty() || car_media.empty()) return out;
  const std::string key = shift::core::lower_ascii(car_media);
  const auto it = std::lower_bound(stock_audio_levels_.begin(), stock_audio_levels_.end(), key,
                                   [](const StockAudioLevelEntry& e, const std::string& k) { return e.media < k; });
  if (it == stock_audio_levels_.end() || it->media != key) return out;
  out.stock_intake_level = it->intake_level;
  out.stock_exhaust_level = it->exhaust_level;
  out.stock_cam_level = it->cam_level;
  if (!requested.explicit_levels && requested.intake_level == 0 && requested.exhaust_level == 0 &&
      requested.cam_level == 0) {
    out.intake_level = it->intake_level;
    out.exhaust_level = it->exhaust_level;
    out.cam_level = it->cam_level;
  }
  return out;
}

bool FmodSessionEngine::set_other_car_engine(uint32_t car_id, const std::string& car_media, double idle_rpm,
                                             double redline_rpm) {
  if (car_media.empty() || !active_.load(std::memory_order_acquire)) return false;
  std::string err;
  auto baked = std::make_shared<BakedSound>();
  const CarAudioUpgrades eff = resolve_car_upgrades(car_media, {});
  const UpgradeLevels lvls{eff.intake_level, eff.exhaust_level};
  if (!load_baked_sound(cache_dir_, car_media, *baked, nullptr, lvls)) {
    SoundFiles files;
    bool opened = vfs_ ? files.open_from_vfs(*vfs_, root_, &err) : false;
    if (!opened && !vfs_ && !disc_root_.empty()) {
      cars::Install install{};
      opened = cars::discover_install(disc_root_, {}, {}, install, &err) && files.open(install, &err);
    }
    const bool decoded = opened && decode_engine_sound_runtime(files, car_media, cache_dir_, *baked, &err, lvls);
    if (!decoded && !((lvls.intake || lvls.exhaust) &&
                      (load_baked_sound(cache_dir_, car_media, *baked, nullptr) ||
                       (opened && decode_engine_sound_runtime(files, car_media, cache_dir_, *baked, &err))))) {
      return false;
    }
  }
  const double safe_idle = std::clamp(std::isfinite(idle_rpm) && idle_rpm > 100.0 ? idle_rpm : 850.0, 400.0, 2500.0);
  const double safe_red = std::clamp(
      std::isfinite(redline_rpm) && redline_rpm > safe_idle + 1000.0 ? redline_rpm : 7500.0, 3500.0, 14000.0);
  auto ep = std::make_unique<EnginePlayer>(baked->loaded.sound, baked->table(), kSampleRate, safe_idle, safe_red,
                                           baked->intake_chuff());
  ep->master = engine_base_master();
  ep->positional = true;  // 3D opponent point source; SfxEngine pans & attenuates (no FocusCar 0.35x crush)
  if (desc_.game_id == "fm3") ep->phase_seed = car_id ? car_id : 1u;
  ep->attach_owner(baked);
  engine_.set_other_car_engine(car_id, std::move(ep));
  engine_.set_other_car_engines_owned(true);
  return true;
}

}  // namespace audio
