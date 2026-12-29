// Multi-title Native ForzaTech audio foundation tests (ABI v7 constants & overread
// safety, shift_audio_set_world, AUTH_MIX >22 categories, removal of hardcoded FH1
// Group-4 SpeedZone trigger, FM3 EnvironmentLayerMapping + InRaceLayer1/2Playlist +
// *_Intro.xma parsing, FH2 .lst radio 3 player stations + Radio4_Silent + 5 3d PA
// feeds, Disc 2 loose EngineTuning/HarmonicTuning VFS resolution, and negative controls).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "audio/audio_engine.h"
#include "audio/audio_title_descriptor.h"
#include "audio/engine_player.h"
#include "audio/fh1_bank_catalog.h"
#include "audio/fm3_music_playlist.h"
#include "audio/fmod_session_engine.h"
#include "audio/fsb4.h"
#include "audio/multi_title_audio.h"
#include "audio/radio.h"
#include "audio/sfx_engine.h"
#include "audio/snapshot_routing.h"
#include "audio/snapshots.h"
#include "audio/sources.h"
#include "audio/world_acoustics.h"
#include "forzatech_audio_mount.h"
#include "forzatech_audio_v9_checks.h"
#include "pass_g_fm3_stereo_checks.h"
#include "shift/core/io_utils.h"
#include "shift/forzatech_audio_api.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void test_audio_abi_v7_and_auth_mix_safety() {
  static_assert(SHIFT_FORZATECH_AUDIO_ABI_VERSION == 10u, "Audio ABI must be v10");
  static_assert(SHIFT_AUDIO_CATEGORY_COUNT == 22u, "FH1 SHIFT_AUDIO_CATEGORY_COUNT must remain 22u");
  static_assert(SHIFT_AUDIO_GROUP_COUNT == 10u, "FH1 SHIFT_AUDIO_GROUP_COUNT must remain 10u");
  static_assert(SHIFT_AUDIO_MAX_CATEGORIES == 32u, "SHIFT_AUDIO_MAX_CATEGORIES must be 32u");
  static_assert(SHIFT_AUDIO_MAX_GROUPS == 16u, "SHIFT_AUDIO_MAX_GROUPS must be 16u");

  // Negative control: wrong ABI version (stale v8) must fail loudly.
  ShiftAudioContext* bad_ctx = nullptr;
  char err[128] = {};
  check(shift_audio_create(8u, &bad_ctx, err, sizeof(err)) != 0 && bad_ctx == nullptr,
        "neg_ctrl: shift_audio_create rejects stale ABI v8");

  // Valid ABI v9 create/destroy + null-guard checks on shift_audio_set_world and shift_audio_set_pa_emitter.
  ShiftAudioContext* ctx = nullptr;
  check(shift_audio_create(SHIFT_FORZATECH_AUDIO_ABI_VERSION, &ctx, err, sizeof(err)) == 0 && ctx != nullptr,
        "shift_audio_create succeeds for ABI v9");
  const float spawn[3] = {10.0f, 1.0f, 20.0f};
  check(shift_audio_set_world(ctx, "LagunaSeca", "Ribbon_00", spawn) == -2,
        "neg_ctrl: shift_audio_set_world returns -2 before mount");
  check(shift_audio_set_world(ctx, nullptr, "Ribbon_00", spawn) == -1,
        "neg_ctrl: shift_audio_set_world rejects null world_name");
  shift_audio_set_pa_emitter(nullptr, 1u, spawn, 10.0f, 180.0f);
  shift_audio_set_pa_emitter(ctx, 1u, spawn, 10.0f, 180.0f);
  shift_audio_destroy(ctx);

  // SnapshotMatrix supports both FH1 (22 categories) and extended titles (up to 32 categories).
  audio::SnapshotMatrix m;
  float gains22[SHIFT_AUDIO_CATEGORY_COUNT];
  for (size_t i = 0; i < SHIFT_AUDIO_CATEGORY_COUNT; ++i) gains22[i] = 0.5f;
  m.set_auth_category_gains(gains22, SHIFT_AUDIO_CATEGORY_COUNT);
  check(m.auth_mix_active() && m.auth_category_count() == 22u && std::fabs(m.auth_category_gain(0) - 0.5f) < 1e-5f &&
            std::fabs(m.auth_category_gain(25) - 1.0f) < 1e-5f,
        "SnapshotMatrix 22-category FH1 auth mix pads trailing slots to 1.0");

  float gains28[28];
  for (size_t i = 0; i < 28; ++i) gains28[i] = 0.25f;
  m.set_auth_category_gains(gains28, 28u);
  check(m.auth_category_count() == 28u && std::fabs(m.auth_category_gain(27) - 0.25f) < 1e-5f,
        "SnapshotMatrix supports extended 28-category multi-title auth mix");
}

void test_no_hardcoded_fh1_speedzone_trigger_in_audio_context() {
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string ctx_src;
  check(shift::core::read_text_file(root / "libs/forzatech_audio/src/forzatech_audio_context.cpp", ctx_src),
        "read forzatech_audio_context.cpp");
  check(ctx_src.find("AverageStart") == std::string::npos && ctx_src.find("AverageEnd") == std::string::npos,
        "hardcoded FH1 Group-4 sid==23/24 SpeedZone trigger removed from forzatech_audio_context.cpp");
}

void test_fm3_environment_layer_and_playlist_parsing() {
  const char* mapping_xml =
      "<Mapping>"
      "  <Environment mediaName=\"Amalfi\" layer=\"1\" />"
      "  <Environment mediaName=\"LagunaSeca\" layer=\"2\" />"
      "  <Environment mediaName=\"FujimiKaido\" layer=\"3\" />"
      "</Mapping>";
  check(audio::parse_fm3_environment_layer(mapping_xml, "Amalfi") == 1, "FM3 Amalfi -> layer 1");
  check(audio::parse_fm3_environment_layer(mapping_xml, "lagunaseca") == 2, "FM3 LagunaSeca -> layer 2");
  check(audio::parse_fm3_environment_layer(mapping_xml, "FujimiKaido") == 3, "FM3 FujimiKaido -> layer 3");
  check(audio::parse_fm3_environment_layer(mapping_xml, "UnknownTrack") == 0,
        "neg_ctrl: unknown FM3 environment returns 0");

  const char* playlist_xml =
      "<Playlist>"
      "  <Song filename=\"Game:\\Media\\Audio\\Music\\Pendulum_Showdown.xma\" title=\"Showdown\" "
      "        artist=\"Pendulum\" intro=\"Pendulum_Showdown_INTRO.xma\" introoffset=\"6446\" "
      "        initialExperience=\"true\"/>"
      "</Playlist>";
  const auto songs = audio::parse_fm3_playlist_xml(playlist_xml);
  check(songs.size() == 1u, "FM3 playlist parses song");
  check(songs[0].vfs_path == "media/audio/music/pendulum_showdown.xma", "FM3 song vfs_path normalized");
  check(songs[0].intro_vfs_path == "media/audio/music/pendulum_showdown_intro.xma", "FM3 intro vfs_path normalized");
  check(songs[0].intro_offset_ms == 6446u && songs[0].initial_experience, "FM3 introoffset & initialExperience");
}

