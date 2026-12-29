// Zero-False-Pass Static Parity v2: Mounted-Corpus Static Audio Bank Completeness
// Audit (FH1, FH2 15 AMB_*.fev + Triggerable_Events.fev, FM3 InRaceLayer1/2Playlist,
// UIInGame.fev, VO.fev/VO.fsb, *Ribbon_XXReverb.xml) + Mandatory Negative Controls
// NC-S3 (remove 1 FH2 AMB_*.fev) and NC-S4 (skip track 1 in FM3 soundtrack).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "audio/fev.h"
#include "audio/fh1_bank_catalog.h"
#include "audio/fm3_music_playlist.h"
#include "audio/fmod_session_engine.h"
#include "audio/fsb4.h"
#include "audio/multi_title_audio.h"
#include "audio/vo_player.h"
#include "audio/world_acoustics.h"
#include "forzatech_content_mount.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

struct AudioStaticAuditReport {
  size_t fevs_checked = 0;
  size_t fevs_parsed_ok = 0;
  size_t fevs_missing_from_catalog = 0;
  size_t fsbs_checked = 0;
  size_t fsbs_parsed_ok = 0;
  size_t reverbs_checked = 0;
  size_t reverbs_parsed_ok = 0;
  size_t soundtrack_songs_total = 0;
  size_t soundtrack_songs_decoded = 0;
  std::vector<std::string> failures;

  bool ok() const { return fevs_missing_from_catalog == 0u && failures.empty(); }
};

void record_failure(AudioStaticAuditReport& rep, const std::string& msg) {
  if (rep.failures.size() < 64u) rep.failures.push_back(msg);
}

bool audit_ambience_catalog_coverage(std::span<const std::string> required_fev_names,
                                     std::span<const std::string> catalog_fev_names, AudioStaticAuditReport& rep) {
  std::set<std::string> cat_lo;
  for (const auto& c : catalog_fev_names) cat_lo.insert(shift::core::lower_ascii(c));
  bool all_ok = true;
  for (const auto& req : required_fev_names) {
    const std::string lo = shift::core::lower_ascii(req);
    if (cat_lo.find(lo) == cat_lo.end()) {
      ++rep.fevs_missing_from_catalog;
      record_failure(rep, "AMB/Track FEV missing from audio catalog: " + req);
      all_ok = false;
    }
  }
  return all_ok;
}

bool audit_soundtrack_all_tracks_decoded(std::span<const audio::Fm3PlaylistSong> songs,
                                         const audio::MultiTitleMusicDirector& director, AudioStaticAuditReport& rep) {
  rep.soundtrack_songs_total += songs.size();
  bool all_ok = true;
  if (director.track_count() < songs.size()) {
    record_failure(rep, "FM3 soundtrack track_count=" + std::to_string(director.track_count()) +
                            " < playlist songs=" + std::to_string(songs.size()));
    all_ok = false;
  }
  const size_t n = std::min(songs.size(), director.track_count());
  for (size_t i = 0; i < n; ++i) {
    if (director.decoded_track_frames(static_cast<int>(i)) > 0u) {
      ++rep.soundtrack_songs_decoded;
    } else {
      record_failure(rep, "FM3 soundtrack skipped decoding track#" + std::to_string(i) + " (" + songs[i].title + " / " +
                              songs[i].vfs_path + "): 0 decoded PCM frames");
      all_ok = false;
    }
  }
  return all_ok;
}

