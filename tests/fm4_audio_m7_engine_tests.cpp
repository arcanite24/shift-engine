// Wave 4 M7 engine tests: FM4 20-category mixer contract (including gameActiveAero),
// retail AudioEngineConfig.xml / ungrouped AudioMixerSnapshots.xml / <321DSPConfig> parsing,
// VO ducking scalar mapping, 100% VFS Autovista/Homespace/VO_DLC/FEV1 0x00400000 resolution,
// and negative controls (zero resolve_host_path, zero Q020 sine-wave oscillators).
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "audio/audio_title_descriptor.h"
#include "audio/fev.h"
#include "audio/fm4_audio_contract.h"
#include "audio/snapshot_routing.h"
#include "audio/snapshots.h"
#include "shift/forzatech_audio_api.h"
#include "shift/vfs/vfs.h"

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_repo_file(const char* rel) {
  const std::filesystem::path p = std::filesystem::path(SHIFT_SOURCE_ROOT) / rel;
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  std::ostringstream oss;
  oss << f.rdbuf();
  return oss.str();
}

void test_20_category_table_and_vo_ducking() {
  const auto specs = audio::fm4_audio_category_specs();
  check(specs.size() == 20u, "FM4 audio contract exposes all 20 CAudioEngine categories");
  check(std::string_view(specs[0].config_attr) == "gamePlayerEngine" &&
            std::fabs(specs[0].retail_default - 0.60f) < 1e-5f && specs[0].isolate_in_native_driving,
        "slot 0 = gamePlayerEngine (0.60, isolated)");
  check(std::string_view(specs[9].config_attr) == "gameActiveAero" &&
            std::fabs(specs[9].retail_default - 0.55f) < 1e-5f && specs[9].isolate_in_native_driving,
        "slot 9 = gameActiveAero (0.55, new FM4 category)");
  check(!specs[15].isolate_in_native_driving && !specs[16].isolate_in_native_driving &&
            !specs[17].isolate_in_native_driving && !specs[18].isolate_in_native_driving,
        "menuMusic/menuMovieMusic/menuUI/gameUI stay untouched during native driving isolation");

  std::array<float, audio::kFm4AudioCategoryCount> live{};
  for (const auto& s : specs) live[s.index] = s.retail_default;
  std::array<float, audio::kCategories> mapped{};
  float aero_gain = 0.0f;
  audio::map_fm4_auth_category_gains(live, 0.40f, mapped, &aero_gain);
  check(std::fabs(mapped[size_t(audio::Category::kFocusCar)] - 0.24f) < 1e-4f,
        "VO duck scalar 0.40 scales FocusCar (0.60 * 0.40 = 0.24)");
  check(std::fabs(aero_gain - 0.22f) < 1e-4f, "VO duck scalar 0.40 scales gameActiveAero (0.55 * 0.40 = 0.22)");
  check(std::fabs(mapped[size_t(audio::Category::kCarWind)] - 0.22f) < 1e-4f,
        "CarWind reflects max(gameCarWind, gameActiveAero) * vo_duck");
  // Negative control 1: VO ducking must NOT attenuate VO, MenuMusic, or GameUI.
  check(std::fabs(mapped[size_t(audio::Category::kVO)] - 1.0f) < 1e-4f &&
            std::fabs(mapped[size_t(audio::Category::kGameUI)] - 0.70f) < 1e-4f &&
            std::fabs(mapped[size_t(audio::Category::kMenuMusic)] - 0.70f) < 1e-4f,
        "NC1: VO ducking keeps VO, MenuMusic, and GameUI unattenuated");
}