void test_fh2_lst_radio_3_stations_silent_and_5_pa_feeds() {
  const char* music_lst =
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\music\\R4_Blank_01.wav, quality=0, fsound_loop_off\n"
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\music\\r1\\HZ2_R1_Panama_Always.wav, quality=0, "
      "fsound_loop_off\n"
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\music\\r2\\HZ2_R2_EricPrydz_Liberate.wav, quality=0, "
      "fsound_loop_off\n"
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\music\\r3\\HZ2_R3_Pixies_Debaser.wav, quality=0, "
      "fsound_loop_off\n"
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\music\\prerace\\HZ2_PreRace_Chromeo_Jealous.wav, quality=0, "
      "fsound_loop_off\n";
  const char* vo_lst =
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\stingers\\Ident_Blank.wav, quality=0, fsound_loop_off\n"
      "Z:\\Anthem\\Forza2\\Main\\Media\\Src\\Audio\\Radio\\vo\\DJ_Blank.wav, quality=0, fsound_loop_off\n";

  std::vector<std::pair<std::string, uint32_t>> entries;
  check(audio::parse_radio_lst_entries(music_lst, entries) && entries.size() == 5u &&
            entries[1].first == "hz2_r1_panama_always" && entries[1].second == 1u,
        "FH2 Radio_Music.lst maps stem to 0-based subsound index");

  const std::string music_xml = audio::synthesize_soundbank_info_xml_from_lst(music_lst);
  const std::string vo_xml = audio::synthesize_soundbank_info_xml_from_lst(vo_lst);
  const char* sys_xml =
      "<RadioSystem>"
      "  <System masterLevel=\"1.0\" musicLevel=\"0.85\" dialogueLevel=\"1.0\" duckValue=\"0.3\"/>"
      "  <RadioStation name=\"Radio1\"><Playlist><MusicTrack name=\"Always\" artist=\"Panama\" "
      "fmodname=\"HZ2_R1_Panama_Always\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio2\"><Playlist><MusicTrack name=\"Liberate\" artist=\"Eric Prydz\" "
      "fmodname=\"HZ2_R2_EricPrydz_Liberate\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio3\"><Playlist><MusicTrack name=\"Debaser\" artist=\"Pixies\" "
      "fmodname=\"HZ2_R3_Pixies_Debaser\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio4_Silent\" isOffStation=\"true\"><Playlist><MusicTrack name=\"Blank\" "
      "artist=\"None\" fmodname=\"R4_Blank_01\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio5_3d_PreRace\"><Playlist><MusicTrack name=\"PA1\" artist=\"None\" "
      "fmodname=\"HZ2_PreRace_Chromeo_Jealous\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio6_3d_Autoshow\"><Playlist><MusicTrack name=\"PA2\" artist=\"None\" "
      "fmodname=\"HZ2_PreRace_Chromeo_Jealous\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio7_3d_Workshop\"><Playlist><MusicTrack name=\"PA3\" artist=\"None\" "
      "fmodname=\"HZ2_PreRace_Chromeo_Jealous\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio8_3d_Paintshop\"><Playlist><MusicTrack name=\"PA4\" artist=\"None\" "
      "fmodname=\"HZ2_PreRace_Chromeo_Jealous\"/></Playlist></RadioStation>"
      "  <RadioStation name=\"Radio9_3d_Streetrace\"><Playlist><MusicTrack name=\"PA5\" artist=\"None\" "
      "fmodname=\"HZ2_PreRace_Chromeo_Jealous\"/></Playlist></RadioStation>"
      "</RadioSystem>";

  audio::RadioData rd{};
  std::string err;
  check(audio::parse_radio(sys_xml, music_xml, vo_xml, rd, &err), "FH2 .lst-backed parse_radio succeeds");
  check(rd.cycle.size() == 4u, "FH2 cycle has 3 player stations + Radio4_Silent");
  check(rd.location_stations.size() == 5u, "FH2 has 5 3d_* PA feed stations");
  check(rd.stations[3].off && rd.stations[3].name == "Radio4_Silent", "FH2 Radio4_Silent at index 3");
}

void test_disc2_loose_engine_and_harmonic_tuning_vfs() {
  shift::vfs::VirtualFileSystem vfs;
  auto mem = std::make_shared<shift::vfs::MemoryMount>("fm3_disc2_audio");
  mem->add_text("media/audio/cars/engines/enginetuning/fer_f430_04_et.xml", "<EngineTuning id=\"disc2\"/>");
  mem->add_text("media/audio/cars/engines/harmonictuning/fer_f430_04_ht.xml", "<HarmonicTuning id=\"disc2\"/>");
  vfs.mount(mem, shift::vfs::MountLayer::kInstallDisc2, 173);

  audio::SoundFiles sf;
  std::string err, text;
  check(sf.open_from_vfs(vfs, std::filesystem::path("vfs://m1"), &err), "SoundFiles::open_from_vfs finds Disc 2 XMLs");
  check(sf.read_tuning(audio::TuningKind::kEngine, "FER_F430_04_ET.xml", text, &err) &&
            text.find("disc2") != std::string::npos,
        "SoundFiles reads Disc 2 EngineTuning XML via VFS");
  check(sf.read_tuning(audio::TuningKind::kHarmonic, "FER_F430_04_HT.xml", text, &err) &&
            text.find("disc2") != std::string::npos,
        "SoundFiles reads Disc 2 HarmonicTuning XML via VFS");
  check(!sf.read_tuning(audio::TuningKind::kEngine, "NONEXISTENT_CAR_ET.xml", text, &err),
        "neg_ctrl: missing tuning fails cleanly");
}