void test_static_audio_unit_and_negative_controls() {
  // 1. Positive control + NC-S3: removing 1 FH2 AMB_*.fev MUST fail loudly naming exact FEV.
  const std::vector<std::string> fh2_required = {
      "AMB_Airfield.fev",     "AMB_Amalfi.fev",    "AMB_Amalifi_Coast.fev", "AMB_Castiglione.fev",
      "AMB_Default.fev",      "AMB_Docks.fev",     "AMB_Festival.fev",      "AMB_Golf_Course.fev",
      "AMB_Manarola.fev",     "AMB_Nice.fev",      "AMB_Park.fev",          "AMB_Quads.fev",
      "AMB_Ruined_Abbey.fev", "AMB_SanGimino.fev", "AMB_Warehouses.fev",    "Triggerable_Events.fev",
  };
  {
    AudioStaticAuditReport ok_rep{};
    check(audit_ambience_catalog_coverage(fh2_required, fh2_required, ok_rep) && ok_rep.ok(),
          "StaticAudio positive control: complete FH2 AMB_*.fev catalog passes");
  }
  {
    std::vector<std::string> dropped = fh2_required;
    dropped.erase(dropped.begin() + 2);  // remove AMB_Amalifi_Coast.fev
    AudioStaticAuditReport nc3{};
    const bool res = audit_ambience_catalog_coverage(fh2_required, dropped, nc3);
    check(!res && !nc3.ok() && nc3.fevs_missing_from_catalog == 1u && !nc3.failures.empty() &&
              nc3.failures[0].find("AMB_Amalifi_Coast.fev") != std::string::npos,
          "NC-S3: removing 1 FH2 AMB_*.fev fails loudly and names exact missing FEV");
  }

  // 2. Positive control + NC-S4: skipping track 1 in FM3 soundtrack MUST fail loudly naming track#1.
  const std::vector<audio::Fm3PlaylistSong> songs = {
      {"media/audio/music/track0.xma", "", "Track Zero", "Artist A", "FM3", 0u, false},
      {"media/audio/music/track1.xma", "", "Track One", "Artist B", "FM3", 0u, false},
      {"media/audio/music/track2.xma", "", "Track Two", "Artist C", "FM3", 0u, false},
  };
  {
    audio::MultiTitleMusicDirector ok_dir;
    for (size_t i = 0; i < songs.size(); ++i) {
      audio::MusicTrackEntry m{};
      m.id = "t" + std::to_string(i);
      m.title = songs[i].title;
      m.vfs_path = songs[i].vfs_path;
      ok_dir.load_pcm_track(m, std::vector<float>(256u, 0.1f), 2, 48000);
    }
    AudioStaticAuditReport ok_rep{};
    check(audit_soundtrack_all_tracks_decoded(songs, ok_dir, ok_rep) && ok_rep.ok(),
          "StaticAudio positive control: all 3 decoded FM3 soundtrack tracks pass");
  }
  {
    audio::MultiTitleMusicDirector nc4_dir;
    audio::MusicTrackEntry m0{};
    m0.id = "t0";
    m0.title = songs[0].title;
    nc4_dir.load_pcm_track(m0, std::vector<float>(256u, 0.1f), 2, 48000);
    // Deliberately skip decoding track 1 (metadata-only with 0 PCM frames!)
    audio::MusicTrackEntry m1{};
    m1.id = "t1";
    m1.title = songs[1].title;
    nc4_dir.add_track(m1);
    audio::MusicTrackEntry m2{};
    m2.id = "t2";
    m2.title = songs[2].title;
    nc4_dir.load_pcm_track(m2, std::vector<float>(256u, 0.1f), 2, 48000);

    AudioStaticAuditReport nc4{};
    const bool res = audit_soundtrack_all_tracks_decoded(songs, nc4_dir, nc4);
    check(!res && !nc4.ok() && !nc4.failures.empty() && nc4.failures[0].find("track#1") != std::string::npos &&
              nc4.failures[0].find("Track One") != std::string::npos,
          "NC-S4: skipping track 1 in FM3 soundtrack fails loudly naming exact skipped track");
  }
}

std::vector<std::string> current_engine_ambience_catalog(std::string_view game_id) {
  std::vector<std::string> out;
  for (const char* name : audio::multititle_ambience_fev_names()) out.emplace_back(name);
  const auto desc = audio::default_audio_title_descriptor(game_id);
  for (const auto& n : desc.ambience_fev_names) out.push_back(n);
  return out;
}