void test_fm4_xml_parsing_config_snapshots_and_dsp() {
  const char* kCfgXml =
      R"(<AudioEngineConfig gamePlayerEngine="0.6" gameOpponentEngine="1.0" gameTransmission="0.6"
         gameEngineDamage="0.3" gameBackfire="1.0" gameSuperCharger="0.5" gameTurbo="0.5"
         gameSuspension="0.3" gameCarWind="0.5" gameActiveAero="0.55" gameTire="0.5"
         gameCollision="0.6" gameAmbientDynamic="0.3" gameAmbientStatic="0.8" gameMusic="0.7"
         menuMusic="0.4" menuMovieMusic="0.7" menuUI="0.7" gameUI="0.7" defaultAudioCue="0.0"
         carOnCarCollisionModifier="6.0" carBottomoutCollisionVal="4.0" />)";
  audio::Fm4AudioConfigGains cfg{};
  check(audio::parse_fm4_audio_engine_config(kCfgXml, cfg) && cfg.parsed,
        "parse_fm4_audio_engine_config parses all 20 FM4 gains");
  check(std::fabs(cfg.gains[9] - 0.55f) < 1e-5f && std::fabs(cfg.gains[13] - 0.80f) < 1e-5f &&
            std::fabs(cfg.car_on_car_collision_mod - 6.0f) < 1e-5f,
        "parsed gameActiveAero=0.55, gameAmbientStatic=0.80, carOnCarCollisionModifier=6.0");

  // FM4 retail ungrouped AudioMixerSnapshots.xml format (<Crash>, <Topspeed>, <EnterZone>, <ExitZone>, <MusicHighpass>).
  const char* kSnapXml = R"(
<MixSnapshots>
  <Crash threshold="50.0" drop="12.0">
    <FocusCar active="1" destvolume="0.0" fadetime="0.0" returntime="0.3" returnfadetime="1.0"/>
    <GameMusic active="1" destvolume="0.0" fadetime="0.0" returntime="2.0" returnfadetime="3.0"/>
  </Crash>
  <Topspeed threshold="0.70" holdtime="200">
    <CarWind active="1" destvolume="1.0" fadetime="0.0" returntime="0.0" returnfadetime="0.0"/>
    <GameMusic active="1" destvolume="0.9" fadetime="0.0" returntime="0.0" returnfadetime="0.0"/>
  </Topspeed>
  <EnterZone>
    <OppCar active="1" destvolume="0.8" fadetime="0.0" returntime="0.0" returnfadetime="0.0"/>
  </EnterZone>
  <ExitZone>
    <OppCar active="1" destvolume="1.0" fadetime="0.0" returntime="0.0" returnfadetime="0.0"/>
  </ExitZone>
  <MusicHighpass fadeinrate="3.0" fadeoutrate="33.0" zonefilterlevel="200.0"/>
</MixSnapshots>)";
  audio::SnapshotMatrix matrix;
  std::string err;
  check(matrix.parse(kSnapXml, &err) && matrix.snapshot_count() == 4,
        "SnapshotMatrix::parse accepts FM4 ungrouped AudioMixerSnapshots.xml (4 snapshots)");
  check(std::fabs(matrix.dynamics().music_hp_cutoff - 200.0f) < 1e-3f &&
            std::fabs(matrix.dynamics().top_speed_threshold - 0.70f) < 1e-3f,
        "SnapshotMatrix captures FM4 top-level MusicHighpass and Topspeed threshold");
  check(matrix.activate("EnterZone") && std::fabs(matrix.gain(audio::Category::kOppCar) - 0.8f) < 1e-4f,
        "FM4 EnterZone snapshot activates and attenuates OppCar to 0.8");

  // Negative control 2: unknown ungrouped XML tag must be rejected, not silently mapped.
  audio::SnapshotMatrix bad_matrix;
  check(!bad_matrix.parse("<MixSnapshots><BogusUnknownSnap><FocusCar active=\"1\" "
                          "destvolume=\"0.1\"/></BogusUnknownSnap></MixSnapshots>",
                          nullptr),
        "NC2: unknown ungrouped snapshot tag is rejected cleanly");

  // FM4 GlobalDSPConfig.xml uses <321DSPConfig> instead of <ThreeTwoOneDSPConfig>.
  const char* kDspXml = R"(
<GlobalDSPConfig>
  <RewindDSPConfig Bypass="0" Gain="0.30" Bandwidth="3.36" Center="3772.0"/>
  <321DSPConfig Bypass="0" Gain="0.10" Bandwidth="3.36" Center="3772.0" FilterStartTime="6.5" FilterEndTime="9.5"/>
</GlobalDSPConfig>)";
  audio::GlobalDspConfig dsp{};
  check(dsp.parse(kDspXml, nullptr) && !dsp.countdown.bypass && std::fabs(dsp.countdown.gain - 0.10f) < 1e-4f &&
            std::fabs(dsp.countdown.center - 3772.0f) < 1e-2f,
        "GlobalDspConfig parses FM4 <321DSPConfig> countdown filter");
}