void write_u16_le(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
}

void write_u32_le(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
  out.push_back(uint8_t((v >> 16) & 0xFFu));
  out.push_back(uint8_t((v >> 24) & 0xFFu));
}

uint32_t ieee_crc32(const std::string& data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (unsigned char b : data) {
    crc ^= uint32_t(b);
    for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

std::vector<uint8_t> make_store_zip_bytes(const std::string& name, const std::string& payload) {
  std::vector<uint8_t> buf;
  const uint32_t crc = ieee_crc32(payload);
  write_u32_le(buf, 0x04034B50u);
  write_u16_le(buf, 20u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u32_le(buf, crc);
  write_u32_le(buf, uint32_t(payload.size()));
  write_u32_le(buf, uint32_t(payload.size()));
  write_u16_le(buf, uint16_t(name.size()));
  write_u16_le(buf, 0u);
  buf.insert(buf.end(), name.begin(), name.end());
  buf.insert(buf.end(), payload.begin(), payload.end());
  const uint32_t cd_off = uint32_t(buf.size());
  write_u32_le(buf, 0x02014B50u);
  write_u16_le(buf, 20u);
  write_u16_le(buf, 20u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u32_le(buf, crc);
  write_u32_le(buf, uint32_t(payload.size()));
  write_u32_le(buf, uint32_t(payload.size()));
  write_u16_le(buf, uint16_t(name.size()));
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u32_le(buf, 0u);
  write_u32_le(buf, 0u);
  buf.insert(buf.end(), name.begin(), name.end());
  const uint32_t cd_sz = uint32_t(buf.size()) - cd_off;
  write_u32_le(buf, 0x06054B50u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 1u);
  write_u16_le(buf, 1u);
  write_u32_le(buf, cd_sz);
  write_u32_le(buf, cd_off);
  write_u16_le(buf, 0u);
  return buf;
}

void test_fm4_audio_descriptor_profile_autodetect_and_vfs_zip() {
  // 1. FM4 auto-detect beats LagunaSeca; FM3-only LagunaSeca still resolves fm3.
  {
    shift::vfs::VirtualFileSystem vfs;
    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm4_audio_detect");
    mem->add_text("media/tracks/lagunaseca/bin.zip", "LS");
    mem->add_text("media/tracks/alps/bin.zip", "ALPS");
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc, 0);
    ShiftAudioMountDesc desc{};
    check(shift::forzatech_audio::resolve_audio_game_id(vfs, desc) == "fm4",
          "FM4 resolve_audio_game_id detects fm4 before lagunaseca");
  }
  {
    shift::vfs::VirtualFileSystem vfs;
    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm3_audio_detect");
    mem->add_text("media/tracks/lagunaseca/bin.zip", "LS");
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc, 0);
    ShiftAudioMountDesc desc{};
    check(shift::forzatech_audio::resolve_audio_game_id(vfs, desc) == "fm3",
          "NC: FM3-only LagunaSeca audio VFS still resolves fm3");
  }

  // 2. FM4 AudioTitleDescriptor & retail AudioEngineConfig.xml gains.
  const auto desc = audio::default_audio_title_descriptor("fm4");
  check(desc.world_key == "BerneseAlps" && !desc.ambience_fev_names.empty(),
        "FM4 AudioTitleDescriptor uses BerneseAlps");
  bool has_vo_dlc = false;
  for (const auto& f : desc.ambience_fev_names) {
    if (f == "VO_DLC.fev") has_vo_dlc = true;
  }
  check(has_vo_dlc, "FM4 AudioTitleDescriptor includes VO_DLC.fev");
  const auto prof = audio::audio_profile_for_game("fm4");
  check(std::fabs(prof.engine_intake_gain - 0.60f) < 1e-4f && std::fabs(prof.gearbox_whine_gain - 0.60f) < 1e-4f &&
            std::fabs(prof.tyre_screech_gain - 0.50f) < 1e-4f && std::fabs(prof.music_default_gain - 0.70f) < 1e-4f,
        "FM4 audio_profile_for_game matches retail AudioEngineConfig.xml gains");

  // 3. VFS-native mount_track_audio_zip works on in-memory VFS ZIP without resolve_host_path.
  {
    shift::vfs::VirtualFileSystem vfs;
    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm4_mem_zip");
    mem->add_file("media/tracks/alps/bin.zip", make_store_zip_bytes("alps.fev", "FEV1_ALPS"));
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc, 0);
    check(shift::forzatech_audio::mount_track_audio_zip(vfs, "Alps", 10),
          "VFS-native mount_track_audio_zip opens in-memory VFS bin.zip without host path");
    std::vector<uint8_t> fev_bytes;
    check(vfs.read_file("media/audio/tracks/alps/alps.fev", fev_bytes, nullptr) &&
              std::string(fev_bytes.begin(), fev_bytes.end()) == "FEV1_ALPS",
          "VFS-native mount_track_audio_zip exposes alps.fev under media/audio/tracks/alps");
  }
}

void test_aud123_catalog_lazy_soundtrack_vo_and_active_reverb() {
  // AUD-1: All 13 newly bound FH2 Anthem + FH1 Triggerable_Events FEVs present in catalog.
  const auto cat = audio::multititle_ambience_fev_names();
  auto has_fev = [&](std::string_view name) {
    for (const char* f : cat) {
      if (name == f) return true;
    }
    return false;
  };
  for (const char* req :
       {"AMB_Airfield.fev", "AMB_Amalfi.fev", "AMB_Amalifi_Coast.fev", "AMB_Castiglione.fev", "AMB_Docks.fev",
        "AMB_Golf_Course.fev", "AMB_Manarola.fev", "AMB_Nice.fev", "AMB_Park.fev", "AMB_Ruined_Abbey.fev",
        "AMB_SanGimino.fev", "AMB_Warehouses.fev", "Triggerable_Events.fev"}) {
    check(has_fev(req), "AUD-1 catalog contains FH2 Anthem / Triggerable_Events FEV");
  }

  // AUD-2: MultiTitleMusicDirector lazy decoder decodes song 1 & 2 on demand + intro auto-advance.
  {
    audio::MultiTitleMusicDirector dir;
    int decode_calls = 0;
    dir.set_lazy_decoder([&](const audio::MusicTrackEntry& m, std::vector<float>& pcm, int& ch, int& rate) {
      ++decode_calls;
      ch = 2;
      rate = 48000;
      const float amp = (m.id == "s0_intro") ? 0.25f : (m.id == "s0_main" ? 0.50f : 0.75f);
      pcm.assign(64u * 2u, amp);
      return true;
    });
    audio::MusicTrackEntry e0i{"s0_intro", "Song0", "A", "FM3", "s0i.xma", true, true};
    audio::MusicTrackEntry e0m{"s0_main", "Song0", "A", "FM3", "s0m.xma", true, false};
    audio::MusicTrackEntry e1m{"s1_main", "Song1", "B", "FM3", "s1m.xma", true, false};
    dir.add_track(e0i);
    dir.add_track(e0m);
    dir.add_track(e1m);
    dir.set_volume(1.0f);
    // Natural playback across intro length transitions from s0_intro -> s0_main seamlessly.
    std::vector<float> buf(96u * 2u, 0.0f);
    dir.mix_into(buf.data(), 96u, 48000);
    check(dir.current_track_index() == 1 && buf[150] > 0.35f,
          "AUD-2 intro cue seamlessly auto-advances into paired main track");
    // Reset to intro and press next_track(): skips paired main track to land directly on Song1!
    dir.select_track(0);
    check(dir.next_track() && dir.current_track_index() == 2 && dir.current_track_title() == "Song1" &&
              dir.decoded_track_frames(2) == 64u,
          "AUD-2 next_track from intro skips to Song1 and lazily decodes PCM");
    check(decode_calls == 3, "AUD-2 lazy decoder decoded all 3 entries on demand without redundant decodes");
  }

  // AUD-3: FM3 VO/EN/VO.fev resolution + active track/ribbon reverb avoids alphabetical AmalfiGP lock.
  namespace fs = std::filesystem;
  const fs::path tmp = fs::temp_directory_path() / "shift_aud3_unit_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp / "media/audio/VO/EN", ec);
  fs::create_directories(tmp / "media/audio/tracks/AmalfiGP/Ribbon_00", ec);
  fs::create_directories(tmp / "media/audio/tracks/FujimiKaido/Ribbon_00", ec);
  {
    std::ofstream(tmp / "media/audio/VO/EN/VO.fev", std::ios::binary) << "FEV1";
    std::ofstream(tmp / "media/audio/tracks/AmalfiGP/Ribbon_00/AmalfiGPRibbon_00Reverb.xml")
        << "<ReverbData><ReverbTemplates><Template Name=\"AmalfiOpen\" "
           "DecayTimeSec=\"1.1\"/></ReverbTemplates></ReverbData>";
    std::ofstream(tmp / "media/audio/tracks/FujimiKaido/Ribbon_00/FujimiKaidoRibbon_00Reverb.xml")
        << "<ReverbData><ReverbTemplates><Template Name=\"FujimiMountain\" "
           "DecayTimeSec=\"2.4\"/></ReverbTemplates></ReverbData>";
  }
  const auto fm3_vo = audio::resolve_fh1_vo_fev(tmp / "media/audio/VO", "EN");
  check(!fm3_vo.empty() && fm3_vo.filename() == "VO.fev", "AUD-3 resolve_fh1_vo_fev locates FM3 VO/EN/VO.fev");
  check(audio::resolve_fh1_vo_fev(tmp / "media/audio/missing_vo", "EN").empty(),
        "AUD-3 neg_ctrl: missing VO dir returns empty path");

  audio::WorldAcousticsData ac;
  check(ac.load_configs(tmp, nullptr, "FujimiKaido", "Ribbon_00") && ac.reverb_templates().size() == 1u &&
            ac.reverb_templates()[0].name == "FujimiMountain",
        "AUD-3 active track/ribbon loads FujimiKaido reverb instead of alphabetical AmalfiGP");
  check(ac.load_configs(tmp, nullptr, "AmalfiGP", "Ribbon_00") && ac.reverb_templates().size() == 1u &&
            ac.reverb_templates()[0].name == "AmalfiOpen",
        "AUD-3 switching active track replaces reverb templates cleanly");
  fs::remove_all(tmp, ec);
}

void test_aud4_abi_v8_torque_pa_and_fh2_fm3_mix_parity() {
  // 1. ABI v8 ShiftAudioVehicleFrame exposes engine_torque + has_engine_torque.
  ShiftAudioVehicleFrame vf{};
  vf.engine_torque = -0.65f;
  vf.has_engine_torque = 1u;
  check(vf.has_engine_torque == 1u && std::fabs(vf.engine_torque + 0.65f) < 1e-5f,
        "AUD-4 ABI v8: ShiftAudioVehicleFrame exposes engine_torque and has_engine_torque");

  // 2. FH2 RetailMixLevels unifies with FH1 snapshot-driven mix (retires ad-hoc driving_bed_gain=1.4)
  //    and engine_base_master() gives kFh1EngineMaster (1.20) to both FH1 and FH2.
  namespace fs = std::filesystem;
  const fs::path tmp = fs::temp_directory_path() / "shift_aud4_mix_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp / "media/audio", ec);
  {
    std::ofstream(tmp / "media/audio/AudioEngineConfig.xml")
        << "<AudioEngineConfig gamePlayerEngine=\"1.0\" gameOpponentEngine=\"1.0\" gameTire=\"1.0\" "
           "gameCollision=\"1.0\" gameCarWind=\"1.0\" gameAmbient=\"1.0\" gameMusic=\"0.4\"/>";
  }
  audio::RetailMixLevels fh2_mix;
  fh2_mix.load_for_title(tmp, "fh2");
  check(std::fabs(fh2_mix.driving_bed_gain - 1.0f) < 1e-5f && std::fabs(fh2_mix.tyre - 1.0f) < 1e-5f &&
            std::fabs(fh2_mix.collision - 1.0f) < 1e-5f,
        "AUD-4 FH2: RetailMixLevels::load_for_title unifies FH2 with FH1 snapshot-driven gains");

  // 3. FM3 non-matrix bus scaling reads retail gameTire=1.0 & gameCollision=1.0 -> +5.1 dB tyre & +5.6 dB collision.
  audio::RetailMixLevels fm3_mix;
  fm3_mix.load_for_title(tmp, "fm3");
  check(std::fabs(fm3_mix.tyre - 1.0f) < 1e-5f && std::fabs(fm3_mix.collision - 1.0f) < 1e-5f &&
            std::fabs(fm3_mix.scale(audio::Bus::kCollision) - 1.0f) < 1e-5f,
        "AUD-4 FM3: RetailMixLevels parses gameCollision and gameTire from AudioEngineConfig.xml");
  const auto [fm3_tyre_g, fm3_coll_g] = audio::FmodSessionEngine::compute_non_matrix_tyre_collision_gains(fm3_mix);
  check(std::fabs(fm3_tyre_g - 1.80f) < 1e-3f && std::fabs(fm3_coll_g - 1.90476f) < 1e-2f,
        "AUD-4 FM3: non-matrix tyre (1.80x) and collision (1.90x) gains match retail AudioEngineConfig ratios");

  // Negative control: FH1 reference config (0.45 / 0.25 / 0.75) yields 1.0x tyre gain (no inflation).
  audio::RetailMixLevels ref_mix;
  const auto [ref_tyre_g, ref_coll_g] = audio::FmodSessionEngine::compute_non_matrix_tyre_collision_gains(ref_mix);
  check(std::fabs(ref_tyre_g - 1.0f) < 1e-3f && ref_coll_g < fm3_coll_g,
        "AUD-4 NC: reference 0.45/0.25/0.75 config produces 1.0x tyre gain and lower collision scale than FM3");

  // 4. Live source-of-truth checks: FH2 uses kFh1EngineMaster, torque pass-through & live PA override wired.
  const fs::path root(SHIFT_SOURCE_DIR);
  std::string fse_h, ctx_cpp;
  check(shift::core::read_text_file(root / "libs/audio/include/audio/fmod_session_engine.h", fse_h) &&
            shift::core::read_text_file(root / "libs/forzatech_audio/src/forzatech_audio_context.cpp", ctx_cpp),
        "read fmod_session_engine.h and forzatech_audio_context.cpp");
  check(fse_h.find("desc_.game_id == \"fh1\" || desc_.game_id == \"fh2\") ? kFh1EngineMaster") != std::string::npos,
        "AUD-4 FH2: engine_base_master() uses kFh1EngineMaster (1.20) for both FH1 and FH2");
  check(ctx_cpp.find("f->has_engine_torque != 0u") != std::string::npos &&
            ctx_cpp.find("shift_audio_set_pa_emitter") != std::string::npos,
        "AUD-4 ABI v8: forzatech_audio_context honors live guest engine_torque and shift_audio_set_pa_emitter");
  fs::remove_all(tmp, ec);
}

audio::PcmSample make_sine_pcm(double hz, int frames, int rate = 48000, float amp = 0.5f) {
  audio::PcmSample s;
  s.rate = rate;
  s.data.resize(size_t(frames));
  constexpr double kTwoPi = 6.283185307179586;
  for (int i = 0; i < frames; ++i) s.data[size_t(i)] = amp * float(std::sin(kTwoPi * hz * double(i) / double(rate)));
  return s;
}

double stereo_rms(const std::vector<float>& lr, double* out_l = nullptr, double* out_r = nullptr,
                  double* out_corr = nullptr) {
  const size_t n = lr.size() / 2u;
  if (n == 0u) return 0.0;
  double sl = 0.0, sr = 0.0, slr = 0.0;
  for (size_t i = 0; i < n; ++i) {
    const double l = double(lr[2u * i]);
    const double r = double(lr[2u * i + 1u]);
    sl += l * l;
    sr += r * r;
    slr += l * r;
  }
  const double rl = std::sqrt(sl / double(n));
  const double rr = std::sqrt(sr / double(n));
  if (out_l) *out_l = rl;
  if (out_r) *out_r = rr;
  if (out_corr) *out_corr = (sl > 1e-18 && sr > 1e-18) ? (slr / std::sqrt(sl * sr)) : 0.0;
  return std::sqrt(0.5 * (sl + sr) / double(n));
}

void test_fh2_fm3_master_dsp_and_auth_mix_without_matrix() {
  audio::MasterDspConfig fm3_cfg{};
  check(fm3_cfg.parse(R"(<AudioEngineConfig compressorBypass="true" compressorThreshold="-1.0" maxExhaustR="1"/>)"),
        "FM3 MasterDspConfig parses retail attributes");
  check(fm3_cfg.compressor_bypass && fm3_cfg.saturator_bypass && fm3_cfg.max_exhaust_r == 1,
        "FM3 MasterDspConfig: omitted saturator* defaults saturator_bypass=true with maxExhaustR=1");

  audio::MasterDspConfig fh2_cfg{};
  check(fh2_cfg.parse(R"(<AudioEngineConfig compressorBypass="false" saturatorBypass="false" maxExhaustR="0"/>)"),
        "FH2 MasterDspConfig parses retail attributes");
  check(!fh2_cfg.compressor_bypass && !fh2_cfg.saturator_bypass && fh2_cfg.max_exhaust_r == 0,
        "NC: FH1/FH2 explicit saturatorBypass=false keeps master saturator enabled");

  audio::EngineSound es{};
  es.audio_rpm_idle = 800.0;
  es.audio_rpm_redline = 7200.0;
  es.engine_volume = 0.8;
  es.global_volume.present = true;
  es.global_volume.y = {0.65, 0.65, 0.65};
  audio::Group g{};
  g.name = "ExhaustL";
  g.gain.present = true;
  g.gain.y = {1.0, 1.0, 1.0};
  g.has_pan_51.fill(true);
  g.pan_51.fill({0.7, 0.7, 0.6, 0.3, 0.3});
  g.pan_left.fill(1.34);
  g.pan_right.fill(1.34);
  g.loops.push_back(audio::Loop{0, 500, 3000, 9000, 1.0, 1.0, 1.0, 1.0, 0, 0});
  es.groups.push_back(g);

  auto pcm = make_sine_pcm(220.0, 4800, 48000, 0.5f);
  audio::AudioEngine ae(48000);
  check(!ae.has_snapshot_matrix(), "FM3 AudioEngine starts with use_matrix_=false");
  ae.set_master_dsp_config(fm3_cfg);
  auto ep = std::make_unique<audio::EnginePlayer>(es, std::vector<std::vector<const audio::PcmSample*>>{{&pcm}}, 48000,
                                                  800.0, 7200.0);
  ep->master = 0.60;
  ae.set_engine_player(std::move(ep));
  ae.set_engine_input({.rpm = 4500.0, .throttle = 1.0, .pos_torque = 1.0, .view = audio::View::kFollow});

  float gains[SHIFT_AUDIO_CATEGORY_COUNT]{};
  for (float& v : gains) v = 1.0f;
  gains[0] = 0.63f;
  ae.set_auth_category_gains(gains, SHIFT_AUDIO_CATEGORY_COUNT);
  std::vector<float> buf(9600 * 2u, 0.0f);
  ae.render_offline(buf.data(), 9600);
  ae.render_offline(buf.data(), 9600);
  const double rms_full = stereo_rms(buf);

  gains[0] = 0.63f * 0.25f;
  ae.set_auth_category_gains(gains, SHIFT_AUDIO_CATEGORY_COUNT);
  ae.render_offline(buf.data(), 9600);
  ae.render_offline(buf.data(), 9600);
  const double rms_ducked = stereo_rms(buf);
  check(rms_full > 0.05 && rms_ducked < rms_full * 0.40,
        "FM3 auth_mix_ without SnapshotMatrix scales FocusCar gain and honors live VO ducking");
}

audio::EngineSound make_test_trash_sound(int exhaust_r_channel, double band3_out_db) {
  audio::EngineSound es{};
  es.audio_rpm_idle = 900.0;
  es.audio_rpm_redline = 8950.0;
  es.engine_volume = 0.8;
  es.global_volume.present = true;
  es.global_volume.y = {0.77, 0.77, 0.77};
  es.trash_dsp.active = true;
  es.trash_dsp.volume_compensate = 0.25;
  es.trash_dsp.cutoff1_hz = 1581.0;
  es.trash_dsp.cutoff2_hz = 5510.0;
  for (int b = 0; b < 3; ++b) {
    auto& tb = es.trash_dsp.bands[size_t(b)];
    tb.effect_type = (b == 1) ? 2 : 1;
    tb.overdrive = 5.0;
    tb.mix = 0.8;
    tb.output_gain_db = (b == 0) ? 3.0 : ((b == 2) ? band3_out_db : 0.0);
    tb.output_gain = std::pow(10.0, tb.output_gain_db / 20.0);
  }
  audio::Group exl{};
  exl.name = "ExhaustL";
  exl.gain.present = true;
  exl.gain.y = {0.58, 0.58, 0.58};
  exl.view_level.fill(1.0);
  exl.has_pan_51.fill(true);
  exl.pan_51.fill({1.0, 0.0, 0.6, 0.5, 0.0});
  exl.pan_left.fill(1.778);
  exl.pan_right.fill(0.424);
  exl.loops.push_back(audio::Loop{0, 500, 4000, 12000, 0.8, 1.0, 1.0, 1.0, 0, 0});
  audio::Group exr = exl;
  exr.name = "ExhaustR";
  exr.view_level.fill(0.8);
  exr.pan_51.fill({0.0, 1.0, 0.6, 0.0, 0.5});
  exr.pan_left.fill(0.424);
  exr.pan_right.fill(1.778);
  exr.loops[0].channel = exhaust_r_channel;
  es.groups.push_back(exl);
  es.groups.push_back(exr);
  return es;
}

void test_fh2_stereo_exhaust_and_ambient_band3_parity() {
  auto pcm_l = make_sine_pcm(220.0, 4800, 48000, 0.5f);
  auto pcm_r = make_sine_pcm(330.0, 4800, 48000, 0.5f);
  auto run_ex = [&](int ch, double* rl, double* rr, double* corr) {
    const auto es = make_test_trash_sound(ch, -5.0);
    audio::EnginePlayer ep(es, {{&pcm_l}, {&pcm_r}}, 48000, 800.0, 9000.0);
    ep.master = 1.20;
    ep.skip_exhaust_r = true;
    ep.set({.rpm = 6620.0, .throttle = 1.0, .pos_torque = 1.0, .view = audio::View::kFollow});
    std::vector<float> buf(4800 * 2u, 0.0f);
    ep.render(buf.data(), 4800);
    ep.render(buf.data(), 4800);
    stereo_rms(buf, rl, rr, corr);
  };
  double rl = 0.0, rr = 0.0, corr = 1.0;
  run_ex(1, &rl, &rr, &corr);
  check(rl > 0.02 && rr > 0.02 && std::fabs(rl - rr) < 0.15 * std::max(rl, rr) && corr < 0.70,
        "FH2 stereo exhaust (ch1) stays balanced & decorrelated even when skip_exhaust_r=true");
  run_ex(0, &rl, &rr, &corr);
  check(rl > rr * 1.8 && corr > 0.95, "NC: mono duplicate ExhaustR (ch0) is still skipped when skip_exhaust_r=true");

  auto run_amb_band3 = [&](double band3_db) {
    auto es = make_test_trash_sound(1, band3_db);
    es.groups.clear();
    audio::Group amb{};
    amb.name = "EngineAmbient";
    amb.gain.present = true;
    amb.gain.y = {0.9, 0.9, 0.9};
    amb.view_level.fill(0.4);
    amb.has_pan_51.fill(true);
    amb.pan_51.fill({0.7, 0.7, 0.9, 0.2, 0.2});
    amb.pan_left.fill(1.48);
    amb.pan_right.fill(1.48);
    amb.loops.push_back(audio::Loop{0, 500, 4000, 12000, 0.8, 1.0, 1.0, 1.0, 0, 0});
    es.groups.push_back(amb);
    auto hi = make_sine_pcm(10000.0, 4800, 48000, 0.4f);
    audio::EnginePlayer ep(es, {{&hi}}, 48000, 800.0, 9000.0);
    ep.master = 1.20;
    ep.set({.rpm = 6620.0, .throttle = 1.0, .pos_torque = 1.0, .view = audio::View::kFollow});
    std::vector<float> buf(4800 * 2u, 0.0f);
    ep.render(buf.data(), 4800);
    ep.render(buf.data(), 4800);
    return stereo_rms(buf);
  };
  const double amb_0db = run_amb_band3(0.0);
  const double amb_m6db = run_amb_band3(-6.0);
  check(amb_0db > 0.02 && amb_m6db < amb_0db * 0.65,
        "FH2 EngineAmbient honors TrashDSP Band3 outputgain (-6 dB attenuates 10 kHz mechanical hiss)");
}

void test_fm3_linear_engine_and_single_slot_tires_fev() {
  auto es = make_test_trash_sound(0, 0.0);
  es.trash_dsp.active = false;
  es.groups.resize(1);
  es.groups[0].gain.y = {1.0, 1.0, 1.0};
  es.groups[0].pan_51.fill({0.7, 0.7, 0.6, 0.3, 0.3});
  es.groups[0].pan_left.fill(1.34);
  es.groups[0].pan_right.fill(1.34);
  auto pcm = make_sine_pcm(220.0, 4800, 48000, 0.5f);
  audio::EnginePlayer ep(es, {{&pcm}}, 48000, 800.0, 7200.0);
  ep.master = 0.60;
  ep.category_gain = 0.63;
  ep.set({.rpm = 4500.0, .throttle = 1.0, .pos_torque = 1.0, .view = audio::View::kFollow});
  std::vector<float> buf(4800 * 2u, 0.0f);
  ep.render(buf.data(), 4800);
  ep.render(buf.data(), 4800);
  const double rms_lin = stereo_rms(buf);
  check(rms_lin > 0.08, "FM3 linear non-TrashDSP focus engine avoids -20.7 dB TrashDSP pre/fold crush");
  ep.category_gain = 0.315;
  ep.render(buf.data(), 4800);
  ep.render(buf.data(), 4800);
  const double rms_half = stereo_rms(buf);
  check(std::fabs(rms_half - 0.5 * rms_lin) < 0.08 * rms_lin,
        "NC: linear non-TrashDSP focus engine scales strictly linearly with FocusCar category_gain");
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string fev_src;
  check(shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_load_fev.cpp", fev_src) &&
            fev_src.find("if (!ev && k == 0) ev = fm3_ev;") != std::string::npos &&
            fev_src.find("if (!l2ev && k == 0) l2ev = fm3_l2;") != std::string::npos,
        "FM3 Tires.fev combined LOD1/LOD2 fallback binds only k==0 slot (no +6 dB double-play)");
}

void test_pass2_fm3_fsb3_tyre_and_ambience() {
  auto put16 = [](std::vector<uint8_t>& b, size_t at, uint16_t v) {
    b[at] = uint8_t(v & 0xFFu);
    b[at + 1] = uint8_t((v >> 8) & 0xFFu);
  };
  auto put32 = [](std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (size_t i = 0; i < 4; ++i) b[at + i] = uint8_t((v >> (8 * i)) & 0xFFu);
  };
  auto fill_hdr = [&](std::vector<uint8_t>& b, uint32_t shdr, uint32_t dsz, uint32_t mode) {
    std::memcpy(b.data(), "FSB3", 4);
    put32(b, 4, 2u), put32(b, 8, shdr), put32(b, 12, dsz), put32(b, 16, 0x30001u), put32(b, 20, mode);
  };
  std::vector<uint8_t> fsb3(24 + 160 + 128, 0u);
  fill_hdr(fsb3, 160u, 128u, 0u);
  for (size_t i = 0; i < 2; ++i) {
    const size_t at = 24 + i * 80;
    put16(fsb3, at, 80u), put32(fsb3, at + 32, 1024u), put32(fsb3, at + 36, 64u);
    put32(fsb3, at + 48, 0x01000020u), put32(fsb3, at + 52, 48000u), put16(fsb3, at + 62, 1u);
  }
  std::vector<audio::FsbSample> fsb3_out;
  check(audio::read_fsb4(fsb3, fsb3_out, nullptr) && fsb3_out.size() == 2u && fsb3_out[0].offset == 184u &&
            fsb3_out[1].offset == 248u,
        "FM3 FSB3 bank (24B header, tight sample packing) parses cleanly");
  std::vector<uint8_t> fsb3b(24 + 160 + 80, 0u);  // mode=0x2 basic_headers + XMA2 chunks
  fill_hdr(fsb3b, 160u, 80u, 0x2u);
  put16(fsb3b, 24, 116u), put32(fsb3b, 56, 512u), put32(fsb3b, 60, 32u), put32(fsb3b, 72, 0x01000000u);
  put32(fsb3b, 76, 32000u), put16(fsb3b, 86, 1u), put32(fsb3b, 104, 32u), put32(fsb3b, 116, 20u);
  put32(fsb3b, 124, 1u), put32(fsb3b, 140, 768u), put32(fsb3b, 144, 48u), put32(fsb3b, 148, 32u);
  put32(fsb3b, 160, 20u), put32(fsb3b, 168, 1u);
  check(audio::read_fsb4(fsb3b, fsb3_out, nullptr) && fsb3_out.size() == 2u && fsb3_out[1].rate == 32000u &&
            fsb3_out[1].offset == 216u && fsb3_out[1].bytes == 48u,
        "FM3 FSB3 basic_headers (mode=0x2) + XMA2 seek chunks parse cleanly");
  fsb3[3] = '2';
  check(!audio::read_fsb4(fsb3, fsb3_out, nullptr), "NC: corrupt FSB2 magic is rejected");

  audio::SfxEngine sfx(48000);
  auto tx_20k = make_sine_pcm(4500.0, 20015, 20015, 0.5f);
  sfx.set_sample(audio::SfxSoundId::kTireSkidOnRoad, tx_20k);
  audio::VehicleAudioState vs{};
  vs.speed_mph = 45.0f;
  vs.wheels[0] = {.slip_combined = 1.2f, .wheel_rpm = 600.0f, .load = 1.0f};
  std::vector<float> tbuf(4800 * 2u, 0.0f);
  float* buses[audio::kBuses]{};
  buses[int(audio::Bus::kTyres)] = tbuf.data();
  sfx.render(vs, buses, 4800);
  std::fill(tbuf.begin(), tbuf.end(), 0.0f);
  sfx.render(vs, buses, 4800);
  double hi16_p = 0.0;
  for (int k = 61; k <= 120; ++k) {
    double re = 0.0, im = 0.0;
    for (int i = 0; i < 256; ++i) {
      const double a = 6.283185307 * double(k * i) / 256.0;
      const double s = double(tbuf[2 * (1024 + i)]) * (0.5 - 0.5 * std::cos(6.283185307 * double(i) / 256.0));
      re += s * std::cos(a), im -= s * std::sin(a);
    }
    hi16_p += (re * re + im * im) / (128.0 * 128.0);
  }
  const double hi16_rms = std::sqrt(hi16_p);
  std::printf("pass3 20kHz linear_16k_rms=%.5f\n", hi16_rms);
  check(hi16_rms > 0.0048, "FH2 20 kHz bank preserves retail FMOD Ex linear 16 kHz energy (>0.0048 vs 0.00328 cubic)");
  audio::FevEnvelope fm3_l0_load;
  fm3_l0_load.points = {{0.0f, 0.0f, 1u}, {0.193f, 0.0f, 1u}, {0.502f, 1.0f, 1u}, {1.0f, 1.0f, 1u}};
  check(fm3_l0_load.eval(std::clamp(2800.0f / 3.0f, 0.0f, 1.0f)) > 0.99f && fm3_l0_load.eval(0.57f / 3.0f) < 0.01f &&
            fm3_l0_load.eval(1.61f / 3.0f) > 0.99f,
        "FM3 Asphalt/LF Load envelope: raw-N pegs 1.0, unloaded wheelspin silences L0, loaded cornering NC stays 1.0");
  check(audio::AmbienceParams::id_of("PreRace") == audio::AmbienceParams::id_of("PreRaceAmbience") &&
            audio::AmbienceParams::id_of("PreRace") >= 0 &&
            audio::classify_ambience_bed_slot_index("track2d/w2d_ambgen") == 0 &&
            audio::classify_ambience_bed_slot_index("track2d/w2d_prerace") == 5 &&
            audio::classify_ambience_bed_slot_index("track3d/unknown") == -1,
        "FM3 PreRace param & Track2D W2D_AMBGen/W2D_Prerace slot classification (+NC)");
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string fev_src, ch_src, ctx_src;
  check(shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_load_fev.cpp", fev_src) &&
            shift::core::read_text_file(root / "libs/audio/src/sfx/sfx_render_chassis.cpp", ch_src) &&
            shift::core::read_text_file(root / "libs/forzatech_audio/src/forzatech_audio_context.cpp", ctx_src) &&
            fev_src.find("\"TireVelocity\"") != std::string::npos &&
            ch_src.find("kFm3TyreEventLevel") != std::string::npos &&
            ctx_src.find("normalize_wheel_loads_for_tyres") != std::string::npos,
        "FM3 Tires.fev binds TireVelocity, uses kFm3TyreEventLevel, and normalizes raw-Newton wheel loads");
}

void test_pass2_fh2_retail_focus_and_fh1_bit_exact() {
  const auto es = make_test_trash_sound(1, -5.0);
  auto pcm_l = make_sine_pcm(240.0, 4800, 48000, 0.45f), pcm_r = make_sine_pcm(360.0, 4800, 48000, 0.45f);
  auto run_ep = [&](bool retail_chain, uint64_t* hash_out) {
    audio::EnginePlayer ep(es, {{&pcm_l}, {&pcm_r}}, 48000, 850.0, 8950.0);
    ep.master = 1.20;
    ep.retail_focus_chain = retail_chain;
    ep.set({.rpm = 6620.0, .throttle = 1.0, .pos_torque = 1.0, .view = audio::View::kFollow});
    std::vector<float> buf(2048 * 2u, 0.0f);
    ep.render(buf.data(), 2048);
    ep.render(buf.data(), 2048);
    if (hash_out) {
      uint64_t h = 14695981039346656037ull;
      for (float s : buf) {
        uint32_t bits = 0;
        std::memcpy(&bits, &s, sizeof(bits));
        h = (h ^ uint64_t(bits)) * 1099511628211ull;
      }
      *hash_out = h;
    }
    return stereo_rms(buf);
  };
  uint64_t fh1_hash = 0;
  const double rms_fh1 = run_ep(false, &fh1_hash), rms_fh2 = run_ep(true, nullptr);
  const double lift_db = 20.0 * std::log10(std::max(1e-9, rms_fh2) / std::max(1e-9, rms_fh1));
  std::printf("FH1_DEFAULT_RMS=%.5f FH2_RETAIL_RMS=%.5f LIFT_DB=%+.2f FH1_HASH=0x%016llx\n", rms_fh1, rms_fh2, lift_db,
              static_cast<unsigned long long>(fh1_hash));
  check(rms_fh1 > 0.01 && fh1_hash == 0x9b872b047ca37e00ull && lift_db > 3.5 && lift_db < 8.5,
        "FH2 retail_focus_chain lifts TrashDSP engine +3.5..+8.5 dB while FH1 default stays bit-exact");
}

}  // namespace