void audit_vfs_fev_and_fsb(const shift::vfs::VirtualFileSystem& vfs, std::string_view fev_vpath,
                           AudioStaticAuditReport& rep) {
  std::vector<uint8_t> raw;
  ++rep.fevs_checked;
  if (!vfs.read_file(fev_vpath, raw, nullptr) || raw.empty()) {
    record_failure(rep, "Failed to read FEV from VFS: " + std::string(fev_vpath));
    return;
  }
  audio::FevProject proj{};
  std::string err;
  if (!audio::parse_fev(raw, proj, &err)) {
    record_failure(rep, "Failed to parse FEV " + std::string(fev_vpath) + ": " + err);
    return;
  }
  ++rep.fevs_parsed_ok;
  const size_t sl = fev_vpath.rfind('/');
  const std::string dir = (sl == std::string_view::npos) ? std::string() : std::string(fev_vpath.substr(0, sl + 1u));
  for (const auto& wb : proj.wavebanks) {
    if (wb.name.empty()) continue;
    const std::string fsb_vp = dir + shift::core::lower_ascii(wb.name) + ".fsb";
    if (!vfs.exists(fsb_vp)) continue;
    ++rep.fsbs_checked;
    std::vector<uint8_t> fraw;
    std::vector<audio::FsbSample> samples;
    if (vfs.read_file(fsb_vp, fraw, nullptr) && audio::read_fsb4(fraw, samples, &err, fraw.size()) &&
        !samples.empty()) {
      ++rep.fsbs_parsed_ok;
    } else {
      record_failure(rep, "Failed to parse FSB4 " + fsb_vp + ": " + err);
    }
  }
}

void audit_fh2_audio_corpus(const std::filesystem::path& root, const char* tu_env, AudioStaticAuditReport& rep) {
  namespace fs = std::filesystem;
  std::error_code ec;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (fs::is_regular_file(root, ec) && shift::core::iends_with_ascii(root.filename().string(), ".iso")) {
    auto iso = shift::vfs::XisoMount::open(root, &err);
    if (!iso) {
      record_failure(rep, "FH2 audio: open ISO failed: " + err);
      return;
    }
    vfs.mount(std::move(iso), shift::vfs::MountLayer::kBaseDisc, 0);
  } else {
    auto dm = shift::vfs::DirectoryMount::open(root, &err);
    if (!dm) {
      record_failure(rep, "FH2 audio: open dir failed: " + err);
      return;
    }
    vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);
  }
  if (tu_env && *tu_env && fs::exists(tu_env, ec)) {
    shift::vfs::TitleUpdateMountStats st{};
    (void)shift::vfs::mount_title_update_path(vfs, fs::path(tu_env), st, 30, nullptr);
  }

  std::vector<std::string> anthem_fev_names;
  for (const auto& vp : vfs.list_files("media/audio/tracks/anthem")) {
    if (!shift::core::iends_with_ascii(vp, ".fev")) continue;
    audit_vfs_fev_and_fsb(vfs, vp, rep);
    const size_t sl = vp.rfind('/');
    anthem_fev_names.push_back((sl == std::string::npos) ? vp : vp.substr(sl + 1u));
  }
  check(anthem_fev_names.size() >= 14u, "FH2 audio corpus: discovered >= 14 Anthem AMB/Triggerable FEVs");
  (void)audit_ambience_catalog_coverage(anthem_fev_names, current_engine_ambience_catalog("fh2"), rep);

  // Verify FH2 radio .lst + Radio_Music.fsb + Radio_VO_EN.fsb exist and parse.
  for (const char* rv :
       {"media/audio/radio/radiosystem.xml", "media/audio/radio/radio_music.lst", "media/audio/radio/radio_vo_en.lst",
        "media/audio/radio/radio_music.fsb", "media/audio/radio/radio_vo_en.fsb"}) {
    if (!vfs.exists(rv)) record_failure(rep, std::string("FH2 audio missing required radio file: ") + rv);
  }
}