void test_vfs_only_homespace_autovista_and_vodlc_paths() {
  auto mem = std::make_shared<shift::vfs::MemoryMount>("fm4_audio_vfs");
  mem->add_text("media/tracks/homespace04/bin.zip", "stub");
  mem->add_text("media/tracks/topgear/bin.zip", "stub");
  mem->add_text("media/audio/homespace/environment/hs_env_desert.fev", "FEV1");
  mem->add_text("media/audio/homespace/homespacecaraudio.xml", "<ui4audio/>");
  mem->add_text("media/audio/homespace/homespaceenvaudio.xml", "<ui4audio/>");
  mem->add_text("media/audio/homespace/homespacecarvo.xml", "<ui4audio/>");
  mem->add_text("media/audio/homespace/vehicle/vip_viper_13.fev", "FEV1");
  mem->add_text("media/audio/homespace/vehicle/vip_viper_13_en.fev", "FEV1");
  mem->add_text("media/audio/homespace/vehicle/hyu_veloster_12.fev", "FEV1");
  mem->add_text("media/audio/homespace/vehicle/bmw_m5_12.fev", "FEV1");
  mem->add_text("media/audio/vo/en/vo_dlc.fev", "FEV1");
  mem->add_text("media/audio/cars/tires/tires.fev", "FEV1");
  mem->add_text("media/audio/cars/activeaero/activeaero.fev", "FEV1");
  mem->add_text("media/audio/music/iemusic/iemusic.fev", "FEV1");
  mem->add_text("media/audio/disc2music/iemusic.fev", "FEV1");
  mem->add_text("media/audio/music/environmentlayermapping.xml", "<Map/>");
  mem->add_text("media/audio/music/inracelayer1playlist.xml", "<List/>");
  mem->add_text("media/audio/music/inracelayer2playlist.xml", "<List/>");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc, 0);

  const auto vip = audio::resolve_fm4_audio_vfs_paths(vfs, "VIP_Viper_13_SLOD", "EN");
  check(vip.homespace_track_zips.size() == 2u, "resolves mounted FM4 homespace/studio bin.zips via VFS");
  check(vip.homespace_env_fev == "media/audio/homespace/environment/hs_env_desert.fev",
        "resolves Homespace environment FEV via VFS");
  check(vip.autovista_car_fev == "media/audio/homespace/vehicle/vip_viper_13.fev" &&
            vip.autovista_car_vo_fev == "media/audio/homespace/vehicle/vip_viper_13_en.fev",
        "resolves VIP_Viper_13 Autovista bank (stripping _SLOD) + localized EN VO bank via VFS");
  check(vip.vo_dlc_fev == "media/audio/vo/en/vo_dlc.fev", "resolves Porsche VO_DLC.fev via VFS");
  check(vip.tires_fev == "media/audio/cars/tires/tires.fev" &&
            vip.active_aero_fev == "media/audio/cars/activeaero/activeaero.fev" &&
            vip.ie_music_fev == "media/audio/music/iemusic/iemusic.fev",
        "resolves Disc 1 Tires, ActiveAero, and IEmusic FEV1 paths via VFS");

  const auto hyu = audio::resolve_fm4_audio_vfs_paths(vfs, "HYU_Veloster_12", "FR");
  const auto bmw = audio::resolve_fm4_audio_vfs_paths(vfs, "BMW_M5_12", "DE");
  check(hyu.autovista_car_fev == "media/audio/homespace/vehicle/hyu_veloster_12.fev" &&
            bmw.autovista_car_fev == "media/audio/homespace/vehicle/bmw_m5_12.fev",
        "resolves HYU_Veloster_12 and BMW_M5_12 Autovista banks via VFS");
  check(hyu.vo_dlc_fev == "media/audio/vo/en/vo_dlc.fev", "falls back to EN VO_DLC.fev when FR bank absent");

  // Negative control 3: missing car Autovista bank must return empty path (zero silent substitution).
  const auto missing = audio::resolve_fm4_audio_vfs_paths(vfs, "NONEXISTENT_CAR_99", "EN");
  check(missing.autovista_car_fev.empty() && missing.autovista_car_vo_fev.empty(),
        "NC3: missing Autovista car bank returns empty path instead of silent substitution");

  // Negative control 4: forzatech_audio_mount.cpp must never call resolve_host_path (100% VFS!).
  const std::string mount_src = read_repo_file("libs/forzatech_audio/src/forzatech_audio_mount.cpp");
  check(!mount_src.empty() && mount_src.find("resolve_host_path") == std::string::npos,
        "NC4: forzatech_audio_mount.cpp has zero resolve_host_path calls (100% VFS)");

  // Negative control 5 (Q020): fm4_audio_contract.cpp must contain zero sine-wave oscillator synthesis.
  const std::string contract_src = read_repo_file("libs/audio/src/fm4_audio_contract.cpp");
  check(!contract_src.empty() && contract_src.find("std::sin") == std::string::npos &&
            contract_src.find("sinf(") == std::string::npos,
        "NC5 (Q020): fm4_audio_contract.cpp has zero synthetic sine-wave oscillators");
}

