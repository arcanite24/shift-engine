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

#include "audio/audio_title_descriptor.h"
#include "audio/fm3_music_playlist.h"
#include "audio/multi_title_audio.h"
#include "audio/radio.h"
#include "audio/snapshots.h"
#include "audio/sources.h"
#include "forzatech_audio_mount.h"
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
  static_assert(SHIFT_FORZATECH_AUDIO_ABI_VERSION == 7u, "Audio ABI must be v7");
  static_assert(SHIFT_AUDIO_CATEGORY_COUNT == 22u, "FH1 SHIFT_AUDIO_CATEGORY_COUNT must remain 22u");
  static_assert(SHIFT_AUDIO_GROUP_COUNT == 10u, "FH1 SHIFT_AUDIO_GROUP_COUNT must remain 10u");
  static_assert(SHIFT_AUDIO_MAX_CATEGORIES == 32u, "SHIFT_AUDIO_MAX_CATEGORIES must be 32u");
  static_assert(SHIFT_AUDIO_MAX_GROUPS == 16u, "SHIFT_AUDIO_MAX_GROUPS must be 16u");

  // Negative control: wrong ABI version must fail loudly.
  ShiftAudioContext* bad_ctx = nullptr;
  char err[128] = {};
  check(shift_audio_create(6u, &bad_ctx, err, sizeof(err)) != 0 && bad_ctx == nullptr,
        "neg_ctrl: shift_audio_create rejects stale ABI v6");

  // Valid ABI v7 create/destroy + null-guard checks on shift_audio_set_world.
  ShiftAudioContext* ctx = nullptr;
  check(shift_audio_create(SHIFT_FORZATECH_AUDIO_ABI_VERSION, &ctx, err, sizeof(err)) == 0 && ctx != nullptr,
        "shift_audio_create succeeds for ABI v7");
  const float spawn[3] = {10.0f, 1.0f, 20.0f};
  check(shift_audio_set_world(ctx, "LagunaSeca", "Ribbon_00", spawn) == -2,
        "neg_ctrl: shift_audio_set_world returns -2 before mount");
  check(shift_audio_set_world(ctx, nullptr, "Ribbon_00", spawn) == -1,
        "neg_ctrl: shift_audio_set_world rejects null world_name");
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

}  // namespace

int main() {
  test_audio_abi_v7_and_auth_mix_safety();
  test_no_hardcoded_fh1_speedzone_trigger_in_audio_context();
  test_fm3_environment_layer_and_playlist_parsing();
  test_fh2_lst_radio_3_stations_silent_and_5_pa_feeds();
  test_disc2_loose_engine_and_harmonic_tuning_vfs();
  test_fm4_audio_descriptor_profile_autodetect_and_vfs_zip();
  if (g_fail == 0) {
    std::printf("forzatech_audio_multititle_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "forzatech_audio_multititle_tests: %d FAILED\n", g_fail);
  return 1;
}