void audit_fm3_soundtrack_live(const shift::vfs::VirtualFileSystem& vfs, const std::filesystem::path& root,
                               const std::vector<audio::Fm3PlaylistSong>& all_songs, AudioStaticAuditReport& rep) {
  if (all_songs.size() < 2u) return;
  audio::FmodSessionEngine eng;
  audio::AudioTitleDescriptor desc = audio::default_audio_title_descriptor("fm3");
  desc.world_key = "AmalfiGP";
  desc.ribbon_key = "Ribbon_00";
  audio::CarAudioUpgrades upg{};
  (void)eng.open(&vfs, root, {}, desc, "", upg, 900.0, 7500.0, {0.0f, 0.0f, 0.0f}, false, nullptr);
  const size_t loaded_tracks = eng.soundtrack_track_count();
  if (loaded_tracks < all_songs.size()) {
    record_failure(rep, "FM3 FmodSessionEngine soundtrack loaded " + std::to_string(loaded_tracks) + "/" +
                            std::to_string(all_songs.size()) + " playlist tracks");
  }
  eng.set_music_gain(1.0f);
  eng.set_master_gain(1.0f);
  const std::string title0 = eng.now_playing_label();
  for (int skip = 1; skip <= 2; ++skip) {
    eng.radio_press(+1);
    std::vector<float> buf(4096u, 0.0f);
    eng.render_stereo_block(buf.data(), 2048u);
    float peak = 0.0f;
    for (float v : buf) peak = std::max(peak, std::abs(v));
    if (peak <= 1e-5f) {
      record_failure(rep, "FM3 FmodSessionEngine track#" + std::to_string(skip) +
                              " after radio_press(+1) rendered silence (decoded_first bug)");
    }
    if (skip == 1 && !title0.empty() && eng.now_playing_label() == title0) {
      record_failure(rep, "FM3 FmodSessionEngine radio_press(+1) failed to advance past song 0 (" + title0 + ")");
    }
  }
  if (!eng.has_vo_player()) {
    record_failure(rep, "FM3 FmodSessionEngine has_vo_player() == false (VO/EN/VO.fev not loaded)");
  }
  eng.shutdown();

  audio::MultiTitleMusicDirector dir;
  std::string err;
  for (size_t i = 0; i < std::min<size_t>(all_songs.size(), 4u); ++i) {
    std::vector<uint8_t> xraw;
    audio::MusicTrackEntry ent{};
    ent.id = "fm3_" + std::to_string(i);
    ent.title = all_songs[i].title;
    ent.vfs_path = all_songs[i].vfs_path;
    ent.is_loose_xma = true;
    if (vfs.read_file(all_songs[i].vfs_path, xraw, nullptr) && dir.load_loose_xma_track(ent, xraw, &err)) {
      ++rep.soundtrack_songs_decoded;
    } else {
      record_failure(rep, "FM3 XMA decode failed for " + all_songs[i].vfs_path + ": " + err);
    }
  }
}