void test_retail_fm4_disc_audio_assets_if_present() {
  const std::filesystem::path fm4_audio = "C:/Users/neri/code/crimson-shift/.local/game/disc/Media/Audio";
  std::error_code ec;
  if (!std::filesystem::exists(fm4_audio / "AudioEngineConfig.xml", ec)) return;

  auto read_text = [](const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream oss;
    oss << f.rdbuf();
    return oss.str();
  };

  audio::Fm4AudioConfigGains cfg{};
  check(audio::parse_fm4_audio_engine_config(read_text(fm4_audio / "AudioEngineConfig.xml"), cfg),
        "retail FM4 AudioEngineConfig.xml parses cleanly");
  check(std::fabs(cfg.gains[9] - 0.55f) < 1e-4f, "retail FM4 gameActiveAero == 0.55");

  audio::SnapshotMatrix matrix;
  check(matrix.parse(read_text(fm4_audio / "AudioMixerSnapshots.xml"), nullptr) && matrix.snapshot_count() == 4,
        "retail FM4 AudioMixerSnapshots.xml parses all 4 ungrouped snapshots");

  audio::GlobalDspConfig dsp{};
  check(dsp.parse(read_text(fm4_audio / "GlobalDSPConfig.xml"), nullptr) && !dsp.countdown.bypass,
        "retail FM4 GlobalDSPConfig.xml parses <321DSPConfig>");

  audio::FevProject tires_fev{};
  check(audio::load_fev(fm4_audio / "cars" / "Tires" / "tires.fev", tires_fev, nullptr) &&
            tires_fev.version == audio::kFm4FevVersion && !tires_fev.events.empty(),
        "retail FM4 cars/Tires/tires.fev parses as FEV1 0x00400000");

  audio::FevProject aero_fev{};
  check(audio::load_fev(fm4_audio / "cars" / "ActiveAero" / "activeaero.fev", aero_fev, nullptr) &&
            aero_fev.version == audio::kFm4FevVersion && !aero_fev.events.empty(),
        "retail FM4 cars/ActiveAero/activeaero.fev parses as FEV1 0x00400000");

  audio::FevProject hs_fev{};
  check(audio::load_fev(fm4_audio / "homespace" / "Environment" / "hs_env_desert.fev", hs_fev, nullptr) &&
            hs_fev.version == audio::kFm4FevVersion,
        "retail FM4 homespace/Environment/hs_env_desert.fev parses as FEV1 0x00400000");

  audio::FevProject car_hs_fev{};
  check(audio::load_fev(fm4_audio / "homespace" / "Vehicle" / "fer_f142_10.fev", car_hs_fev, nullptr) &&
            car_hs_fev.version == audio::kFm4FevVersion,
        "retail FM4 homespace/Vehicle/fer_f142_10.fev parses as FEV1 0x00400000");
}

}  // namespace

int main() {
  static_assert(SHIFT_FORZATECH_AUDIO_ABI_VERSION == 7u, "Audio ABI must remain frozen at v7");
  test_20_category_table_and_vo_ducking();
  test_fm4_xml_parsing_config_snapshots_and_dsp();
  test_vfs_only_homespace_autovista_and_vodlc_paths();
  test_retail_fm4_disc_audio_assets_if_present();
  if (g_failures == 0) {
    std::printf("fm4_audio_m7_engine_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fm4_audio_m7_engine_tests: %d FAILED\n", g_failures);
  return 1;
}