int main() {
  test_audio_abi_v7_and_auth_mix_safety();
  test_no_hardcoded_fh1_speedzone_trigger_in_audio_context();
  test_fm3_environment_layer_and_playlist_parsing();
  test_fh2_lst_radio_3_stations_silent_and_5_pa_feeds();
  test_disc2_loose_engine_and_harmonic_tuning_vfs();
  test_fm4_audio_descriptor_profile_autodetect_and_vfs_zip();
  test_aud123_catalog_lazy_soundtrack_vo_and_active_reverb();
  test_aud4_abi_v8_torque_pa_and_fh2_fm3_mix_parity();
  test_fh2_fm3_master_dsp_and_auth_mix_without_matrix();
  test_fh2_stereo_exhaust_and_ambient_band3_parity();
  test_fm3_linear_engine_and_single_slot_tires_fev();
  test_pass2_fm3_fsb3_tyre_and_ambience();
  test_pass2_fh2_retail_focus_and_fh1_bit_exact();
  forzatech_audio_v9_tests::run_forzatech_audio_v9_checks(check);
  pass_g_fm3_checks::run_pass_g_checks(check);
  if (g_fail == 0) {
    std::printf("forzatech_audio_multititle_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "forzatech_audio_multititle_tests: %d FAILED\n", g_fail);
  return 1;
}