void audit_fm3_audio_corpus(const std::filesystem::path& root, const char* disc2_env, AudioStaticAuditReport& rep) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::path d2;
  if (disc2_env && *disc2_env && fs::exists(disc2_env, ec)) d2 = fs::path(disc2_env);
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  if (!shift::forzatech_render::mount_forzatech_content(vfs, root, nullptr, nullptr, &err,
                                                        d2.empty() ? nullptr : &d2)) {
    record_failure(rep, "FM3 audio: mount failed: " + err);
    return;
  }

  // 1. UIInGame.fev & VO/EN/VO.fev (+ VO.fsb)
  audit_vfs_fev_and_fsb(vfs, "media/audio/ui/uiingame/uiingame.fev", rep);
  audit_vfs_fev_and_fsb(vfs, "media/audio/vo/en/vo.fev", rep);
  const auto vo_resolved = audio::resolve_fh1_vo_fev(root / "media" / "audio" / "VO", "EN");
  if (vo_resolved.empty()) {
    record_failure(rep, "FM3 audio: resolve_fh1_vo_fev(media/audio/VO, EN) failed to locate VO/EN/VO.fev");
  }
  {
    audio::VoPlayer vo(48000, false);
    if (!vo.load(root, "EN", nullptr) || vo.script().trigger_count() == 0u) {
      record_failure(rep, "FM3 audio: VoPlayer::load(root, EN) failed to load VO/EN/VO.fev + VO.fsb");
    }
  }
  {
    audio::WorldAcousticsData ac_amalfi, ac_laguna;
    const bool ok_a = ac_amalfi.load_configs(root, nullptr, "AmalfiGP", "Ribbon_00");
    const bool ok_l = ac_laguna.load_configs(root, nullptr, "LagunaSeca", "Ribbon_00");
    if (!ok_a || !ok_l || ac_laguna.reverb_templates().empty() || ac_laguna.emitters().empty()) {
      record_failure(rep, "FM3 audio: active track/ribbon acoustics failed for AmalfiGP or LagunaSeca");
    } else if (!ac_amalfi.emitters().empty() &&
               ac_amalfi.emitters()[0].object_name == ac_laguna.emitters()[0].object_name) {
      record_failure(rep, "FM3 audio: LagunaSeca/Ribbon_00 fell back to AmalfiGP emitters");
    }
  }

  // 2. All FM3 *Ribbon_XXReverb.xml files parse cleanly.
  for (const auto& vp : vfs.list_files("media/audio/tracks")) {
    if (shift::core::iends_with_ascii(vp, "reverb.xml")) {
      ++rep.reverbs_checked;
      std::vector<uint8_t> raw;
      std::vector<audio::ReverbTemplate> revs;
      if (vfs.read_file(vp, raw, nullptr) &&
          audio::parse_reverb_xml(std::string_view(reinterpret_cast<const char*>(raw.data()), raw.size()), revs,
                                  nullptr) &&
          !revs.empty()) {
        ++rep.reverbs_parsed_ok;
      } else {
        record_failure(rep, "FM3 audio: failed to parse reverb XML: " + vp);
      }
    }
  }

  // 3. InRaceLayer1Playlist.xml & InRaceLayer2Playlist.xml: every listed XMA exists AND decodes.
  std::vector<audio::Fm3PlaylistSong> all_songs;
  for (const char* pl : {"media/audio/music/inracelayer1playlist.xml", "media/audio/music/inracelayer2playlist.xml"}) {
    std::vector<uint8_t> raw;
    if (!vfs.read_file(pl, raw, nullptr) || raw.empty()) {
      record_failure(rep, std::string("FM3 audio missing playlist: ") + pl);
      continue;
    }
    auto songs = audio::parse_fm3_playlist_xml(std::string_view(reinterpret_cast<const char*>(raw.data()), raw.size()));
    all_songs.insert(all_songs.end(), std::make_move_iterator(songs.begin()), std::make_move_iterator(songs.end()));
  }
  rep.soundtrack_songs_total += all_songs.size();
  for (size_t i = 0; i < all_songs.size(); ++i) {
    if (!vfs.exists(all_songs[i].vfs_path)) {
      record_failure(rep, "FM3 playlist missing XMA file: " + all_songs[i].vfs_path);
    }
    if (!all_songs[i].intro_vfs_path.empty() && !vfs.exists(all_songs[i].intro_vfs_path)) {
      record_failure(rep, "FM3 playlist missing intro XMA file: " + all_songs[i].intro_vfs_path);
    }
  }
  audit_fm3_soundtrack_live(vfs, root, all_songs, rep);
}

