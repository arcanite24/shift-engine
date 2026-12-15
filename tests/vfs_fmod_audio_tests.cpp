#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "audio/audio_title_descriptor.h"
#include "audio/fmod_session_engine.h"
#include "audio/vfs_audio_bridge.h"
#include "shift/vfs/vfs.h"

namespace {

int g_fails = 0;

#define CHECK(expr)                                                                        \
  do {                                                                                     \
    if (!(expr)) {                                                                         \
      std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " << #expr << std::endl; \
      ++g_fails;                                                                           \
    }                                                                                      \
  } while (0)

double rms_stereo(const std::vector<float>& pcm) {
  if (pcm.empty()) return 0.0;
  double acc = 0.0;
  for (float s : pcm) acc += double(s) * double(s);
  return std::sqrt(acc / double(pcm.size()));
}

void test_vfs_bridge_and_descriptor() {
  shift::vfs::VirtualFileSystem vfs;
  auto mem = std::make_shared<shift::vfs::MemoryMount>("test");
  const std::string payload = "HELLO_VFS_AUDIO_BRIDGE_1234567890";
  mem->add_file("media/audio/radio/test.txt", std::vector<uint8_t>(payload.begin(), payload.end()));
  mem->add_file("media/audio/cars/Engines/Soundbanks/LOD1/test_exh.fsb",
                std::vector<uint8_t>{'F', 'S', 'B', '4', 0, 0, 0, 0});
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  audio::ScopedVfsAudioMount mount(&vfs);
  CHECK(mount.valid());
  CHECK(audio::is_vfs_audio_path(mount.root() / "media/audio/radio/test.txt"));
  CHECK(audio::io_exists(mount.root() / "media/audio/radio/test.txt"));
  CHECK(!audio::io_exists(mount.root() / "media/audio/radio/missing.txt"));
  uint64_t sz = 0;
  CHECK(audio::io_file_size(mount.root() / "media/audio/radio/test.txt", sz) && sz == payload.size());
  CHECK(audio::io_read_text(mount.root() / "media/audio/radio/test.txt") == payload);
  std::vector<uint8_t> slice;
  CHECK(audio::io_read_range(mount.root() / "media/audio/radio/test.txt", 6, 9, slice));
  CHECK(std::string(slice.begin(), slice.end()) == "VFS_AUDIO");
  const auto listed = audio::io_list_dir(mount.root() / "media/audio/cars/Engines/Soundbanks/LOD1");
  CHECK(listed.size() == 1u);

  const auto fh2_desc = audio::default_audio_title_descriptor("fh2");
  CHECK(fh2_desc.world_key == "Anthem");
  CHECK(fh2_desc.quad_biomes.size() >= 4u);
  CHECK(!fh2_desc.dj_speakers.empty());

  // set_music_pcm must NOT cancel an already-active state or crash when called on inactive engine.
  audio::FmodSessionEngine eng;
  auto stub = std::make_shared<std::vector<float>>(9600u, 0.25f);
  eng.set_music_pcm(stub, 48000);
  eng.set_radio_dj_enabled(true);
  eng.set_satnav_enabled(true);
  CHECK(!eng.has_native_radio());
}

int test_mounted_fh2_vfs_fmod_audio() {
  const char* iso_env = std::getenv("SHIFT_FH2_ISO");
  const char* tu_env = std::getenv("SHIFT_FH2_TU");
  if (!iso_env || !*iso_env || !std::filesystem::exists(iso_env)) {
    std::cout << "SKIP: SHIFT_FH2_ISO not set or missing" << std::endl;
    return 77;
  }
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  auto iso = shift::vfs::XisoMount::open(iso_env, &err);
  CHECK(iso != nullptr);
  if (!iso) return 1;
  vfs.mount(iso, shift::vfs::MountLayer::kBaseDisc);
  if (tu_env && *tu_env && std::filesystem::exists(tu_env)) {
    if (auto tu = shift::vfs::ZipArchiveMount::open(tu_env, &err)) vfs.mount(tu, shift::vfs::MountLayer::kTitleUpdate);
  }

  audio::FmodSessionEngine eng;
  const auto desc = audio::default_audio_title_descriptor("fh2");
  const auto cache_dir = std::filesystem::temp_directory_path() / "shift_m61_vfs_audio_corpus_cache";
  std::string note;
  const bool ok = eng.open(&vfs, {}, cache_dir, desc, "LAM_Huracan_15", {}, 850.0, 8500.0, {9990.0f, 7.0f, -7920.0f},
                           /*wait_for_sfx_decode=*/true, &note);
  std::cout << "[corpus] " << note << std::endl;
  CHECK(ok);
  if (!ok) return 1;
  CHECK(eng.active());
  CHECK(eng.has_native_radio());
  CHECK(eng.has_vo_player());
  CHECK(eng.has_satnav());

  // 1. Verify native Radio music + station switching directly over VFS (Radio_Music.fsb + Radio_VO_EN.fsb).
  eng.set_music_gain(1.0f);
  eng.set_radio_off(false);
  eng.set_radio_dj_enabled(true);
  std::vector<float> buf(4800u * 2u, 0.0f);
  for (int i = 0; i < 6; ++i) eng.render_stereo_block(buf.data(), 4800u);
  const std::string lbl0 = eng.now_playing_label();
  std::cout << "[corpus] radio now_playing=" << lbl0 << " rms=" << rms_stereo(buf) << std::endl;
  CHECK(!lbl0.empty() && lbl0 != "Radio Off");
  CHECK(rms_stereo(buf) > 1e-4);

  eng.radio_press(1);
  for (int i = 0; i < 4; ++i) eng.render_stereo_block(buf.data(), 4800u);
  const std::string lbl1 = eng.now_playing_label();
  std::cout << "[corpus] radio after press(+1)=" << lbl1 << std::endl;
  CHECK(lbl1 != lbl0);

  // 2. Verify Radio DJ VO subsound + ImmediateDialogue decodes directly from VFS Radio_VO_EN.fsb.
  CHECK(eng.play_radio_vo_subsound(83u, 0.9f));
  eng.radio_trigger_immediate("DJOffTheBoat");

  // 3. Verify Game VO (VO_EN_Stream.fsb) + ANNA SatNav (SatNav_EN.fsb) render non-zero audio over VFS.
  eng.set_engine_gain(0.0f);
  eng.set_music_gain(0.0f);
  eng.set_radio_off(true);
  eng.trigger_vo("AutoshowGreet", true);
  eng.trigger_satnav(audio::SatNavCue::kTurnLeft);
  double vo_peak_rms = 0.0;
  for (int i = 0; i < 15; ++i) {
    eng.render_stereo_block(buf.data(), 4800u);
    vo_peak_rms = std::max(vo_peak_rms, rms_stereo(buf));
  }
  std::cout << "[corpus] vo+satnav peak_rms=" << vo_peak_rms << std::endl;
  CHECK(vo_peak_rms > 1e-4);

  eng.shutdown();
  return g_fails == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") corpus = true;
  }
  if (corpus) return test_mounted_fh2_vfs_fmod_audio();
  test_vfs_bridge_and_descriptor();
  return g_fails == 0 ? 0 : 1;
}