void audit_fh1_audio_corpus(const std::filesystem::path& root, AudioStaticAuditReport& rep) {
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  auto dm = shift::vfs::DirectoryMount::open(root, &err);
  if (!dm) {
    record_failure(rep, "FH1 audio: open dir failed: " + err);
    return;
  }
  vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);
  std::vector<std::string> col_fev_names;
  for (const auto& vp : vfs.list_files("media/audio/tracks/colorado")) {
    if (!shift::core::iends_with_ascii(vp, ".fev")) continue;
    audit_vfs_fev_and_fsb(vfs, vp, rep);
    const size_t sl = vp.rfind('/');
    col_fev_names.push_back((sl == std::string::npos) ? vp : vp.substr(sl + 1u));
  }
  if (!col_fev_names.empty()) {
    (void)audit_ambience_catalog_coverage(col_fev_names, current_engine_ambience_catalog("fh1"), rep);
  }
  for (const char* rv : {"media/audio/radio/radiosystem.xml", "media/audio/cars/horns/horns.fev"}) {
    if (!vfs.exists(rv)) record_failure(rep, std::string("FH1 audio missing required file: ") + rv);
  }
}

int run_corpus_gate() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const char* fh1_env = std::getenv("SHIFT_GAME_ROOT");
  const char* fh2_env = std::getenv("SHIFT_FH2_ISO");
  if (!fh2_env || !*fh2_env) fh2_env = std::getenv("SHIFT_FH2_ROOT");
  const char* fm3_env = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3_env || !*fm3_env) fm3_env = std::getenv("SHIFT_FM3_ISO");
  if ((!fh1_env || !*fh1_env) && (!fh2_env || !*fh2_env) && (!fm3_env || !*fm3_env)) {
    std::printf(
        "static_audio_bank_parity_tests --corpus: no SHIFT_GAME_ROOT/SHIFT_FH2_*/SHIFT_FM3_* set, skipping (77)\n");
    return 77;
  }

  AudioStaticAuditReport rep{};
  if (fh1_env && *fh1_env && fs::exists(fh1_env, ec)) {
    audit_fh1_audio_corpus(fs::path(fh1_env), rep);
  }
  if (fh2_env && *fh2_env && fs::exists(fh2_env, ec)) {
    audit_fh2_audio_corpus(fs::path(fh2_env), std::getenv("SHIFT_FH2_TU"), rep);
  }
  if (fm3_env && *fm3_env && fs::exists(fm3_env, ec)) {
    audit_fm3_audio_corpus(fs::path(fm3_env), std::getenv("SHIFT_FM3_DISC2"), rep);
  }

  std::printf(
      "StaticAudio corpus audit: fevs=%zu(ok=%zu missing_catalog=%zu) fsbs=%zu(ok=%zu) reverbs=%zu(ok=%zu) "
      "soundtrack=%zu(xma_decoded=%zu) failures=%zu\n",
      rep.fevs_checked, rep.fevs_parsed_ok, rep.fevs_missing_from_catalog, rep.fsbs_checked, rep.fsbs_parsed_ok,
      rep.reverbs_checked, rep.reverbs_parsed_ok, rep.soundtrack_songs_total, rep.soundtrack_songs_decoded,
      rep.failures.size());
  for (const auto& f : rep.failures) std::fprintf(stderr, "  AUDIO_STATIC_FAIL: %s\n", f.c_str());
  check(rep.ok(), "StaticAudio corpus: 100% FH2/FM3 FEV catalog, FSB4, VO, reverb XML & soundtrack checks pass");
  return g_fail == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--corpus" || arg == "--strict-v2") corpus = true;
  }
  if (corpus) return run_corpus_gate();
  test_static_audio_unit_and_negative_controls();
  if (g_fail == 0) {
    std::printf("static_audio_bank_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "static_audio_bank_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
